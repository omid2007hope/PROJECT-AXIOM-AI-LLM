# `rmsnorm.cuh`

- **Path:** `core/src/CUDA/kernel/rmsnorm.cuh`
- **Role:** `extern "C" CUDA_API` declarations for standalone BF16 RMSNorm and residual add.

## Exported Functions
- `launch_rmsnorm_bf16`: per-row BF16 RMSNorm over `num_tokens x hidden_dim`.
- `launch_residual_add_bf16`: in-place BF16 residual add over `hidden_dim`.

## Includes
- `../util/gpu_types.cuh`, CUDA headers under `__CUDACC__`.
