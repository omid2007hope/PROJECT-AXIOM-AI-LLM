<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/ai.cpp` — Core `AI` Lifecycle, Persistence, Transformer/MoE Dispatch & `XIOM` Inference

- **Source File:** `core/src/ai.cpp` ([View Source](../../../core/src/ai.cpp))
- **Line Count:** `2061` lines
- **Language / Standard:** C++23 (`-std=c++23` via `g++` per [Makefile](../../../core/Makefile); includes Win32 file-mapping APIs via `<windows.h>`)
- **Subsystem:** Core Neural Engine Implementation (`AI` Construction/Teardown, Parameter Reset & Sync, Vocabulary Resizing, `AXIOM_V1`/`AXIOM_V2` Checkpointing, Phase 3 Transformer & Phase 6 MoE Dispatch, and Native `XIOM` Mmap Stacked GQA Inference)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The primary host-side implementation unit for `class AI` (declared in [ai.hpp](../../../core/include/ai.hpp)), covering object lifecycle, CPU/GPU weight synchronization, binary checkpoint verification and atomic loading, transformer/MoE host-to-CUDA orchestration, and the memory-mapped `XIOM` GQA inference pipeline.
- **What it does:** Implements constructors and deterministic destructor cleanup, chaotic weight/embedding initialization (`reset_weights`), canonical transformer geometry resolution (`resolve_transformer_layout`), dynamic vocabulary table alignment/resizing (`resize_vocabulary`), `AXIOM_V1`/`AXIOM_V2` + `TXFM`/`TXF2`/`TXF3` checkpoint validation and atomic loading (`verify_weight_checksum`, `load_weights`), KV-cached trained-transformer stepping (`ensure_trained_cache`, `step_trained_transformer`), Phase 3 transformer and Phase 6 Sparse MoE wrappers, Win32 memory-mapped `XIOM` model loading (`load_axiom_model_mmap`), single-token GQA forward pass (`forward_transformer_step`), and prefix-cached autoregressive generation (`generate`).
- **How it works:** Maintains strict separation between host C++23 logic (`g++`) and NVCC-compiled CUDA kernels (`cuda_transfer.dll`) by driving device allocations, stream synchronization, CUTLASS BF16 GEMMs, RMSNorm, RoPE, SwiGLU, Paged GQA, and argmax kernels strictly through C-ABI handles (`void*` streams/buffers, `GpuWeights`, `GpuActivations`, `GpuEmbeddings`, `AxiomModelConfig`, `TransformerLayerWeights`).
- **Why it exists:** Isolates lifecycle management, binary persistence safety (endian-matched headers, NaN/Inf guards, staged atomic swaps), and high-throughput stacked inference orchestration from the training loop ([training.cpp](../../../core/src/training.cpp) is separate), PagedAttention block management, and CUDA Graph capture translation units.

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<algorithm>` | `std::fill`, `std::min`, `std::max`, `std::partial_sort`, `std::sort` | [ai.cpp#L16](../../../core/src/ai.cpp#L16) |
| `<cmath>` | `sqrtf`, `std::sqrt`, `std::isfinite`, `std::exp` | [ai.cpp#L17](../../../core/src/ai.cpp#L17) |
| `<cstddef>` | Defines `size_t` | [ai.cpp#L18](../../../core/src/ai.cpp#L18) |
| `<cstring>` | `std::memcpy`, `std::memcmp` for header/magic validation and buffer copies | [ai.cpp#L19](../../../core/src/ai.cpp#L19) |
| `<filesystem>` | Included at file top (no direct `std::filesystem` symbol calls in this TU) | [ai.cpp#L20](../../../core/src/ai.cpp#L20) |
| `<fstream>` | `std::ifstream` binary checkpoint and vocabulary loading | [ai.cpp#L21](../../../core/src/ai.cpp#L21) |
| `<iomanip>` | `std::hex`, `std::setfill`, `std::setw` for 64-bit checksum diagnostics | [ai.cpp#L22](../../../core/src/ai.cpp#L22) |
| `<iostream>` | `std::cout`, `std::cerr`, `std::flush` status and error reporting | [ai.cpp#L23](../../../core/src/ai.cpp#L23) |
| `<random>` | `std::mt19937`, `std::uniform_real_distribution`, `std::random_device` | [ai.cpp#L24](../../../core/src/ai.cpp#L24) |
| `<windows.h>` | Guarded by `#ifdef _WIN32`; Win32 mmap APIs (`CreateFileA`, `GetFileSizeEx`, `CreateFileMappingA`, `MapViewOfFile`, `UnmapViewOfFile`, `CloseHandle`) | [ai.cpp#L25-L30](../../../core/src/ai.cpp#L25-L30) |

### Project & CUDA Headers

| Header | Symbols Consumed in `ai.cpp` | Source Line |
| :--- | :--- | :--- |
| [ai.hpp](../../../core/include/ai.hpp) | `AI`, `TransformerLayout`, `config::*`, `axiom::*`, `vocab::*`, `FormatGuard`, `LegacyWeightHeader`, `AxiomWeightHeader`, `AxiomModelConfig`, `TransformerLayerWeights` | [ai.cpp#L14](../../../core/src/ai.cpp#L14) |
| [parser.hpp](../../../core/include/parser.hpp) | `Parser::tokenize_exact_code` | [ai.cpp#L32](../../../core/src/ai.cpp#L32) |
| [transfer.hpp](../../../core/include/transfer.hpp) | `Transfer::upload_weights`, `Transfer::download_weights`, `Transfer::upload_embeddings`, `Transfer::download_embeddings` | [ai.cpp#L33](../../../core/src/ai.cpp#L33) |
| [forward_pass.cuh](../../../core/src/CUDA/kernel/forward_pass.cuh) | `forward_trained_step`, `transformer_forward_block`, `transformer_backward_block`, `forward_mixture_experts`, `gather_single_token`, `launch_cutlass_gemm_bf16`, `launch_residual_add_bf16`, `launch_tied_logits_bf16`, `launch_softmax_argmax` | [ai.cpp#L34](../../../core/src/ai.cpp#L34) |
| [paged_gqa.cuh](../../../core/src/CUDA/kernel/paged_gqa.cuh) | `launch_append_paged_kv`, `launch_paged_gqa_decode` | [ai.cpp#L35](../../../core/src/ai.cpp#L35) |
| [rmsnorm.cuh](../../../core/src/CUDA/kernel/rmsnorm.cuh) | `launch_rmsnorm_bf16` | [ai.cpp#L36](../../../core/src/ai.cpp#L36) |
| [rope.cuh](../../../core/src/CUDA/kernel/rope.cuh) | `rotate_single_position` | [ai.cpp#L37](../../../core/src/ai.cpp#L37) |
| [swiglu.cuh](../../../core/src/CUDA/kernel/swiglu.cuh) | `launch_swiglu_bf16` | [ai.cpp#L38](../../../core/src/ai.cpp#L38) |
| [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh) | `create_cuda_stream`, `destroy_cuda_stream`, `sync_cuda_stream`, `synchronize_stream`, `allocate_device_memory`, `free_device_memory`, `upload_device_buffer`, `download_device_buffer`, `allocate_gpu_embeddings`, `free_gpu_embeddings`, `randomize_embedding_table`, `upload_embeddings`, `download_embeddings`, `upload_final_scale`, `download_final_scale`, `allocate_transformer_weights`, `upload_transformer_weights`, `upload_norm_scales`, `free_gpu`, `free_gpu_weights`, `free_legacy_gpu_weights`, `free_gpu_activations`, `download_loss`, `allocate_expert_weights`, `download_expert_counts` | [ai.cpp#L39](../../../core/src/ai.cpp#L39) |

---

## 3. Constants, Macros, Types & Data Structures

### Preprocessor Macros

- **`NOMINMAX`** ([ai.cpp#L26-L28](../../../core/src/ai.cpp#L26-L28)): Defined under `#ifdef _WIN32` (`#ifndef NOMINMAX`) before `#include <windows.h>` so Windows headers do not define `min`/`max` macros that break `std::min` and `std::max`.

### File-Scope Constants

- **`canary_forensic_fingerprint`** ([ai.cpp#L41-L43](../../../core/src/ai.cpp#L41-L43)):
  - Declaration: `[[maybe_unused]] static volatile const char canary_forensic_fingerprint[] = "AXIOM-CANARY-0x5445494D4F5259-2026-OMID-TEIMORY";`
  - Purpose: Cryptographic provenance watermark (`0x5445494D4F5259` = ASCII `"TEIMORY"`); `volatile const` prevents dead-data stripping during optimization.

### Local Types Defined Inside Methods

#### `struct LayerPayload` (local to `AI::load_weights`, [ai.cpp#L932-L938](../../../core/src/ai.cpp#L932-L938))

Holds host-side FP32 buffers for one parsed transformer checkpoint layer prior to finiteness verification and staged GPU upload:

| Field | Type | Expected Size | Description |
| :--- | :--- | :--- | :--- |
| `q`, `k`, `v`, `o` | `std::vector<float>` | `xform_dim * xform_dim` each | Attention Q, K, V, and output projection matrices |
| `gate`, `up`, `down` | `std::vector<float>` | `xform_dim * xform_ffn` each | SwiGLU FFN gate, up, and down projection matrices |
| `attention_scale` | `std::vector<float>` | `xform_dim` | Pre-attention RMSNorm scale vector (initialized to `1.0f`; loaded only for `TXF3`) |
| `feedforward_scale` | `std::vector<float>` | `xform_dim` | Pre-FFN RMSNorm scale vector (initialized to `1.0f`; loaded only for `TXF3`) |

### External Constants & Structs Used from Headers

- **From [shared_params.h](../../../core/include/shared_params.h):** `axiom::FAN_IN_DIM` (`1024 * 2048`), `axiom::TOKEN_DIM` (`2048`), `axiom::NUM_HEADS` (`32`), `axiom::MAX_HEAD_DIM` (`64`), `axiom::FFN_DIM` (`6144`), `axiom::VOCAB_SIZE` (`151936`).
- **From [config.hpp](../../../core/include/config.hpp):**
  - `LegacyWeightHeader` (`56` bytes, `#pragma pack(push, 1)`), `AxiomWeightHeader` (`64` bytes, `#pragma pack(push, 1)`), `FormatGuard`, `Elements`, `AxiomModelConfig`, `TransformerLayerWeights`.
  - `config::weight_min` (`-0.0011960399f`), `config::weight_max` (`0.0011960399f`), `config::default_vocab_size` (`32768`), `config::default_training_layers` (`4`), `config::default_transformer_randomizer_seed` (`42U`), `config::xform_magic` (`0x5458464DU`), `config::xform_v2_magic` (`0x54584632U`), `config::xform_v3_magic` (`0x54584633U`), `config::axiom_model_magic` (`0x4D4F4958U`), `config::axiom_model_header_bytes` (`64`), `config::max_seq_len_cap` (`32768U`), `config::mmap_chunk_bytes` (`128 MB`), `config::paged_block_size` (`16`).
  - `vocab::ENDOFTEXT_TOKEN_ID` (`151643`), `vocab::IM_START_TOKEN_ID` (`151644`), `vocab::IM_END_TOKEN_ID` (`151645`).

---

## 4. Functions, Methods & Kernels Reference

> Note: `core/src/ai.cpp` defines **29** member functions of `class AI`. No CUDA `__global__` or `__device__` kernels are defined directly inside this `.cpp` translation unit; CUDA kernels are launched through C-ABI wrappers imported from `CUDA/.../*.cuh`.

---

### 1. `AI::AI()` ([ai.cpp#L45-L56](../../../core/src/ai.cpp#L45-L56))

- **Signature:** `AI::AI()`
- **Parameters:** None (default constructor for standalone inference/serving).
- **Return Value:** N/A (constructor).
- **Control Flow & Behavior:**
  1. Member initializer list sets `input_elements_x_total = axiom::FAN_IN_DIM`, `target_elements_y_total = axiom::TOKEN_DIM`, `weight_min = config::weight_min`, and `weight_max = config::weight_max`.
  2. Body sets `vocab_size = config::default_vocab_size`, `embedding_dim = axiom::TOKEN_DIM`, `num_heads = axiom::NUM_HEADS`, `ffn_dimension = axiom::FFN_DIM`.
  3. Creates the dedicated inference/step CUDA stream: `compute_stream_ = create_cuda_stream()`.
- **Edge Cases & Memory:** Performs no host vector resizing, no weight randomization, and no GPU model/embedding allocation.

---

### 2. `AI::AI(...)` — Parameterized Training/Model Constructor ([ai.cpp#L58-L99](../../../core/src/ai.cpp#L58-L99))

- **Signature:**
  ```cpp
  AI::AI(size_t input_elements_x_total,
         size_t target_elements_y_total,
         float weight_min,
         float weight_max,
         Elements& elements,
         bool allocate_legacy_flat,
         bool allocate_embeddings)
  ```
- **Parameters:**
  - `input_elements_x_total` — flattened input dimension (`X`).
  - `target_elements_y_total` — flattened target/embedding width (`Y`).
  - `weight_min`, `weight_max` — uniform initialization bounds for legacy weights.
  - `elements` — output `Elements` struct updated with flat weight/bias counts.
  - `allocate_legacy_flat` — when `true`, allocates legacy `host_weights` and `host_bias`.
  - `allocate_embeddings` — when `true`, allocates/initializes GPU training embeddings.
- **Return Value:** N/A (constructor).
- **Control Flow & Behavior:**
  1. Initializes `input_elements_x_total`, `target_elements_y_total`, `weight_min`, `weight_max`.
  2. If `allocate_legacy_flat` is `true`, computes `elements.weight_elements = input_elements_x_total * target_elements_y_total`, `elements.bias_elements = target_elements_y_total`, and resizes `host_weights` and `host_bias`; otherwise zeroes both fields in `elements`.
  3. Sets `vocab_size = config::default_vocab_size`, `embedding_dim = target_elements_y_total` (falling back to `axiom::TOKEN_DIM` if `0`), `num_heads = axiom::NUM_HEADS`, `ffn_dimension = axiom::FFN_DIM`.
  4. Calls `reset_weights(elements)`.
  5. If `allocate_embeddings` is `true`, calls `ensure_training_embeddings()`; prints a warning to `std::cerr` on failure without aborting construction.
  6. Creates `compute_stream_ = create_cuda_stream()`.

---

### 3. `void AI::reset_weights(Elements& elements)` ([ai.cpp#L101-L104](../../../core/src/ai.cpp#L101-L104))

- **Signature:** `void AI::reset_weights(Elements& elements)`
- **Parameters:** `elements` — parameter count descriptor populated by `reset_weights`.
- **Return Value:** `void`.
- **Behavior:** Delegates directly to `reset_weights(elements, false)`.

---

### 4. `void AI::reset_weights(Elements& elements, bool verbose)` ([ai.cpp#L106-L211](../../../core/src/ai.cpp#L106-L211))

- **Signature:** `void AI::reset_weights(Elements& elements, bool verbose)`
- **Parameters:**
  - `elements` — updated with current `host_weights.size()` and `host_bias.size()`.
  - `verbose` — prints confirmation to `std::cout` if `true`.
- **Return Value:** `void`.
- **Control Flow & Behavior:**
  1. Records `elements.weight_elements = host_weights.size()` and `elements.bias_elements = host_bias.size()`.
  2. Seeds `std::mt19937 gen(random_seed++)` and fills `host_weights` uniformly from `[weight_min, weight_max]`; fills `host_bias` with `0.0f`.
  3. Embedding reset branch:
     - If `gpu_embeddings.d_table_master != nullptr && gpu_embeddings.d_table != nullptr`: invokes `randomize_embedding_table(&gpu_embeddings, random_seed++)`. On success, if `!host_embeddings.empty()`, resizes `host_embeddings` if needed to `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim` and syncs back via `download_embeddings`. Logs warnings to `std::cerr` on either failure.
     - Else if `!host_embeddings.empty() && embedding_dim > 0`: initializes `host_embeddings` uniformly in `[-1.0f / sqrtf(embedding_dim), +1.0f / sqrtf(embedding_dim)]` and zeroes the first `std::min(embedding_dim, host_embeddings.size())` floats (`PAD` row `0`).
  4. Resets `accumulation_micro_step = 0` and `pending_optimizer_steps = 0`.
  5. If `enable_transformer` is `true`:
     - When `layer_weights.empty()`, resolves `layout = resolve_transformer_layout()`, derives `seed_base = config::default_transformer_randomizer_seed + (random_seed++ * 257U)` (clamped to `1U` if `0U`), and invokes `build_transformer_block(...)`.
     - Otherwise iterates `l = 0 .. layer_weights.size() - 1`: for each layer with `d_query_weights != nullptr`, derives `layer_seed = seed_base + static_cast<uint32_t>(l)` (clamped to `1U` if `0U`), calls `allocate_transformer_weights(&layer_weights[l], layer_weights[l].transformer_dim, layer_weights[l].transformer_ffn, layer_count, layer_seed)`, and resets `layer_weights[l].step_count = 0`.
     - Resets `gpu_weights.step_count = 0` and calls `release_trained_cache()`.
  6. If `verbose` is `true`, prints confirmation message and flushes `std::cout`.

---

### 5. `void AI::free_training_layers()` ([ai.cpp#L213-L226](../../../core/src/ai.cpp#L213-L226))

- **Signature:** `void AI::free_training_layers()`
- **Parameters:** None.
- **Return Value:** `void`.
- **Control Flow & Behavior:**
  1. Calls `release_trained_cache()` first so stale trained KV cache buffers cannot outlive layer weights.
  2. Iterates `layer_weights` calling `free_gpu_weights(&w)`.
  3. Iterates `layer_activations` calling `free_gpu_activations(&a)`.
  4. Clears both `layer_weights` and `layer_activations`.

---

### 6. `TransformerLayout AI::resolve_transformer_layout() const noexcept` ([ai.cpp#L228-L299](../../../core/src/ai.cpp#L228-L299))

- **Signature:** `TransformerLayout AI::resolve_transformer_layout() const noexcept`
- **Parameters:** None.
- **Return Value:** `TransformerLayout` containing resolved `model_dimension`, `head_count`, `feedforward_dimension`, and `layer_count`.
- **Control Flow & Edge-Case Guards:**
  1. `model_dimension`: selects `embedding_dim` if `> 0`, else `target_elements_y_total` if `> 0`, else `axiom::TOKEN_DIM`.
  2. `head_count` via local lambda `valid_head_count(candidate)` (`candidate > 0 && (dim % candidate) == 0 && (dim / candidate) <= axiom::MAX_HEAD_DIM`):
     - Tries `num_heads`, then `axiom::NUM_HEADS`.
     - Else if `dim % axiom::MAX_HEAD_DIM == 0 && dim >= axiom::MAX_HEAD_DIM`, uses `dim / axiom::MAX_HEAD_DIM`.
     - Else scans upward from `min_heads = (dim + axiom::MAX_HEAD_DIM - 1) / axiom::MAX_HEAD_DIM` to `dim` for the first divisor of `dim` (defaulting to `1` if none).
  3. `has_live_layers = !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr`.
  4. `feedforward_dimension`: if `has_live_layers` and `layer_weights[0].transformer_dim == dim` and `layer_weights[0].transformer_ffn > 0`, takes `layer_weights[0].transformer_ffn`; else `ffn_dimension` if `> 0`; else `axiom::FFN_DIM`.
  5. `layer_count`: `layer_weights.size()` if `has_live_layers`, else `training_layers` if `> 0`, else `config::default_training_layers`.

---

### 7. `AI::~AI()` ([ai.cpp#L301-L318](../../../core/src/ai.cpp#L301-L318))

- **Signature:** `AI::~AI()`
- **Parameters:** None.
- **Return Value:** N/A (destructor).
- **Control Flow & Teardown Order:**
  1. `free_training_graph_resources()`
  2. `free_paged_cache_memory()`
  3. `release_trained_cache()`
  4. `free_gpu(&gpu_portion)`
  5. `free_gpu_weights(&gpu_weights)`
  6. `free_gpu_activations(&gpu_activations)`
  7. `free_gpu_embeddings(&gpu_embeddings)`
  8. `free_training_layers()`
  9. `release_inference_model()`
  10. If `compute_stream_ != nullptr`, calls `destroy_cuda_stream(compute_stream_)` and sets `compute_stream_ = nullptr`.

---

### 8. `bool AI::upload_weights()` ([ai.cpp#L320-L345](../../../core/src/ai.cpp#L320-L345))

- **Signature:** `bool AI::upload_weights()`
- **Parameters:** None.
- **Return Value:** `bool` (`true` if all applicable host-to-GPU transfers succeed).
- **Control Flow & Behavior:**
  1. If both `host_weights` and `host_bias` are non-empty, calls `Transfer::upload_weights(host_weights, host_bias, pending_steps, gpu_weights, gpu_activations)` and returns `false` on failure.
  2. Otherwise drains any stale loss accumulator via `download_loss(&gpu_activations, &stale_loss)` and resets `pending_steps = 0`.
  3. If `gpu_embeddings.d_table != nullptr && !host_embeddings.empty()`, calls `Transfer::upload_embeddings(host_embeddings, gpu_embeddings)` and returns `false` on failure.
  4. Returns `true`.

---

### 9. `bool AI::download_weights()` ([ai.cpp#L347-L365](../../../core/src/ai.cpp#L347-L365))

- **Signature:** `bool AI::download_weights()`
- **Parameters:** None.
- **Return Value:** `bool` (`true` if all active GPU-to-host syncs succeed).
- **Control Flow & Behavior:**
  1. If `gpu_weights.d_weights_master != nullptr && !host_weights.empty() && !host_bias.empty()`, invokes `Transfer::download_weights(host_weights, host_bias, gpu_weights)` (returns `false` on failure).
  2. If `gpu_embeddings.d_table_master != nullptr && !host_embeddings.empty()`, invokes `Transfer::download_embeddings(host_embeddings, gpu_embeddings)` (returns `false` on failure).
  3. Returns `true`.

---

### 10. `void AI::release_legacy_weights()` ([ai.cpp#L367-L372](../../../core/src/ai.cpp#L367-L372))

- **Signature:** `void AI::release_legacy_weights()`
- **Parameters:** None.
- **Return Value:** `void`.
- **Behavior:** Force-deallocates `host_weights` and `host_bias` capacity via swap-with-empty-vector idiom and calls `free_legacy_gpu_weights(&gpu_weights)`.

---

### 11. `bool AI::ensure_training_embeddings(bool populate_host)` ([ai.cpp#L374-L416](../../../core/src/ai.cpp#L374-L416))

- **Signature:** `bool AI::ensure_training_embeddings(bool populate_host)`
- **Parameters:** `populate_host` — if `true`, populates/syncs `host_embeddings` from GPU when host size mismatches `vocab_size * embedding_dim`.
- **Return Value:** `bool` (`true` if GPU embeddings—and optionally host embeddings—are ready).
- **Control Flow & Edge-Case Guards:**
  1. Clamps/normalizes `vocab_size` (`0` -> `config::default_vocab_size`, `> axiom::VOCAB_SIZE` -> `axiom::VOCAB_SIZE`) and `embedding_dim` (`0` -> `target_elements_y_total` if `> 0`, else `axiom::TOKEN_DIM`).
  2. Checks `gpu_ready` (`d_table != nullptr && d_table_master != nullptr` with matching `vocab_size` and `embedding_dim`).
  3. If not ready: calls `allocate_gpu_embeddings(&gpu_embeddings, vocab_size, embedding_dim)`. On allocation failure, calls `release_training_embeddings()` and returns `false`. If `host_embeddings` already holds `vocab_size * embedding_dim` floats, uploads them via `upload_embeddings` and returns early (`false` + cleanup on failure, `true` on success).
  4. If `populate_host && host_embeddings.size() != total_elements`: resizes `host_embeddings` and calls `download_embeddings`; on failure releases embeddings and returns `false`.

---

### 12. `bool AI::resize_vocabulary(size_t new_vocab_size)` ([ai.cpp#L418-L507](../../../core/src/ai.cpp#L418-L507))

- **Signature:** `bool AI::resize_vocabulary(size_t new_vocab_size)`
- **Parameters:** `new_vocab_size` — requested target vocabulary count.
- **Return Value:** `bool` (`true` on success or when already at target aligned capacity).
- **Control Flow & Edge-Case Guards:**
  1. Rejects `new_vocab_size == 0`.
  2. Computes `aligned_vocab` rounded up to a multiple of `8` (`((new_vocab_size + 7U) / 8U) * 8U`), clamped to `[config::default_vocab_size, axiom::VOCAB_SIZE]`. Normalizes `embedding_dim` if `0`.
  3. Early-returns `true` if `vocab_size` and `gpu_embeddings` already match `(aligned_vocab, embedding_dim)`.
  4. Synchronizes both PCIe staging streams (`synchronize_stream(&gpu_portion, 0)` and `synchronize_stream(&gpu_portion, 1)`).
  5. Snapshots existing embedding rows (`old_table`) and `old_final_scale` (default `1.0f` per element) from `gpu_embeddings` if allocated (with matching `embedding_dim`), or from `host_embeddings` if its size matches `old_vocab * embedding_dim`.
  6. Allocates `GpuEmbeddings staged {}` for `(aligned_vocab, embedding_dim)` (returns `false` on failure, leaving live `gpu_embeddings` untouched).
  7. If `had_old_data`: downloads newly initialized `staged` into `merged`, copies `min(old_vocab, aligned_vocab)` rows from `old_table`, zeroes row `0` (`PAD` invariant), uploads `merged` and `old_final_scale` to `staged` (rolling back `staged` on error), and moves `merged` into `host_embeddings` if `host_embeddings` was non-empty.
  8. Else if `!host_embeddings.empty()`: resizes `host_embeddings` and downloads `staged` into it (rolling back `staged` on error).
  9. Frees old `gpu_embeddings`, commits `gpu_embeddings = staged`, updates `vocab_size = aligned_vocab`, resets `accumulation_micro_step = 0`, and calls `release_trained_cache()`.

---

### 13. `void AI::release_training_embeddings()` ([ai.cpp#L509-L514](../../../core/src/ai.cpp#L509-L514))

- **Signature:** `void AI::release_training_embeddings()`
- **Parameters:** None.
- **Return Value:** `void`.
- **Behavior:** Releases `host_embeddings` vector storage, calls `free_gpu_embeddings(&gpu_embeddings)`, and calls `release_trained_cache()`.

---

### 14. `bool AI::ensure_trained_cache(size_t max_seq_len)` ([ai.cpp#L516-L575](../../../core/src/ai.cpp#L516-L575))

- **Signature:** `bool AI::ensure_trained_cache(size_t max_seq_len)`
- **Parameters:** `max_seq_len` — minimum sequence capacity required for KV caches of trained transformer layers.
- **Return Value:** `bool` (`true` if per-layer KV caches and logits buffer are allocated).
- **Control Flow & Edge-Case Guards:**
  1. Returns `false` if `!enable_transformer`, `layer_weights.empty()`, `gpu_embeddings.d_table == nullptr`, or `max_seq_len == 0`.
  2. Derives `dim = layer_weights[0].transformer_dim` and `vocab_bound = (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size`. Rejects if either is `0`.
  3. Checks `kv_ready` (`cached_attention_keys.size() == layer_count`, `cached_attention_values.size() == layer_count`, `trained_cache_capacity >= max_seq_len`, `trained_cache_dim == dim`).
  4. If not ready: calls `release_trained_cache()`, allocates `max_seq_len * dim * sizeof(uint16_t)` device bytes for K and V cache at each layer `0 .. layer_count - 1`. On any allocation failure, calls `release_trained_cache()` and returns `false`.
  5. Ensures `trained_logits_buffer` has capacity `>= vocab_bound * sizeof(float)`; reallocates if missing or undersized, releasing all trained cache state on allocation failure.

---

### 15. `void AI::release_trained_cache()` ([ai.cpp#L577-L600](../../../core/src/ai.cpp#L577-L600))

- **Signature:** `void AI::release_trained_cache()`
- **Parameters:** None.
- **Return Value:** `void`.
- **Behavior:** Frees every non-null device pointer in `cached_attention_keys` and `cached_attention_values`, clears both vectors, resets `trained_cache_capacity = 0` and `trained_cache_dim = 0`, and frees/nullifies `trained_logits_buffer` (`trained_logits_capacity = 0`).

---

### 16. `bool AI::step_trained_transformer(...)` ([ai.cpp#L602-L656](../../../core/src/ai.cpp#L602-L656))

- **Signature:**
  ```cpp
  bool AI::step_trained_transformer(uint32_t token_id,
                                    size_t token_pos,
                                    std::vector<float>* out_logits)
  ```
- **Parameters:**
  - `token_id` — input token ID to step.
  - `token_pos` — zero-based position in `cached_attention_keys`/`cached_attention_values`.
  - `out_logits` — optional host output vector receiving `vocab_bound` FP32 logits when non-null.
- **Return Value:** `bool` (`true` on successful kernel launch and optional logits download).
- **Control Flow & CUDA Details:**
  1. Validates `enable_transformer`, `!layer_weights.empty()`, `gpu_embeddings.d_table != nullptr`, and `token_pos < trained_cache_capacity`.
  2. Resolves `layout = resolve_transformer_layout()` and `vocab_bound`.
  3. Writes `gpu_embeddings.active_vocab_size = vocab_bound` and `gpu_embeddings.temperature = 1.0f`.
  4. When `out_logits != nullptr`, verifies `trained_logits_buffer` is valid and `trained_logits_capacity >= vocab_bound`.
  5. Dispatches `forward_trained_step(...)` on `compute_stream_`.
  6. If `out_logits != nullptr`, synchronizes `compute_stream_` via `sync_cuda_stream`, resizes `*out_logits` to `vocab_bound`, and downloads `vocab_bound * sizeof(float)` bytes from `trained_logits_buffer`.

---

### 17. `void AI::release_inference_model()` ([ai.cpp#L658-L689](../../../core/src/ai.cpp#L658-L689))

- **Signature:** `void AI::release_inference_model()`
- **Parameters:** None.
- **Return Value:** `void`.
- **Behavior:**
  1. Frees and nullifies all 16 device buffers for the `XIOM` pipeline: `d_weights_arena_`, `d_curr_token_`, `d_curr_pos_`, `d_residual_stream_`, `d_normed_x_`, `d_q_`, `d_k_`, `d_v_`, `d_attn_out_`, `d_proj_tmp_`, `d_gate_buf_`, `d_up_buf_`, `d_act_buf_`, `d_pred_id_`, `d_logits_`, and `d_block_table_`.
  2. Frees every non-null buffer in `d_k_cache_` and `d_v_cache_` and clears both vectors.
  3. Nullifies non-owning weight arena sub-pointers (`d_embed_tokens_`, `d_final_norm_weight_`, `d_lm_head_weight_`).
  4. Clears `layers_` and `cached_tokens_`.

---

### 18. `bool AI::verify_weight_checksum(...)` ([ai.cpp#L691-L754](../../../core/src/ai.cpp#L691-L754))

- **Signature:**
  ```cpp
  bool AI::verify_weight_checksum(const std::string& path,
                                  uint64_t expected_vocabulary_checksum,
                                  uint64_t* file_vocabulary_checksum)
  ```
- **Parameters:**
  - `path` — path to checkpoint binary.
  - `expected_vocabulary_checksum` — expected 64-bit FNV-1a vocabulary hash (`0ULL` skips comparison).
  - `file_vocabulary_checksum` — optional output receiving checkpoint checksum (zeroed upfront if non-null).
- **Return Value:** `bool` (`true` if header is valid `AXIOM_V1` or matching `AXIOM_V2`).
- **Control Flow & Edge-Case Guards:**
  1. Opens `path` in binary mode; reads `LegacyWeightHeader` (56 bytes). Returns `false` if open or read length fails.
  2. If magic is `"AXIOM_V2"`: reads trailing 8-byte `uint64_t stored_checksum`, assigns `*file_vocabulary_checksum` if requested, and if `expected_vocabulary_checksum != 0ULL && stored_checksum != expected_vocabulary_checksum`, formats hex diagnostics using `FormatGuard` to `std::cerr` and returns `false`.
  3. If magic is `"AXIOM_V1"`: emits upgrade warning to `std::cerr` when `expected_vocabulary_checksum != 0ULL` and returns `true`.
  4. Otherwise logs invalid magic error and returns `false`.

---

### 19. `bool AI::load_weights(...)` ([ai.cpp#L756-L1201](../../../core/src/ai.cpp#L756-L1201))

- **Signature:** `bool AI::load_weights(const std::string& path, uint64_t expected_vocabulary_checksum)`
- **Parameters:**
  - `path` — checkpoint file path.
  - `expected_vocabulary_checksum` — expected 64-bit vocabulary checksum (`0ULL` skips enforcement).
- **Return Value:** `bool` (`true` only after full validation, GPU upload, and atomic commit).
- **Control Flow & Edge-Case Guards:**
  1. **Header Validation (lines 758–854):** Opens file, reads `LegacyWeightHeader` into `base_header`, promotes fields into `AxiomWeightHeader`. For `"AXIOM_V2"` reads `vocabulary_checksum` and validates against `expected_vocabulary_checksum` (`FormatGuard` hex error on mismatch); allows `"AXIOM_V1"` with warning if checksum expected; rejects unknown magic. Checks exact `input_elements_x_total` and `target_elements_y_total` match, legacy payload counts (if `weight_count != 0 || bias_count != 0`), `embedding_dim` compatibility (when `!= 0`), and `vocab_size <= axiom::VOCAB_SIZE`.
  2. **Flat & Embedding Payload Read + Finiteness Check (lines 856–924):** Reads `loaded_weights`, `loaded_bias`, and `loaded_embeddings` (`vocab_size * embedding_dim` floats if both `> 0`), validating exact byte counts (`in.gcount()`) and rejecting any `NaN`/`Inf` via local `check_finite` lambda (`std::isfinite`).
  3. **Optional Transformer Section Read + Finiteness Check (lines 926–1032):** Attempts to read `uint64_t xform_magic`:
     - `config::xform_magic` (`TXFM`): `xform_layers = 1`, `has_norm_scales = false`.
     - `config::xform_v2_magic` (`TXF2`) / `config::xform_v3_magic` (`TXF3`): sets `has_norm_scales = (xform_magic == config::xform_v3_magic)`, reads `xform_layers` guarded to `[1, 256]`.
     - Reads non-zero `xform_dim` and `xform_ffn`.
     - Initializes `loaded_final_scale` to `1.0f` (`xform_dim` elements) and reads+checks it if `has_norm_scales`.
     - Reads each layer `0 .. xform_layers - 1` into `std::vector<LayerPayload> loaded_layers`: `q, k, v, o` (`xform_dim * xform_dim`), `gate, up, down` (`xform_dim * xform_ffn`), plus `attention_scale` and `feedforward_scale` if `has_norm_scales` (otherwise defaulted to `1.0f`). Validates exact read sizes and finiteness on every tensor.
  4. **Structural Sanity (lines 1034–1046):** Rejects checkpoint if neither legacy payload nor transformer payload is present, or if `has_xform_payload && target_elements_y_total > 0 && xform_dim != target_elements_y_total`.
  5. **Staged GPU Allocation & Upload with Atomic Rollback (lines 1048–1160):**
     - Defines `rollback_staged()` lambda to free `staged_embeddings`, `staged_layers`, and `staged_acts`.
     - Allocates and uploads `staged_embeddings` (+ `loaded_final_scale` when `has_xform_payload` and dimensions match).
     - Allocates each layer in `staged_layers` via `allocate_transformer_weights` and uploads Q/K/V/O/Gate/Up/Down (`upload_transformer_weights`) and norm scales (`upload_norm_scales`), setting `step_count = 0`.
     - Uploads legacy flat weights via `Transfer::upload_weights` if `has_legacy_payload` (moving into `host_weights`/`host_bias`), else calls `release_legacy_weights()`, drains `download_loss`, and sets `pending_steps = 0`. Any failure invokes `rollback_staged()` and returns `false` without altering live `gpu_embeddings` or `layer_weights`.
  6. **Atomic Commit (lines 1161–1200):** Swaps `staged_embeddings` into `gpu_embeddings` (updating `vocab_size`, `embedding_dim`, `host_embeddings`), calls `free_training_layers()`, moves `staged_layers` and `staged_acts` into `layer_weights` and `layer_activations` when `has_xform_payload` (updating `ffn_dimension`, `training_layers`, `enable_transformer = true`, and `num_heads` via `resolve_transformer_layout()`), or sets `enable_transformer = false`. Resets `accumulation_micro_step = 0`, `pending_optimizer_steps = 0`, sets `vocabulary_checksum = header.vocabulary_checksum`, and calls `release_trained_cache()`.

---

### 20. `bool AI::build_transformer_block(...)` ([ai.cpp#L1203-L1239](../../../core/src/ai.cpp#L1203-L1239))

- **Signature:**
  ```cpp
  bool AI::build_transformer_block(size_t hidden_dim,
                                   size_t heads,
                                   size_t feedforward_network_dimension,
                                   size_t transformer_layer_count,
                                   uint32_t transformer_randomizer_seed)
  ```
- **Parameters:** `hidden_dim`, `heads`, `feedforward_network_dimension`, `transformer_layer_count`, `transformer_randomizer_seed`.
- **Return Value:** `bool` (`true` if all layers allocate successfully).
- **Control Flow & Behavior:**
  1. Rejects if any of the 5 parameters is `0`.
  2. Frees existing layers via `free_training_layers()`.
  3. Sets `num_heads = heads`, `ffn_dimension = feedforward_network_dimension`, `training_layers = transformer_layer_count`, `enable_transformer = true`.
  4. Resizes `layer_weights` and `layer_activations` to `transformer_layer_count`.
  5. For each layer `l`, calls `allocate_transformer_weights(&layer_weights[l], hidden_dim, feedforward_network_dimension, transformer_layer_count, transformer_randomizer_seed + static_cast<uint32_t>(l))` and sets `step_count = 0`; on any failure calls `free_training_layers()` and returns `false`.

---

### 21. `bool AI::forward_transformer(...)` ([ai.cpp#L1241-L1282](../../../core/src/ai.cpp#L1241-L1282))

- **Signature:** `bool AI::forward_transformer(std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length)`
- **Parameters:**
  - `hidden_states` — in/out flat `[sequence_length * hidden_dim]` `std::bfloat16_t` activation tensor.
  - `sequence_length` — number of sequence positions.
- **Return Value:** `bool` (`true` if all layer forward blocks execute and download succeeds).
- **Control Flow & CUDA Details:**
  1. Rejects if `hidden_states.empty()`, `sequence_length == 0`, `layer_weights.empty()`, `layer_weights[0].d_query_weights == nullptr`, or `hidden_states.size() % sequence_length != 0`.
  2. Computes `hidden_dim = hidden_states.size() / sequence_length` and requires `hidden_dim == layer_weights[0].transformer_dim`. Resolves `layout = resolve_transformer_layout()`.
  3. Allocates `d_temp` (`hidden_states.size() * sizeof(std::bfloat16_t)`), uploads `hidden_states`.
  4. Sequentially executes `transformer_forward_block(d_temp, &layer_weights[l], &layer_activations[l], sequence_length, hidden_dim, layout.head_count, layout.feedforward_dimension, 0)` on stream `0` for `l = 0 .. layer_weights.size() - 1`, breaking on failure.
  5. Downloads updated activations into `hidden_states` on success and always frees `d_temp`.

---

### 22. `bool AI::backward_transformer(...)` ([ai.cpp#L1284-L1335](../../../core/src/ai.cpp#L1284-L1335))

- **Signature:**
  ```cpp
  bool AI::backward_transformer(const std::vector<float>& grad_output,
                                std::vector<float>& grad_input,
                                const std::vector<std::bfloat16_t>& hidden_states,
                                size_t sequence_length,
                                float learning_rate)
  ```
- **Parameters:**
  - `grad_output` — upstream FP32 gradient `[sequence_length * hidden_dim]`.
  - `grad_input` — output FP32 gradient propagated back to layer 0 input.
  - `hidden_states` — explicitly unused (`(void)hidden_states;`; forward activations are read from `layer_activations`).
  - `sequence_length` — number of sequence positions.
  - `learning_rate` — optimizer learning rate passed to `transformer_backward_block`.
- **Return Value:** `bool` (`true` if all layer backward blocks execute).
- **Control Flow & CUDA Details:**
  1. Validates `grad_output` non-empty, `sequence_length > 0`, valid `layer_weights`, divisibility by `sequence_length`, and `hidden_dim == layer_weights[0].transformer_dim`.
  2. Resizes `grad_input` to `grad_output.size()`, allocates `d_grad_out` (`grad_output.size() * sizeof(float)`), uploads `grad_output`.
  3. Reverse-iterates `idx` from `layer_weights.size() - 1` down to `0`, invoking `transformer_backward_block(d_grad_out, d_grad_out, nullptr, &layer_weights[idx], &layer_activations[idx], sequence_length, hidden_dim, layout.head_count, layout.feedforward_dimension, learning_rate, 0, true, &layer_activations[0])` (in-place gradient buffer, `update_weights = true`, stream `0`).
  4. Downloads `d_grad_out` into `grad_input` on success and frees `d_grad_out`.

---

### 23. `bool AI::build_expert_layers(...)` ([ai.cpp#L1337-L1346](../../../core/src/ai.cpp#L1337-L1346))

- **Signature:**
  ```cpp
  bool AI::build_expert_layers(size_t hidden_dim,
                               size_t feedforward_network_dimension,
                               size_t num_experts)
  ```
- **Parameters:** `hidden_dim`, `feedforward_network_dimension`, `num_experts`.
- **Return Value:** `bool` (`true` if `allocate_expert_weights` succeeds).
- **Behavior:** Rejects if any dimension is `0`, stores `this->ffn_dimension = feedforward_network_dimension`, and calls `allocate_expert_weights(&gpu_weights, hidden_dim, feedforward_network_dimension, num_experts)`.

---

### 24. `bool AI::forward_mixture_experts(...)` ([ai.cpp#L1348-L1374](../../../core/src/ai.cpp#L1348-L1374))

- **Signature:**
  ```cpp
  bool AI::forward_mixture_experts(std::vector<std::bfloat16_t>& hidden_states,
                                   size_t sequence_length,
                                   std::vector<int>& routing_histogram)
  ```
- **Parameters:** `hidden_states` (in/out `bf16`), `sequence_length`, `routing_histogram` (output token-per-expert counts).
- **Return Value:** `bool` (`true` if MoE kernel execution succeeds).
- **Control Flow & CUDA Details:**
  1. Guards against empty `hidden_states`, `sequence_length == 0`, or `gpu_weights.d_router_weights == nullptr`.
  2. Allocates temporary device buffer `d_temp`, uploads `hidden_states`, and invokes global `::forward_mixture_experts(d_temp, &gpu_weights, &gpu_activations, sequence_length, hidden_dim, ffn_dimension, 0)`.
  3. On success, downloads `hidden_states`, resizes `routing_histogram` to `gpu_weights.expert_count`, and reads counts via `download_expert_counts`.
  4. Frees `d_temp`.

---

### 25. `bool AI::verify_routing_balance(...)` ([ai.cpp#L1376-L1409](../../../core/src/ai.cpp#L1376-L1409))

- **Signature:**
  ```cpp
  bool AI::verify_routing_balance(const std::vector<int>& routing_histogram,
                                  size_t total_tokens,
                                  size_t num_experts)
  ```
- **Parameters:** `routing_histogram`, `total_tokens`, `num_experts`.
- **Return Value:** `bool` (`true` iff all MoE load-balancing invariants hold).
- **Invariants Checked:**
  1. `routing_histogram.size() == num_experts`, `total_tokens > 0`, `num_experts > 0`.
  2. Computes `sum_tokens`, `min_tokens`, and `max_tokens` across `routing_histogram`.
  3. **Top-2 Conservation:** `sum_tokens == static_cast<int>(total_tokens * 2)`.
  4. **Zero Dead Experts:** `min_tokens > 0`.
  5. **Load Balance Ratio:** `max_tokens / (sum_tokens / float(num_experts)) < 3.0f`.

---

### 26. `bool AI::load_vocabulary(const std::string& vocab_path)` ([ai.cpp#L1411-L1449](../../../core/src/ai.cpp#L1411-L1449))

- **Signature:** `bool AI::load_vocabulary(const std::string& vocab_path)`
- **Parameters:** `vocab_path` — path to binary vocabulary file for the native stacked inference pipeline.
- **Return Value:** `bool` (`true` if at least one entry is loaded).
- **Control Flow & Edge-Case Guards:**
  1. Opens `vocab_path` in binary mode; logs error and returns `false` on failure.
  2. Reads `uint32_t count`; rejects if read fails or `count > 2000000U`.
  3. Clears and reserves `axiom_vocab_` and `axiom_reverse_vocab_` for `count` entries.
  4. Loops `i = 0 .. count - 1`: reads `uint32_t token_id` and `uint32_t str_len` (breaking if read fails or `str_len > 1048576U`), reads `str_len` bytes into `token_str`, and inserts `axiom_vocab_[token_str] = token_id` and `axiom_reverse_vocab_[token_id] = token_str`.
  5. Logs count loaded to `std::cout` and returns `!axiom_vocab_.empty()`.

---

### 27. `bool AI::load_axiom_model_mmap(const char* filepath)` ([ai.cpp#L1451-L1721](../../../core/src/ai.cpp#L1451-L1721))

- **Signature:** `bool AI::load_axiom_model_mmap(const char* filepath)`
- **Parameters:** `filepath` — path to native `XIOM` binary model file.
- **Return Value:** `bool` (`true` when weights arena, layer slices, activation scratch, paged block table, and KV caches are all mapped and allocated in VRAM).
- **Control Flow & Edge-Case Guards:**
  1. **Win32 Memory Mapping (lines 1453–1489):** Calls `CreateFileA` (`GENERIC_READ`, `FILE_SHARE_READ`, `FILE_FLAG_SEQUENTIAL_SCAN`), `GetFileSizeEx` (requires `total_bytes > config::axiom_model_header_bytes`), `CreateFileMappingA` (`PAGE_READONLY`), and `MapViewOfFile` (`FILE_MAP_READ`), cleanly closing prior handles on any error.
  2. **Header & Format Guard (lines 1491–1539):**
     - Rejects `"AXIOM_V1"` or `"AXIOM_V2"` training checkpoints with an informative error message (expects `0x4D4F4958`).
     - Copies `sizeof(AxiomModelConfig)` bytes into `config_` and requires: `magic == config::axiom_model_magic`, `num_layers > 0`, `hidden_dim > 0`, `head_dim` even in `[2, 256]`, `num_q_heads > 0`, `num_kv_heads > 0`, `num_q_heads % num_kv_heads == 0`, `feedforward_network_dimension > 0`, `vocab_size > 0`, `max_seq_len > 0`. Clamps `config_.max_seq_len` to `config::max_seq_len_cap`.
     - Computes `per_layer_elements = D + (Qd*D) + Qd + (KVd*D) + KVd + (KVd*D) + KVd + (D*Qd) + D + (FFN*D) + (FFN*D) + (D*FFN)` and `min_required_elements = (V*D) + num_layers * per_layer_elements + D`, checking `weights_bytes >= min_required_elements * sizeof(uint16_t)`.
  3. **VRAM Reclamation & Chunked Upload (lines 1541–1580):**
     - Releases legacy weights, training embeddings, training layers, `gpu_activations`, and any prior inference model before allocating `d_weights_arena_ = allocate_device_memory(weights_bytes)`.
     - Streams `weights_bytes` to `d_weights_arena_` in chunks of `config::mmap_chunk_bytes` (`128 MB`) via `upload_device_buffer`; on failure unmaps/closes Win32 handles, calls `release_inference_model()`, and returns `false`.
     - Unmaps view and closes `hMap` / `hFile` immediately after upload finishes.
  4. **Arena Pointer Carving (lines 1581–1619):**
     - Walks a `const uint16_t* cursor` from `d_weights_arena_` across `d_embed_tokens_` (`V*D`), each of `layers_[0..num_layers-1]` (12 BF16 views: `d_input_layernorm`, `d_q_proj_weight`, `d_q_proj_bias`, `d_k_proj_weight`, `d_k_proj_bias`, `d_v_proj_weight`, `d_v_proj_bias`, `d_o_proj_weight`, `d_post_attn_layernorm`, `d_gate_proj_weight`, `d_up_proj_weight`, `d_down_proj_weight`), and `d_final_norm_weight_` (`D`).
     - Sets `d_lm_head_weight_` to `cursor` if `weights_bytes >= (min_required_elements + V*D) * sizeof(uint16_t)` (untied), else ties it to `d_embed_tokens_`.
  5. **Activation, Block Table & KV Cache Allocation (lines 1621–1720):**
     - Frees and reallocates all 14 single-step working buffers (`d_curr_token_`, `d_curr_pos_`, `d_pred_id_`, `d_logits_`, `d_residual_stream_`, `d_normed_x_`, `d_q_`, `d_k_`, `d_v_`, `d_attn_out_`, `d_proj_tmp_`, `d_gate_buf_`, `d_up_buf_`, `d_act_buf_`).
     - Builds identity-mapped `h_block_table` (`num_blocks = ceil(max_seq_len / config::paged_block_size)`, fallback `512` if `<= 0`) and uploads it to `d_block_table_`.
     - Validates all working/table allocations (calling `release_inference_model()` on OOM).
     - Allocates per-layer `d_k_cache_[l]` and `d_v_cache_[l]` of size `max_seq_len * num_kv_heads * head_dim * sizeof(uint16_t)` bytes (releasing and returning `false` on OOM).
     - Clears `cached_tokens_`, logs summary, and returns `true`.

---

### 28. `void AI::forward_transformer_step(...)` ([ai.cpp#L1723-L1817](../../../core/src/ai.cpp#L1723-L1817))

- **Signature:** `void AI::forward_transformer_step(int token_id, int token_pos, float* d_out_logits, void* stream)`
- **Parameters:**
  - `token_id` — input token ID.
  - `token_pos` — sequence position (`0`-based) for RoPE and KV-cache append/decode.
  - `d_out_logits` — device logits output pointer (`nullptr` during non-final prefill steps to skip LM head GEMM).
  - `stream` — CUDA stream handle (`void*` cast internally by kernel launchers).
- **Return Value:** `void`.
- **Kernel Launch Sequence:**
  1. `gather_single_token` gathers embedding row `token_id` from `d_embed_tokens_` into `d_residual_stream_`.
  2. For each layer `l = 0 .. config_.num_layers - 1`:
     - Pre-attention RMSNorm (`launch_rmsnorm_bf16`: `d_residual_stream_` -> `d_normed_x_`).
     - Q/K/V projections (`launch_cutlass_gemm_bf16`, `M=1`, with bias into `d_q_`, `d_k_`, `d_v_`).
     - Single-position RoPE (`rotate_single_position` on `d_q_`, `d_k_` with `config_.rope_theta`).
     - Append K/V (`launch_append_paged_kv` into `d_k_cache_[l]`/`d_v_cache_[l]` indexed by `d_block_table_` at `token_pos`).
     - Paged GQA decode (`launch_paged_gqa_decode` over `token_pos + 1` tokens with `scale = 1.0f / std::sqrt(head_dim)` into `d_attn_out_`).
     - Output projection (`launch_cutlass_gemm_bf16`, `bias = nullptr` into `d_proj_tmp_`) + residual add (`launch_residual_add_bf16` into `d_residual_stream_`).
     - Post-attention RMSNorm (`launch_rmsnorm_bf16`: `d_residual_stream_` -> `d_normed_x_`).
     - SwiGLU MLP: gate GEMM (`d_gate_buf_`) + up GEMM (`d_up_buf_`) -> `launch_swiglu_bf16` (`d_act_buf_`) -> down GEMM (`d_proj_tmp_`) + residual add (`launch_residual_add_bf16` into `d_residual_stream_`).
  3. Final RMSNorm (`launch_rmsnorm_bf16` with `d_final_norm_weight_` into `d_normed_x_`).
  4. If `d_out_logits != nullptr`, launches `launch_tied_logits_bf16(d_normed_x_, d_lm_head_weight_, d_out_logits, 1, config_.vocab_size, D, stream)`.

---

### 29. `bool AI::generate(...)` — Native Stacked Pipeline Overload ([ai.cpp#L1819-L2061](../../../core/src/ai.cpp#L1819-L2061))

- **Signature:**
  ```cpp
  bool AI::generate(const std::string& prompt,
                    size_t max_new_tokens,
                    float temperature,
                    int top_k,
                    float top_p,
                    std::function<void(const std::string&)> token_callback)
  ```
- **Parameters:**
  - `prompt` — raw UTF-8 prompt text tokenized via `Parser::tokenize_exact_code`.
  - `max_new_tokens` — maximum decode iterations.
  - `temperature` — sampling temperature (`<= 0.01f` triggers GPU argmax greedy decoding).
  - `top_k` — top-k shortlist size (`<= 0` falls back to `min(64, candidates.size())`).
  - `top_p` — nucleus cumulative probability threshold when `0.0f < top_p < 1.0f`.
  - `token_callback` — optional per-token streaming callback.
- **Return Value:** `bool` (`true` when generation completes or hits EOS/context cap cleanly; `false` on uninitialized model/vocab, empty tokenization, or logits allocation failure).
- **Control Flow & Edge-Case Guards:**
  1. **Concurrency & Preconditions (lines 1826–1837):** Locks `inference_mutex_` via `std::lock_guard`. Verifies `d_weights_arena_ != nullptr` and `!axiom_vocab_.empty()`. Tokenizes `prompt` and rejects empty token streams.
  2. **Middle-Out Context Budgeting (lines 1839–1852):** Reserves `reserve_tokens = min(max_new_tokens + 64, max_seq_len / 2)`. Computes `max_allowed_prompt`. If `prompt_tokens.size() > max_allowed_prompt`, retains the first `head_keep = max_allowed_prompt / 3` tokens and the tail, erasing `excess` tokens from the middle.
  3. **Logits Staging & KV Prefix Cache (lines 1854–1889):** Uses `d_logits_` or allocates a local fallback `d_logits` buffer (`allocated_local_logits`). Computes `prefix_match` between `cached_tokens_` and `prompt_tokens`; clamps `prefix_match` to at most `prompt_tokens.size() - 1` so the final prompt token always executes and populates fresh `d_logits`. Prefills `prefix_match .. prompt_tokens.size() - 1` on `compute_stream_` (`target_logits` passed only on final prompt token), syncs stream, and stores `cached_tokens_ = prompt_tokens`.
  4. **Autoregressive Decode Loop (lines 1897–2054):** Iterates `step = 0 .. max_new_tokens - 1`, stopping early if `current_pos >= config_.max_seq_len`:
     - *Greedy path (`temperature <= 0.01f && d_pred_id_`)*: launches `launch_softmax_argmax`, syncs `compute_stream_`, downloads `h_pred_id_`. On `step == 0`, if the top token is one of `vocab::ENDOFTEXT_TOKEN_ID`, `vocab::IM_START_TOKEN_ID`, or `vocab::IM_END_TOKEN_ID`, downloads `h_logits` and selects the highest finite logit outside `[ENDOFTEXT_TOKEN_ID, IM_END_TOKEN_ID]`.
     - *Sampling path*: downloads `h_logits`; on `step == 0` (when `config_.vocab_size > vocab::IM_END_TOKEN_ID`) suppresses `ENDOFTEXT_TOKEN_ID`, `IM_START_TOKEN_ID`, and `IM_END_TOKEN_ID` to `-1e30f`. Scales finite logits by `1.0f / max(temperature, 0.01f)`, collects candidates within `20.0f` of `max_scaled`, applies top-`k` (`partial_sort`/`sort`), exponentiates shifted by `max_val`, optionally truncates at cumulative `top_p` and recomputes `sum_exp`, and samples via `std::mt19937(std::random_device{}())`. (Falls back to token `0` if `candidates` is empty.)
     - *EOS check*: breaks before caching/stepping if `next_token` equals `ENDOFTEXT_TOKEN_ID`, `IM_START_TOKEN_ID`, or `IM_END_TOKEN_ID`.
     - *Commit & step*: pushes `next_token` to `cached_tokens_`, maps via `axiom_reverse_vocab_`, appends to `generated_so_far`, fires `token_callback`, launches `forward_transformer_step(next_token, current_pos, d_logits, compute_stream_)`, syncs stream, and increments `current_pos`.
  5. **Cleanup (lines 2056–2060):** Frees `d_logits` if `allocated_local_logits` is `true` and returns `true`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Deterministic Teardown:**
  - `AI` owns `compute_stream_`, host mirrors (`host_weights`, `host_bias`, `host_embeddings`), training/transformer descriptors (`gpu_weights`, `gpu_activations`, `gpu_portion`, `gpu_embeddings`, `layer_weights`, `layer_activations`), trained KV caches (`cached_attention_keys`, `cached_attention_values`, `trained_logits_buffer`), and the `XIOM` inference arena (`d_weights_arena_`), working buffers, `d_block_table_`, and per-layer `d_k_cache_` / `d_v_cache_`.
  - Weight view pointers (`d_embed_tokens_`, `d_final_norm_weight_`, `d_lm_head_weight_`, and fields of `layers_[l]`) are non-owning offsets inside `d_weights_arena_` and must never be individually freed.
  - `AI::~AI()` releases CUDA Graph state, paged cache, trained cache, PCIe portion buffers, training weights/activations/embeddings, training layers, `XIOM` inference buffers, and `compute_stream_` in deterministic order.
- **VRAM Protection & Atomic Operations:**
  - `load_weights` stages all GPU allocations and uploads into temporary `GpuEmbeddings`/`GpuWeights` objects (`rollback_staged()`) and validates every float with `std::isfinite` before touching live model state.
  - `load_axiom_model_mmap` proactively calls `release_legacy_weights()`, `release_training_embeddings()`, `free_training_layers()`, `free_gpu_activations(&gpu_activations)`, and `release_inference_model()` before allocating `d_weights_arena_` and streams mapped file chunks in `128 MB` (`config::mmap_chunk_bytes`) increments to protect 16 GB host DDR5 and 12 GB VRAM.
  - `resize_vocabulary` synchronizes both PCIe staging streams (`gpu_portion` streams `0` and `1`) before swapping `staged` into `gpu_embeddings` and guarantees `PAD` row `0` stays zeroed.
- **CUDA Stream & Thread-Safety Discipline:**
  - Training/MoE test wrappers (`forward_transformer`, `backward_transformer`, `forward_mixture_experts`) dispatch on default stream `0`.
  - `step_trained_transformer`, `forward_transformer_step`, and `generate` dispatch on `compute_stream_` and call `sync_cuda_stream(compute_stream_)` prior to host downloads (`h_logits`, `h_pred_id_`, `trained_logits_buffer`).
  - `AI::generate` serializes concurrent callers under `std::lock_guard<std::mutex> lock(inference_mutex_)`, protecting `cached_tokens_`, `d_k_cache_`, `d_v_cache_`, and single-token scratch buffers.
- **Key Domain Invariants:**
  - `HEAD_DIM` in `resolve_transformer_layout()` is constrained to `<= axiom::MAX_HEAD_DIM` (`64`), and in `load_axiom_model_mmap()` must be even in `[2, 256]` with `num_q_heads % num_kv_heads == 0`.
  - `verify_routing_balance` enforces strict Top-2 routing (`sum_tokens == 2 * total_tokens`), zero dead experts (`min_tokens > 0`), and `< 3.0f` max-to-average load ratio.
  - Token `step == 0` in `generate` masks/skips immediate `<|endoftext|>`, `<|im_start|>`, and `<|im_end|>` emission to prevent empty responses.

---

## 6. Cross-References

- **Source File:** [ai.cpp](../../../core/src/ai.cpp)
- **Paired Header & Header Documentation:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
- **Referenced Project Headers & Existing Docs:**
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
  - [shared_params.h](../../../core/include/shared_params.h) — [shared_params_documentation.md](../include/shared_params_documentation.md)
  - [parser.hpp](../../../core/include/parser.hpp) — [parser_documentation.md](../include/parser_documentation.md)
  - [transfer.hpp](../../../core/include/transfer.hpp) — [transfer_documentation.md](../include/transfer_documentation.md)
  - [forward_pass.cuh](../../../core/src/CUDA/kernel/forward_pass.cuh)
  - [paged_gqa.cuh](../../../core/src/CUDA/kernel/paged_gqa.cuh)
  - [rmsnorm.cuh](../../../core/src/CUDA/kernel/rmsnorm.cuh)
  - [rope.cuh](../../../core/src/CUDA/kernel/rope.cuh)
  - [swiglu.cuh](../../../core/src/CUDA/kernel/swiglu.cuh)
  - [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh)
- **Build Configuration:** [Makefile](../../../core/Makefile)
- **Documentation Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
