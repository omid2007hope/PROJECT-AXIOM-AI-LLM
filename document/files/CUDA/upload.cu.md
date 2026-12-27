# `upload.cu`

- **Path:** `core/src/CUDA/gpu/upload.cu`
- **Role:** Host-to-device uploads, lazy stream/event/buffer initialization, FP32-to-BF16 weight casting, and double-buffer stream synchronization.

## Functions
- **Kernel:** `float_to_bf16_kernel` — casts FP32 array to BF16 (256 threads/block).
- **Exported API:**
  - `upload_to_gpu`: ensures streams/events, allocates/uploads BF16 context + target via BFC allocator; clears `token_ids_active`.
  - `upload_tokens_to_gpu`: ensures streams/events, uploads `uint32_t` token IDs + BF16 target; sets `token_ids_active = true`.
  - `upload_ai_weights`: syncs device, reallocates legacy weights/bias if size changed, copies FP32 master and casts to BF16.
  - `upload_transformer_weights`: copies all 7 FP32 transformer matrices (`Q, K, V, O, gate, up, down`) and casts to BF16.
  - `synchronize_stream`: `cudaStreamSynchronize` for `gpu->stream[buffer_index]`.
  - `wait_previous_step`: inserts `cudaStreamWaitEvent` on `compute_done[1 - buffer_index]` (skipped during stream capture).
  - `init_gpu_portion`: pre-allocates streams, events, `d_token_ids`, `d_context_window`, `d_hidden_state`, `d_loss_scalar`, and pinned loss slots for both buffers.
  - `upload_tokens_async`: async H2D copy of pinned `uint32_t` token IDs on `stream_idx`.
