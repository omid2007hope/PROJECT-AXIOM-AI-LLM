# `backward_pass.cu`

- **Path:** `core/src/CUDA/kernel/backward_pass.cu`
- **Role:** Loss/telemetry kernels, embedding scatter, fused AdamW/SGD updates, causal FlashAttention backward, transformer block backward, and global L2-clipped optimizer step.

## Internal Helpers & Kernels
- **Stream/buffer:** `is_stream_capturing`, `record_loss_event`, `ensure_device_buffer`, `ensure_gradient_slot`.
- **Loss & CE:** `is_ignored_target`, `resolve_target_token`, `compute_softmax_stats`, `count_valid_targets`, `compute_loss_and_dz_kernel`, `compute_ce_tile_kernel`, `evaluate_ce_tile_kernel`, `measure_output_telemetry_kernel`, `scale_dh_to_dx_kernel`.
- **Legacy & RMSNorm:** `backward_pass_kernel`, `backward_pass_adamw_kernel`, `compute_input_gradient`, `backward_rms_norm`, `update_output_head`.
- **Embedding scatter:** `backward_scatter_embeddings_kernel`, `sync_scattered_embeddings`, `accumulate_scatter_grad_kernel`.
- **Optimizer & norm:** `accumulate_block_grad_sq`, `accumulate_norm_squared`, `add_scalar_value`, `compute_bias_scales`, `fused_matrix_adamw_kernel`, `fused_matrix_sgd_kernel`, `apply_embedding_optimizer`.
- **Attention backward:** `attention_backward_query`, `attention_backward_keys`, `load_head_tile`, `tensor_backward_query`, `tensor_backward_keys`, `supports_tensor_backward`.
- **Misc/debug:** `clamp_finite_grad`, `add_residual_gradient`, `sum_three_gradients`, `float_to_bf16_grad_kernel`, `probe_l1_kernel`, `calc_l1_norm` (`#ifdef AXIOM_DEBUG_PROBES`).

## Exported C API
- `backward_scatter_embeddings` — `training.cpp`, `cuda_graph_capture.cu`, `test_forward_backward.cu`
- `backward_pass_with_embeddings` — `training.cpp`, `cuda_graph_capture.cu`, `test_forward_backward.cu`, `test_loss.cu`, `test_cuda_transfer.cpp`
- `backward_pass` — `training.cpp`, `test_forward_backward.cu`, `test_cuda_transfer.cpp`
- `evaluate_sequence_loss` — `training.cpp`, `test_forward_backward.cu`, `test_loss.cu`
- `fused_causal_backward` — `transformer_backward_block`, `test_forward_backward.cu`
- `transformer_backward_block` — `training.cpp`, `cuda_graph_capture.cu`, `ai.cpp`, `test_forward_backward.cu`
- `apply_global_adamw` — `training.cpp`
