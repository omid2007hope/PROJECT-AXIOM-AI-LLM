<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/transfer.hpp` — Host-Device Weight & Embedding Transfer Facade

- **Source File:** `core/include/transfer.hpp` ([View Source](../../../core/include/transfer.hpp))
- **Line Count:** `46` lines
- **Language / Standard:** C++ header (`include_transfer` guard; compiled under `g++ -std=c++23` per [Makefile](../../../core/Makefile))
- **Subsystem:** Host-to-GPU & GPU-to-Host Memory Transfer Layer (`Transfer`)
- **Paired Implementation:** [transfer.cpp](../../../core/src/transfer.cpp)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A lightweight C++ facade header (`class Transfer`) exposing four `static` host-device transfer entry points for legacy flat weights/biases and embedding tables.
- **What it does:** Bridges `std::vector<float>` host buffers owned by `AI` with the raw C-ABI CUDA upload and download functions declared in `transfer.cuh` (`upload.cuh`, `download.cuh`, `memory_allocation.cuh`).
- **How it works:** Accepts C++ `std::vector<float>` references and `GpuWeights` / `GpuActivations` / `GpuEmbeddings` structs, then forwards raw `.data()` pointers and element counts across the `CUDA_API` DLL boundary (`cuda_transfer.dll`), resetting stale GPU loss accumulators on weight upload.
- **Why it exists:** Isolates CPU-side C++23 code (`ai.cpp`, etc.) from direct raw-pointer C-ABI marshaling and keeps the weight-upload loss-invalidation invariant in one canonical helper.

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<cstddef>` | Defines `size_t` | [transfer.hpp#L17](../../../core/include/transfer.hpp#L17) |
| `<vector>` | Defines `std::vector<float>` parameters | [transfer.hpp#L18](../../../core/include/transfer.hpp#L18) |

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header providing `GpuWeights`, `GpuActivations`, `GpuEmbeddings`, and underlying `upload_*` / `download_*` declarations | [transfer.hpp#L20](../../../core/include/transfer.hpp#L20) |
| `"config.hpp"` | Pulls in configuration and shared parameter types | [transfer.hpp#L21](../../../core/include/transfer.hpp#L21) |

### Include Guard

- `#ifndef include_transfer` / `#define include_transfer` ([transfer.hpp#L14-L15](../../../core/include/transfer.hpp#L14-L15), closed at [transfer.hpp#L46](../../../core/include/transfer.hpp#L46); note file ends at line `46` with no trailing newline).

---

## 3. Constants, Macros, Types & Data Structures

### `class Transfer` (lines 23–44)

Stateless utility class containing only `public static` member functions and zero data members, macros, enums, or templates.

---

## 4. Functions, Methods & Kernels Reference

> All four methods are declared `public static` in `core/include/transfer.hpp` and implemented in [transfer.cpp](../../../core/src/transfer.cpp). No CUDA kernels are declared or launched directly in `transfer.hpp`.

### `static bool Transfer::upload_weights(const std::vector<float>& host_weights, const std::vector<float>& host_bias, size_t& pending_steps, GpuWeights& gpu_weights, GpuActivations& gpu_activations)` ([transfer.hpp#L26-L30](../../../core/include/transfer.hpp#L26-L30))
- **Parameters:**
  - `host_weights` — read-only host FP32 weight vector (`const std::vector<float>&`).
  - `host_bias` — read-only host FP32 bias vector (`const std::vector<float>&`).
  - `pending_steps` — in/out counter of unaveraged training steps since last loss read (`size_t&`).
  - `gpu_weights` — target `GpuWeights` descriptor receiving device copies.
  - `gpu_activations` — target `GpuActivations` descriptor whose loss accumulator is drained.
- **Return Value:** `bool` — `true` if `upload_ai_weights` succeeded; `false` otherwise.
- **Internal Control Flow (observed in [transfer.cpp#L23-L44](../../../core/src/transfer.cpp#L23-L44)):**
  1. Calls `upload_ai_weights(host_weights.data(), host_weights.size(), host_bias.data(), host_bias.size(), &gpu_weights)` (declared in [upload.cuh#L45-L49](../../../core/src/CUDA/gpu/upload.cuh#L45-L49)).
  2. Returns `false` immediately if `upload_ai_weights` returns `false` (preserving existing `pending_steps`).
  3. Drains and discards any stale accumulated GPU loss via `download_loss(&gpu_activations, &stale_loss)` (declared in [download.cuh#L32](../../../core/src/CUDA/gpu/download.cuh#L32)) because loss measured under previous weights no longer reflects the newly uploaded network.
  4. Resets `pending_steps = 0` and returns `true`.

### `static bool Transfer::upload_embeddings(const std::vector<float>& host_embeddings, GpuEmbeddings& gpu_embeddings)` ([transfer.hpp#L33-L34](../../../core/include/transfer.hpp#L33-L34))
- **Parameters:**
  - `host_embeddings` — read-only host FP32 embedding vector (`const std::vector<float>&`).
  - `gpu_embeddings` — destination `GpuEmbeddings` descriptor.
- **Return Value:** `bool` — return value forwarded from `::upload_embeddings`.
- **Internal Control Flow (observed in [transfer.cpp#L46-L49](../../../core/src/transfer.cpp#L46-L49)):** Delegates directly to `::upload_embeddings(host_embeddings.data(), &gpu_embeddings)` (declared in [memory_allocation.cuh#L40](../../../core/src/CUDA/util/memory_allocation.cuh#L40)). Note that `host_embeddings.size()` is not passed across the C ABI; `::upload_embeddings` relies on `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim`.

### `static bool Transfer::download_weights(std::vector<float>& host_weights, std::vector<float>& host_bias, const GpuWeights& gpu_weights)` ([transfer.hpp#L37-L39](../../../core/include/transfer.hpp#L37-L39))
- **Parameters:**
  - `host_weights` — pre-sized destination host FP32 weight vector (`std::vector<float>&`).
  - `host_bias` — pre-sized destination host FP32 bias vector (`std::vector<float>&`).
  - `gpu_weights` — read-only `GpuWeights` source descriptor.
- **Return Value:** `bool` — return value forwarded from `download_ai_weights`.
- **Internal Control Flow (observed in [transfer.cpp#L55-L63](../../../core/src/transfer.cpp#L55-L63)):** Calls `download_ai_weights(&gpu_weights, host_weights.data(), host_weights.size(), host_bias.data(), host_bias.size())` (declared in [download.cuh#L49-L53](../../../core/src/CUDA/gpu/download.cuh#L49-L53)).

### `static bool Transfer::download_embeddings(std::vector<float>& host_embeddings, const GpuEmbeddings& gpu_embeddings)` ([transfer.hpp#L42-L43](../../../core/include/transfer.hpp#L42-L43))
- **Parameters:**
  - `host_embeddings` — pre-sized destination host FP32 embedding vector (`std::vector<float>&`).
  - `gpu_embeddings` — read-only `GpuEmbeddings` source descriptor.
- **Return Value:** `bool` — return value forwarded from `::download_embeddings`.
- **Internal Control Flow (observed in [transfer.cpp#L65-L68](../../../core/src/transfer.cpp#L65-L68)):** Delegates directly to `::download_embeddings(host_embeddings.data(), &gpu_embeddings)` (declared in [memory_allocation.cuh#L42](../../../core/src/CUDA/util/memory_allocation.cuh#L42)).

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Allocation:** `Transfer` allocates and owns no host or device memory; callers must pre-allocate and appropriately size `host_*` vectors and GPU descriptors (`GpuWeights`, `GpuActivations`, `GpuEmbeddings`) before calling `upload_*` or `download_*`.
- **Sizing Contract:**
  - `upload_weights` and `download_weights` pass explicit `.size()` bounds to `upload_ai_weights` / `download_ai_weights`.
  - `upload_embeddings` and `download_embeddings` pass only `host_embeddings.data()`; `host_embeddings.size()` must therefore be at least `gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim`.
- **Telemetry Invariant:** `Transfer::upload_weights` drains `gpu_activations` via `download_loss` and zeroes `pending_steps` whenever weights change, guaranteeing subsequent `AI::read_loss()` calls do not mix pre-upload and post-upload losses.
- **Concurrency:** `Transfer` holds no mutable static state; thread safety depends entirely on exclusive synchronization of the caller's `GpuWeights`, `GpuActivations`, `GpuEmbeddings`, `pending_steps`, and CUDA stream operations.

---

## 6. Cross-References

- **Source File:** [transfer.hpp](../../../core/include/transfer.hpp)
- **Paired Implementation:** [transfer.cpp](../../../core/src/transfer.cpp)
- **CUDA C-ABI Interfaces:**
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
  - [upload.cuh](../../../core/src/CUDA/gpu/upload.cuh)
  - [download.cuh](../../../core/src/CUDA/gpu/download.cuh)
  - [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh)
  - [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
- **Related Header Docs:**
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](./config_documentation.md)
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](./ai_documentation.md)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
