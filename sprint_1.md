# Sprint 1 — Fix Chat Runtime & Inference Speed (`INF-01..08`, `CUDA-01`)

> **Goal:** Eliminate the `4.7s` Turn-3 TTFT stall and `110 t/s` decode collapse, fix chat formatting/RoPE/stop-token bugs, and reclaim `~6.45 GB` of pinned training VRAM before touching corpus or retraining.
> **Exit Gate:** Turn 1/2/3 TTFT `< 50 ms` | Steady decode `>= 350–500 t/s` at `ctx=1024` | Zero RoPE overflow past trained context | `> 10,000 MB` free VRAM in Benchmark after training | 1-token answers (`"4"`) stop cleanly on `<EOS>`/`<|im_end|>`.

---

## 1. Kill the `4.7s` TTFT Stall: KV Prefix Caching + Batched Prompt Prefill (`INF-01`)

### Why It's Broken Today

Right now, trained `AI::generate` has **no prefix cache**. Every chat turn re-runs `step_trained_transformer(history[pos], pos, ...)` from `pos = 0` one token at a time. Each `M=1` call launches `64×64×32` CUTLASS GEMM tiles (wasting 63/64 rows) and streams all `~436 MB` of BF16 weights from VRAM per token—reading `~469 GB` on Turn 3 (`4,705 ms`).

### Where

- `core/include/ai.hpp:144–155` (KV cache state on `AI`)
- `core/src/ai.cpp:582–662` (`release_trained_cache`, `step_trained_transformer`)
- `core/src/interface.cpp:697–768` (cache capacity growth & prefill loop at `L728`)
- `core/src/CUDA/kernel/forward_pass.cu:2221, 2517–2756` (`transformer_forward_block`, `forward_trained_step`)
- `core/src/main.cpp:696–702` (`clear` / `reset` chat commands)

### What & How

1. **Track cached prefix tokens on `AI`:**
   - Add `std::vector<uint32_t> cached_prefix_tokens;` to `AI`. DONE as void* vector, entered token must be uint32_t, entry gate must be check for type

   - Clear `cached_prefix_tokens` inside `release_trained_cache()` (`ai.cpp:582`), DONE -- AS void* 

     `load_weights()`, `reset_weights()`, and add a public `clear_attention_cache()` called when the user types `clear`/`reset` in `main.cpp:699`. DONE

2. **Compute longest matching prefix in `interface.cpp:715–732`:**
   - Compare `cached_prefix_tokens` against `history` element-by-element to find `prefix_match`.
   - **Critical rule:** Clamp `prefix_match = std::min(prefix_match, history.size() - 1)` so the **last** prompt token is always evaluated to produce fresh logits for sampling!
   - If `prefix_match < cached_prefix_tokens.size()`, truncate `cached_prefix_tokens.resize(prefix_match)` and only prefill `history[prefix_match .. history.size() - 1]`.
