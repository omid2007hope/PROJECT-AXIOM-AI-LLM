<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/paged_cache.cpp` — Host-Side PagedAttention KV-Cache & Copy-on-Write Orchestration

- **Source File:** `core/src/paged_cache.cpp` ([View Source](../../../core/src/paged_cache.cpp))
- **Line Count:** `190` lines
- **Language / Standard:** C++23 (`-std=c++23`, uses `std::bfloat16_t`; compiled into `app.exe`, `test.exe`, and `axiom_core.dll` per [Makefile](../../../core/Makefile))
- **Subsystem:** Phase 4 PagedAttention KV-Cache Lifecycle, Sequence Forking, Copy-On-Write (CoW) & Causal Attention Dispatch
- **Paired Headers:** [ai.hpp](../../../core/include/ai.hpp) ([ai_documentation.md](../include/ai_documentation.md)), [paged_cache.hpp](../../../core/include/paged_cache.hpp) ([paged_cache_documentation.md](../include/paged_cache_documentation.md))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 implementation of `AI`'s six Phase 4 PagedAttention methods declared in [ai.hpp](../../../core/include/ai.hpp#L222-L234).
- **What it does:** Allocates and frees physical KV-cache VRAM pools (`GpuPagedCache`) alongside the host-side `PagedBlockManager`, forks sequences via zero-copy reference-counted block sharing, appends KV token vectors with automatic Copy-On-Write (CoW) page duplication on shared partially-filled tail blocks, releases sequence block tables, and executes paged causal attention with host-device staging.
- **How it works:** Combines `PagedBlockManager` reference counting on the host with CUDA C-ABI memory/kernel operations (`allocate_paged_cache`, `free_paged_cache`, `copy_physical_block`, `append_paged_kv`, `paged_causal_attention`, `upload_device_buffer`, `download_device_buffer`, `allocate_device_memory`, `free_device_memory`) exported from `cuda_transfer.dll`.
- **Why it exists:** Enables multiple branched or concurrent sequences (`SequenceContext`) to share prefix KV pages in `GpuPagedCache` without duplicating VRAM until a sequence diverges mid-block, while cleanly encapsulating GPU staging and fallback buffer reuse behind `AI`'s C++23 interface.

---

## 2. Dependencies & Includes

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | Declares `class AI`, `gpu_paged_cache`, `block_manager`, `gpu_activations`, `embedding_dim`, `num_heads`, `axiom::TOKEN_DIM`, `axiom::NUM_HEADS`, `<stdfloat>` (`std::bfloat16_t`) | [paged_cache.cpp#L14](../../../core/src/paged_cache.cpp#L14) |
| `"../src/CUDA/kernel/paged_gqa.cuh"` | Declares `allocate_paged_cache`, `free_paged_cache`, `copy_physical_block`, `append_paged_kv`, `paged_causal_attention` | [paged_cache.cpp#L15](../../../core/src/paged_cache.cpp#L15) |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header exposing `GpuPagedCache` and `GpuActivations` | [paged_cache.cpp#L16](../../../core/src/paged_cache.cpp#L16) |
| `"../src/CUDA/util/memory_allocation.cuh"` | Declares `upload_device_buffer`, `download_device_buffer`, `allocate_device_memory`, `free_device_memory` | [paged_cache.cpp#L17](../../../core/src/paged_cache.cpp#L17) |

### System & C++ Standard Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<atomic>` | `std::atomic<int> sequence_counter` for thread-safe ID generation | [paged_cache.cpp#L19](../../../core/src/paged_cache.cpp#L19) |
| `<memory>` | `std::make_unique<PagedBlockManager>` | [paged_cache.cpp#L20](../../../core/src/paged_cache.cpp#L20) |
| `<vector>` | `std::vector<std::bfloat16_t>` query/key/value/output vectors and `SequenceContext::block_table` | [paged_cache.cpp#L21](../../../core/src/paged_cache.cpp#L21) |

---

## 3. Constants, Macros, Types & Data Structures

### Anonymous Namespace Global ([paged_cache.cpp#L23-L25](../../../core/src/paged_cache.cpp#L23-L25))

| Symbol | Type | Initial Value | Description |
| :--- | :--- | :--- | :--- |
| `sequence_counter` | `std::atomic<int>` | `10000` | Monotonic process-wide sequence ID generator incremented via `fetch_add(1, std::memory_order_relaxed)` in `AI::fork_sequence_context()` |

### Referenced External Types & Constants

- **`SequenceContext` & `PagedBlockManager`** ([paged_cache.hpp](../../../core/include/paged_cache.hpp)) — host-side `sequence_id`, `sequence_length`, `block_table`, and reference-counted LIFO block allocator.
- **`GpuPagedCache`** ([gpu_types.cuh#L291-L302](../../../core/src/CUDA/util/gpu_types.cuh#L291-L302)) — holds `d_key_blocks`, `d_value_blocks`, `d_block_table`, `total_blocks`, `block_size`, `hidden_dimension`, and `num_heads`.
- **`axiom::TOKEN_DIM`** (`2048`) and **`axiom::NUM_HEADS`** (`32`) ([shared_params.h#L71-L73](../../../core/include/shared_params.h#L71-L73)) — fallback hidden dimension and head count used by `AI::build_paged_cache()`.

---

## 4. Functions, Methods & Kernels Reference

> No CUDA `__global__` or `__device__` kernels are defined directly in `paged_cache.cpp`; GPU memory transfers, block copies, KV writes, and paged causal attention are dispatched through `cuda_transfer.dll` C-ABI calls.

### `bool AI::build_paged_cache(size_t total_blocks, size_t block_size)` ([paged_cache.cpp#L27-L41](../../../core/src/paged_cache.cpp#L27-L41))
- **Parameters:**
  - `total_blocks` (`size_t`) — total physical blocks to allocate in the KV-cache pool (defaults to `config::paged_total_blocks` in [ai.hpp#L223](../../../core/include/ai.hpp#L223)).
  - `block_size` (`size_t`) — token capacity per physical block (defaults to `config::paged_block_size` in [ai.hpp#L224](../../../core/include/ai.hpp#L224)).
- **Return Value:** `bool` — `true` on successful GPU cache allocation and `PagedBlockManager` creation; `false` if `allocate_paged_cache()` fails.
- **Internal Control Flow & Guards:**
  1. Calls `free_paged_cache_memory()` first to release any existing `gpu_paged_cache` and `block_manager`.
  2. Resolves `hidden_dim = embedding_dim > 0 ? embedding_dim : axiom::TOKEN_DIM`.
  3. Resolves `heads`: selects `num_heads` if `num_heads > 0 && hidden_dim % num_heads == 0`; else selects `axiom::NUM_HEADS` if `hidden_dim % axiom::NUM_HEADS == 0`; else falls back to `1`.
  4. Allocates VRAM pools via `allocate_paged_cache(&gpu_paged_cache, total_blocks, block_size, hidden_dim, heads)`; returns `false` on failure.
  5. Constructs `block_manager = std::make_unique<PagedBlockManager>(total_blocks, block_size)` and returns `true`.

### `void AI::free_paged_cache_memory()` ([paged_cache.cpp#L43-L46](../../../core/src/paged_cache.cpp#L43-L46))
- **Parameters:** None.
- **Return Value:** `void`.
- **Internal Control Flow:** Calls `free_paged_cache(&gpu_paged_cache)` and `block_manager.reset()`. (Also called in `AI::~AI()` at [ai.cpp#L304](../../../core/src/ai.cpp#L304).)

### `bool AI::fork_sequence_context(const SequenceContext& parent, SequenceContext& child)` ([paged_cache.cpp#L48-L58](../../../core/src/paged_cache.cpp#L48-L58))
- **Parameters:**
  - `parent` (`const SequenceContext&`) — source sequence whose prefix block table is shared.
  - `child` (`SequenceContext&`) — destination sequence initialized as a branched copy.
- **Return Value:** `bool` — `true` on success; `false` if `!block_manager`.
- **Internal Control Flow & Guards:**
  1. Returns `false` if `!block_manager`.
  2. Assigns `child.sequence_id = sequence_counter.fetch_add(1, std::memory_order_relaxed)`.
  3. Copies `child.sequence_length = parent.sequence_length` and `child.block_table = parent.block_table`.
  4. Iterates over every `block_id` in `child.block_table` and increments its refcount via `block_manager->retain_physical_block(block_id)`.
  5. Returns `true`.

### `bool AI::append_sequence_token(SequenceContext& sequence, const std::vector<std::bfloat16_t>& key, const std::vector<std::bfloat16_t>& value)` ([paged_cache.cpp#L60-L110](../../../core/src/paged_cache.cpp#L60-L110))
- **Parameters:**
  - `sequence` (`SequenceContext&`) — target sequence receiving one new KV token entry.
  - `key` (`const std::vector<std::bfloat16_t>&`) — key vector of length `gpu_paged_cache.hidden_dimension`.
  - `value` (`const std::vector<std::bfloat16_t>&`) — value vector of length `gpu_paged_cache.hidden_dimension`.
- **Return Value:** `bool` — `true` if the KV pair was written and `sequence.sequence_length` incremented; `false` on validation, block allocation, CoW copy, or device write failure.
- **Internal Control Flow & Edge-Case Guards:**
  1. Returns `false` if `!block_manager || !gpu_paged_cache.d_key_blocks`.
  2. Returns `false` if `key.size() != gpu_paged_cache.hidden_dimension || value.size() != gpu_paged_cache.hidden_dimension`.
  3. Computes `block_size = block_manager->get_block_size()`, `current_token_index = sequence.sequence_length`, and `offset = current_token_index % block_size`.
  4. **Page Boundary (`offset == 0`):**
     - Calls `target_block = block_manager->allocate_physical_block()`; returns `false` if `< 0`.
     - Appends `target_block` to `sequence.block_table` and marks `allocated_fresh_block = true`.
  5. **Existing Tail Page (`offset != 0`):**
     - Returns `false` if `sequence.block_table.empty()`.
     - Reads `target_block = sequence.block_table.back()`.
     - **Copy-On-Write (CoW):** If `block_manager->get_reference_count(target_block) > 1`:
       - Allocates `new_block = block_manager->allocate_physical_block()`; returns `false` if `< 0`.
       - Copies existing `offset` valid token slots on GPU via `copy_physical_block(&gpu_paged_cache, target_block, new_block, offset, nullptr)`. On failure, calls `block_manager->release_physical_block(new_block)` and returns `false`.
       - Releases old shared block (`block_manager->release_physical_block(target_block)`), replaces `sequence.block_table.back() = new_block`, and sets `target_block = new_block`.
  6. Writes `(key, value)` into `target_block` at `offset` via `append_paged_kv(&gpu_paged_cache, target_block, offset, key.data(), value.data(), nullptr)`.
     - If `append_paged_kv` fails and `allocated_fresh_block` is `true`, pops `sequence.block_table` and calls `block_manager->release_physical_block(target_block)`. (Note: if CoW succeeded in step 5 and `append_paged_kv` subsequently fails, `sequence.block_table.back()` retains the newly duplicated private `new_block` while `sequence.sequence_length` stays unchanged.)
  7. Increments `sequence.sequence_length++` and returns `true`.

### `void AI::release_sequence_context(SequenceContext& sequence)` ([paged_cache.cpp#L112-L120](../../../core/src/paged_cache.cpp#L112-L120))
- **Parameters:** `sequence` (`SequenceContext&`) — sequence whose physical block references should be released.
- **Return Value:** `void`.
- **Internal Control Flow:** Returns immediately if `!block_manager`; otherwise calls `block_manager->release_physical_block(block_id)` for every entry in `sequence.block_table`, clears `sequence.block_table`, and resets `sequence.sequence_length = 0`.

### `bool AI::forward_paged_attention(const SequenceContext& sequence, const std::vector<std::bfloat16_t>& query, std::vector<std::bfloat16_t>& output, size_t query_length)` ([paged_cache.cpp#L122-L189](../../../core/src/paged_cache.cpp#L122-L189))
- **Parameters:**
  - `sequence` (`const SequenceContext&`) — active context sequence providing `block_table` and `sequence_length`.
  - `query` (`const std::vector<std::bfloat16_t>&`) — host query tensor of length `query_length * gpu_paged_cache.hidden_dimension`.
  - `output` (`std::vector<std::bfloat16_t>&`) — host output vector resized and populated on success.
  - `query_length` (`size_t`) — number of query tokens.
- **Return Value:** `bool` — `true` if block table upload, query upload, `paged_causal_attention()` execution, and output download all succeeded; `false` on any guard or CUDA transfer/execution failure.
- **Internal Control Flow & Edge-Case Guards:**
  1. Validates `!gpu_paged_cache.d_key_blocks || sequence.block_table.empty()`, `query_length == 0 || sequence.sequence_length == 0`, `query.size() != query_length * gpu_paged_cache.hidden_dimension`, and `sequence.block_table.size() > gpu_paged_cache.total_blocks`; returns `false` if any check fails.
  2. Uploads `sequence.block_table` (`sequence.block_table.size() * sizeof(int)` bytes) to `gpu_paged_cache.d_block_table` via `upload_device_buffer`; returns `false` on failure.
  3. Computes `query_bytes = query.size() * sizeof(std::bfloat16_t)` and checks buffer reuse eligibility: `can_reuse = (gpu_activations.d_query != nullptr && gpu_activations.d_attention_output != nullptr && gpu_activations.xform_seq_elements >= query.size())`.
  4. Uses `gpu_activations.d_query` / `gpu_activations.d_attention_output` when `can_reuse` is `true`; otherwise allocates temporary device buffers `d_q` and `d_out` via `allocate_device_memory(query_bytes)`. If either pointer is `nullptr`, frees any non-reused allocation and returns `false`.
  5. Uploads `query.data()` to `d_q` via `upload_device_buffer`; on failure frees non-reused `d_q` / `d_out` and returns `false`.
  6. Launches `paged_causal_attention(d_q, &gpu_paged_cache, static_cast<const int*>(gpu_paged_cache.d_block_table), d_out, query_length, sequence.sequence_length, gpu_paged_cache.hidden_dimension, gpu_paged_cache.num_heads, nullptr)`.
  7. If `ok`, resizes `output` to `query_length * gpu_paged_cache.hidden_dimension` and calls `download_device_buffer(output.data(), d_out, query_bytes)`; sets `ok = false` if download fails.
  8. If `!can_reuse`, frees `d_q` and `d_out` via `free_device_memory` before returning `ok`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & VRAM Allocation:**
  - `AI::gpu_paged_cache` owns device buffers (`d_key_blocks`, `d_value_blocks`, `d_block_table`), allocated by `build_paged_cache()` and freed by `free_paged_cache_memory()` (called automatically on rebuild and in `AI::~AI()`).
  - `AI::block_manager` (`std::unique_ptr<PagedBlockManager>`) owns host-side free lists and reference counts.
  - `forward_paged_attention()` preferentially reuses pre-allocated `gpu_activations.d_query` and `gpu_activations.d_attention_output` buffers when `gpu_activations.xform_seq_elements >= query.size()`, falling back to transient `allocate_device_memory()` / `free_device_memory()` pairs otherwise.
- **Streams:**
  - `copy_physical_block()`, `append_paged_kv()`, and `paged_causal_attention()` are all invoked with `nullptr` for the CUDA `stream` argument, executing on the default CUDA stream alongside synchronous `upload_device_buffer()` / `download_device_buffer()` calls.
- **Copy-On-Write & Refcount Invariants:**
  - Forking (`fork_sequence_context`) never copies VRAM blocks; every shared block in `child.block_table` has its reference count incremented in `PagedBlockManager`.
  - Writing mid-block (`offset != 0`) checks `get_reference_count(target_block) > 1` and duplicates the valid prefix (`offset` tokens) into a newly allocated block before appending, preserving parent/sibling sequences' KV contents intact.
  - Releasing a sequence (`release_sequence_context`) decrements every referenced block and zeroes `sequence.sequence_length` while clearing `sequence.block_table`.
- **Concurrency:**
  - Only `sequence_counter` (ID generation in `fork_sequence_context`) is atomic; `PagedBlockManager`, `gpu_paged_cache.d_block_table`, `gpu_activations` scratch reuse, and `SequenceContext` mutations are NOT mutex-protected. Callers must serialize concurrent paged-cache operations externally.

---

## 6. Cross-References

- **Source File:** [paged_cache.cpp](../../../core/src/paged_cache.cpp)
- **Paired Headers & Docs:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [paged_cache.hpp](../../../core/include/paged_cache.hpp) — [paged_cache_documentation.md](../include/paged_cache_documentation.md)
- **Related Headers & Docs:**
  - [shared_params.h](../../../core/include/shared_params.h) — [shared_params_documentation.md](../include/shared_params_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
- **CUDA PagedAttention & Memory Interfaces:**
  - [paged_gqa.cuh](../../../core/src/CUDA/kernel/paged_gqa.cuh) / [paged_gqa.cu](../../../core/src/CUDA/kernel/paged_gqa.cu)
  - [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh)
  - [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
- **Callers & Tests:**
  - [ai.cpp](../../../core/src/ai.cpp) (calls `free_paged_cache_memory()` in `AI::~AI()`)
  - [test_inference.cpp](../../../core/test/test_inference.cpp) (exercises `build_paged_cache`, `append_sequence_token`, `fork_sequence_context`, CoW divergence, `forward_paged_attention`, `release_sequence_context`, and `free_paged_cache_memory`)
- **Architecture Guides:**
  - [03_MEMORY_HIERARCHY_AND_PCIE_DMA.md](../../03_MEMORY_HIERARCHY_AND_PCIE_DMA.md)
  - [04_CUDA_AND_TENSOR_CORES_COMPUTE.md](../../04_CUDA_AND_TENSOR_CORES_COMPUTE.md)
  - [07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
