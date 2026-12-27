# `moe_router.cuh`

- **Path:** `core/src/CUDA/kernel/moe_router.cuh`
- **Role:** `extern "C" CUDA_API` declarations for Top-2 Mixture-of-Experts routing, execution, backward, and histogram management.

## Exported Functions
- `compute_mixture_experts`: route + dispatch Top-2 experts into `expert_output`.
- `forward_mixture_experts`: `compute_mixture_experts` + in-place residual add.
- `backward_mixture_experts`: analytical backward into `input_gradient` and expert/router grads.
- `download_expert_counts`: copy `d_expert_histogram` to host.
- `reset_expert_histogram`: zero `d_expert_histogram`.

## Includes
- `../util/gpu_types.cuh`, `<cstddef>`, `<cstdint>`, CUDA headers under `__CUDACC__`.
