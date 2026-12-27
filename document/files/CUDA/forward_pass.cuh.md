# `forward_pass.cuh`

- **Path:** `core/src/CUDA/kernel/forward_pass.cuh`
- **Role:** `extern "C" CUDA_API` declarations for forward pass, GEMMs, attention, transformer block, cached decode, and benchmarks.

## Exported Functions
- `forward_pass` / `forward_pass_with_embeddings`: linear-only and full embedding+RMSNorm+readout+softmax forward steps.
- `run_cutlass_saturation_benchmark` / `run_vram_saturation_benchmark`: Tensor Core and GDDR6 bandwidth/integrity diagnostics.
- `batched_gemm_multiply`: BF16 `C = op(A) * op(B)` (CUTLASS NN/NT or tiled fallback).
- `accumulate_transpose_left` / `multiply_transpose_left` / `multiply_transpose_right`: FP32-output transposed products.
- `fused_causal_attention`: WMMA (`head_dim==64`, `sm_80+`) or warp FlashAttention.
- `swiglu_forward`: declared here, implemented in `swiglu.cu`.
- `transformer_forward_block`: one Pre-Norm layer in-place on `hidden_states`.
- `gather_single_token` / `forward_trained_step`: single-token KV-cached decode.
- `launch_gather_embeddings_batched`, `launch_cutlass_gemm_bf16`, `launch_tied_logits_bf16`, `launch_softmax_argmax`.

## Includes
- `../util/gpu_types.cuh`, `cuda_graph_capture.cuh`, `moe_router.cuh`, `paged_gqa.cuh`.
