# `moe_router.cu`

- **Path:** `core/src/CUDA/kernel/moe_router.cu`
- **Role:** Sparse Top-2 Mixture-of-Experts routing, SwiGLU expert dispatch, analytical backward, and load-balancing histogram helpers.

## Key Implementation Details
- Supports up to 16 experts per router (`logits[16]` stack array); softmax + Top-2 selection with renormalized weights.
- `moe_top2_dispatch_kernel` tiles over `feedforward_network_dimension` in 1024-wide shared-memory tiles and keeps outputs in registers when `hidden_dim <= blockDim.x * 32`.
- `moe_top2_backward_kernel` tiles in 512-wide chunks and `atomicAdd`s gradients for both selected experts and router logits scaled by `gradient_scale`.

## Functions
- **Device/kernels:** `silu_activation`, `silu_derivative`, `top2_router_kernel`, `moe_top2_dispatch_kernel`, `moe_top2_backward_kernel`, `moe_tensor_add_inplace_kernel`.
- **Exported API:**
  - `compute_mixture_experts` — alloc router buffers, reset histogram, run router + dispatch (`forward_pass.cu`, `test_ai.cpp`).
  - `forward_mixture_experts` — `compute_mixture_experts` + in-place residual add (`ai.cpp`).
  - `backward_mixture_experts` — ensure FP32 grad slots and launch backward kernel (`backward_pass.cu`, `test_ai.cpp`).
  - `download_expert_counts` — copy `d_expert_histogram` to host (`ai.cpp`).
  - `reset_expert_histogram` — zero `d_expert_histogram` on stream.
