<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/paged_cache.hpp`

[View Source](../../../core/include/paged_cache.hpp) | **Lines:** `111` | **Language / Standard:** `C++23` (Header) | **Subsystem:** PagedAttention KV-Cache Block Management

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A self-contained C++ header defining `SequenceContext` (per-sequence logical-to-physical block mapping) and `PagedBlockManager` (host-side reference-counted physical block pool allocator).
- **What it does:** Tracks active token lengths and logical block tables for variable-length sequences, allocates and frees fixed-capacity physical block IDs from a bounded pool, maintains per-block reference counts for zero-copy sequence sharing, and exposes reference-count queries needed to trigger Copy-On-Write (CoW) page duplication.
- **How it works:** `PagedBlockManager` pre-populates a LIFO stack (`free_block_indices`) of block IDs from `total_blocks - 1` down to `0` alongside a zero-initialized `reference_counts` vector of length `total_blocks`. Calling `allocate_physical_block()` pops a free ID and initializes its reference count to `1`. Forked sequences copy the parent's `block_table` and increment reference counts via `retain_physical_block()`. Calling `release_physical_block()` decrements the count and returns the block ID to `free_block_indices` only once its reference count reaches `0`.
- **Why it exists:** Eliminates static contiguous KV-cache pre-allocation per sequence and decouples logical sequence length growth from physical VRAM placement in `GpuPagedCache`, enabling high-density prefix sharing and Copy-On-Write sequence branching on bounded VRAM (`AI::fork_sequence_context` and `AI::append_sequence_token` in `core/src/paged_cache.cpp`).

---

## 2. Dependencies & Includes

- **Include Guard:** `PAGED_CACHE_HPP` (`#ifndef PAGED_CACHE_HPP` / `#define PAGED_CACHE_HPP` / `#endif // PAGED_CACHE_HPP`)
- **System / Standard Headers:**
  - `<algorithm>` — provides `std::fill` used in `PagedBlockManager::reset()`.
  - `<cstddef>` — provides `size_t`.
  - `<cstdint>` — included fixed-width integer definitions header.
  - `<vector>` — provides `std::vector<int>` for `SequenceContext::block_table`, `PagedBlockManager::free_block_indices`, and `PagedBlockManager::reference_counts`.
- **Project Headers:**
  - `"config.hpp"` ([config.hpp](../../../core/include/config.hpp)) — provides default constructor constants `config::paged_total_blocks` (`2048`) and `config::paged_block_size` (`16`), sourced from `axiom::PAGED_TOTAL_BLOCKS` and `axiom::PAGED_BLOCK_SIZE` in [shared_params.h](../../../core/include/shared_params.h).

---

## 3. Constants, Macros, Types & Data Structures

### Include Guard Macro

| Macro | Purpose | Scope |
| :--- | :--- | :--- |
| `PAGED_CACHE_HPP` | Prevents multiple inclusion of `core/include/paged_cache.hpp`. | File-wide (`lines 14–15`, `111`) |

### `struct SequenceContext` (lines 26–30)

Logical sequence descriptor mapping an inference/attention sequence onto physical KV-cache pages.

| Member | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `sequence_id` | `int` | `0` | Identifier assigned to the logical sequence (populated with monotonic IDs by `AI::fork_sequence_context` in `core/src/paged_cache.cpp`). |
| `sequence_length` | `size_t` | `0` | Current number of KV token positions populated in this sequence. |
| `block_table` | `std::vector<int>` | `{}` | Ordered mapping where logical block index `i` (covering token offsets `[i * block_size, (i + 1) * block_size)`) holds the assigned physical block ID. |

### `class PagedBlockManager` (lines 33–109)

Host-side physical block allocator and reference-counting tracker for PagedAttention.

| Member | Visibility | Type | Description |
| :--- | :--- | :--- | :--- |
| `total_blocks_count` | `private` | `size_t` | Total physical block capacity managed by this instance. |
| `block_token_capacity` | `private` | `size_t` | Token slots per physical block (`block_size`). |
| `free_block_indices` | `private` | `std::vector<int>` | LIFO stack storing currently unallocated physical block IDs. |
| `reference_counts` | `private` | `std::vector<int>` | Reference count for each physical block ID in `[0, total_blocks_count)`. |

---

## 4. Functions, Methods & Kernels Reference

> Note: This header declares and defines all `PagedBlockManager` methods inline; it contains no free functions or CUDA kernels.

### `PagedBlockManager::PagedBlockManager` (lines 35–44)

```cpp
explicit PagedBlockManager(size_t total_blocks = config::paged_total_blocks,
                           size_t block_size = config::paged_block_size)
```

- **Parameters:**
  - `total_blocks` (`size_t`) — total physical blocks to manage; defaults to `config::paged_total_blocks` (`2048`).
  - `block_size` (`size_t`) — tokens per block; defaults to `config::paged_block_size` (`16`).
- **Control Flow:**
  1. Initializes `total_blocks_count(total_blocks)`, `block_token_capacity(block_size)`, and `reference_counts(total_blocks, 0)`.
  2. Calls `free_block_indices.reserve(total_blocks)`.
  3. Loops `i` from `static_cast<int>(total_blocks) - 1` down to `0`, pushing each `i` onto `free_block_indices` so subsequent pops dispense block IDs in ascending order (`0, 1, 2, ...`).
- **Edge-Case Guards:** Casting `total_blocks` to `int` assumes `total_blocks <= INT_MAX`; when `total_blocks == 0`, the loop terminates immediately without underflow because `static_cast<int>(0) - 1 == -1 < 0`.

### `PagedBlockManager::allocate_physical_block` (lines 46–54)

