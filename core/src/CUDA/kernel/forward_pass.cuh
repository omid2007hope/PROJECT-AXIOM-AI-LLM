// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
 */

#ifndef FORWARD_PASS_CUH
#define FORWARD_PASS_CUH

#include "../util/gpu_types.cuh"
#include "cuda_graph_capture.cuh"
#include "moe_router.cuh"
#include "paged_gqa.cuh"

#ifdef __cplusplus
extern "C" {
#endif

CUDA_API bool forward_pass(const GpuPortion* gpu_portion,
			   const GpuWeights* gpu_weights,
			   GpuActivations* gpu_activations,
			   size_t input_dim,
			   size_t output_dim,
			   int buffer_index);

CUDA_API bool forward_pass_with_embeddings(const GpuPortion* gpu_portion,
					   const GpuEmbeddings* gpu_embeddings,
					   const GpuWeights* gpu_weights,
					   GpuActivations* gpu_activations,
					   size_t input_dim,
					   size_t output_dim,
					   int buffer_index,
					   bool gather_embeddings = true,
					   bool compute_output_probs = true);

CUDA_API bool run_cutlass_saturation_benchmark(int M,
					       int N,
					       int K,
					       int iterations,
					       double* out_tflops,
					       double* out_bandwidth_gb_s,
					       float* out_avg_ms,
					       double* out_stability_pct = nullptr);

CUDA_API bool run_vram_saturation_benchmark(size_t safety_headroom_bytes,
					    size_t* out_allocated_bytes,
					    double* out_bandwidth_gb_s,
					    float* out_elapsed_ms,
					    size_t* out_remaining_bytes = nullptr);

// Phase 3: Multi-Head Attention, SwiGLU & Transformer Forward Block
CUDA_API bool batched_gemm_multiply(const void* matrix_a,
				    const void* matrix_b,
				    void* matrix_c,
				    int rows_a,
				    int cols_b,
				    int common_dim,
				    bool transpose_a,
				    bool transpose_b,
				    void* stream);

CUDA_API bool accumulate_transpose_left(const void* matrix_a,
					const void* matrix_b,
					float* matrix_c,
					int rows_out,
					int cols_out,
					int common_dim,
					float alpha,
					float beta,
					void* stream);

CUDA_API bool multiply_transpose_left(const void* matrix_a,
				      const void* matrix_b,
				      float* matrix_c,
				      int rows_out,
				      int cols_out,
				      int common_dim,
				      void* stream);

CUDA_API bool multiply_transpose_right(const void* matrix_a,
				       const void* matrix_b,
				       float* matrix_c,
				       int rows_out,
				       int cols_out,
				       int common_dim,
				       void* stream);

CUDA_API bool fused_causal_attention(const void* query,
				     const void* key,
				     const void* value,
				     void* output,
				     size_t sequence_length,
				     size_t embedding_dim,
				     size_t num_heads,
				     void* stream);

CUDA_API bool swiglu_forward(
	const void* gate, const void* up, void* output, size_t total_elements, void* stream);

CUDA_API bool transformer_forward_block(void* hidden_states,
					const GpuWeights* gpu_weights,
					GpuActivations* gpu_activations,
					size_t sequence_length,
					size_t embedding_dim,
					size_t num_heads,
					size_t feedforward_network_dimension,
					void* stream);


CUDA_API void gather_single_token(uint32_t token_id,
				  const void* table,
				  void* output,
				  uint32_t hidden_dim,
				  uint32_t vocab_size,
				  void* stream);

CUDA_API bool forward_trained_step(uint32_t token_id,
				   int token_pos,
				   const GpuEmbeddings* embeddings,
				   const GpuWeights* layers,
				   size_t layer_count,
				   size_t num_heads,
				   size_t ffn_dim,
				   void* const* key_caches,
				   void* const* value_caches,
				   size_t max_sequence_length,
				   GpuActivations* scratch,
				   float* out_logits,
				   void* stream);

CUDA_API void launch_gather_embeddings_batched(const uint32_t* d_token_ids,
					       const void* d_table,
					       void* d_output,
					       uint32_t batch_tokens,
					       uint32_t hidden_dim,
					       uint32_t vocab_size,
					       void* stream);

CUDA_API void launch_cutlass_gemm_bf16(int M,
				       int N,
				       int K,
				       const void* d_x,
				       const void* d_w,
				       const void* d_b,
				       void* d_y,
				       void* stream);

CUDA_API void launch_tied_logits_bf16(const void* d_normed_x,
				      const void* d_lm_head_weight,
				      float* d_out_logits,
				      int M,
				      int vocab_size,
				      int hidden_dim,
				      void* stream);

CUDA_API void launch_softmax_argmax(float* d_logits_and_probs,
				    uint32_t* d_pred_id,
				    size_t n,
				    void* stream,
				    bool exclude_pad = false);

#ifdef __cplusplus
}
#endif

#endif // FORWARD_PASS_CUH
