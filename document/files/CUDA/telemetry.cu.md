# `telemetry.cu`

- **Path:** `core/src/CUDA/util/telemetry.cu`
- **Role:** GPU VRAM usage query, hardware spec detection (with Ada Lovelace `sm_89` peak defaults), and CUDA Event timing wrappers.

## Exported Functions
- `get_gpu_telemetry`: wraps `cudaMemGetInfo`, zeroing outputs on error.
- `get_hardware_specs`: reads device name, SM version, memory bus width/clock, SM clock/count; computes theoretical memory bandwidth (GB/s) and dense BF16 TFLOPS with `sm_89` fallbacks (RTX 4090/4080/4070 Ti/4070).
- `create_cuda_event` / `destroy_cuda_event`: event lifecycle.
- `record_cuda_event` / `sync_cuda_event`: record on stream and host wait.
- `elapsed_cuda_events_ms`: wraps `cudaEventElapsedTime`.
