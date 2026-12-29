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

#ifndef MOE_ROUTER_CUH
#define MOE_ROUTER_CUH

#ifdef __CUDACC__
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#endif
#include <cstddef>
#include <cstdint>

#include "../util/gpu_types.cuh"

#ifdef __cplusplus
extern "C"
{
#endif

	// Run Top-2 router + dispatch experts into expert_output (callers: forward_pass.cu, test_ai.cpp).
	CUDA_API bool compute_mixture_experts(const void* normalized_input,
	                                      void* expert_output,
	                                      const GpuWeights* gpu_weights,
	                                      GpuActivations* gpu_activations,
	                                      size_t sequence_length,
	                                      size_t embedding_dim,
	                                      size_t feedforward_network_dimension,
	                                      void* stream);

	// Run compute_mixture_experts and add result into hidden_states in-place (caller: ai.cpp).
	CUDA_API bool forward_mixture_experts(void* hidden_states,
	                                      const GpuWeights* gpu_weights,
	                                      GpuActivations* gpu_activations,
	                                      size_t sequence_length,
	                                      size_t embedding_dim,
	                                      size_t feedforward_network_dimension,
	                                      void* stream);

	// Analytical Top-2 MoE backward into input_gradient and expert/router grad buffers (caller: backward_pass.cu).
	CUDA_API bool backward_mixture_experts(const void* upstream_gradient,
	                                       void* input_gradient,
	                                       const void* normalized_input,
	                                       GpuWeights* gpu_weights,
	                                       const GpuActivations* gpu_activations,
	                                       size_t sequence_length,
	                                       size_t embedding_dim,
	                                       size_t feedforward_network_dimension,
	                                       float gradient_scale,
	                                       void* stream);

	// Copy d_expert_histogram [num_experts] from GPU to host (caller: ai.cpp).
	CUDA_API bool download_expert_counts(const GpuActivations* gpu_activations,
	                                     int32_t* h_histogram,
	                                     size_t num_experts);

	// Zero d_expert_histogram [num_experts] on stream.
	CUDA_API bool reset_expert_histogram(GpuActivations* gpu_activations,
	                                     size_t num_experts,
	                                     void* stream);

#ifdef __cplusplus
}
#endif

#endif // MOE_ROUTER_CUH