```cpp
int allocate_physical_block()
```

- **Parameters:** None.
- **Returns:** `int` — newly allocated physical block ID, or `-1` if no free blocks remain.
- **Control Flow & Guards:**
  1. Checks `if (free_block_indices.empty())` and returns `-1`.
  2. Reads `block_id = free_block_indices.back()`, invokes `pop_back()`, sets `reference_counts[block_id] = 1`, and returns `block_id`.

### `PagedBlockManager::retain_physical_block` (lines 56–60)

```cpp
void retain_physical_block(int block_id)
```

- **Parameters:**
  - `block_id` (`int`) — physical block ID whose reference count should be incremented.
- **Returns:** `void`.
- **Control Flow & Guards:** Checks `block_id >= 0 && static_cast<size_t>(block_id) < total_blocks_count`; if in bounds, executes `reference_counts[block_id]++`. Out-of-range or negative IDs are ignored.

### `PagedBlockManager::release_physical_block` (lines 62–71)

```cpp
void release_physical_block(int block_id)
```

- **Parameters:**
  - `block_id` (`int`) — physical block ID to release.
- **Returns:** `void`.
- **Control Flow & Guards:**
  1. Bounds-checks `block_id >= 0 && static_cast<size_t>(block_id) < total_blocks_count`.
  2. Guards against underflow/double-free with `if (reference_counts[block_id] > 0)`.
  3. Decrements `reference_counts[block_id]--`; when it reaches `0`, appends `block_id` back onto `free_block_indices`.

### `PagedBlockManager::get_reference_count` (lines 73–78)

```cpp
int get_reference_count(int block_id) const
```

- **Parameters:**
  - `block_id` (`int`) — physical block ID to query.
- **Returns:** `int` — current reference count in `reference_counts[block_id]`, or `0` if `block_id` is negative or `>= total_blocks_count`.

### `PagedBlockManager::get_free_count` (lines 80–82)

```cpp
size_t get_free_count() const
```

- **Returns:** `size_t` — number of currently unallocated physical blocks (`free_block_indices.size()`).

### `PagedBlockManager::get_used_count` (lines 84–86)

```cpp
size_t get_used_count() const
```

- **Returns:** `size_t` — number of currently allocated blocks (`total_blocks_count - free_block_indices.size()`).

### `PagedBlockManager::get_total_blocks` (lines 88–90)

```cpp
size_t get_total_blocks() const
```

- **Returns:** `size_t` — total physical block capacity (`total_blocks_count`).

### `PagedBlockManager::get_block_size` (lines 92–94)

```cpp
size_t get_block_size() const
```

- **Returns:** `size_t` — token capacity per block (`block_token_capacity`).

### `PagedBlockManager::reset` (lines 96–102)

```cpp
void reset()
```

- **Parameters:** None.
- **Returns:** `void`.
- **Control Flow:** Clears `free_block_indices`, repopulates IDs from `static_cast<int>(total_blocks_count) - 1` down to `0`, and resets all entries in `reference_counts` to `0` via `std::fill`. Leaves external `SequenceContext` tables untouched.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & VRAM Separation:** `PagedBlockManager` owns only host-side `std::vector<int>` bookkeeping structures and performs zero GPU allocations. Actual device memory for KV pages (`GpuPagedCache`) is allocated and freed separately via `allocate_paged_cache` / `free_paged_cache` and managed by `AI::build_paged_cache` / `AI::free_paged_cache_memory` in [paged_cache.cpp](../../../core/src/paged_cache.cpp). `SequenceContext` values hold non-owning integer block IDs referencing the active `PagedBlockManager` instance.
- **Accounting Invariants:**
  - `get_free_count() + get_used_count() == get_total_blocks()` holds at all times.
  - Allocated blocks maintain `reference_counts[block_id] >= 1` and are absent from `free_block_indices`; released blocks return to `free_block_indices` strictly on the `1 -> 0` transition.
  - Because `retain_physical_block` checks only array bounds (and not `reference_counts[block_id] > 0`), callers must only retain IDs already returned by `allocate_physical_block`.
  - Copy-On-Write correctness relies on callers inspecting `get_reference_count(block_id) > 1` before modifying a partially filled tail block (`AI::append_sequence_token`), allocating a new block, duplicating prior tokens on device (`copy_physical_block`), and releasing the shared block.
- **Thread Safety:** `PagedBlockManager` and `SequenceContext` contain no mutexes or atomic primitives. Concurrent allocations, retains, releases, or resets from multiple host threads require external synchronization.

---

## 6. Cross-References

- **Source File:** [paged_cache.hpp](../../../core/include/paged_cache.hpp)
- **Host Integration & Callers:** [ai.hpp](../../../core/include/ai.hpp), [paged_cache.cpp](../../../core/src/paged_cache.cpp)
- **Configuration Constants:** [config.hpp](../../../core/include/config.hpp), [shared_params.h](../../../core/include/shared_params.h)
- **CUDA Paged GQA Implementation:** [paged_gqa.cuh](../../../core/src/CUDA/kernel/paged_gqa.cuh), [paged_gqa.cu](../../../core/src/CUDA/kernel/paged_gqa.cu)
- **Verification Tests:** [test_inference.cpp](../../../core/test/test_inference.cpp)
- **Architecture Guides:** [03_MEMORY_HIERARCHY_AND_PCIE_DMA.md](../../03_MEMORY_HIERARCHY_AND_PCIE_DMA.md), [04_CUDA_AND_TENSOR_CORES_COMPUTE.md](../../04_CUDA_AND_TENSOR_CORES_COMPUTE.md), [07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
