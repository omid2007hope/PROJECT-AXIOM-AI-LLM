# `rmsnorm.cu`

- **Path:** `core/src/CUDA/kernel/rmsnorm.cu`
- **Role:** Standalone BF16 RMSNorm and residual add CUDA kernels and launchers.

## Functions
- `warp_reduce_sum`: butterfly warp shuffle sum across 32 lanes.
- `rmsnorm_bf16_kernel`: per-row BF16 RMSNorm (`1` block per token), computes `x * rsqrt(mean(x^2) + eps) * weight`.
- `residual_add_bf16_kernel`: in-place BF16 elementwise add with FP32 accumulation.
- `launch_rmsnorm_bf16`: launches with 256 threads if `hidden_dim >= 512`, else 128.
- `launch_residual_add_bf16`: launches with 256 threads/block over `hidden_dim`.
