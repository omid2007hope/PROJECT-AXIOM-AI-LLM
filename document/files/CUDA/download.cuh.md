# `download.cuh`

- **Path:** `core/src/CUDA/gpu/download.cuh`
- **Role:** `extern "C" CUDA_API` declarations for device-to-host transfers and loss telemetry readback.

## Exported Functions
- `download_from_gpu`: copy context/target buffers back to host.
- `download_loss` / `download_telemetry`: read and clear `d_loss` telemetry slots.
- `poll_loss_telemetry`: non-blocking telemetry poll via `loss_event`.
- `download_output`: copy BF16 forward output.
- `download_pred_token`: copy `uint32_t` argmax prediction.
- `download_ai_weights`: copy FP32 master weights and bias.
- `download_probabilities`: copy FP32 softmax probabilities.
- `download_transformer_weights`: copy all 7 FP32 transformer master matrices.
- `enqueue_loss_download` / `poll_loss_nonblocking`: async scalar loss download/poll on `GpuPortion`.

## Includes
- `../util/gpu_types.cuh`.
