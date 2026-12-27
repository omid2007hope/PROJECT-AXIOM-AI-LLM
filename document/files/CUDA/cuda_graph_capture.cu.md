# `cuda_graph_capture.cu`

- **Path:** `core/src/CUDA/kernel/cuda_graph_capture.cu`
- **Role:** Captures, updates, launches, benchmarks, and destroys CUDA Graphs for single-layer and multi-layer transformer training steps.

## Key Implementation Details
- Runs a warmup pass outside capture so all lazy scratchpads and gradient buffers exist before `cudaStreamBeginCapture`.
- Stores `device_step_counter` and `device_learning_rate` in VRAM so LR updates and step increments happen without re-capturing the graph.
- Uses RAII pointer guards to clear `active_step_counter` / `active_learning_rate` on `GpuActivations` after capture.

## Functions
- **Kernels/helpers:** `advance_graph_step`, `write_graph_rate`, `initialize_graph_scalars`.
- **Exported API:**
  - `capture_training_graph` — warmup + capture single-layer forward/backward (`cuda_graph.cpp`).
  - `capture_transformer_graph` — warmup + capture gather, L layers, readout, backward, scatter (`cuda_graph.cpp`).
  - `update_graph_schedule` — update device LR in-place via kernel or `cudaMemcpy` (`test_ai.cpp`).
  - `launch_training_graph` — launch instantiated `cudaGraphExec_t` (`cuda_graph.cpp`).
  - `free_training_graph` — destroy graph, exec, and scalar device buffers (`cuda_graph.cpp`, `capture_*`).
  - `benchmark_graph_latency` — mean host dispatch latency (ms) over `iterations` (`cuda_graph.cpp`).
