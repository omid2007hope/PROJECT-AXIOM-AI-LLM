# `memory_allocation.cuh`

- **Path:** `core/src/CUDA/util/memory_allocation.cuh`
- **Role:** `extern "C" CUDA_API` declarations for GPU lifecycle, embeddings, norm scales, pinned/device buffers, streams, transformer weights, and MoE expert weights.

## Exported Function Groups
- **Free:** `free_gpu`, `free_legacy_gpu_weights`, `free_gpu_weights`, `free_gpu_activations`.
- **Embeddings:** `allocate_gpu_embeddings`, `randomize_embedding_table`, `free_gpu_embeddings`, `upload_embeddings`, `download_embeddings`.
- **Scales:** `upload_norm_scales`, `download_norm_scales`, `upload_final_scale`, `download_final_scale`.
- **Memory:** `pinned_alloc`, `allocate_readback_memory`, `pinned_free`, `allocate_device_memory`, `free_device_memory`, `register_host_memory`, `unregister_host_memory`.
- **Copies & streams:** `upload_device_buffer`, `download_device_buffer`, `create_cuda_stream`, `destroy_cuda_stream`, `sync_cuda_stream`, `upload_device_buffer_async`, `download_device_buffer_async`, `copy_device_buffer`.
- **Weights:** `allocate_transformer_weights`, `allocate_expert_weights`, `free_expert_weights`.

## Includes
- `gpu_types.cuh`, `shared_params.h`.
