# `caching_allocator.cuh`

- **Path:** `core/src/CUDA/util/caching_allocator.cuh`
- **Role:** `extern "C" CUDA_API` declarations for the userspace BFC VRAM caching allocator.

## Exported Functions
- `allocate_vram`: allocate 256B-aligned device memory from arena or async pool fallback.
- `free_vram`: release pointer back to arena with stream-event tracking and neighbor coalescing.
- `purge_vram_cache`: free the entire arena and fallback allocations back to CUDA driver.
- `is_vram_allocated`: query whether pointer is currently allocated.
- `get_arena_size`: total arena capacity in bytes.
- `get_allocated_vram`: currently allocated bytes across arena and fallback blocks.

## Includes
- `<cstddef>`, `<cstdint>`, `gpu_types.cuh`.
