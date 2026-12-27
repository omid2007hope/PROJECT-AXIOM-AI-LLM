# `upload.cuh`

- **Path:** `core/src/CUDA/gpu/upload.cuh`
- **Role:** `extern "C" CUDA_API` declarations for host-to-device uploads, `GpuPortion` init, and stream synchronization.

## Exported Functions
- `upload_to_gpu`: upload BF16 context and target.
- `upload_tokens_to_gpu`: upload `uint32_t` token IDs and BF16 target.
- `init_gpu_portion`: pre-allocate persistent double-buffered streams, events, and VRAM buffers.
- `upload_tokens_async`: async H2D copy from pinned token IDs.
- `synchronize_stream`: wait for one buffer's stream.
- `wait_previous_step`: order current buffer's stream after the previous buffer's `compute_done` event.
- `upload_ai_weights`: upload legacy FP32 master weights/bias and cast to BF16.
- `upload_transformer_weights`: upload all 7 transformer FP32 master matrices and cast to BF16.

## Includes
- `<cstdint>`, `../util/gpu_types.cuh`.
