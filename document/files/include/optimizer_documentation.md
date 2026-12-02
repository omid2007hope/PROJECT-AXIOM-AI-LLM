<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/optimizer.hpp`

> **Updated as of 2nd December 2026.**

| Property | Value |
| :--- | :--- |
| **Source File** | `core/include/optimizer.hpp` ([View Source](../../../core/include/optimizer.hpp)) |
| **Line Count** | 376 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`; inherits `std::bfloat16_t` and `std::max` from `parser.hpp`) |
| **Subsystem** | Host RAM Buffering, Lock-Free SPSC Prefetching & Pinned PCIe DMA Staging |

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 header defining Project Axiom's host-side training data streaming hierarchy (`Portion`, `ChunkSlot`, `ChunkRingBuffer<Capacity>`, `Optimizer`, `LockFreeSPSCRingBuffer<T, Capacity>`) and FFI declarations for CUDA write-combined pinned host allocations (`pinned_alloc`, `pinned_free`).
- **What it does:** Bridges sequential binary disk reads (`uint32_t` token ocean or legacy `bfloat16_t` embeddings) into a Tier-1 host RAM pool (`Portion::ram_buffer_token_ids` / `ram_buffer_tokens`), overlaps background disk I/O with training via a 4-slot lock-free SPSC ring buffer (`ChunkRingBuffer<4>`) driven by `Optimizer::prefetch_worker`, shuffles sliding-window indices per epoch (`Portion::window_order`), and stages double-buffered write-combined pinned host memory (`context_window_tokens[2]`, `context_token_ids[2]`, `target_tokens[2]`) for non-blocking `cudaMemcpyAsync` DMA transfers.
- **How it works:** Separates synchronization into atomic barriers (`buffer_in_use`, `context_in_use` on `Portion`; cache-line-aligned `write_index`/`read_index` with `acquire`/`release` memory ordering in `ChunkRingBuffer` and `LockFreeSPSCRingBuffer`) and keeps `g++`-compiled host objects decoupled from `cudart.lib` by importing `pinned_alloc` and `pinned_free` from `cuda_transfer.dll` (`__declspec(dllimport)`).
- **Why it exists:** Prevents storage I/O stalls and synchronous pageable-memory `cudaMemcpyAsync` fallbacks on the host-to-device PCIe boundary while keeping host memory compact (targeting a 16 GB DDR5 profile).

---

## 2. Dependencies & Includes

### Include Guard

