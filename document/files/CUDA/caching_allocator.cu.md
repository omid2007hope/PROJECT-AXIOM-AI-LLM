# `caching_allocator.cu`

- **Path:** `core/src/CUDA/util/caching_allocator.cu`
- **Role:** Thread-safe userspace Best-Fit with Coalescing (BFC) VRAM arena allocator with stream-event deferred reuse and async fallback.

## Key Implementation Details
- Default arena: **64 MB** (falls back to **16 MB** if VRAM is constrained); **256-byte** alignment and `MIN_SPLIT_SIZE = 256`.
- Allocation pass 1 picks best-fit free block with no pending release event; pass 2 reuses a stream-deferred block after `cudaStreamWaitEvent`.
- Deallocation records a `cudaEvent_t` on the caller stream (skipped during CUDA Graph capture) and coalesces adjacent ready free blocks.
- If the arena is exhausted, falls back to `cudaMallocAsync` then `cudaMalloc` and tracks pointers in `fallback_blocks`.

## Components
- `MemoryBlock`: doubly-linked block node with address, size, free/event flags, `release_event`, `release_stream`.
- `CachingAllocator`: `destroy_block`, `coalesce_free_neighbors`, `reclaim_completed_blocks`, `initialize_arena`, `is_capturing_stream`, `allocate`, `deallocate`, `purge`, `is_allocated`, `get_arena_size`, `get_allocated_vram`.
- Global instance: `global_caching_allocator`.
- **Exported API:** `allocate_vram`, `free_vram`, `purge_vram_cache`, `is_vram_allocated`, `get_arena_size`, `get_allocated_vram`.
