# Sprint 3 — Rebalance Architecture & Harden Training (`MDL-01..04`, `TRN-01..08`, `CUDA-02..07`)

> **Goal:** Replace the over-wide, shallow `4L × D=2048` MHA geometry (`512:1` width/depth, `47.6%` dead vocab rows) with a deep, balanced **`12L × D=1024, FFN=3072, 16Q/4KV (4:1 GQA)`** architecture, and fix every training-math, checkpointing, and CUDA kernel bug before launching the clean Stage-1 Base pretraining run.
> **Exit Gate:** `12L × D=1024` 4:1 GQA trains at `>= 25k tok/s` in `< 6 GB` VRAM | `0%` wasted embedding rows | GQA finite-difference gradient check passes (`<= 5%` rel error) | `Rolling` tracks true loss | Crash-atomic + best-val checkpoints work.

---

## 1. Rebalance Geometry & Eliminate Dead Embedding Rows (`MDL-01`, `MDL-02`)

### Why This Matters
`4L × D=2048` (`285M` params) is too shallow for multi-step reasoning and too wide for `10M–100M` tokens. Moving to **`12L × D=1024, FFN=3072, H=16, KV=4`** makes the network **3× deeper** while shrinking active params to `~151M` (with GQA)—fitting full FP32 AdamW in `~3.0 GB` VRAM and leaving room for micro-batching `B=2–4`. Also, `config::default_vocab_size = 32768` currently wastes `~511 MB` VRAM on unused rows above your active vocab.

### Where
- `core/include/shared_params.h:28–100` (`AXIOM_TOKEN_DIM`, `AXIOM_FFN_DIM`, `AXIOM_NUM_HEADS`, `AXIOM_NUM_KV_HEADS`, `AXIOM_Weight_LAYERS`)
- `core/include/config.hpp:103, 122, 143` (`default_token_budget`, `default_vocab_size`)
- `core/src/ai.cpp:428–430` (`resize_vocabulary`) & `core/src/main.cpp:2395`

### What & How
1. **Introduce a `ModelProfile` config struct (`MDL-01`):**
   - Update defaults (or make them CLI-selectable via `--layers`, `--dim`, `--ffn`, `--heads`, `--kv-heads`) to **`12L, D=1024, FFN=3072, H=16, KV=4, HEAD_DIM=64, S=1024`**.
   - Persist `num_layers`, `hidden_dim`, `ffn_dim`, `num_q_heads`, `num_kv_heads` in the checkpoint header (`TXF4`) so loading any checkpoint automatically configures the exact geometry without recompiling.
2. **Tightly align allocated vocabulary (`MDL-02`):**
   - When a corpus vocabulary is built/loaded, compute `needed_vocab = compute_active_vocabulary(input, 0)` and round up to a 128-multiple (`(needed_vocab + 127) & ~127`) instead of forcing `32,768`.
   - Keep `default_vocab_size` only as a fallback when no corpus vocabulary exists.

### Mentoring Tips & Pitfalls
- **Tensor Core alignment:** Keep `D`, `FFN`, and `vocab_size` divisible by `128` (and `HEAD_DIM = D / H = 64`) so CUTLASS BF16 Tensor Core tiles stay at peak saturation (`~90%+` MFU).

---

## 2. Native 4:1 GQA in Training Forward/Backward & KV-Cache (`MDL-03`, `MDL-04`)

### Why This Matters
`shared_params.h:36–37` already declares `NUM_HEADS` and `NUM_KV_HEADS`, and `rope.cu:43–44` already supports distinct Q/KV head counts—yet native training still hardcodes full MHA (`kv_dim == D`), bloating attention weights by 37.5% and KV cache by **4×**.

### Where
- `core/src/CUDA/util/memory_allocation.cu` (`allocate_transformer_weights` K/V shapes)
- `core/src/CUDA/kernel/forward_pass.cu` (`transformer_forward_block`, attention forward, `cached_attention_step`)
- `core/src/CUDA/kernel/backward_pass.cu` (`transformer_backward_block`, attention backward)
- `core/src/ai.cpp` (`TXF4` checkpoint save/load)

### What & How
1. **Parameterize `kv_dim = num_kv_heads * head_dim`:**
   - Allocate `W_k`, `W_v` as `[D × kv_dim]` (and corresponding gradients/AdamW buffers).
   - In forward attention, map each query head `qh` to KV head `kvh = qh / group_size` (`group_size = num_q_heads / num_kv_heads = 4`).
   - In backward attention, **accumulate** `dK` and `dV` across all `group_size` query heads that share `kvh` (either via a clean reduction over the 4 query heads per KV head or `atomicAdd` into FP32 `dK`/`dV` scratch before BF16 cast).
   - Update `cached_attention_step` / FlashDecoding to index `kvh = qh / group_size` (instant 4× KV cache savings!).
2. **Optional optimizer memory savings (`MDL-04`):**
   - If you want `16L+` or `B=2–4` micro-batches on 12 GB VRAM, add `--bf16-moments` (or blockwise 8-bit `m`/`v`) and/or activation checkpointing per layer.

### Mentoring Tips & Pitfalls
- **Never skip the gradient check on GQA backward:** The #1 bug in GQA backward is forgetting to sum gradients across all 4 query heads per KV head (or dividing by `group_size` by mistake—it's a **sum**, not an average!). Verify with `test_forward_backward.exe` (`<= 5%` rel error across all 11 parameter groups).

