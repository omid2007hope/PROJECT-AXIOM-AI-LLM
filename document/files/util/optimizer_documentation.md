<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/util/optimizer.cpp`

> **Updated as of 2nd December 2026.**

| Property | Value |
| :--- | :--- |
| **Source File** | `core/util/optimizer.cpp` ([View Source](../../../core/util/optimizer.cpp)) |
| **Line Count** | 384 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`; uses `std::bfloat16_t` from `<stdfloat>` via `parser.hpp`) |
| **Subsystem** | Host RAM Buffering, Lock-Free SPSC Prefetching & Pinned PCIe DMA Staging (`core/include/` + `core/util/`) |

---

## 1. Purpose & Architectural Role

- **What it is:** The out-of-line C++23 implementation of `class Optimizer` declared in [optimizer.hpp](../../../core/include/optimizer.hpp), defining all 8 streaming, background prefetching, stream-reset, and pinned context-window staging methods.
- **What it does:** Sequentially streams binary training chunks from disk (`data_path`) into either discrete `uint32_t` token-ID vectors (`read_token_chunk`) or legacy `std::bfloat16_t` embedding vectors (`read_chunk_into`) while carrying context-window seam overlap across intra-epoch chunk boundaries; asynchronously prefetches up to 4 chunks ahead in a dedicated worker thread (`prefetch_loop`, `start_prefetch`, `stop_prefetch`) via `ChunkRingBuffer<4>`; transfers chunks into `Portion` RAM pools (`disk_to_ram`) and rewinds epoch state (`reset_stream`); and shuffles/copies sliding context windows plus next-token targets into double-buffered write-combined CUDA pinned host buffers (`load_context_window`).
- **How it works:** Keeps a persistent `std::ifstream` (`file_stream`) open under single-owner discipline (owned by `prefetch_worker` when `prefetch_active` is `true`, otherwise read synchronously on the consumer thread), synchronizes ring-buffer slots with `acquire`/`release` atomics, guards `Portion` staging with `buffer_in_use` and `context_in_use` atomic flags, and writes context/target payloads into `Portion`'s pinned double-buffer slot `buffer_index`.
- **Why it exists:** Eliminates storage I/O stalls and pageable-host PCIe staging penalties during GPU training while preserving boundary context windows across finite RAM pools (`ram_buffer_size`) and randomized per-epoch window visitation (`window_order`).

---

## 2. Dependencies & Includes

### Project Headers

| Header | Line | Purpose in `optimizer.cpp` |
| :--- | :--- | :--- |
| [`"../include/optimizer.hpp"`](../../../core/include/optimizer.hpp) | 14 | Supplies `Optimizer`, `Portion`, `ChunkSlot`, and `ChunkRingBuffer<4>` declarations; transitively brings in `<atomic>`, `<cstddef>`, `<cstdint>`, `<filesystem>`, `<fstream>`, `<iostream>`, `<random>`, `<vector>`, `"config.hpp"` (providing `vocab::EOS`), and `"parser.hpp"` (providing `<stdfloat>` / `std::bfloat16_t`). |

### System Headers

| Header | Line | Purpose in `optimizer.cpp` |
| :--- | :--- | :--- |
| `<algorithm>` | 16 | `std::shuffle` (`window_order` permutation) and `std::min` (`token_seam_carry` clamp and `window_stride` cap). |
| `<chrono>` | 17 | `std::chrono::microseconds(100)` backoff sleep in `prefetch_loop` and `disk_to_ram`. |
| `<cstring>` | 18 | `std::memcpy` and `std::memset` when populating pinned host buffers in `load_context_window`. |
| `<numeric>` | 19 | Included with comment `// std::iota` (currently unused; `window_order` is filled via an explicit `for` loop). |
| `<thread>` | 20 | `std::thread` construction/join in `start_prefetch`/`stop_prefetch` and `std::this_thread::sleep_for` in `prefetch_loop`/`disk_to_ram`. |

### Third-Party Headers & Macros

- None. `optimizer.cpp` includes no third-party headers and defines no preprocessor macros.

---

## 3. Constants, Macros, Types & Data Structures

`optimizer.cpp` defines no local macros, enums, structs, classes, typedefs, templates, or `static_assert` declarations. It implements methods of `class Optimizer` operating on `Portion`, `ChunkSlot`, and `ChunkRingBuffer<4>` declared in [optimizer.hpp](../../../core/include/optimizer.hpp), plus `vocab::EOS` (`3`) from [config.hpp](../../../core/include/config.hpp).

### Operational Constants Embedded in Implementation

