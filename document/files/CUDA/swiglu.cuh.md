# `swiglu.cuh`

- **Path:** `core/src/CUDA/kernel/swiglu.cuh`
- **Role:** `extern "C" CUDA_API` declarations for SwiGLU forward and backward.

## Exported Functions
- `launch_swiglu_bf16`: unchecked BF16 forward launcher.
- `swiglu_forward`: checked BF16 forward (`forward_pass.cu`).
- `swiglu_backward`: checked FP32-grad backward (`backward_pass.cu`).

## Includes
- `../util/gpu_types.cuh`, `<cstddef>`, CUDA headers under `__CUDACC__`.
