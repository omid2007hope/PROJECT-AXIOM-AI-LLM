<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/training.cpp` — Training Loop Orchestration, Telemetry & Checkpoint Serialization

- **Source File:** `core/src/training.cpp` ([View Source](../../../core/src/training.cpp))
- **Line Count:** `739` lines
- **Language / Standard:** C++23 (compiled with `g++ -std=c++23` per [Makefile](../../../core/Makefile); uses `<stdfloat>` / `std::bfloat16_t` and `<filesystem>`)
- **Subsystem:** Core Neural Engine Training Orchestration, Gradient Accumulation, Telemetry Readback, Validation Evaluation & Binary Weight Serialization (`AI` Class)
- **Header Declaration:** [ai.hpp](../../../core/include/ai.hpp) ([ai_documentation.md](../include/ai_documentation.md))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** Out-of-line implementation of the `AI` class's training-step orchestrator, gradient accumulation flusher, binary checkpoint serializer, telemetry reader, and validation evaluator.
- **What it does:** Implements `AI::train()`, `AI::flush_accumulated_gradients()`, `AI::save_weights()`, `AI::read_loss()`, `AI::read_telemetry()`, and `AI::evaluate_validation()`.
- **How it works:** Pulls double-buffered context windows from `Optimizer` into `Portion`, dispatches asynchronous PCIe uploads and CUDA kernel chains (multi-layer transformer sequence training with micro-step gradient accumulation and global L2-clipped AdamW, single-layer embedding-table training, or legacy BF16 flat training), synchronizes CUDA streams before host telemetry aggregation or checkpoint export, and writes atomic `AXIOM_V2` (+ optional `TXF3`) binary files.
- **Why it exists:** Isolates host-side training orchestration, gradient accumulation state transitions, validation sampling, and disk persistence from CUDA kernel definitions (`cuda_transfer.dll`), model lifecycle/allocation code ([ai.cpp](../../../core/src/ai.cpp)), and inference/sampling entry points ([interface.cpp](../../../core/src/interface.cpp)).

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<algorithm>` | `std::min`, `std::max`, and `std::fill` for sequence bounds, gradient accumulation clamping, probability floor, and fallback norm scale initialization | [training.cpp#L14](../../../core/src/training.cpp#L14) |
| `<cmath>` | `std::isfinite`, `std::sqrt`, and `std::log` for checkpoint NaN/Inf rejection, RMS telemetry metrics, and cross-entropy validation loss | [training.cpp#L15](../../../core/src/training.cpp#L15) |
| `<cstring>` | `std::memcpy` for populating `AxiomWeightHeader::magic` (`"AXIOM_V2"`) and packing `uint32_t target_id` into `dummy_target` | [training.cpp#L16](../../../core/src/training.cpp#L16) |
| `<filesystem>` | Parent directory creation (`create_directories`), temp-file cleanup (`remove`), and atomic checkpoint swap (`rename` / `copy_file`) | [training.cpp#L17](../../../core/src/training.cpp#L17) |
| `<fstream>` | `std::ofstream` binary checkpoint output to `<path>.tmp` | [training.cpp#L18](../../../core/src/training.cpp#L18) |
| `<iostream>` | Error diagnostics (`std::cerr`), checkpoint summaries, and optional `AXIOM_DEBUG_PROBES` stdout logging (`std::cout`) | [training.cpp#L19](../../../core/src/training.cpp#L19) |

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | Declares `class AI`, `struct TransformerLayout`, and member handles (`gpu_portion`, `gpu_weights`, `gpu_activations`, `gpu_embeddings`, `layer_weights`, `layer_activations`) | [training.cpp#L21](../../../core/src/training.cpp#L21) |
| `"../include/optimizer.hpp"` | Declares `struct Portion` (double-buffered pinned host buffers and `buffer_index`) and `class Optimizer` (`load_context_window()`, `learning_rate`) | [training.cpp#L22](../../../core/src/training.cpp#L22) |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header providing upload/download functions, BFC VRAM allocator (`allocate_vram`, `free_vram`), forward/backward kernels, and `TelemetrySlot` enum | [training.cpp#L23](../../../core/src/training.cpp#L23) |

### Third-Party Headers & Compile-Time Macros

- **Third-Party Headers:** None directly included in `core/src/training.cpp`.
- **Conditional Compilation Macro:** `AXIOM_DEBUG_PROBES` ([training.cpp#L116-L139](../../../core/src/training.cpp#L116-L139)) — when defined, enables a one-shot (`static bool probed_protocol_1`) diagnostic printout on Step 1 showing the first 8 context token IDs, last 8 context token IDs, and the target token ID `Y`.

---

## 3. Constants, Macros, Types & Data Structures

No new public classes, structs, enums, typedefs, templates, or `static_assert` declarations are defined in `core/src/training.cpp`. The translation unit defines local helper state/constants inside method bodies and relies on project-wide types from [config.hpp](../../../core/include/config.hpp) and [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh):

### File-Local Constants, Static Flags & Lambdas

| Item | Location | Scope & Description |
| :--- | :--- | :--- |
| Sequence length cap `2048` | [training.cpp#L39](../../../core/src/training.cpp#L39) | Upper clamp applied to `portion.context_window_size` during token-ID training (`std::min<size_t>(portion.context_window_size, 2048)`). |
| `probed_protocol_1` | [training.cpp#L117](../../../core/src/training.cpp#L117) | `static bool` guarded by `#ifdef AXIOM_DEBUG_PROBES`; ensures Protocol 1 pipeline audit prints once per process. |
| `"AXIOM_V2"` magic & `".tmp"` suffix | [training.cpp#L317](../../../core/src/training.cpp#L317), [training.cpp#L364](../../../core/src/training.cpp#L364) | 8-byte binary header magic copied into `AxiomWeightHeader::magic` and temporary staging suffix appended to `path` for atomic writes. |
| `check_finite` | [training.cpp#L408-L414](../../../core/src/training.cpp#L408-L414) | Local lambda `[](const std::vector<float>& vec) -> bool` returning `false` if any element fails `std::isfinite(val)`. |
| Validation cap `32` | [training.cpp#L605](../../../core/src/training.cpp#L605) | Maximum number of evenly strided windows evaluated per `AI::evaluate_validation()` call (`std::min<size_t>(32, total_windows)`). |
| Probability floor `1e-35f` | [training.cpp#L727](../../../core/src/training.cpp#L727) | Minimum probability clamp before `-std::log(target_prob)` on the non-transformer validation path to prevent `log(0)`. |

### Key Referenced External Types & Constants

| Symbol | Source | Role in `training.cpp` |
| :--- | :--- | :--- |
| `TrainStatus` (`Trained`, `NoData`, `Failed`) | [config.hpp#L304-L309](../../../core/include/config.hpp#L304-L309) | Return status of `AI::train()`. |
| `AxiomWeightHeader` | [config.hpp#L58-L68](../../../core/include/config.hpp#L58-L68) | Packed 64-byte binary header written at the start of `AI::save_weights()`. |
| `TrainingTelemetry` | [config.hpp#L311-L319](../../../core/include/config.hpp#L311-L319) | Output telemetry struct populated by `AI::read_telemetry()`. |
| `config::default_transformer_randomizer_seed` | [config.hpp#L230](../../../core/include/config.hpp#L230) | PRNG seed passed to `build_transformer_block()` when lazily allocating layers. |
| `config::max_gradient_norm` (`1.0f`) | [config.hpp#L223](../../../core/include/config.hpp#L223) | Global L2 gradient clipping threshold passed to `apply_global_adamw()`. |
| `config::xform_v3_magic` (`0x54584633U`) | [config.hpp#L209](../../../core/include/config.hpp#L209) | `uint64_t` `"TXF3"` section marker written before serialized transformer weights and RMSNorm scales. |
| `vocab::PAD` (`0`), `vocab::UNK` (`1`) | [config.hpp#L254-L255](../../../core/include/config.hpp#L254-L255) | Target tokens skipped during `AI::evaluate_validation()`. |
| `TelemetrySlot` (`telemetry_loss` .. `telemetry_slot_count`) | [gpu_types.cuh#L210-L218](../../../core/src/CUDA/util/gpu_types.cuh#L210-L218) | Indexes the 5-float GPU telemetry array downloaded into `slots[]` in `AI::read_telemetry()`. |

---

## 4. Functions, Methods & Kernels Reference

> Note: `core/src/training.cpp` contains 6 `AI` member function definitions and no CUDA `__global__` or `__device__` kernels. All GPU execution occurs via C-ABI calls imported from `transfer.cuh`.

### 1. `TrainStatus AI::train(Optimizer& optimizer, Portion& portion)` ([training.cpp#L25-L262](../../../core/src/training.cpp#L25-L262))

- **Parameters:**
  - `optimizer` (`Optimizer&`) — Host data streamer providing the next context window and `learning_rate`.
  - `portion` (`Portion&`) — Double-buffered host staging struct containing `buffer_index` (`0` or `1`), pinned context/token/target arrays, and buffer flags.
- **Return Value:** `TrainStatus` — `TrainStatus::Trained` on success, `TrainStatus::NoData` if `optimizer.load_context_window(portion)` returns `false`, or `TrainStatus::Failed` if any CUDA upload, allocation, synchronization, forward, backward, or optimizer step fails.
- **Internal Control Flow & Execution Paths:**
  1. **Stream Sync & Host Window Load (lines 27–35):** Calls `synchronize_stream(&gpu_portion, portion.buffer_index)` so the GPU finishes consuming the target buffer before host overwrite. Calls `optimizer.load_context_window(portion)`; returns `TrainStatus::NoData` if exhausted. Captures `buffer_index` and `learning_rate = optimizer.learning_rate`.
  2. **Token-ID Path (`portion.has_token_ids && portion.context_token_ids[buffer_index] != nullptr && gpu_embeddings.d_table != nullptr`, lines 37–234):**
     - Computes `sequence_length = std::min<size_t>(portion.context_window_size, 2048)` and transfers token IDs + target via `upload_tokens_to_gpu(...)` (returns `TrainStatus::Failed` on error).
     - Sets `gpu_embeddings.active_vocab_size = active_vocab_size` and `gpu_embeddings.temperature = 1.0f`.
     - **Path A — Multi-Layer Transformer Sequence Training (`if (enable_transformer)`, lines 52–216):**
       - Calls `wait_previous_step(&gpu_portion, buffer_index)` to enforce sequential weight-update ordering across alternating streams.
       - Resolves canonical dimensions via `resolve_transformer_layout()` and verifies that `layer_weights` matches `layout.layer_count`, is non-empty, and every layer has a non-null `d_query_weights` with matching `transformer_dim` and `transformer_ffn`. If not, invokes `build_transformer_block(model_dim, heads, feedforward_network_dimension, layout.layer_count, config::default_transformer_randomizer_seed)`.
       - Checks `resized_context = (gpu_portion.context_elements != input_elements_x_total)`. Across `i = 0 .. gpu_portion.context_ptr - 1`, frees stale `d_context_window[i]` / `d_dx[i]` via `free_vram()` and reallocates `d_context_window[i]` (`input_elements_x_total * sizeof(std::bfloat16_t)`) via `allocate_vram(..., gpu_portion.stream[i])`; updates `gpu_portion.context_elements = input_elements_x_total`.
       - Lazily allocates `gpu_portion.d_dx[buffer_index]` (`sequence_length * model_dim * sizeof(float)`) on `stream = gpu_portion.stream[buffer_index]`; returns `TrainStatus::Failed` if allocation fails.
       - Launches `launch_gather_embeddings_batched(...)` to gather `[S x D]` BF16 embeddings into `gpu_portion.d_context_window[buffer_index]`.
       - Under `#ifdef AXIOM_DEBUG_PROBES`, prints a one-shot Protocol 1 audit of the first 8 and last 8 context token IDs plus the target token ID `Y`.
       - Runs the forward transformer stack sequentially across `l = 0 .. layer_weights.size() - 1` via `transformer_forward_block(gpu_portion.d_context_window[buffer_index], &layer_weights[l], &layer_activations[l], sequence_length, model_dim, heads, feedforward_network_dimension, stream)`.
       - Calls `forward_pass_with_embeddings(&gpu_portion, &gpu_embeddings, &layer_weights[0], &gpu_activations, input_elements_x_total, target_elements_y_total, buffer_index, false, false)` for the readout projection (skipping redundant embedding gather and single-token softmax probabilities).
       - Computes accumulation state: `accum_steps = std::max<size_t>(1, gradient_accumulation_steps)`, `is_first_micro = (accumulation_micro_step == 0)`, `grad_scale = 1.0f / static_cast<float>(accum_steps)`.
       - Calls `backward_pass_with_embeddings(..., &layer_weights[0], &gpu_activations, ..., learning_rate, buffer_index, true /* use_adamw */, true /* scatter_embeddings */, true /* defer_embedding_update */, !is_first_micro /* accumulate_existing */, grad_scale)` to compute readout loss, telemetry, upstream gradient `d_dx`, and accumulated output-head gradients.
       - Runs the backward transformer stack in reverse (`idx = layer_weights.size() - 1` down to `0`): syncs `layer_weights[idx].step_count = gpu_weights.step_count` and calls `transformer_backward_block(gpu_portion.d_dx[buffer_index], gpu_portion.d_dx[buffer_index], nullptr, &layer_weights[idx], &layer_activations[idx], sequence_length, model_dim, heads, feedforward_network_dimension, learning_rate, stream, false /* advance_step */, &gpu_activations, true /* accumulate_gradients */, is_first_micro /* reset_accumulators */, grad_scale)`.
       - Calls `backward_scatter_embeddings(&gpu_portion, &gpu_embeddings, gpu_portion.d_dx[buffer_index], sequence_length, model_dim, learning_rate, buffer_index, stream, &gpu_activations, &gpu_weights, false /* apply_adamw */, true /* accumulate_only */, grad_scale)` to accumulate post-transformer input gradients onto the embedding gradient table.
       - Increments `accumulation_micro_step`; once `accumulation_micro_step >= accum_steps`, invokes `apply_global_adamw(&gpu_embeddings, layer_weights.data(), layer_weights.size(), &gpu_activations, learning_rate, config::max_gradient_norm, true /* use_adamw */, stream, &gpu_portion, buffer_index)`, updates `gpu_weights.step_count = layer_weights[0].step_count`, resets `accumulation_micro_step = 0`, and increments `pending_optimizer_steps`.
     - **Path B — Non-Transformer Embedding Training (`else`, lines 217–234):**
       - Invokes `forward_pass_with_embeddings(&gpu_portion, &gpu_embeddings, &gpu_weights, &gpu_activations, input_elements_x_total, target_elements_y_total, buffer_index)` followed by `backward_pass_with_embeddings(..., true /* use_adamw */)`.
  3. **Path C — Legacy Float/BF16 Fallback (`else`, lines 235–255):**
     - Calls `upload_to_gpu(portion.context_window_tokens[buffer_index], portion.all_elements, portion.target_tokens[buffer_index], portion.target_elements, &gpu_portion, buffer_index)`, `forward_pass(...)`, and `backward_pass(...)`.
  4. **Double-Buffer Flip & Accounting (lines 257–261):** Flips `portion.buffer_index = 1 - portion.buffer_index`, increments `pending_steps`, and returns `TrainStatus::Trained`.

---

### 2. `bool AI::flush_accumulated_gradients(float learning_rate)` ([training.cpp#L264-L282](../../../core/src/training.cpp#L264-L282))

- **Parameters:** `learning_rate` (`float`) — Optimizer step size applied to the pending partial accumulation window.
- **Return Value:** `bool` — `true` if no flush was needed or if the global AdamW step succeeded; `false` if `apply_global_adamw()` failed.
- **Internal Control Flow & Edge-Case Guards:**
  1. If `!enable_transformer || accumulation_micro_step == 0 || layer_weights.empty()`, resets `accumulation_micro_step = 0` and immediately returns `true`.
  2. Synchronizes both double-buffered CUDA streams (`0` and `1`) via `synchronize_stream()`.
  3. Calls `apply_global_adamw(&gpu_embeddings, layer_weights.data(), layer_weights.size(), &gpu_activations, learning_rate, config::max_gradient_norm, true /* use_adamw */, gpu_portion.stream[0], &gpu_portion, 0)`. Returns `false` on error.
  4. Syncs `gpu_weights.step_count = layer_weights[0].step_count`, resets `accumulation_micro_step = 0`, increments `pending_optimizer_steps`, calls `synchronize_stream(&gpu_portion, 0)`, and returns `true`.

---

### 3. `bool AI::save_weights(const std::string& path, uint64_t checkpoint_checksum)` ([training.cpp#L284-L544](../../../core/src/training.cpp#L284-L544))

- **Parameters:**
  - `path` (`const std::string&`) — Destination file path (default `config::weights_file` in [ai.hpp#L179](../../../core/include/ai.hpp#L179)).
  - `checkpoint_checksum` (`uint64_t`) — Optional 64-bit vocabulary checksum override; if `0ULL`, falls back to `this->vocabulary_checksum` (default `0` in [ai.hpp#L180](../../../core/include/ai.hpp#L180)).
- **Return Value:** `bool` — `true` if weights, biases, embeddings, and optional transformer weights/scales pass all integrity checks and are atomically written to `path`; `false` on GPU download failure, dimension mismatch, NaN/Inf detection, or file I/O failure.
- **Internal Control Flow & Edge-Case Guards:**
  1. **Stream Synchronization (lines 286–287):** Calls `synchronize_stream(&gpu_portion, 0)` and `synchronize_stream(&gpu_portion, 1)`.
  2. **GPU-to-Host Synchronization (lines 290–308):** Tracks `had_host_embeddings = !host_embeddings.empty()`. If `gpu_embeddings.d_table_master != nullptr` with non-zero dimensions, resizes `host_embeddings` to `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim` and syncs `vocab_size` / `embedding_dim`. If either `gpu_weights.d_weights_master != nullptr` or `gpu_embeddings.d_table_master != nullptr`, invokes `download_weights()`. If download fails and `!had_host_embeddings`, releases temporary `host_embeddings` capacity via `std::vector<float>().swap(host_embeddings)` and returns `false`.
  3. **Header & Integrity Checks (lines 310–355):**
     - Populates `AxiomWeightHeader`: `"AXIOM_V2"` magic, `input_elements_x_total`, `target_elements_y_total`, `weight_count`, `bias_count`, `vocab_size` / `embedding_dim` (set to `0` unless `has_embeddings` holds), and `vocabulary_checksum = (checkpoint_checksum != 0ULL) ? checkpoint_checksum : vocabulary_checksum`.
     - If `!enable_transformer || (!host_weights.empty() || !host_bias.empty())`, enforces `header.weight_count == input_elements_x_total * target_elements_y_total` and `header.bias_count == target_elements_y_total`.
     - Scans `host_weights`, `host_bias`, and `host_embeddings` with `std::isfinite()`, aborting before opening disk output if any NaN/Inf is present.
  4. **Temporary File Serialization (lines 358–503):**
     - Ensures `target_p.parent_path()` exists via `std::filesystem::create_directories()`.
     - Opens `temp_path = path + ".tmp"` with `std::ios::binary | std::ios::trunc`.
     - Writes `AxiomWeightHeader`, `host_weights`, `host_bias`, and (if `has_embeddings`) `host_embeddings`.
     - **Optional Transformer (`TXF3`) Payload (lines 386–493):** Active when `enable_transformer && !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr && layer_weights[0].transformer_dim > 0 && layer_weights[0].transformer_ffn > 0`:
       - Allocates host staging buffers `host_q`, `host_k`, `host_v`, `host_o` (`dim * dim`), `host_gate`, `host_up`, `host_down` (`dim * ffn`), and RMSNorm scale buffers `host_attn_scale`, `host_ffn_scale`, `host_final_scale` (`dim`, initialized to `1.0f`).
       - If `gpu_embeddings.final_scale_master != nullptr && gpu_embeddings.embedding_dim == xform_dim`, downloads `host_final_scale` via `download_final_scale()` and checks `check_finite()`.
       - Writes four `uint64_t` values (`config::xform_v3_magic`, `xform_layers`, `xform_dim`, `xform_ffn`) followed by `host_final_scale`.
       - Iterates `l = 0 .. xform_layers - 1`: calls `download_transformer_weights(...)`, calls `download_norm_scales(...)` when both `attention_scale_master` and `feedforward_scale_master` are non-null (otherwise fills scales with `1.0f`), validates `check_finite` across all 9 buffers, and writes Q, K, V, O, gate, up, down, `attn_scale`, and `ffn_scale`. On any error, closes `out`, deletes `temp_path`, and returns `false`.
     - Flushes `out`, verifies `out.good()`, and closes `out` (removing `temp_path` on stream error).
  5. **Atomic Swap & Cleanup (lines 506–543):** Removes any pre-existing file at `path`, calls `std::filesystem::rename(temp_path, path, ec)`, and falls back to `std::filesystem::copy_file(..., overwrite_existing)` + `remove(temp_path)` if `rename` fails. Updates `this->vocabulary_checksum`, logs saved element counts to `std::cout`, swaps `host_embeddings` to free host RAM if `!had_host_embeddings`, and returns `true`.

---

### 4. `bool AI::read_loss(double& mean_loss, size_t& steps)` ([training.cpp#L546-L554](../../../core/src/training.cpp#L546-L554))

- **Parameters:**
  - `mean_loss` (`double&`) — Output average training loss across completed steps since the last telemetry read.
  - `steps` (`size_t&`) — Output step count included in the window.
- **Return Value:** `bool` — `true` on successful GPU telemetry download; `false` otherwise.
- **Internal Control Flow:** Allocates zero-initialized `TrainingTelemetry telemetry {}`, delegates to `read_telemetry(telemetry)`, and assigns `mean_loss = telemetry.mean_loss` and `steps = telemetry.steps`.

---

### 5. `bool AI::read_telemetry(TrainingTelemetry& telemetry)` ([training.cpp#L556-L592](../../../core/src/training.cpp#L556-L592))

- **Parameters:** `telemetry` (`TrainingTelemetry&`) — Destination structure populated with aggregated training metrics.
- **Return Value:** `bool` — `true` if `download_telemetry()` succeeded; `false` otherwise.
- **Internal Control Flow:**
  1. Synchronizes CUDA streams `0` and `1` via `synchronize_stream()`.
  2. Downloads and resets the 5-float GPU accumulator into `float slots[telemetry_slot_count]` via `download_telemetry(&gpu_activations, slots)`.
  3. Captures `telemetry.steps = pending_steps` and `opt_steps = pending_optimizer_steps`, then resets both `pending_steps = 0` and `pending_optimizer_steps = 0`.
  4. Computes guarded divisors: `step_count = (telemetry.steps > 0) ? steps : 1.0`, `grad_divisor = (opt_steps > 0) ? opt_steps : step_count`, and `output_count = max(steps, 1) * max(target_elements_y_total, 1)`.
  5. Populates:
     - `telemetry.mean_loss = (telemetry.steps > 0) ? slots[telemetry_loss] / step_count : 0.0`
     - `telemetry.gradient_norm = std::sqrt(slots[telemetry_gradient_square] / grad_divisor)`
     - `telemetry.nonfinite_count = static_cast<size_t>(slots[telemetry_nonfinite])`
     - `telemetry.dead_fraction = slots[telemetry_dead_output] / output_count`
     - `telemetry.activation_magnitude = std::sqrt(slots[telemetry_activation_square] / output_count)`

---

### 6. `bool AI::evaluate_validation(const std::vector<uint32_t>& validation_tokens, size_t window_size, double& validation_loss)` ([training.cpp#L594-L739](../../../core/src/training.cpp#L594-L739))

- **Parameters:**
  - `validation_tokens` (`const std::vector<uint32_t>&`) — Held-out sequence of token IDs.
  - `window_size` (`size_t`) — Context window length used for next-token evaluation.
  - `validation_loss` (`double&`) — Output mean cross-entropy loss across evaluated windows.
- **Return Value:** `bool` — `true` if at least one window was evaluated without error; `false` on invalid arguments, missing embeddings, CUDA failure, or `evaluated == 0`.
- **Internal Control Flow & Edge-Case Guards:**
  1. Guards `window_size == 0 || validation_tokens.size() <= window_size || gpu_embeddings.d_table == nullptr`.
  2. Synchronizes streams `0` and `1`.
  3. Computes strided sampling parameters: `total_windows = validation_tokens.size() - window_size`, `max_windows = std::min<size_t>(32, total_windows)`, `stride = (total_windows > max_windows) ? (total_windows / max_windows) : 1`, and `vocab_bound = (active_vocab_size > 0) ? active_vocab_size : vocab_size`.
  4. Allocates `dummy_target(target_elements_y_total, 0.0f)` and, when `!enable_transformer`, `probabilities(vocab_bound, 0.0f)`. Sets `gpu_embeddings.active_vocab_size = active_vocab_size` and `gpu_embeddings.temperature = 1.0f`.
  5. If `enable_transformer`, verifies/lazily initializes `layer_weights` via `resolve_transformer_layout()` / `build_transformer_block(...)` and ensures `gpu_portion.d_context_window[0]` matches `input_elements_x_total * sizeof(std::bfloat16_t)`.
  6. Iterates `idx = 0 .. max_windows - 1` (`start = idx * stride`):
     - Breaks if `start + window_size >= validation_tokens.size()`.
     - Extracts `target_id = validation_tokens[start + window_size]`; skips (`continue`) if `target_id == vocab::PAD || target_id == vocab::UNK || target_id >= vocab_bound`.
     - Packs `target_id` into the first 4 bytes of `dummy_target` via `std::memcpy` when `dummy_target` is at least `sizeof(uint32_t)` bytes, then calls `upload_tokens_to_gpu(validation_tokens.data() + start, window_size, dummy_target.data(), dummy_target.size(), &gpu_portion, 0)`.
     - **Transformer Branch:** Launches `launch_gather_embeddings_batched` -> `transformer_forward_block` per layer -> `forward_pass_with_embeddings(..., 0, false, false)` -> `evaluate_sequence_loss(&gpu_portion, &gpu_embeddings, &gpu_activations, window_size, model_dim, 0, &window_loss)` on stream `0`, adding `window_loss` to `total_loss`.
     - **Non-Transformer Branch:** Calls `forward_pass_with_embeddings(..., &gpu_weights, ..., 0)`, calls `synchronize_stream(&gpu_portion, 0)`, calls `download_probabilities(&gpu_activations, probabilities.data(), vocab_bound)`, clamps `target_prob = std::max(probabilities[safe_target], 1e-35f)`, and accumulates `-std::log(target_prob)`.
  7. Returns `false` if `evaluated == 0`; otherwise computes `validation_loss = total_loss / static_cast<double>(evaluated)` and returns `true`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Double-Buffered PCIe & Stream Ordering:**
  - `AI::train()` alternates `portion.buffer_index` between `0` and `1`, matching the two streams (`gpu_portion.stream[0..1]`) and device staging pointers (`d_token_ids[0..1]`, `d_context_window[0..1]`, `d_target[0..1]`, `d_dx[0..1]`).
  - Before overwriting host/device staging for `buffer_index`, `train()` calls `synchronize_stream(&gpu_portion, buffer_index)`; inside the transformer path, `wait_previous_step(&gpu_portion, buffer_index)` orders sequential weight updates across alternating streams.
- **BFC VRAM Lifecycle (`d_context_window` & `d_dx`):**
  - `gpu_portion.d_context_window[i]` (`BF16`) and `gpu_portion.d_dx[buffer_index]` (`FP32`) are allocated/freed via the BFC caching allocator (`allocate_vram` / `free_vram`) bound to each buffer's CUDA stream. Whenever `gpu_portion.context_elements != input_elements_x_total`, all active `d_context_window[i]` and `d_dx[i]` buffers are freed and re-sized uniformly.
- **Gradient Accumulation & Step-Count Invariants:**
  - On the first micro-step of a window (`accumulation_micro_step == 0`), `backward_pass_with_embeddings` receives `accumulate_existing = false` and `transformer_backward_block` receives `reset_accumulators = true`; subsequent micro-steps accumulate scaled gradients (`1.0f / accum_steps`).
  - `apply_global_adamw()` is triggered once `accumulation_micro_step >= accum_steps` or explicitly via `AI::flush_accumulated_gradients()`. Both paths synchronize `gpu_weights.step_count = layer_weights[0].step_count` and increment `pending_optimizer_steps`.
- **Host Buffer Economy & Atomic Persistence:**
  - `AI::save_weights()` temporarily populates `host_embeddings` if empty and frees its heap allocation (`std::vector<float>().swap(host_embeddings)`) upon exit or download failure.
  - All weights, biases, embeddings, final RMSNorm scale, and per-layer transformer weights/scales are verified finite (`std::isfinite`) before or during serialization to `<path>.tmp`; failed writes delete the `.tmp` file without disturbing any existing checkpoint at `path`.
- **Single-Stream Telemetry/Validation Serialization:**
  - `read_telemetry()`, `flush_accumulated_gradients()`, `save_weights()`, and `evaluate_validation()` all synchronize both streams (`0` and `1`) before reading device state or mutating stream `0` buffers.

---

## 6. Cross-References

- **Source File:** [training.cpp](../../../core/src/training.cpp)
- **Paired Declaration & Related Sources:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [optimizer.hpp](../../../core/include/optimizer.hpp) — [optimizer_documentation.md](../include/optimizer_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
  - [ai.cpp](../../../core/src/ai.cpp) (lifecycle, allocation, `load_weights`, `build_transformer_block`)
  - [interface.cpp](../../../core/src/interface.cpp) — [interface_documentation.md](./interface_documentation.md)
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
