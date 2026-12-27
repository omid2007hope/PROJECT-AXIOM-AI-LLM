# `memory_allocation.cu`

- **Path:** `core/src/CUDA/util/memory_allocation.cu`
- **Role:** Allocation, initialization, host sync, and cleanup for GPU portions, weights, embeddings, RMSNorm scales, MoE experts, pinned memory, streams, and device buffers.

## Internal Kernels & Helpers
- `float_to_bf16_array_kernel`, `initialize_constant_scales`, `uniform_hash_value`, `initialize_uniform_weights`.
- `free_transformer_gradient_slots`, `initialize_scale_vector`, `sync_scale_from_host`, `init_weight_matrix`.

## Exported API Groups
- **Lifecycle:** `free_gpu`, `free_legacy_gpu_weights`, `free_gpu_weights`, `free_gpu_activations`.
- **Embeddings:** `allocate_gpu_embeddings` (BF16 + FP32 master + AdamW + `final_scale` + uniform init with zero PAD row 0), `randomize_embedding_table`, `free_gpu_embeddings`, `upload_embeddings`, `download_embeddings`.
- **RMSNorm scales:** `upload_norm_scales`, `download_norm_scales`, `upload_final_scale`, `download_final_scale`.
- **Pinned/device memory:** `pinned_alloc` (write-combined), `allocate_readback_memory` (portable), `pinned_free`, `allocate_device_memory` (`cudaMalloc` with `cudaMallocManaged` fallback), `free_device_memory`, `register_host_memory` (read-only), `unregister_host_memory`.
- **Streams & copies:** `create_cuda_stream`, `destroy_cuda_stream`, `sync_cuda_stream`, `upload_device_buffer`, `download_device_buffer`, `upload_device_buffer_async`, `download_device_buffer_async`, `copy_device_buffer`.
- **Transformer & MoE weights:** `allocate_transformer_weights` (with `1/sqrt(2*L)` residual scaling on `O`/`down`), `allocate_expert_weights`, `free_expert_weights`.
