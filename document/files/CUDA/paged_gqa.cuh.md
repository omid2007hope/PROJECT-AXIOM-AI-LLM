# `paged_gqa.cuh`

- **Path:** `core/src/CUDA/kernel/paged_gqa.cuh`
- **Role:** `extern "C" CUDA_API` declarations and `KV_PAGE_BLOCK_SIZE` constant for PagedAttention KV cache and GQA decode.

## Constants
- `KV_PAGE_BLOCK_SIZE = static_cast<int>(AXIOM_PAGED_BLOCK_SIZE)`

## Exported Functions
- `launch_append_paged_kv`: write one token's K/V heads into paged cache.
- `launch_paged_gqa_decode`: single-token paged GQA decode (`head_dim <= 256`).
- `allocate_paged_cache` / `free_paged_cache`: page pool lifecycle.
- `copy_physical_block`: async D2D block copy.
- `append_paged_kv`: copy one token's K/V vectors into `physical_block[block_offset]`.
- `paged_causal_attention`: causal paged MHA (`head_dim <= 64`).

## Includes
- `../util/gpu_types.cuh`, `<cstddef>`, `<cstdint>`, CUDA headers under `__CUDACC__`.
