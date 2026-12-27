# `cuda_graph_capture.cuh`

- **Path:** `core/src/CUDA/kernel/cuda_graph_capture.cuh`
- **Role:** `extern "C" CUDA_API` declarations for CUDA Graph training capture and execution.

## Exported Functions
- `capture_training_graph`: capture single-layer forward+backward step.
- `capture_transformer_graph`: capture multi-layer transformer training step.
- `update_graph_schedule`: update device learning rate without re-capture.
- `launch_training_graph`: launch captured `cudaGraphExec_t`.
- `free_training_graph`: release graph, exec handle, and device scalars.
- `benchmark_graph_latency`: measure host dispatch latency (ms).

## Includes
- `../util/gpu_types.cuh`, `<cstddef>`, and `<cuda_runtime.h>` under `__CUDACC__`.
