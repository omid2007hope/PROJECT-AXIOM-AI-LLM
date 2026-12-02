<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/cuda_graph.cpp` — Host-Side CUDA Graph Capture, Replay & Benchmarking Methods

- **Source File:** `core/src/cuda_graph.cpp` ([View Source](../../../core/src/cuda_graph.cpp))
- **Line Count:** `93` lines
- **Language / Standard:** C++23 (`-std=c++23`, compiled into `app.exe`, `test.exe`, and `axiom_core.dll` per [Makefile](../../../core/Makefile))
- **Subsystem:** Phase 5 CUDA Graph Training Acceleration (`AI::build_training_graph`, `launch_training_graph_step`, `free_training_graph_resources`, `benchmark_graph_launch_latency`)
- **Paired Header:** [ai.hpp](../../../core/include/ai.hpp) ([ai_documentation.md](../include/ai_documentation.md))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 host-side implementation of `AI`'s four Phase 5 CUDA Graph lifecycle methods declared in [ai.hpp](../../../core/include/ai.hpp#L236-L241).
- **What it does:** Synchronizes double-buffered device streams, stages a training context window and optional token IDs onto the GPU, captures either a multi-layer transformer training step or a legacy flat training step into `GpuGraphExecution`, replays the instantiated graph in subsequent steps while updating host step counters, benchmarks launch latency, and releases graph resources.
- **How it works:** Bridges `AI` and `Optimizer` / `Portion` state on the CPU (`g++ -std=c++23`) with the C-ABI CUDA Graph engine declared in [cuda_graph_capture.cuh](../../../core/src/CUDA/kernel/cuda_graph_capture.cuh) and [upload.cuh](../../../core/src/CUDA/gpu/upload.cuh) (`cuda_transfer.dll`).
- **Why it exists:** Isolates CUDA Graph orchestration (`cudaGraph_t` / `cudaGraphExec_t` handles stored opaquely inside `GpuGraphExecution`) from `ai.cpp` and `training.cpp`, keeping C++23 translation units free of `<cuda_runtime.h>` dependencies while eliminating per-kernel CPU launch overhead across repeated training steps.

---

## 2. Dependencies & Includes

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | Declares `class AI` and member fields (`input_elements_x_total`, `target_elements_y_total`, `gpu_portion`, `gpu_embeddings`, `gpu_weights`, `gpu_activations`, `gpu_graph_execution`, `layer_weights`, `layer_activations`, `enable_transformer`, `num_heads`, `pending_steps`) and pulls in `axiom::NUM_HEADS`, `axiom::FFN_DIM` | [cuda_graph.cpp#L14](../../../core/src/cuda_graph.cpp#L14) |
| `"../include/optimizer.hpp"` | Declares `Optimizer` (`learning_rate`, `load_context_window()`) and `Portion` (`buffer_index`, `has_token_ids`, `context_token_ids`, `context_window_size`, `target_tokens`, `target_elements`) | [cuda_graph.cpp#L15](../../../core/src/cuda_graph.cpp#L15) |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header exposing `synchronize_stream`, `upload_tokens_to_gpu`, `capture_transformer_graph`, `capture_training_graph`, `launch_training_graph`, `free_training_graph`, `benchmark_graph_latency` | [cuda_graph.cpp#L16](../../../core/src/cuda_graph.cpp#L16) |

### System & C++ Standard Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<vector>` | Standard vector support for `layer_weights` / `layer_activations` | [cuda_graph.cpp#L18](../../../core/src/cuda_graph.cpp#L18) |

---

## 3. Constants, Macros, Types & Data Structures

No new macros, constants, structs, classes, or enums are defined in `core/src/cuda_graph.cpp`. It consumes the following external types and constants:

- **`AI`** ([ai.hpp](../../../core/include/ai.hpp)) — host model instance owning `gpu_graph_execution` (`GpuGraphExecution`).
- **`GpuGraphExecution`** ([gpu_types.cuh#L305-L314](../../../core/src/CUDA/util/gpu_types.cuh#L305-L314)) — C-ABI descriptor storing opaque `graph` (`cudaGraph_t`), `graph_exec` (`cudaGraphExec_t`), `stream` (`cudaStream_t`), `device_step_counter`, `device_learning_rate`, `is_instantiated`, and `launch_latency_ms`.
- **`axiom::NUM_HEADS`** (`32`) and **`axiom::FFN_DIM`** (`6144`) ([shared_params.h#L73-L77](../../../core/include/shared_params.h#L73-L77)) — fallback dimensions used when `AI::num_heads` or `layer_weights[0].transformer_ffn` is `0`.

---

## 4. Functions, Methods & Kernels Reference

> No CUDA `__global__` or `__device__` kernels are defined directly in `cuda_graph.cpp`; all four methods delegate GPU operations to `cuda_transfer.dll` C-ABI functions.

### `bool AI::build_training_graph(Optimizer& optimizer, Portion& portion)` ([cuda_graph.cpp#L20-L69](../../../core/src/cuda_graph.cpp#L20-L69))
- **Parameters:**
  - `optimizer` (`Optimizer&`) — supplies `load_context_window(portion)` and `learning_rate`.
  - `portion` (`Portion&`) — supplies `buffer_index`, `context_token_ids`, `context_window_size`, `target_tokens`, `target_elements`, and `has_token_ids`.
- **Return Value:** `bool` — `true` if the CUDA training graph was successfully captured and instantiated; `false` if `input_elements_x_total == 0`, `target_elements_y_total == 0`, or the underlying `capture_*_graph` call fails.
- **Internal Control Flow & Guards:**
  1. Validates `input_elements_x_total != 0 && target_elements_y_total != 0`; returns `false` if either is `0`.
  2. Reads `int buffer_index = portion.buffer_index;` and drains pending GPU work on that buffer's stream via `synchronize_stream(&gpu_portion, buffer_index)`.
  3. Loads the next window into pinned host buffers via `optimizer.load_context_window(portion)`.
  4. If `portion.has_token_ids && portion.context_token_ids[buffer_index] != nullptr && gpu_embeddings.d_table != nullptr`, calls `upload_tokens_to_gpu(...)` to copy `portion.context_token_ids[buffer_index]` (`portion.context_window_size` tokens) and `portion.target_tokens[buffer_index]` (`portion.target_elements` elements) into `gpu_portion` for `buffer_index`.
  5. Reads `float lr = optimizer.learning_rate;`.
  6. **Transformer branch (`enable_transformer && !layer_weights.empty()`):**
     - Resizes `layer_activations` to match `layer_weights.size()` if their sizes differ.
     - Resolves `heads = num_heads > 0 ? num_heads : axiom::NUM_HEADS` and `ffn_dim = layer_weights[0].transformer_ffn > 0 ? layer_weights[0].transformer_ffn : axiom::FFN_DIM`.
     - Calls `capture_transformer_graph(&gpu_graph_execution, &gpu_portion, &gpu_embeddings, layer_weights.data(), layer_activations.data(), layer_weights.size(), heads, ffn_dim, &gpu_activations, input_elements_x_total, target_elements_y_total, lr, buffer_index)` and returns the result.
  7. **Legacy/flat branch:**
     - Calls `capture_training_graph(&gpu_graph_execution, &gpu_portion, &gpu_embeddings, &gpu_weights, &gpu_activations, input_elements_x_total, target_elements_y_total, lr, buffer_index)` and returns the result.

### `bool AI::launch_training_graph_step()` ([cuda_graph.cpp#L71-L82](../../../core/src/cuda_graph.cpp#L71-L82))
- **Parameters:** None.
- **Return Value:** `bool` — `true` if the instantiated graph launched successfully; `false` if `!gpu_graph_execution.is_instantiated` or `launch_training_graph` fails.
- **Internal Control Flow & Guards:**
  1. Checks `if (!gpu_graph_execution.is_instantiated)` and returns `false`.
  2. Invokes `launch_training_graph(&gpu_graph_execution, nullptr)`; returns `false` on failure.
  3. Updates host-side tracking counters: increments `pending_steps`, `gpu_weights.step_count`, and `lw.step_count` for every `GpuWeights` in `layer_weights`.
  4. Returns `true`.

### `void AI::free_training_graph_resources()` ([cuda_graph.cpp#L84-L86](../../../core/src/cuda_graph.cpp#L84-L86))
- **Parameters:** None.
- **Return Value:** `void`.
- **Internal Control Flow:** Calls `free_training_graph(&gpu_graph_execution)` to destroy graph/exec/stream handles and device schedule buffers managed inside `gpu_graph_execution`.

### `float AI::benchmark_graph_launch_latency(int iterations)` ([cuda_graph.cpp#L88-L92](../../../core/src/cuda_graph.cpp#L88-L92))
- **Parameters:**
  - `iterations` (`int`) — number of graph launches to average (defaults to `config::default_graph_benchmark_iterations = 100` in [ai.hpp#L241](../../../core/include/ai.hpp#L241)).
- **Return Value:** `float` — measured launch latency in milliseconds from `benchmark_graph_latency(&gpu_graph_execution, nullptr, iterations)`, or `-1.0f` if `!gpu_graph_execution.is_instantiated`.
- **Internal Control Flow & Guards:** Checks `if (!gpu_graph_execution.is_instantiated)` returning `-1.0f`; otherwise delegates to `benchmark_graph_latency(&gpu_graph_execution, nullptr, iterations)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Resource Lifecycle:**
  - `AI` owns `gpu_graph_execution` (`GpuGraphExecution`) by value. CUDA objects (`graph`, `graph_exec`, `stream`, `device_step_counter`, `device_learning_rate`) are allocated inside `capture_training_graph` / `capture_transformer_graph` and released deterministically via `AI::free_training_graph_resources()`, which is invoked by `AI::~AI()` in [ai.cpp#L303](../../../core/src/ai.cpp#L303).
  - `build_training_graph` mutates `AI::layer_activations` (resizing it to match `layer_weights.size()`) when `enable_transformer && !layer_weights.empty()`.
- **Streams & Synchronization:**
  - Prior to capturing, `build_training_graph` calls `synchronize_stream(&gpu_portion, buffer_index)` to avoid reading or overwriting pinned `Portion` buffers still in use by prior DMA/compute operations on that slot.
  - Both `launch_training_graph_step()` and `benchmark_graph_launch_latency()` pass `nullptr` as the `stream` argument to `launch_training_graph` / `benchmark_graph_latency`, delegating stream selection to `GpuGraphExecution::stream`.
- **Step Counter Invariant:**
  - Every successful `launch_training_graph_step()` increments host `pending_steps`, `gpu_weights.step_count`, and each `layer_weights[i].step_count` in lockstep with the captured GPU execution so loss averaging (`AI::read_loss()`) and AdamW bias-correction counters remain synchronized.
- **Preconditions & Thread Safety:**
  - `build_training_graph()` assumes `gpu_portion`, `gpu_embeddings`, `gpu_weights` (or `layer_weights`), and `gpu_activations` have valid device pointers matching `input_elements_x_total` and `target_elements_y_total` and remain alive for the lifetime of the captured graph.
  - No mutexes protect `gpu_graph_execution` or `pending_steps`; callers must invoke graph capture, launch, benchmark, and cleanup from a single synchronized host thread.

---

## 6. Cross-References

- **Source File:** [cuda_graph.cpp](../../../core/src/cuda_graph.cpp)
- **Paired Header & Doc:** [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
- **Related Headers & Docs:**
  - [optimizer.hpp](../../../core/include/optimizer.hpp) — [optimizer_documentation.md](../include/optimizer_documentation.md)
  - [shared_params.h](../../../core/include/shared_params.h) — [shared_params_documentation.md](../include/shared_params_documentation.md)
- **CUDA Graph & Transfer Interfaces:**
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
  - [cuda_graph_capture.cuh](../../../core/src/CUDA/kernel/cuda_graph_capture.cuh) / [cuda_graph_capture.cu](../../../core/src/CUDA/kernel/cuda_graph_capture.cu)
  - [upload.cuh](../../../core/src/CUDA/gpu/upload.cuh)
  - [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
- **Callers & Tests:**
  - [ai.cpp](../../../core/src/ai.cpp) (calls `free_training_graph_resources()` in `AI::~AI()`)
  - [test_ai.cpp](../../../core/test/test_ai.cpp) (tests `build_training_graph`, `launch_training_graph_step`, `benchmark_graph_launch_latency`, and `free_training_graph_resources`)
- **Architecture Guides:**
  - [04_CUDA_AND_TENSOR_CORES_COMPUTE.md](../../04_CUDA_AND_TENSOR_CORES_COMPUTE.md)
  - [09_VERIFICATION_AND_TEST_SUITE.md](../../09_VERIFICATION_AND_TEST_SUITE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