---

## 3. Fix Training Loop Math, Validation, Seeds & Atomic Checkpoints (`TRN-01..08`)

### Where
- `core/src/main.cpp:1544–1551, 1707, 2421, 2436` (`rolling_loss`, early stop, seed, vocab save)
- `core/src/training.cpp:74, 264–368, 506–532, 594–639` (seeds, partial flush, atomic save, `evaluate_validation`)
- `core/util/optimizer.cpp:214–338` (phase jitter, atomic locks, `memcpy` target read)
- `core/util/parser.cpp:1020` (doc-level validation split)
- `core/src/CUDA/kernel/backward_pass.cu:3376` (`matrix_decay`)

### What & How
1. **Fix lagging `rolling_loss` EMA (`TRN-01`):** In `main.cpp:1551`, replace `0.95 * rolling + 0.05 * current` (which only runs once every 1,000 steps!) with bias-corrected `alpha = 0.25` (`rolling / (1 - 0.75^k)`) or a 4-window moving average so `Rolling` tracks `Loss` within `±0.15`.
2. **Document-level validation + 128–256 windows (`TRN-02`):** Hold out contiguous end-of-document blocks (or whole documents when `>= 20` files) and raise `evaluate_validation` (`training.cpp:594`) from `32` windows to `128` mid-epoch / `256` at epoch end.
3. **Epoch phase jitter & UB fixes (`TRN-03`):** On each epoch wrap in `optimizer.cpp`, offset start by `epoch_offset = rng() % context_window_size` so 1024-token seams aren't frozen across epochs; use `compare_exchange_strong` for buffer locks and `std::memcpy` instead of `reinterpret_cast<uint32_t*>` at `L338`.
4. **Wire `--seed` (`TRN-04`):** Pass `this->random_seed` instead of hardcoded `config::default_transformer_randomizer_seed` (`42U`) / `1337U` at `training.cpp:74, 639`.
5. **Crash-atomic + best-val + optimizer checkpoints (`TRN-05`, `TRN-06`):**
   - Never call `std::filesystem::remove(dst)` before renaming `.tmp` (`training.cpp:508`)—use `MoveFileExW(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` on Windows.
   - Wrap temporary `host_embeddings` (`training.cpp:331–368`) in RAII so error returns don't leak 256 MB.
   - Save `weights_best.axiom` whenever validation loss improves, and optionally write `optimizer.axiom` (`step_count`, `m`, `v`) for seamless resume.
6. **Stronger regularization & clean partial flush (`TRN-07`, `TRN-08`):**
   - Bump `matrix_decay` in `backward_pass.cu:3376` from `0.01f` → **`0.1f`** (keep `0.0f` on RMSNorm scales).
   - In `flush_accumulated_gradients` (`training.cpp:264`), rescale partial `k < 16` accumulated grads by `float(accum_steps) / float(k)` before `apply_global_adamw`.

---

## 4. Fix CUDA Kernel, RMSNorm & Allocator Bugs (`CUDA-02..07`)

### Where
- `core/src/CUDA/kernel/forward_pass.cu:369, 928, 1485–1517, 2282–2445, 2587–2608`
- `core/src/CUDA/kernel/backward_pass.cu:501–503, 686–750, 987, 1525, 1637, 3135, 3243, 3366`
- `core/src/CUDA/util/caching_allocator.cu:164–411`
- `core/src/CUDA/kernel/cuda_graph_capture.cu:106–306` & `moe_router.cu` & `core/include/tensor.hpp`

### What & How
1. **RMSNorm warp UB (`CUDA-02`):** Round `norm_threads` up to a multiple of 32 (`min(1024, max(32, ((dim + 31) / 32) * 32))`) at all 6 launch sites so `__shfl_down_sync(0xffffffff, ...)` never reads inactive lanes.
2. **RMSNorm backward `y / gamma` bug (`CUDA-03`):** In `backward_rms_norm` (`backward_pass.cu:686–750`), pass pre-norm input `x` + `inv_rms` and compute `x_hat = x * inv_rms` directly instead of `y / gamma` (which permanently kills `d_gamma` when `|gamma| <= 1e-6`).
3. **Propagation & 64-bit indexing (`CUDA-04`):** Check every `batched_gemm_multiply` / `swiglu_forward` `bool` return, update `xform_seq_elements` *after* allocation succeeds, and cast `safe_id * hidden_dim` / `row * K` to `size_t` / `int64_t`.
4. **Allocator & Graph safety (`CUDA-05`, `CUDA-06`, `CUDA-07`):**
   - Track `bool is_async` on fallback allocations in `caching_allocator.cu` so `cudaMalloc` blocks call `cudaFree` (not `cudaFreeAsync`), defer coalescing during graph capture, and call `shutdown_vram_allocator()` before `main()` exits.
   - Switch `cuda_graph_capture.cu` to `cudaStreamCaptureModeThreadLocal`; fix `s_dead[8]` → `[32]` in `backward_pass.cu:501–503`, `active_step` freeze when `layer_count == 0`, and `poll_loss_telemetry` over-zeroing in `download.cu:246–268`.

### How to Verify Sprint 3
```powershell
mingw32-make -C core all test
.\core\test_forward_backward.exe   # Verify GQA + RMSNorm grad checks <= 5% rel error
compute-sanitizer --tool memcheck .\core\test_loss.exe
```
