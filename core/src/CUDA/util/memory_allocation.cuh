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

#ifndef MEMORY_ALLOCATION_CUH
#define MEMORY_ALLOCATION_CUH

#include "gpu_types.cuh"
#include "shared_params.h"

#ifdef __cplusplus
extern "C"
{
#endif

	CUDA_API void free_gpu(GpuPortion* gpu);

	CUDA_API void free_legacy_gpu_weights(GpuWeights* gpu);

	CUDA_API void free_gpu_weights(GpuWeights* gpu);

	CUDA_API void free_optimizer_states(GpuWeights* gpu);

	CUDA_API void free_embedding_optimizer(GpuEmbeddings* gpu_emb);

	CUDA_API void free_gpu_activations(GpuActivations* gpu);

	CUDA_API bool allocate_gpu_embeddings(GpuEmbeddings* gpu_emb,
	                                      size_t vocab_size,
	                                      size_t embedding_dim,
	                                      bool allocate_optimizer_states = true);
	CUDA_API bool randomize_embedding_table(GpuEmbeddings* embeddings, uint32_t seed);
	CUDA_API void free_gpu_embeddings(GpuEmbeddings* gpu_emb);

	CUDA_API bool upload_embeddings(const float* host_embeddings,
	                                GpuEmbeddings* gpu_embeddings,
	                                void* stream = nullptr);

	CUDA_API bool download_embeddings(float* host_embeddings, const GpuEmbeddings* gpu_embeddings);

	CUDA_API bool upload_norm_scales(const float* attention_scale,
	                                 const float* feedforward_scale,
	                                 GpuWeights* gpu,
	                                 size_t hidden_dim);

	CUDA_API bool download_norm_scales(float* attention_scale,
	                                   float* feedforward_scale,
	                                   const GpuWeights* gpu,
	                                   size_t hidden_dim);

	CUDA_API bool upload_final_scale(const float* final_scale, GpuEmbeddings* gpu_emb);

	CUDA_API bool download_final_scale(float* final_scale, const GpuEmbeddings* gpu_emb);

	CUDA_API void* pinned_alloc(size_t bytes);

	CUDA_API void* allocate_readback_memory(size_t bytes);

	CUDA_API void pinned_free(void* ptr);

	CUDA_API void* allocate_device_memory(size_t bytes);

	CUDA_API void free_device_memory(void* ptr);

	CUDA_API bool upload_device_buffer(void* dst, const void* src, size_t bytes);

	CUDA_API bool download_device_buffer(void* dst, const void* src, size_t bytes);

	CUDA_API bool register_host_memory(void* ptr, size_t bytes);

	CUDA_API void unregister_host_memory(void* ptr);

	CUDA_API void* create_cuda_stream();

	CUDA_API void destroy_cuda_stream(void* stream);

	CUDA_API void sync_cuda_stream(void* stream);

	CUDA_API bool upload_device_buffer_async(void* dst,
	                                         const void* src,
	                                         size_t bytes,
	                                         void* stream);

	CUDA_API bool download_device_buffer_async(void* dst,
	                                           const void* src,
	                                           size_t bytes,
	                                           void* stream);

	CUDA_API bool copy_device_buffer(void* dst, const void* src, size_t bytes, void* stream);

	CUDA_API bool allocate_transformer_weights(
	    GpuWeights* gpu,
	    size_t hidden_dim,
	    size_t feedforward_dimension,
	    size_t transformer_layer_count = axiom::TRANSFORMER_LAYER_COUNT,
	    uint32_t transformer_randomizer_seed = axiom::TRANSFORMER_RANDOMIZER_SEED,
	    bool allocate_optimizer_states = true);

	CUDA_API bool allocate_expert_weights(GpuWeights* gpu,
	                                      size_t hidden_dim,
	                                      size_t feedforward_dimension,
	                                      size_t num_experts);

	CUDA_API void free_expert_weights(GpuWeights* gpu);

#ifdef __cplusplus
}
#endif

#endif // MEMORY_ALLOCATION_CUH