3. **Add batched prefill `forward_trained_prefill(...)` in `forward_pass.cu`:**
   - Mirror `transformer_forward_block` (`forward_pass.cu:2221`), taking `(d_token_ids, start_pos, count, key_caches, value_caches, ...)`.
   - Run batched Tensor Core GEMMs (`M = count`) for Q/K/V/O/Gate/Up/Down so all `count` tokens share one weight read.
   - Apply RoPE with `base_position = start_pos` (so token `i` gets position `start_pos + i`).
   - Write K/V slices directly into `key_caches[l]` / `value_caches[l]` at rows `[start_pos .. start_pos + count - 1]`.
   - Run causal attention where query `start_pos + i` attends to cached keys `[0 .. start_pos + i]`.
   - Compute LM-head logits **only** for the final token row `count - 1` (don't waste a `[count × V]` GEMM when you only sample from the last token).

### Mentoring Tips & Pitfalls

- **Validate numerical parity first:** Write a quick test comparing logits from `forward_trained_prefill(tokens, 0, N)` against calling `step_trained_transformer` `N` times sequentially. Max diff should be `<= 1e-2` in BF16. If it's larger, check RoPE `base_position` offset or causal mask indexing (`k_pos <= start_pos + q_idx`).
- **Pre-allocate once:** In `interface.cpp:697–706`, allocate `trained_cache_capacity` directly to `trained_max_context` (`1024`) on Turn 1 instead of growing mid-chat and invalidating your prefix cache on Turn 2.

---

## 2. Fix Decode Speed Collapse: Split-K FlashDecoding + `M=1` GEMV (`INF-02`)

### Why It's Broken Today

`cached_attention_step<<<num_heads, 32>>>` (`forward_pass.cu:2456, 2662`) launches only `32 × 32 = 1,024` threads total (<3% SM occupancy on RTX 4080's 58 SMs) with unvectorized 2-byte BF16 loads, adding `~5.2 ms` per 1,000 cached tokens. Meanwhile, `forward_trained_step` dispatches `64×64×32` CUTLASS GEMM for `M=1` (only `145.7 GB/s` / `33.7%` bus saturation).

### Where

- `core/src/CUDA/kernel/forward_pass.cu:2456–2515` (`cached_attention_step`)
- `core/src/CUDA/kernel/forward_pass.cu:2629–2723` (`forward_trained_step` projections)

### What & How

1. **Rewrite `cached_attention_step` with Split-K FlashDecoding:**
   - Split the KV sequence `[0 .. context_length - 1]` into `num_splits` chunks (e.g., `8` or `16` splits when `context_length >= 128`).
   - Launch `grid(num_heads, num_splits)` with `128` threads/block.
   - Load K/V with **128-bit `uint4`** (`8 × __nv_bfloat16` per transaction) and accumulate online softmax (`m_i`, `l_i`, `o_i`) in FP32 registers per split.
   - Launch a tiny reduction kernel over `num_splits` using log-sum-exp (`m_global = max(m_s)`, `w_s = exp(m_s - m_global) * l_s`) to combine partial outputs into the final `[num_heads × head_dim]` output.
2. **Add a dedicated `M=1` Warp-Vectorized BF16 GEMV kernel:**
   - For `M == 1` matrix-vector multiplies (`y[N] = x[K] * W[K × N]` or `W_T[N × K]`), assign 1 warp (32 threads) per output row (or 4 warps/block for 4 output rows), reading `x` and `W` via `uint4` (8 BF16s at a time) and reducing with `__shfl_down_sync`.
   - Bonus win: fuse Q/K/V and Gate/Up launches if weights are contiguous, or dispatch the GEMV kernel for all 7 projections when `M == 1`.

### Mentoring Tips & Pitfalls

- **Memory layout matters for GEMV:** Coalesced `uint4` reads require the inner reduction dimension (`K`) to be contiguous per row (`W` stored `[N × K]`). Check whether your weights are `[K × N]` or `[N × K]` in `forward_trained_step` before indexing—strided column reads will be slower than CUTLASS!
- **Benchmark with `ctx = 100` AND `ctx = 1024`:** Target `>= 280 GB/s` (`>= 65%` GDDR6 peak) and `>= 300–450 tok/s`.

---

## 3. Fix Chat Prompting, RoPE Horizon Overflow, Stop Tokens & Sampling (`INF-03`, `INF-04`, `INF-05`, `INF-06`)

### Why It's Broken Today

- `main.cpp:740` wraps base checkpoints in `"User: " + user_input + "\nAssistant: "` instead of atomic chat tokens.
- `main.cpp:769` trims `trained_history` at `12,288` **chars** (~3,500 tokens), pushing Turn 3 to `pos = 1075..1586` past the trained `1,024`-token RoPE horizon (causing syntax collapse).
- `interface.cpp:462, 751, 812` blocks stop tokens for `step < 4` (`stop_allowed_now = allow_stop_tokens && step_index >= 4`), making `"4<EOS>"` impossible.
- Every decode token does a blocking pageable `cudaMemcpy` + fresh `std::unordered_set` and `std::vector` heap allocations.

### Where

- `core/src/main.cpp:671–780` (chat loop, `trained_history`, interactive commands)
- `core/src/interface.cpp:397–565, 697–815` (`allowed_token`, `is_stop_token`, `stop_allowed_now`, decode loop)
- `core/include/config.hpp:140, 389–396` (`repetition_penalty`, `SamplingConfig`)
- `core/src/ai.cpp:563–660` (pinned logits download)

### What & How

1. **Token-based RoPE ceiling (`INF-03`):**
   - Store `trained_max_context = config::context_window_size` (default `1024`).
   - Store `trained_history` as a `std::vector<Turn>` (each `{user, assistant}`) rather than one raw string. Before calling `ai.generate()`, tokenize the formatted history; while `prompt_tokens.size() + max_new_tokens > trained_max_context` and `turns.size() > 1`, drop the oldest turn.
2. **Allow 1-token answers & wire stop sequences (`INF-04`):**
   - In `interface.cpp:462, 751, 812`, change `step_index >= 4` / `step >= 4` to **`step_index >= 1`** / **`step >= 1`** (suppressing stop only at step `0` prevents empty replies while allowing `"4"` to stop cleanly at step `1`).
   - Add `std::vector<std::string> stop_sequences`, `bool allow_media_tokens = false`, and `size_t repetition_window = 128` to `SamplingConfig` (`config.hpp:389`).
   - In `main.cpp:740`, use atomic `<|im_start|>user\n...<|im_end|>\n<|im_start|><|assistance|>\n` (matching `tokenizer.cpp:511–531`) for SFT checkpoints, and warn/default to single-turn raw completion (with `mode raw|chat` toggle) for unaligned base checkpoints.
3. **Sampling hygiene (`INF-05`):**
   - Bump `Config::repetition_penalty` from `1.05f` to **`1.09f`** (`config.hpp:140`).
   - In `interface.cpp:401–435`, skip media byte IDs `[8..775]` when `!config.allow_media_tokens`.
   - Add interactive commands: `rep <val>`, `topk <int>`, `topp <val>`, `max <int>`, `mode raw|chat`, `stats`.
4. **Zero-alloc pinned decode (`INF-06`):**
   - Allocate a persistent pinned host buffer (`trained_host_logits_`) once and use async D2H + stream sync.
   - Hoist `candidates` outside the token loop and replace `std::unordered_set<uint32_t>` with a reusable flat `std::vector<uint32_t> recent_stamp(vocab_sz, 0)` + monotonically incrementing `uint32_t stamp_id` (O(1), zero allocations).

### Mentoring Tips & Pitfalls

- **Watch the exact control token spelling in `tokenizer.cpp:523`:** Your `AxiomTokenizer` currently matches `<|assistance|>` (ID `6`), `<|im_start|>` (`4`), `<|im_end|>` (`5`), `<|end_of_turn|>` (`7`). Make sure `main.cpp` and your SFT formatter use the **exact** strings `tokenizer.cpp` matches (or rename `<|assistance|>` → `<|assistant|>` consistently in both `config.hpp` and `tokenizer.cpp` _before_ pretraining!).

---

## 4. Reclaim `6.45 GB` Training VRAM & Fix Telemetry / C-ABI Bugs (`INF-07`, `INF-08`, `CUDA-01`)

### Where

- `core/src/CUDA/util/memory_allocation.cu:714–805` (`allocate_transformer_weights`, `allocate_gpu_embeddings`)
- `core/src/ai.cpp:195, 955, 1148–1190, 1460–1498` (`load_weights`, `load_vocabulary`)
- `core/src/main.cpp:1298–1322, 2464–2467` (Stage-1 benchmark & post-training cleanup)
- `core/include/telemetry.hpp:107–140, 244, 347` & `core/src/CUDA/util/telemetry.cu:35–82`
- `core/src/axiom_c_api.cpp:33, 116–173` & `core/src/cuda_graph.cpp:26, 30`

### What & How

1. **Inference-only weight allocation (`INF-07`):**
   - Add `bool allocate_optimizer_states = true` to `allocate_transformer_weights` and `allocate_gpu_embeddings`. When `false` (for `[1] Chat` and `[3] Benchmark`), skip allocating FP32 `master`, `m`, `v`, and `gradient` buffers—cutting chat VRAM by **~7×** (`6.45 GB` → `~0.65 GB`).
   - Add `AI::release_training_state()` and call it at the end of `execute_training_session()` (`main.cpp:2464`).
2. **Telemetry accuracy (`CUDA-01`):**
   - Pass `void* stream` (`compute_stream_`) to `begin_inference(stream)` / `end_inference(..., stream)` instead of recording CUDA events on stream `0`.
   - Use `active_vocab_size` (not `32768`) for Stage-1 bandwidth calculation in `main.cpp:1301, 1320`, add `#include <sstream>`, and query `cudaGetDevice()` in `telemetry.cu`.
3. **Close C-ABI / Serialization gaps (`INF-08`):**
   - Return `false` on truncated EOF in `AI::load_vocabulary` (`ai.cpp:1460–1498`) and reject trailing garbage bytes after embeddings in `AI::load_weights` (`ai.cpp:955`).
   - Require non-empty `vocab_path` for `AXIOM_V2` checkpoints in `axiom_c_api.cpp` and swap state transactionally only after load succeeds.
   - Check `bool` returns of `load_context_window` and `upload_tokens_to_gpu` in `cuda_graph.cpp:26, 30`.

### How to Verify Sprint 1

```powershell
mingw32-make -C core all test
.\core\app.exe --benchmark   # Check > 10,000 MB free VRAM & >= 280 GB/s Stage 1
.\core\app.exe --chat        # Run 3 turns: confirm TTFT < 50 ms on all 3 turns, steady t/s
```