| Symbol / Literal | Location | Value | Purpose |
| :--- | :--- | :--- | :--- |
| Polling sleep duration | `prefetch_loop` ([L185](../../../core/util/optimizer.cpp#L185)), `disk_to_ram` ([L221](../../../core/util/optimizer.cpp#L221)) | `std::chrono::microseconds(100)` | Backoff interval while waiting on a full `ChunkRingBuffer<4>` (producer) or an empty ring with active prefetcher (consumer). |
| EOS padding token | `read_token_chunk` ([L142–L143](../../../core/util/optimizer.cpp#L142-L143)) | `vocab::EOS` (`3`) | Delimiter inserted between repeated copies when padding undersized token oceans (`< context_size + 1`) in RAM. |
| Max window stride | `load_context_window` ([L294](../../../core/util/optimizer.cpp#L294)) | `2048` | Upper cap for `window_stride = std::min<size_t>(portion.context_window_size, 2048)` in token-ID mode. |

---

## 4. Functions, Methods & Kernels Reference

> All 8 declared-only member functions of `class Optimizer` from [optimizer.hpp](../../../core/include/optimizer.hpp) are implemented in `optimizer.cpp`. No free functions or CUDA kernels exist in this file.

### Private Streaming & Prefetch Methods

1. **`void Optimizer::read_chunk_into(std::vector<std::bfloat16_t>& buffer, size_t chunk_size, size_t context_size, size_t dim)`** ([optimizer.cpp:22–85](../../../core/util/optimizer.cpp#L22-L85))
   - **Parameters:** `buffer` — output vector receiving `bfloat16_t` embedding elements; `chunk_size` — target total `bfloat16_t` count in `buffer`; `context_size` — context window token width for seam overlap; `dim` — `bfloat16_t` elements per token.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     1. Lazily opens `file_stream` (`data_path`, `std::ios::binary`) if not open; prints `"Failed to open " << data_path << "\n"` to `std::cerr` and returns early on failure (`L26–L32`).
     2. If `file_stream.eof()`, clears stream flags and rewinds `seekg(0, std::ios::beg)` (`L34–L37`).
     3. Copies `seam_carry` into `carry`, trimming to the last `carry_elements = context_size * dim` elements if larger, clears `buffer`, and initializes `buffer = carry` (`L40–L47`).
     4. Computes `brain_floats_needed = (chunk_size > buffer.size()) ? (chunk_size - buffer.size()) : 0`, resizes `buffer` to `prev_size + brain_floats_needed`, reads binary data via `file_stream.read(...)`, computes `brain_floats_read = gcount() / sizeof(std::bfloat16_t)`, and shrinks `buffer` to `prev_size + brain_floats_read` (`L49–L60`).
     5. **Small-file wrap loop (`L63–L79`):** While `buffer.size() > 0` and `buffer.size() < min_needed` (`(context_size + 1) * dim`), clears/rewinds `file_stream` to byte 0 and appends reads until `min_needed` elements exist or `file_stream.gcount() == 0` (breaks to prevent infinite loops on zero-byte files).
     6. If `buffer.size() >= carry_elements`, saves the trailing `carry_elements` elements into `seam_carry` for the next chunk (`L82–L84`).

2. **`void Optimizer::read_token_chunk(std::vector<uint32_t>& buffer, size_t chunk_size, size_t context_size, bool& at_epoch_end)`** ([optimizer.cpp:87–161](../../../core/util/optimizer.cpp#L87-L161))
   - **Parameters:** `buffer` — destination `uint32_t` token-ID vector; `chunk_size` — maximum tokens per RAM pool; `context_size` — intra-epoch seam overlap width; `at_epoch_end` — output boolean set to `true` when this chunk reaches EOF.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     1. Clears `buffer` and sets `at_epoch_end = false` (`L91–L92`).
     2. Lazily opens `file_stream` (`data_path`, `std::ios::binary`); logs to `std::cerr` and returns on open failure (`L94–L100`).
     3. **Clean epoch wrap (`L103–L107`):** If `file_stream.eof()` is set or `file_stream.peek() == std::ifstream::traits_type::eof()`, clears stream state, rewinds `seekg(0, std::ios::beg)`, and clears `token_seam_carry` so consecutive epochs do not splice across the EOF seam.
     4. **Intra-epoch seam prepend (`L110–L114`):** If `!token_seam_carry.empty() && context_size > 0`, assigns the trailing `std::min<size_t>(token_seam_carry.size(), context_size)` tokens from `token_seam_carry` to `buffer`.
     5. Reads up to `tokens_needed = (chunk_size > previous_size) ? (chunk_size - previous_size) : 0` `uint32_t` IDs into `buffer + previous_size`, computing `tokens_read = (bytes_read > 0) ? (static_cast<size_t>(bytes_read) / sizeof(uint32_t)) : 0` and resizing `buffer` to `previous_size + tokens_read` (`L116–L127`).
     6. Evaluates `reached_eof = file_stream.eof() || (file_stream.peek() == std::ifstream::traits_type::eof())` (`L129–L130`).
     7. **EOF & tiny-ocean handling (`L132–L152`):** When `reached_eof` is `true`, sets `at_epoch_end = true` and clears `token_seam_carry`. If `!buffer.empty() && buffer.size() < minimum_tokens && previous_size == 0` (where `minimum_tokens = context_size + 1`), pads `buffer` in RAM up to `minimum_tokens` by repeating `seed_tokens` separated by `vocab::EOS` (skipping redundant `vocab::EOS` if `buffer.back() == vocab::EOS`), keeping `file_stream` at EOF so the next call triggers a clean epoch wrap; then returns early.
     8. **Seam carry update (`L155–L160`):** When mid-epoch (`!reached_eof`), if `context_size > 0 && buffer.size() >= context_size`, stores the trailing `context_size` tokens in `token_seam_carry`; otherwise clears `token_seam_carry`.

3. **`void Optimizer::prefetch_loop(size_t chunk_size, size_t context_size, size_t dim)`** ([optimizer.cpp:163–188](../../../core/util/optimizer.cpp#L163-L188))
   - **Parameters:** `chunk_size` — chunk capacity; `context_size` — context window width; `dim` — token embedding dimension.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     1. Loops while `prefetch_active.load(std::memory_order_acquire)` remains `true`.
     2. If `chunk_buffer.can_produce()` (`L165–L183`): fetches `ChunkSlot& slot = chunk_buffer.get_producer_slot()`, populates either `slot.token_values` + `slot.at_epoch_end` via `read_token_chunk` (when `token_stream_mode` is `true`) or `slot.tokens` with `slot.at_epoch_end = false` via `read_chunk_into`, sets `slot.elements` to the loaded count, and calls `chunk_buffer.push_produced()`.
     3. **Empty-stream shutdown guard (`L180–L183`):** If `slot.elements == 0`, clears `prefetch_active` (`memory_order_release`) and exits the loop so a missing or empty file does not spin infinitely.
     4. When `chunk_buffer` is full (`L184–L186`), sleeps `100` microseconds before re-checking.

### Public Prefetch Lifecycle, Streaming & Staging Methods

4. **`void Optimizer::start_prefetch(const Portion& portion)`** ([optimizer.cpp:190–203](../../../core/util/optimizer.cpp#L190-L203))
   - **Parameters:** `portion` — `const Portion&` supplying `ram_buffer_size`, `context_window_size`, and `token_dim`.
   - **Returns:** `void`.
   - **Control Flow & Guards:** Proceeds only if `!prefetch_active.load(std::memory_order_acquire)` (idempotent if already active). Joins any previously exited but still `joinable()` `prefetch_worker` before reassigning the `std::thread` (`L192–L194`), stores `prefetch_active = true` (`memory_order_release`), and launches `prefetch_worker` on `&Optimizer::prefetch_loop`.

5. **`void Optimizer::stop_prefetch()`** ([optimizer.cpp:205–211](../../../core/util/optimizer.cpp#L205-L211))
   - **Parameters:** None.
   - **Returns:** `void`.
   - **Control Flow & Guards:** Sets `prefetch_active` to `false` (`memory_order_release`), joins `prefetch_worker` if `joinable()`, and calls `chunk_buffer.clear()` after thread exit so producer/consumer quiescence holds during slot cleanup.

6. **`void Optimizer::disk_to_ram(Portion& portion)`** ([optimizer.cpp:213–256](../../../core/util/optimizer.cpp#L213-L256))
   - **Parameters:** `portion` — destination `Portion&` receiving the next RAM pool chunk.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     1. Checks `portion.buffer_in_use.load(acquire) == false && portion.context_in_use.load(acquire) == false`; if both are free, sets `portion.buffer_in_use.store(true, release)`. (If either flag is `true`, returns immediately without touching `portion`.)
     2. **Prefetch synchronization (`L219–L222`):** While `prefetch_active.load(acquire)` is `true` and `!chunk_buffer.can_consume()`, sleeps `100` microseconds waiting for the background worker to push a chunk or deactivate.
     3. **Token-ID mode (`token_stream_mode == true`, `L224–L238`):** If `chunk_buffer.can_consume()`, moves `slot.token_values` into `portion.ram_buffer_token_ids`, sets `portion.pool_at_epoch_end = slot.at_epoch_end`, and calls `chunk_buffer.pop_consumed()`. Otherwise calls `read_token_chunk(...)` synchronously into `portion.ram_buffer_token_ids` and records `portion.pool_at_epoch_end`.
     4. **Legacy `bfloat16_t` mode (`token_stream_mode == false`, `L239–L251`):** If `chunk_buffer.can_consume()`, moves `slot.tokens` into `portion.ram_buffer_tokens` and calls `chunk_buffer.pop_consumed()`. Otherwise calls `read_chunk_into(...)` synchronously into `portion.ram_buffer_tokens`.
     5. Resets `portion.offset = 0` and stores `portion.buffer_in_use = false` (`memory_order_release`).

7. **`void Optimizer::reset_stream(Portion& portion, bool restart_prefetch)`** ([optimizer.cpp:258–271](../../../core/util/optimizer.cpp#L258-L271))
   - **Parameters:** `portion` — target `Portion&`; `restart_prefetch` — restarts `prefetch_worker` after loading initial pool when `true`.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     1. Calls `close_stream()` (stops prefetching, closes `file_stream`, clears `seam_carry` and `token_seam_carry`).
     2. Resets `portion.offset = 0`, clears `portion.window_order`, `portion.ram_buffer_tokens`, `portion.ram_buffer_token_ids`, and sets `portion.pool_at_epoch_end = true`.
     3. If `!data_path.empty()`, invokes `disk_to_ram(portion)` to load the opening pool from offset `0`.
     4. If `restart_prefetch` is `true`, calls `start_prefetch(portion)`.

8. **`bool Optimizer::load_context_window(Portion& portion)`** ([optimizer.cpp:273–384](../../../core/util/optimizer.cpp#L273-L384))
   - **Parameters:** `portion` — `Portion&` supplying RAM pool data/shuffle state and double-buffered pinned host target buffers.
   - **Returns:** `true` if a context window and target were staged into `portion`'s active slot `portion.buffer_index`; `false` if locks were busy, pinned buffers were unallocated, or the current RAM pool was exhausted.
   - **Control Flow & Guards:**
     1. **Synchronization gate (`L274–L279`, `L383`):** Checks `context_in_use == false && buffer_in_use == false` (`memory_order_acquire`); acquires both flags (`memory_order_release`). Returns `false` immediately if either flag is held.
     2. **Pinned allocation check (`L280–L289`):** Reads `buffer_index = portion.buffer_index`. If `!portion.context_window_tokens[buffer_index] || !portion.target_tokens[buffer_index]`, logs `"[Optimizer] Pinned memory not allocated. Call portion.allocate_pinned() first.\n"` to `std::cerr`, releases `buffer_in_use` and `context_in_use`, and returns `false`.
     3. **Token-ID path (`!portion.ram_buffer_token_ids.empty()`, `L291–L352`):**
        - Computes `window_stride = (portion.context_window_size > 0) ? std::min<size_t>(portion.context_window_size, 2048) : 1`.
        - Computes `available_span = (ram_buffer_token_ids.size() > context_window_size) ? (ram_buffer_token_ids.size() - context_window_size) : 0`.
        - Computes `total_windows = (available_span > 0) ? ((available_span - 1) / window_stride + 1) : 0`.
        - Sets `append_tail_window = portion.pool_at_epoch_end && (available_span > 1) && (((available_span - 1) % window_stride) != 0)` and increments `total_windows` when `true` so partial tail tokens at epoch end remain reachable.
        - **Window index rebuild & shuffle (`L311–L326`):** Whenever `portion.offset == 0 || portion.window_order.size() != total_windows`, resizes `window_order` to `total_windows`, populates strided start indices `i * window_stride` for `0 <= i < aligned_count`, appends `available_span - 1` if `append_tail_window`, and permutes `window_order` via `std::shuffle(..., portion.shuffle_engine)`.
        - **Window staging (`L328–L345`):** If `portion.offset < total_windows`: takes `window_start = portion.window_order[portion.offset]`; if `portion.context_token_ids[buffer_index]` is non-null, `std::memcpy`s `context_window_size * sizeof(uint32_t)` bytes from `ram_buffer_token_ids.data() + window_start`; reads `target_id = ram_buffer_token_ids[window_start + context_window_size]`, zeroes `target_tokens[buffer_index]` (`target_elements * sizeof(std::bfloat16_t)` bytes), and writes `*reinterpret_cast<uint32_t*>(portion.target_tokens[buffer_index]) = target_id`. Sets `has_token_ids = true`, increments `offset += 1`, releases both flags, and returns `true`.
        - **Pool exhaustion (`L346–L351`):** Resets `portion.offset = 0`, releases both flags, and returns `false`.
     4. **Legacy `bfloat16_t` embedding path (`L354–L380`):**
        - If `portion.offset + portion.all_elements + portion.target_elements <= portion.ram_buffer_tokens.size()`: copies `all_elements * sizeof(std::bfloat16_t)` bytes from `ram_buffer_tokens.data() + offset` into `context_window_tokens[buffer_index]`, copies `target_elements * sizeof(std::bfloat16_t)` bytes from `offset + all_elements` into `target_tokens[buffer_index]`, sets `has_token_ids = false`, advances `offset += portion.token_dim`, releases both flags, and returns `true`.
        - Otherwise resets `portion.offset = 0`, releases both flags, and returns `false`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Buffer Transfers:**
  - `Optimizer` owns `file_stream`, `prefetch_worker`, `chunk_buffer`, `seam_carry`, and `token_seam_carry`.
  - `disk_to_ram` transfers heap vectors out of `ChunkRingBuffer<4>` into `Portion` using `std::move` (`slot.token_values` -> `portion.ram_buffer_token_ids`, `slot.tokens` -> `portion.ram_buffer_tokens`), avoiding large full-pool copies.
  - `load_context_window` does not allocate CUDA or pinned memory itself; it writes into caller-owned pinned host buffers previously allocated by `Portion::allocate_pinned()`.
- **Concurrency & Synchronization Model:**
  - **SPSC Prefetch Channel:** `prefetch_worker` is the sole producer calling `ChunkRingBuffer<4>::can_produce`, `get_producer_slot`, and `push_produced`; `disk_to_ram` is the sole consumer calling `can_consume`, `get_consumer_slot`, and `pop_consumed`.
  - **Stream Ownership:** While `prefetch_active` is `true`, `file_stream` is accessed exclusively by `prefetch_worker`. `stop_prefetch()` clears `prefetch_active` (`memory_order_release`) and joins `prefetch_worker` before `chunk_buffer.clear()` or `close_stream()` executes.
  - **`Portion` Atomic Barriers:** `disk_to_ram` and `load_context_window` inspect `buffer_in_use` and `context_in_use` using `memory_order_acquire` and update them using `memory_order_release` (check-then-store without CAS, assuming coordinated host calls rather than concurrent contention between `disk_to_ram` and `load_context_window`).
- **Streaming & Staging Invariants:**
  - **Epoch Seam Discipline:** `read_token_chunk` carries up to `context_size` tokens across intra-epoch chunks via `token_seam_carry` so boundary windows remain valid, but clears `token_seam_carry` on `eof()`/`peek() == eof()` so epochs never stitch end-to-start across unrelated documents.
  - **Undersized Token Ocean Padding:** When an entire token ocean is shorter than `context_size + 1` elements (`previous_size == 0` at EOF), `read_token_chunk` expands the in-RAM `buffer` using `vocab::EOS` delimiters while leaving `file_stream` at EOF so epoch boundaries still advance cleanly.
  - **Pinned Target Buffer Size Contract:** In token-ID mode, `load_context_window` zeroes `target_elements * sizeof(std::bfloat16_t)` bytes in `target_tokens[buffer_index]` and stores a 4-byte `uint32_t` at the base address; `Portion::allocate_pinned()` guarantees at least `std::max(target_elements * sizeof(std::bfloat16_t), sizeof(uint32_t))` bytes are allocated.

---

## 6. Cross-References

- **Source File:** [`core/util/optimizer.cpp`](../../../core/util/optimizer.cpp)
- **Paired Header:** [`core/include/optimizer.hpp`](../../../core/include/optimizer.hpp) ([optimizer_documentation.md](../include/optimizer_documentation.md))
- **Transitively Referenced Headers & Documentation:**
  - [`core/include/config.hpp`](../../../core/include/config.hpp) ([config_documentation.md](../include/config_documentation.md))
  - [`core/include/parser.hpp`](../../../core/include/parser.hpp) ([parser_documentation.md](../include/parser_documentation.md))
- **Direct Consumers on Disk (via `optimizer.hpp`):**
  - [`core/include/ai.hpp`](../../../core/include/ai.hpp) ([ai_documentation.md](../include/ai_documentation.md))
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