- `#ifndef include_optimizer` / `#define include_optimizer` / `#endif` ([optimizer.hpp:14-15, 376](../../../core/include/optimizer.hpp#L14-L15))

### System Headers

| Header | Purpose in `optimizer.hpp` |
| :--- | :--- |
| `<atomic>` | `std::atomic<bool>` (`buffer_in_use`, `context_in_use`, `prefetch_active`) and `std::atomic<size_t>` ring-buffer indices with explicit `memory_order` semantics. |
| `<chrono>` | Timing support for background prefetch/sleep loops in [optimizer.cpp](../../../core/util/optimizer.cpp). |
| `<cstddef>` | `size_t` across buffer capacities, element counts, and `pinned_alloc(size_t)`. |
| `<cstdint>` | `uint32_t` token IDs and PRNG seeds. |
| `<filesystem>` | `std::filesystem::path` for `Optimizer::data_path`. |
| `<fstream>` | Persistent `std::ifstream Optimizer::file_stream` for zero-reopen sequential disk chunks. |
| `<iostream>` | `std::cerr` allocation failure diagnostic inside `Portion::allocate_pinned()`. |
| `<random>` | `std::mt19937 Portion::shuffle_engine` for per-epoch window-order shuffling. |
| `<string>` | Transitive/string utilities used with path/stream reporting. |
| `<thread>` | `std::thread Optimizer::prefetch_worker` for asynchronous disk-to-ring prefetching. |
| `<utility>` | `std::move` in `Optimizer` constructor. |
| `<vector>` | Tier-1 RAM buffers, validation token storage, shuffled window offsets, and seam-carry buffers. |

### Project Headers

| Header | Purpose in `optimizer.hpp` |
| :--- | :--- |
| [`"config.hpp"`](../../../core/include/config.hpp) | Supplies `config::random_seed` (`1337U`). |
| [`"parser.hpp"`](../../../core/include/parser.hpp) | Transitively supplies `<stdfloat>` (`std::bfloat16_t`) and `<algorithm>` (`std::max` used in `Portion::allocate_pinned()`). |

### Third-Party Headers & Macros

| Macro / ABI Symbol | Definition | Purpose |
| :--- | :--- | :--- |
| `CUDA_API` | `#define CUDA_API __declspec(dllimport)` (guarded by `#ifndef CUDA_API`) | Marks `pinned_alloc` and `pinned_free` as DLL imports from `cuda_transfer.dll` when compiling host `.cpp` units via `g++`. |

---

## 3. Constants, Macros, Types & Data Structures

### Macros & External C FFI Functions

- `include_optimizer` — header include guard ([optimizer.hpp:14-15](../../../core/include/optimizer.hpp#L14-L15)).
- `CUDA_API` — defaults to `__declspec(dllimport)` ([optimizer.hpp:37-39](../../../core/include/optimizer.hpp#L37-L39)).
- `extern "C" CUDA_API void* pinned_alloc(size_t bytes);` ([optimizer.hpp:40](../../../core/include/optimizer.hpp#L40)) — allocates write-combined pinned host memory via `cudaHostAlloc(..., cudaHostAllocWriteCombined)` inside [memory_allocation.cu](../../../core/src/CUDA/util/memory_allocation.cu).
- `extern "C" CUDA_API void pinned_free(void* ptr);` ([optimizer.hpp:41](../../../core/include/optimizer.hpp#L41)) — releases pinned host memory via `cudaFreeHost(ptr)` inside [memory_allocation.cu](../../../core/src/CUDA/util/memory_allocation.cu).

### `struct Portion` ([optimizer.hpp:46-203](../../../core/include/optimizer.hpp#L46-L203))

Non-copyable double-buffered host staging and RAM-pool structure shared between `Optimizer` (CPU disk/window loader) and `AI` (PCIe DMA producer/consumer):

| Field | Type | Default / Init | Description |
| :--- | :--- | :--- | :--- |
| `buffer_index` | `int` | `0` | Active double-buffer slot index (`0` or `1`). |
| `buffer_in_use` | `std::atomic<bool>` | `{false}` | Sequentially consistent synchronization lock guarding the active RAM/buffer transfer boundary. |
| `context_in_use` | `std::atomic<bool>` | `{false}` | Sequentially consistent synchronization lock guarding active context-window consumption. |
| `ram_buffer_size` | `size_t` | Constructor arg | Tier-1 RAM pool capacity in tokens (e.g., `100,000`–`4,194,304` tokens). |
| `ram_buffer_tokens` | `std::vector<std::bfloat16_t>` | `{}` | Legacy Tier-1 RAM buffer storing `ram_buffer_size * token_dim` `bfloat16_t` embedding elements. |
| `token_dim` | `size_t` | Constructor arg | Elements per token embedding vector. |
| `context_window_size` | `size_t` | Constructor arg | Number of tokens per context window (Tier-2 AI field of view). |
| `all_elements` | `size_t` | `context_window_size * token_dim` | Total `bfloat16_t` elements per input window `X`. |
| `target_elements` | `size_t` | `1 * token_dim` | Total `bfloat16_t` elements per target token `Y`. |
| `offset` | `size_t` | `0` | Current index into `window_order` for the active RAM pool. |
| `context_window_tokens[2]` | `std::bfloat16_t*[2]` | `{nullptr, nullptr}` | Double-buffered pinned host input buffers (`all_elements` `bfloat16_t` values each). |
| `context_token_ids[2]` | `uint32_t*[2]` | `{nullptr, nullptr}` | Double-buffered pinned host token-ID buffers (`context_window_size` `uint32_t` IDs each). |
| `target_tokens[2]` | `std::bfloat16_t*[2]` | `{nullptr, nullptr}` | Double-buffered pinned host target buffers (`max(target_elements * sizeof(bfloat16_t), sizeof(uint32_t))` bytes each). |
| `has_token_ids` | `bool` | `false` | Indicates whether the current loaded window holds discrete `uint32_t` token IDs. |
| `pool_at_epoch_end` | `bool` | `true` | Marks whether the current RAM pool reached the end of an epoch (allowing tail window consumption). |
| `ram_buffer_token_ids` | `std::vector<uint32_t>` | `{}` | Tier-1 RAM pool for discrete `uint32_t` token IDs. |
| `validation_token_ids` | `std::vector<uint32_t>` | `{}` | Disjoint held-out validation token IDs for generalization checks. |
| `window_order` | `std::vector<uint32_t>` | `{}` | Start indices of sliding windows within the active RAM pool, reshuffled at epoch start (`offset == 0`). |
| `shuffle_seed` | `uint32_t` | `config::random_seed` (`1337U`) | Seed recorded for deterministic window-order shuffling. |
| `shuffle_engine` | `std::mt19937` | `{config::random_seed}` | Mersenne Twister PRNG instance used to permute `window_order`. |

### `struct ChunkSlot` ([optimizer.hpp:208-213](../../../core/include/optimizer.hpp#L208-L213))

Single pre-allocated slot payload stored inside `ChunkRingBuffer`:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `tokens` | `std::vector<std::bfloat16_t>` | `{}` | Legacy `bfloat16_t` chunk buffer. |
| `token_values` | `std::vector<uint32_t>` | `{}` | Discrete `uint32_t` token ID chunk buffer. |
| `elements` | `size_t` | `0` | Active token/element count populated in this slot. |
| `at_epoch_end` | `bool` | `false` | Signals whether this chunk reached the end of the underlying binary stream. |

### `template <size_t Capacity = 4> class ChunkRingBuffer` ([optimizer.hpp:215-269](../../../core/include/optimizer.hpp#L215-L269))

Lock-free Single-Producer Single-Consumer (SPSC) ring buffer of `ChunkSlot` items used by `Optimizer` (`Capacity = 4` by default):

| Member | Access | Type | Description |
| :--- | :--- | :--- | :--- |
| `slots[Capacity]` | `private` | `ChunkSlot[Capacity]` | Fixed array of chunk buffers. |
| `write_index` | `private` | `alignas(64) std::atomic<size_t> {0}` | Monotonic producer counter aligned to a 64-byte cache line to avoid false sharing. |
| `read_index` | `private` | `alignas(64) std::atomic<size_t> {0}` | Monotonic consumer counter aligned to a 64-byte cache line. |

### `class Optimizer` ([optimizer.hpp:271-344](../../../core/include/optimizer.hpp#L271-L344))

Sequential stream reader, asynchronous chunk prefetcher, and window feeder:

| Member | Access | Type | Default / Init | Description |
| :--- | :--- | :--- | :--- | :--- |
| `file_stream` | `private` | `std::ifstream` | Default | Persistent input stream kept open across chunk reads. |
| `prefetch_worker` | `private` | `std::thread` | Default | Background producer thread executing `prefetch_loop`. |
| `prefetch_active` | `private` | `std::atomic<bool>` | `{false}` | Controls lifecycle of `prefetch_worker`. |
| `chunk_buffer` | `private` | `ChunkRingBuffer<4>` | Default | 4-slot SPSC ring buffer staging disk chunks ahead of `disk_to_ram`. |
| `seam_carry` | `private` | `std::vector<std::bfloat16_t>` | `{}` | Context-seam overlap carried across legacy `bfloat16_t` chunk boundaries. |
| `token_seam_carry` | `private` | `std::vector<uint32_t>` | `{}` | Context-seam overlap carried across `uint32_t` token chunk boundaries. |
| `token_stream_mode` | `private` | `bool` | `false` | Selects discrete `uint32_t` token-ID streaming (`true`) vs. legacy `bfloat16_t` streaming (`false`). |
| `data_path` | `public` | `std::filesystem::path` | Constructor arg | Path to the binary ocean file read by `disk_to_ram()`. |
| `learning_rate` | `public` | `float` | Constructor arg | Step size consumed by `AI::train()`. |

### `template <typename T, size_t Capacity> class LockFreeSPSCRingBuffer` ([optimizer.hpp:346-374](../../../core/include/optimizer.hpp#L346-L374))

Generic power-of-two lock-free SPSC queue:

| Item | Access | Definition / Type | Description |
| :--- | :--- | :--- | :--- |
| `static_assert` | Class body | `(Capacity & (Capacity - 1)) == 0` | Enforces power-of-two `Capacity` for bitmask wraparound (`& (Capacity - 1)`). |
| `write_idx_` | `private` | `alignas(64) std::atomic<size_t> {0}` | Cache-line-isolated producer write cursor. |
| `read_idx_` | `private` | `alignas(64) std::atomic<size_t> {0}` | Cache-line-isolated consumer read cursor. |
| `buffer_[Capacity]` | `private` | `alignas(64) T[Capacity]` | Fixed-capacity element ring storage (usable slots = `Capacity - 1`). |

---

## 4. Functions, Methods & Kernels Reference

> Note: Inline and template methods are defined directly in `optimizer.hpp`; declared-only methods of `Optimizer` are implemented out-of-line in [optimizer.cpp](../../../core/util/optimizer.cpp). No CUDA kernels are declared in this header.

### `Portion` Methods ([optimizer.hpp:97-202](../../../core/include/optimizer.hpp#L97-L202))

1. **`Portion::Portion(size_t ram_buffer_size, size_t token_dim, size_t context_window_size)`** ([optimizer.hpp:97-102](../../../core/include/optimizer.hpp#L97-L102))
   - **Parameters:** `ram_buffer_size` — Tier-1 pool size in tokens; `token_dim` — embedding dimension per token; `context_window_size` — tokens per context window.
   - **Returns:** Constructor. Derives `all_elements = context_window_size * token_dim` and `target_elements = 1 * token_dim`.

2. **`Portion::Portion(const Portion&) = delete` & `Portion& Portion::operator=(const Portion&) = delete`** ([optimizer.hpp:176-177](../../../core/include/optimizer.hpp#L176-L177))
   - **Purpose:** Explicitly disables copying and copy assignment to prevent double-free or dangling aliasing of pinned host pointers and `std::atomic<bool>` members.

3. **`Portion::~Portion()`** ([optimizer.hpp:179-181](../../../core/include/optimizer.hpp#L179-L181))
   - **Behavior:** Calls `free_pinned()` to deterministically release any allocated CUDA pinned buffers on destruction.

4. **`void Portion::seed_shuffle(uint32_t seed)`** ([optimizer.hpp:143-146](../../../core/include/optimizer.hpp#L143-L146))
   - **Parameters:** `seed` — PRNG seed.
   - **Returns:** `void`. Sets `shuffle_seed = seed` and calls `shuffle_engine.seed(seed)`.

5. **`bool Portion::allocate_pinned()`** ([optimizer.hpp:150-174](../../../core/include/optimizer.hpp#L150-L174))
   - **Parameters:** None.
   - **Returns:** `true` if buffers are already allocated or all 6 pinned allocations succeed; `false` on allocation failure.
   - **Control Flow & Guards:**
     1. Idempotency check: if `context_window_tokens[0] || target_tokens[0] || context_token_ids[0]` is non-null, returns `true`.
     2. For `i` in `{0, 1}`: allocates `context_window_tokens[i]` (`all_elements * sizeof(std::bfloat16_t)` bytes), `context_token_ids[i]` (`context_window_size * sizeof(uint32_t)` bytes), and `target_tokens[i]` (`std::max(target_elements * sizeof(std::bfloat16_t), sizeof(uint32_t))` bytes — ensuring at least 4 bytes even if `token_dim` were smaller) via `pinned_alloc`.
     3. If any of the three pointers in iteration `i` is `nullptr`, writes `"[Portion] pinned_alloc failed\n"` to `std::cerr`, invokes `free_pinned()` to clean up partial allocations, and returns `false`.

6. **`void Portion::free_pinned()`** ([optimizer.hpp:185-202](../../../core/include/optimizer.hpp#L185-L202))
   - **Parameters:** None.
   - **Returns:** `void`.
   - **Control Flow:** Loops `i` over `{0, 1}`; for each non-null pointer among `context_window_tokens[i]`, `context_token_ids[i]`, and `target_tokens[i]`, calls `pinned_free(...)` and resets the pointer to `nullptr`. Safe to invoke repeatedly or before `allocate_pinned()`.

### `ChunkRingBuffer<Capacity>` Methods ([optimizer.hpp:223-268](../../../core/include/optimizer.hpp#L223-L268))

7. **`bool ChunkRingBuffer<Capacity>::can_produce() const`** ([optimizer.hpp:223-227](../../../core/include/optimizer.hpp#L223-L227))
   - **Returns:** `(write_index.load(relaxed) - read_index.load(acquire)) < Capacity`.

8. **`bool ChunkRingBuffer<Capacity>::can_consume() const`** ([optimizer.hpp:229-233](../../../core/include/optimizer.hpp#L229-L233))
   - **Returns:** `read_index.load(relaxed) < write_index.load(acquire)`.

9. **`size_t ChunkRingBuffer<Capacity>::available_chunks() const`** ([optimizer.hpp:235-239](../../../core/include/optimizer.hpp#L235-L239))
   - **Returns:** Number of unconsumed chunks (`w >= r ? w - r : 0`), reading `write_index` with `acquire` and `read_index` with `relaxed`.

10. **`ChunkSlot& ChunkRingBuffer<Capacity>::get_producer_slot()`** ([optimizer.hpp:241-244](../../../core/include/optimizer.hpp#L241-L244))
    - **Returns:** Reference to `slots[write_index.load(relaxed) % Capacity]`. Caller must verify `can_produce()` before writing.

11. **`void ChunkRingBuffer<Capacity>::push_produced()`** ([optimizer.hpp:246-248](../../../core/include/optimizer.hpp#L246-L248))
    - **Behavior:** Publishes the filled producer slot via `write_index.fetch_add(1, std::memory_order_release)`.

12. **`ChunkSlot& ChunkRingBuffer<Capacity>::get_consumer_slot()`** ([optimizer.hpp:250-253](../../../core/include/optimizer.hpp#L250-L253))
    - **Returns:** Reference to `slots[read_index.load(relaxed) % Capacity]`. Caller must verify `can_consume()` before reading.

13. **`void ChunkRingBuffer<Capacity>::pop_consumed()`** ([optimizer.hpp:255-257](../../../core/include/optimizer.hpp#L255-L257))
    - **Behavior:** Releases the consumed slot back to the producer via `read_index.fetch_add(1, std::memory_order_release)`.

14. **`void ChunkRingBuffer<Capacity>::clear()`** ([optimizer.hpp:259-268](../../../core/include/optimizer.hpp#L259-L268))
    - **Behavior:** Resets `read_index` and `write_index` to `0` (`memory_order_relaxed`) and clears `tokens`, `token_values`, `elements = 0`, and `at_epoch_end = false` across all `Capacity` slots. Intended only when producer and consumer threads are quiescent.

### `Optimizer` Private Methods (Declared, Defined in [optimizer.cpp](../../../core/util/optimizer.cpp))

15. **`void Optimizer::prefetch_loop(size_t chunk_size, size_t context_size, size_t dim)`** ([optimizer.hpp:285](../../../core/include/optimizer.hpp#L285))
    - **Parameters:** `chunk_size` — tokens/elements per chunk; `context_size` — context window width for seam carry; `dim` — token embedding dimension.
    - **Declared Contract:** Background thread entry loop executed by `prefetch_worker` while `prefetch_active` remains `true`.

16. **`void Optimizer::read_chunk_into(std::vector<std::bfloat16_t>& buffer, size_t chunk_size, size_t context_size, size_t dim)`** ([optimizer.hpp:286-289](../../../core/include/optimizer.hpp#L286-L289))
    - **Parameters:** `buffer` — output vector; `chunk_size`, `context_size`, `dim` — chunk and embedding dimensions.
    - **Declared Contract:** Legacy `bfloat16_t` sequential chunk reader preserving context seam carry.

17. **`void Optimizer::read_token_chunk(std::vector<uint32_t>& buffer, size_t chunk_size, size_t context_size, bool& at_epoch_end)`** ([optimizer.hpp:290-293](../../../core/include/optimizer.hpp#L290-L293))
    - **Parameters:** `buffer` — output `uint32_t` token vector; `chunk_size` — pool capacity in tokens; `context_size` — seam overlap length; `at_epoch_end` — output flag set when EOF/wrap occurs.
    - **Declared Contract:** Discrete `uint32_t` token-ID sequential chunk reader preserving `token_seam_carry`.

### `Optimizer` Public Constructor, Destructor & Methods

18. **`Optimizer::Optimizer(std::filesystem::path data_path, float learning_rate)`** ([optimizer.hpp:303-304](../../../core/include/optimizer.hpp#L303-L304))
    - **Parameters:** `data_path` — path to binary ocean file; `learning_rate` — gradient-descent step size.
    - **Returns:** Constructor (`std::move`s `data_path`).

19. **`Optimizer::~Optimizer()`** ([optimizer.hpp:306-309](../../../core/include/optimizer.hpp#L306-L309))
    - **Behavior:** Calls `stop_prefetch()` and `close_stream()` so the worker thread is joined and `file_stream` is closed deterministically before object teardown.

20. **`void Optimizer::set_token_mode(bool enabled)`** ([optimizer.hpp:311-315](../../../core/include/optimizer.hpp#L311-L315))
    - **Parameters:** `enabled` — `true` for `uint32_t` token ocean mode; `false` for legacy `bfloat16_t` mode.
    - **Control Flow:** Safely halts background prefetching (`stop_prefetch()`), closes/clears the active stream (`close_stream()`), and sets `token_stream_mode = enabled`.

21. **`bool Optimizer::is_token_mode() const`** ([optimizer.hpp:317-319](../../../core/include/optimizer.hpp#L317-L319))
    - **Returns:** Current `token_stream_mode`.

22. **`void Optimizer::close_stream()`** ([optimizer.hpp:321-328](../../../core/include/optimizer.hpp#L321-L328))
    - **Control Flow:** Calls `stop_prefetch()`, closes `file_stream` if `is_open()`, and clears `seam_carry` and `token_seam_carry`.

23. **`void Optimizer::start_prefetch(const Portion& portion)`** ([optimizer.hpp:330](../../../core/include/optimizer.hpp#L330))
    - **Parameters:** `portion` — geometry configuration (`ram_buffer_size`, `context_window_size`, `token_dim`).
    - **Declared Contract:** Spawns `prefetch_worker` running `prefetch_loop`. Implemented in [optimizer.cpp](../../../core/util/optimizer.cpp).

24. **`void Optimizer::stop_prefetch()`** ([optimizer.hpp:331](../../../core/include/optimizer.hpp#L331))
    - **Declared Contract:** Signals `prefetch_active = false` and joins `prefetch_worker` if joinable. Implemented in [optimizer.cpp](../../../core/util/optimizer.cpp).

25. **`bool Optimizer::is_prefetch_running() const`** ([optimizer.hpp:332-334](../../../core/include/optimizer.hpp#L332-L334))
    - **Returns:** `prefetch_active.load(std::memory_order_acquire)`.

26. **`size_t Optimizer::get_prefetched_chunks() const`** ([optimizer.hpp:335-337](../../../core/include/optimizer.hpp#L335-L337))
    - **Returns:** `chunk_buffer.available_chunks()`.

27. **`void Optimizer::disk_to_ram(Portion& portion)`** ([optimizer.hpp:339](../../../core/include/optimizer.hpp#L339))
    - **Parameters:** `portion` — destination RAM pool and shuffle state.
    - **Declared Contract:** Refills `portion` (from `chunk_buffer` if prefetched, or directly from `file_stream`) and resets/reshuffles `window_order`. Implemented in [optimizer.cpp](../../../core/util/optimizer.cpp).

28. **`void Optimizer::reset_stream(Portion& portion, bool restart_prefetch = false)`** ([optimizer.hpp:341](../../../core/include/optimizer.hpp#L341))
    - **Parameters:** `portion` — target `Portion` state; `restart_prefetch` — whether to resume background prefetching after reset.
    - **Declared Contract:** Rewinds ocean stream state back to offset 0 for epoch restart or testing. Implemented in [optimizer.cpp](../../../core/util/optimizer.cpp).

29. **`bool Optimizer::load_context_window(Portion& portion)`** ([optimizer.hpp:343](../../../core/include/optimizer.hpp#L343))
    - **Parameters:** `portion` — `Portion` supplying RAM pool + `window_order[offset]` and receiving double-buffered pinned host data.
    - **Returns:** `true` if a context window and target were staged into the inactive pinned buffer slot; `false` when the RAM pool is exhausted (`TrainStatus::NoData` trigger). Implemented in [optimizer.cpp](../../../core/util/optimizer.cpp).

### `LockFreeSPSCRingBuffer<T, Capacity>` Methods ([optimizer.hpp:356-373](../../../core/include/optimizer.hpp#L356-L373))

30. **`bool LockFreeSPSCRingBuffer<T, Capacity>::try_push(const T& item) noexcept`** ([optimizer.hpp:356-364](../../../core/include/optimizer.hpp#L356-L364))
    - **Parameters:** `item` — element copied into the ring.
    - **Returns:** `true` on enqueue; `false` if the ring is full (`next_w == read_idx_.load(acquire)`).
    - **Control Flow:** Computes `next_w = (w + 1) & (Capacity - 1)` from `write_idx_.load(relaxed)`, checks fullness against `read_idx_.load(acquire)`, writes `buffer_[w] = item`, and publishes via `write_idx_.store(next_w, release)`.

31. **`bool LockFreeSPSCRingBuffer<T, Capacity>::try_pop(T& out_item) noexcept`** ([optimizer.hpp:366-373](../../../core/include/optimizer.hpp#L366-L373))
    - **Parameters:** `out_item` — destination reference receiving the popped item.
    - **Returns:** `true` on dequeue; `false` if the ring is empty (`r == write_idx_.load(acquire)`).
    - **Control Flow:** Compares `r = read_idx_.load(relaxed)` against `write_idx_.load(acquire)`, copies `out_item = buffer_[r]`, and releases via `read_idx_.store((r + 1) & (Capacity - 1), release)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Pinned Write-Combined Host Buffers:** `Portion::allocate_pinned()` acquires six buffers (`context_window_tokens[0..1]`, `context_token_ids[0..1]`, `target_tokens[0..1]`) via `pinned_alloc`, backed by `cudaHostAlloc(..., cudaHostAllocWriteCombined)` in `cuda_transfer.dll`. Write-combining bypasses CPU L1/L2 caches and locks physical pages so `cudaMemcpyAsync` executes true asynchronous PCIe DMA without degrading to a synchronous copy.
- **Deterministic Cleanup & Non-Copyability:** `Portion` deletes copy construction and copy assignment and unconditionally calls `free_pinned()` in `~Portion()`. `Portion::allocate_pinned()` rolls back all partial allocations via `free_pinned()` if any single `pinned_alloc` returns `nullptr`. Similarly, `~Optimizer()` invokes `stop_prefetch()` and `close_stream()` to prevent detached threads or leaked file handles.
- **Synchronization Contracts:**
  - `Portion::buffer_in_use` and `Portion::context_in_use` are `std::atomic<bool>` flags providing sequentially consistent cross-thread synchronization between host loading and GPU transfers.
  - `ChunkRingBuffer<Capacity>` and `LockFreeSPSCRingBuffer<T, Capacity>` isolate producer and consumer indices onto separate 64-byte cache lines (`alignas(64)`) and use `acquire`/`release` fences on cursor updates—strictly valid only under a single-producer, single-consumer (SPSC) discipline.
- **Ring Buffer Capacity Invariant:** `LockFreeSPSCRingBuffer` enforces `(Capacity & (Capacity - 1)) == 0` via `static_assert` and reserves one sentinel slot, yielding `Capacity - 1` usable entries (so practical instantiations must use power-of-two `Capacity >= 2`). `ChunkRingBuffer<Capacity>` uses modulo indexing (`% Capacity`) with monotonic `size_t` counters and can fill all `Capacity` slots (`4` in `Optimizer`).
- **Stream Switching Invariant:** `Optimizer::set_token_mode` always stops the background prefetcher and closes/clears the active stream and seam-carry buffers before toggling `token_stream_mode`, preventing mixed `uint32_t` / `bfloat16_t` reads.

---

## 6. Cross-References

- **Source Header:** [`core/include/optimizer.hpp`](../../../core/include/optimizer.hpp)
- **Paired Implementation:** [`core/util/optimizer.cpp`](../../../core/util/optimizer.cpp)
- **Included Headers & Documentation:**
  - [`core/include/config.hpp`](../../../core/include/config.hpp)
  - [`core/include/parser.hpp`](../../../core/include/parser.hpp) ([parser_documentation.md](./parser_documentation.md))
- **Pinned Memory FFI Implementation (`cuda_transfer.dll`):**
  - [`core/src/CUDA/util/memory_allocation.cuh`](../../../core/src/CUDA/util/memory_allocation.cuh)
  - [`core/src/CUDA/util/memory_allocation.cu`](../../../core/src/CUDA/util/memory_allocation.cu)
- **Direct Consumers on Disk:**
  - [`core/include/ai.hpp`](../../../core/include/ai.hpp)
  - [`core/src/main.cpp`](../../../core/src/main.cpp)
  - [`core/src/training.cpp`](../../../core/src/training.cpp)
  - [`core/src/cuda_graph.cpp`](../../../core/src/cuda_graph.cpp)
  - [`core/test/test_optimizer.cpp`](../../../core/test/test_optimizer.cpp)
  - [`core/test/test_ai.cpp`](../../../core/test/test_ai.cpp)
- **Related Architecture Chapters:**
  - [Memory Hierarchy & PCIe DMA](../../03_MEMORY_HIERARCHY_AND_PCIE_DMA.md)
  - [Training Optimizer & Backpropagation](../../05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md)
  - [Training Data & Stream Pipeline](../../training_structure.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
