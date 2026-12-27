# `rope.cuh`

- **Path:** `core/src/CUDA/kernel/rope.cuh`
- **Role:** `extern "C" CUDA_API` declarations for forward BF16 and inverse FP32 RoPE.

## Exported Functions
- `launch_rope_inplace_bf16`: forward BF16 RoPE with explicit per-token `d_pos` (nullable).
- `rotate_single_position`: single-token forward BF16 RoPE (`forward_pass.cu`).
- `launch_rope_sequence`: sequence forward BF16 RoPE `0..num_tokens-1` (`forward_pass.cu`).
- `launch_rope_backward`: sequence inverse FP32 RoPE on Q/K grads (`backward_pass.cu`).

## Includes
- `../util/gpu_types.cuh`, `<cstdint>`, CUDA headers under `__CUDACC__`.
