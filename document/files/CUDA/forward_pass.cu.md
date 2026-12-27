# `forward_pass.cu`

- **Path:** `core/src/CUDA/kernel/forward_pass.cu`
- **Role:** Forward-pass kernels, CUTLASS Tensor Core GEMMs, causal FlashAttention, transformer block, KV-cached decode, and GPU benchmarks.

## Key Implementation Details
- **Fused linear readout:** CUTLASS `Sm80` BF16->FP32 EVT (`Store(Add(Accum, Bias))`) when not in transformer readout mode.
- **Large/small tile dispatch:** Uses `128x128x32` tile for `M>=128, N>=128, K>=64`, else `64x64x32`, else 16x16 shared-memory fallback.
- **Causal attention:** Dispatches WMMA `m16n16k16` (`tensor_attention_forward`) for 16B-aligned `head_dim == 64` on `sm_80+`; otherwise warp online-softmax (`flash_attention_forward`).
- **Tied logits & softmax:** Warp-vectorized `uint4` dot products; single-block `softmax_argmax_kernel` avoids host round-trips.

## Functions
- **Embeddings:** `gather_embeddings_kernel` (recency `1/lag^1.5`), `gather_single_kernel` / `gather_single_token`, `gather_embeddings_batched_kernel` / `launch_gather_embeddings_batched`.
- **Warp dot / linear:** `warp_dot_bf16`, `cutlass_gemm_bf16_kernel` / `launch_cutlass_gemm_bf16` (direct warp reduction, not CUTLASS), `tied_logits_bf16_kernel` / `launch_tied_logits_bf16`.
- **Norm / logits / softmax:** `normalize_tokens_out`, `fill_float_array`, `compute_tied_logits_kernel`, `copy_bf16_to_float_kernel`, `softmax_argmax_kernel` / `launch_softmax_argmax`.
- **High-level forward:** `forward_pass_with_embeddings`, `forward_pass`.
- **Benchmarks:** `run_cutlass_saturation_benchmark`, `vram_saturation_kernel`, `verify_vram_copy`, `run_vram_saturation_benchmark`.
- **GEMMs:** `batched_gemm_multiply_kernel` / `batched_gemm_multiply`, `fallback_transpose_left`, `fallback_transpose_right`, `accumulate_transpose_left`, `multiply_transpose_left`, `multiply_transpose_right`.
- **Attention & block:** `flash_attention_forward`, `load_head_tile`, `tensor_attention_forward`, `supports_tensor_attention`, `fused_causal_attention`, `tensor_add_inplace_kernel`, `transformer_forward_block`.
- **Cached decode:** `cached_attention_step`, `forward_trained_step`.

## Callers
- `training.cpp`, `interface.cpp`, `ai.cpp`, `main.cpp`, `backward_pass.cu`, `cuda_graph_capture.cu`, `core/test/`.
