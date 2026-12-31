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

#ifndef BACKWARD_PASS_CUH
#define BACKWARD_PASS_CUH

#include "../util/gpu_types.cuh"

#ifdef __cplusplus
extern "C"
{
#endif

	// Linear-only backward pass (no embeddings).
	CUDA_API bool backward_pass(const GpuPortion* gpu_portion,
	                            GpuWeights* gpu_weights,
	                            const GpuActivations* gpu_activations,
	                            size_t input_dim,
	                            size_t output_dim,
	                            float learning_rate,
	                            int buffer_index);

	// Backward pass with optional tied-embedding CE loss, scatter, and deferred/accumulated updates.
	CUDA_API bool backward_pass_with_embeddings(const GpuPortion* gpu_portion,
	                                            GpuEmbeddings* gpu_embeddings,
	                                            GpuWeights* gpu_weights,
	                                            const GpuActivations* gpu_activations,
	                                            size_t input_dim,
	                                            size_t output_dim,
	                                            float learning_rate,
	                                            int buffer_index,
	                                            bool use_adamw,
	                                            bool scatter_embeddings = true,
	                                            bool defer_embedding_update = false,
	                                            bool accumulate_existing = false,
	                                            float gradient_scale = 1.0f);

	// Scatter input grads d_dx back to embedding rows (with optional AdamW or accumulate-only mode).
	CUDA_API bool backward_scatter_embeddings(const GpuPortion* gpu_portion,
	                                          GpuEmbeddings* gpu_embeddings,
	                                          const void* d_dx,
	                                          size_t num_tokens,
	                                          size_t embedding_dim,
	                                          float learning_rate,
	                                          int buffer_index,
	                                          void* stream,
	                                          GpuActivations* gpu_activations = nullptr,
	                                          const GpuWeights* gpu_weights = nullptr,
	                                          bool apply_adamw = false,
	                                          bool accumulate_only = false,
	                                          float gradient_scale = 1.0f);

	// Compute mean cross-entropy loss across sequence_length tokens without updating weights.
	CUDA_API bool evaluate_sequence_loss(const GpuPortion* gpu_portion,
	                                     const GpuEmbeddings* gpu_embeddings,
	                                     GpuActivations* gpu_activations,
	                                     size_t sequence_length,
	                                     size_t embedding_dim,
	                                     int buffer_index,
	                                     double* out_loss);

	// Causal multi-head self-attention backward pass (produces grad_query, grad_key, grad_value).
	CUDA_API bool fused_causal_backward(const void* grad_output,
	                                    const void* query,
	                                    const void* key,
	                                    const void* value,
	                                    void* grad_query,
	                                    void* grad_key,
	                                    void* grad_value,
	                                    size_t sequence_length,
	                                    size_t embedding_dim,
	                                    size_t num_heads,
	                                    void* stream);

	// SwiGLU backward: FP32 grad_gate and grad_up from BF16 grad_output/gate/up.
	CUDA_API bool swiglu_backward(const void* grad_output,
	                              const void* gate,
	                              const void* up,
	                              void* grad_gate,
	                              void* grad_up,
	                              size_t total_elements,
	                              void* stream);

	// One Pre-Norm transformer block backward pass (supports grad accumulation and optional step advance).
	CUDA_API bool transformer_backward_block(const void* grad_output,
	                                         void* grad_input,
	                                         const void* hidden_states,
	                                         GpuWeights* gpu_weights,
	                                         const GpuActivations* gpu_activations,
	                                         size_t sequence_length,
	                                         size_t embedding_dim,
	                                         size_t num_heads,
	                                         size_t feedforward_dimension,
	                                         float learning_rate,
	                                         void* stream,
	                                         bool advance_step = true,
	                                         GpuActivations* scratch_owner = nullptr,
	                                         bool accumulate_gradients = false,
	                                         bool reset_accumulators = false,
	                                         float gradient_scale = 1.0f);

	// Global L2-clipped AdamW step across embeddings and all transformer layers.
	CUDA_API bool apply_global_adamw(GpuEmbeddings* embeddings,
	                                 GpuWeights* layers,
	                                 size_t transformer_layer_count,
	                                 GpuActivations* readout_act,
	                                 float learning_rate,
	                                 float max_grad_norm,
	                                 bool use_adamw,
	                                 void* stream,
	                                 const GpuPortion* gpu_portion = nullptr,
	                                 int buffer_index = -1);

#ifdef __cplusplus
}
#endif

#endif // BACKWARD_PASS_CUH
