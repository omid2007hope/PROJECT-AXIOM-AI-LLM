<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/transfer.cpp` — Host-Device Weight & Embedding Transfer Implementation

- **Source File:** `core/src/transfer.cpp` ([View Source](../../../core/src/transfer.cpp))
- **Line Count:** `68` lines
- **Language / Standard:** C++23 (`-std=c++23`, compiled into `app.exe`, `test.exe`, and `axiom_core.dll` per [Makefile](../../../core/Makefile))
- **Subsystem:** Host-to-GPU & GPU-to-Host Memory Transfer Layer (`Transfer`)
- **Paired Header:** [transfer.hpp](../../../core/include/transfer.hpp) ([transfer_documentation.md](../include/transfer_documentation.md))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 implementation of the four `static` host-device transfer methods on `class Transfer` declared in [transfer.hpp](../../../core/include/transfer.hpp).
- **What it does:** Bridges `std::vector<float>` buffers owned by `AI` (legacy flat weights, biases, and embedding tables) with the C-ABI CUDA upload/download routines exported by `cuda_transfer.dll`, and drains stale loss accumulators whenever legacy weights are overwritten on the GPU.
- **How it works:** Unpacks `.data()` pointers and `.size()` element counts from C++ `std::vector<float>` arguments and forwards them to `upload_ai_weights`, `download_loss`, `::upload_embeddings`, `download_ai_weights`, and `::download_embeddings`. Uses explicit global scope (`::`) when calling `::upload_embeddings` and `::download_embeddings` to avoid infinite recursion with `Transfer`'s identically named static methods.
- **Why it exists:** Keeps `AI` ([ai.cpp](../../../core/src/ai.cpp)) decoupled from direct raw-pointer C-ABI marshaling and centralizes the invariant that uploading new weights invalidates previously accumulated GPU loss telemetry.

---

## 2. Dependencies & Includes

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/transfer.hpp"` | Declares `class Transfer`, brings in `<cstddef>`, `<vector>`, `config.hpp`, and `../src/CUDA/transfer.cuh` | [transfer.cpp#L14](../../../core/src/transfer.cpp#L14) |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header exposing `GpuWeights`, `GpuActivations`, `GpuEmbeddings`, `upload_ai_weights`, `download_loss`, `upload_embeddings`, `download_ai_weights`, and `download_embeddings` | [transfer.cpp#L16](../../../core/src/transfer.cpp#L16) |

---

## 3. Constants, Macros, Types & Data Structures

No constants, macros, enums, structs, classes, templates, or `static_assert` statements are defined in `core/src/transfer.cpp`. All referenced parameter types (`GpuWeights`, `GpuActivations`, `GpuEmbeddings`) are defined in [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh), and `class Transfer` is declared in [transfer.hpp](../../../core/include/transfer.hpp).

---

## 4. Functions, Methods & Kernels Reference

> No CUDA `__global__` or `__device__` kernels are defined or launched directly in `transfer.cpp`. All GPU memory copies are delegated to C-ABI functions in `cuda_transfer.dll`.

### `bool Transfer::upload_weights(const std::vector<float>& host_weights, const std::vector<float>& host_bias, size_t& pending_steps, GpuWeights& gpu_weights, GpuActivations& gpu_activations)` ([transfer.cpp#L23-L44](../../../core/src/transfer.cpp#L23-L44))
- **Parameters:**
  - `host_weights` (`const std::vector<float>&`) — read-only host FP32 weight array.
  - `host_bias` (`const std::vector<float>&`) — read-only host FP32 bias array.
  - `pending_steps` (`size_t&`) — in/out counter of unaveraged steps since last loss read; reset to `0` on success.
  - `gpu_weights` (`GpuWeights&`) — target device weights descriptor.
  - `gpu_activations` (`GpuActivations&`) — target device activations descriptor whose `d_loss` accumulator is drained.
- **Return Value:** `bool` — `true` if `upload_ai_weights()` succeeded; `false` otherwise.
- **Internal Control Flow & Guards:**
  1. Calls `upload_ai_weights(host_weights.data(), host_weights.size(), host_bias.data(), host_bias.size(), &gpu_weights)` (declared in [upload.cuh#L45-L49](../../../core/src/CUDA/gpu/upload.cuh#L45-L49)).
  2. Returns `false` immediately on failure (leaving `pending_steps` and `gpu_activations` untouched).
  3. Initializes `float stale_loss = 0.0f;` and calls `download_loss(&gpu_activations, &stale_loss)` (declared in [download.cuh#L32](../../../core/src/CUDA/gpu/download.cuh#L32)) to drain and clear any loss accumulated under the previous weights; ignores the return value of `download_loss`.
  4. Sets `pending_steps = 0` and returns `true`.

### `bool Transfer::upload_embeddings(const std::vector<float>& host_embeddings, GpuEmbeddings& gpu_embeddings)` ([transfer.cpp#L46-L49](../../../core/src/transfer.cpp#L46-L49))
- **Parameters:**
  - `host_embeddings` (`const std::vector<float>&`) — read-only host FP32 embedding buffer.
  - `gpu_embeddings` (`GpuEmbeddings&`) — destination device embeddings descriptor.
- **Return Value:** `bool` — return value forwarded from `::upload_embeddings(...)`.
- **Internal Control Flow & Guards:** Calls global-scope `::upload_embeddings(host_embeddings.data(), &gpu_embeddings)` (declared in [memory_allocation.cuh#L40](../../../core/src/CUDA/util/memory_allocation.cuh#L40)). Because vector size is not passed across the C ABI, the underlying CUDA routine assumes `host_embeddings.size()` covers `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim` floats.

### `bool Transfer::download_weights(std::vector<float>& host_weights, std::vector<float>& host_bias, const GpuWeights& gpu_weights)` ([transfer.cpp#L55-L63](../../../core/src/transfer.cpp#L55-L63))
- **Parameters:**
  - `host_weights` (`std::vector<float>&`) — pre-sized host FP32 buffer receiving downloaded weights.
  - `host_bias` (`std::vector<float>&`) — pre-sized host FP32 buffer receiving downloaded biases.
  - `gpu_weights` (`const GpuWeights&`) — source device weights descriptor.
- **Return Value:** `bool` — return value forwarded from `download_ai_weights(...)`.
- **Internal Control Flow:** Invokes `download_ai_weights(&gpu_weights, host_weights.data(), host_weights.size(), host_bias.data(), host_bias.size())` (declared in [download.cuh#L49-L53](../../../core/src/CUDA/gpu/download.cuh#L49-L53)).

### `bool Transfer::download_embeddings(std::vector<float>& host_embeddings, const GpuEmbeddings& gpu_embeddings)` ([transfer.cpp#L65-L68](../../../core/src/transfer.cpp#L65-L68))
- **Parameters:**
  - `host_embeddings` (`std::vector<float>&`) — pre-sized host FP32 buffer receiving downloaded embeddings.
  - `gpu_embeddings` (`const GpuEmbeddings&`) — source device embeddings descriptor.
- **Return Value:** `bool` — return value forwarded from `::download_embeddings(...)`.
- **Internal Control Flow:** Invokes global-scope `::download_embeddings(host_embeddings.data(), &gpu_embeddings)` (declared in [memory_allocation.cuh#L42](../../../core/src/CUDA/util/memory_allocation.cuh#L42)). Like `upload_embeddings`, relies on caller pre-sizing `host_embeddings` to at least `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim` floats.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Sizing:**
  - `Transfer` is completely stateless and owns neither host vectors nor device buffers.
  - `upload_weights` and `download_weights` pass explicit element bounds (`host_weights.size()`, `host_bias.size()`) to the C-ABI CUDA layer.
  - `upload_embeddings` and `download_embeddings` pass only `.data()`, imposing a strict precondition that `host_embeddings.size() >= gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim`.
- **Loss-Invalidation Invariant:**
  - Uploading new legacy weights via `Transfer::upload_weights()` always clears `gpu_activations` telemetry via `download_loss()` and zeroes `pending_steps`, ensuring subsequent `AI::read_loss()` calls reflect only steps trained on the newly uploaded parameters.
- **Concurrency:**
  - Because `Transfer` holds no global or static mutable state, thread safety depends solely on caller synchronization around `host_*`, `pending_steps`, `gpu_weights`, `gpu_activations`, and `gpu_embeddings` across CUDA streams.

---

## 6. Cross-References

- **Source File:** [transfer.cpp](../../../core/src/transfer.cpp)
- **Paired Header & Doc:** [transfer.hpp](../../../core/include/transfer.hpp) — [transfer_documentation.md](../include/transfer_documentation.md)
- **CUDA C-ABI Interfaces:**
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
  - [upload.cuh](../../../core/src/CUDA/gpu/upload.cuh)
  - [download.cuh](../../../core/src/CUDA/gpu/download.cuh)
  - [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh)
  - [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
- **Related Header Docs:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
- **Callers & Tests:**
  - [ai.cpp](../../../core/src/ai.cpp) (calls `Transfer::upload_weights`, `Transfer::upload_embeddings`, `Transfer::download_weights`, `Transfer::download_embeddings`)
  - [test_transfer.cpp](../../../core/test/test_transfer.cpp) (tests `Transfer::upload_weights` and `Transfer::download_weights`)
- **Architecture Guide:**
  - [03_MEMORY_HIERARCHY_AND_PCIE_DMA.md](../../03_MEMORY_HIERARCHY_AND_PCIE_DMA.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
