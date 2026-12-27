# `transfer.cuh`

- **Path:** `core/src/CUDA/transfer.cuh`
- **Role:** Umbrella header aggregating all modular CUDA GPU transfer, kernel, and utility headers for CPU-side code.

## Included Headers
- **GPU transfers:** `gpu/download.cuh`, `gpu/upload.cuh`
- **Kernels:** `kernel/backward_pass.cuh`, `kernel/cuda_graph_capture.cuh`, `kernel/forward_pass.cuh`, `kernel/moe_router.cuh`, `kernel/paged_gqa.cuh`, `kernel/rmsnorm.cuh`, `kernel/rope.cuh`, `kernel/swiglu.cuh`
- **Utilities:** `util/caching_allocator.cuh`, `util/gpu_types.cuh`, `util/memory_allocation.cuh`, `util/telemetry.cuh`
