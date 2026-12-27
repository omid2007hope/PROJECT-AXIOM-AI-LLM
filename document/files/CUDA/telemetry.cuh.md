# `telemetry.cuh`

- **Path:** `core/src/CUDA/util/telemetry.cuh`
- **Role:** `extern "C" CUDA_API` declarations for VRAM telemetry, GPU spec detection, and CUDA Event profiling.

## Exported Functions
- `get_gpu_telemetry`: free and total VRAM bytes.
- `get_hardware_specs`: name, SM version, bus width, mem clock, peak bandwidth (GB/s), peak dense BF16 TFLOPS.
- `create_cuda_event`, `destroy_cuda_event`, `record_cuda_event`, `sync_cuda_event`, `elapsed_cuda_events_ms`.

## Includes
- `gpu_types.cuh`.
