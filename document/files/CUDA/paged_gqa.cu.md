# `paged_gqa.cu`

- **Path:** `core/src/CUDA/kernel/paged_gqa.cu`
- **Role:** PagedAttention KV-cache allocation, block copy/append, grouped-query decode attention, and causal paged MHA.

## Key Implementation Details
- Maps logical token index `t` via `block_table[t / KV_PAGE_BLOCK_SIZE]` and offset `t % KV_PAGE_BLOCK_SIZE`.
- `paged_gqa_decode_kernel` uses 4 warps/head with online softmax merged in shared memory (supports `head_dim <= 256`).
- `paged_causal_attention_kernel` runs 1 thread per `(query, head)` pair with online softmax (`head_dim <= 64`).

## Functions
- **Kernels:** `append_paged_kv_kernel`, `paged_gqa_decode_kernel`, `paged_causal_attention_kernel`.
- **Exported API:**
  - `launch_append_paged_kv` / `launch_paged_gqa_decode`: direct kernel launchers.
  - `allocate_paged_cache`: alloc zeroed K/V blocks + `0xFF`-initialized block table (`paged_cache.cpp`).
  - `free_paged_cache`: free buffers and reset metadata (`paged_cache.cpp`).
  - `copy_physical_block`: async D2D copy of `valid_tokens` between physical blocks (`paged_cache.cpp`).
  - `append_paged_kv`: copy K/V vectors (host or device ptr) into a block slot (`paged_cache.cpp`).
  - `paged_causal_attention`: launch causal paged MHA over `GpuPagedCache` (`paged_cache.cpp`).
