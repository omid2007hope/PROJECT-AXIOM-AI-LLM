# `swiglu.cu`

- **Path:** `core/src/CUDA/kernel/swiglu.cu`
- **Role:** Elementwise BF16 SwiGLU activation forward and analytical FP32 backward kernels.

## Key Implementation Details
- Forward computes `SiLU(g) * u` in FP32 and writes BF16.
- Backward computes `grad_up = dh * swish(g)` and `grad_gate = dh * u * (sig + g * sig * (1 - sig))` in FP32.
- All launchers use 256 threads/block.

## Functions
- **Kernels:** `swiglu_bf16_kernel`, `swiglu_backward_kernel`.
- **Exported API:**
  - `launch_swiglu_bf16`: unchecked void wrapper for forward.
  - `swiglu_forward`: null/zero-checked forward returning `bool` (`forward_pass.cu`, `test_ai.cpp`, `test_forward_backward.cu`).
  - `swiglu_backward`: null/zero-checked backward returning `bool` (`backward_pass.cu`, `test_ai.cpp`, `test_loss.cu`, `test_forward_backward.cu`).
