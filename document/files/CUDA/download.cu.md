# `download.cu`

- **Path:** `core/src/CUDA/gpu/download.cu`
- **Role:** Device-to-host copies for context/target buffers, telemetry/loss readback, outputs, argmax predictions, probabilities, and FP32 master weights.

## Exported Functions
- `download_from_gpu`: async D2H copy of `d_context_window` / `d_target` + stream sync.
- `download_telemetry`: waits on `loss_event`, copies `telemetry_slot_count` floats via pinned readback buffer, clears `d_loss`.
- `download_loss`: wrapper calling `download_telemetry` and returning slot `telemetry_loss`.
- `poll_loss_telemetry`: non-blocking `cudaEventQuery` check; copies slot 0 and clears `d_loss` when ready.
- `download_output`: copies BF16 `d_output` to host.
- `download_pred_token`: copies `uint32_t d_pred_id` to host.
- `download_ai_weights`: syncs device and copies FP32 `d_weights_master` + `d_bias_master` to host.
- `download_probabilities`: copies FP32 `d_probs[0..count]` to host.
- `download_transformer_weights`: syncs device and copies all 7 FP32 master matrices (`Q, K, V, O, gate, up, down`).
- `enqueue_loss_download`: async D2H copy of `d_loss_scalar[stream_idx]` + records `loss_ready_event`.
- `poll_loss_nonblocking`: queries `loss_ready_event[stream_idx]` and reads `h_pinned_loss`.
