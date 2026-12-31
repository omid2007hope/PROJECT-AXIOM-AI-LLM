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

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#include <random>
#include <vector>

#include "caching_allocator.cuh"
#include "cuda_utils.cuh"
#include "memory_allocation.cuh"

__global__ static void float_to_bf16_array_kernel(const float* __restrict__ src,
                                                  __nv_bfloat16* __restrict__ dst,
                                                  size_t n)
{
	size_t i = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	if (i < n)
	{
		dst[i] = __float2bfloat16(src[i]);
	}
}

__global__ static void fill_scales_kernel(float* __restrict__ master_buffer,
                                          __nv_bfloat16* __restrict__ scale_buffer,
                                          size_t total_elements,
                                          float constant_value)
{
	size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		if (master_buffer)
		{
			master_buffer[idx] = constant_value;
		}
		scale_buffer[idx] = __float2bfloat16(constant_value);
	}
}

__device__ __forceinline__ float uniform_hash_value(uint64_t index, uint32_t seed, float bound)
{
	uint64_t state =
	    index + (static_cast<uint64_t>(seed) * 0x9E3779B97F4A7C15ULL) + 0xBF58476D1CE4E5B9ULL;
	state = (state ^ (state >> 30)) * 0xBF58476D1CE4E5B9ULL;
	state = (state ^ (state >> 27)) * 0x94D049BB133111EBULL;
	state = state ^ (state >> 31);
	const float unit = static_cast<float>(state >> 40) * (1.0f / 16777216.0f);
	return (unit * 2.0f - 1.0f) * bound;
}

__global__ static void fill_weights_kernel(float* __restrict__ master_buffer,
                                           __nv_bfloat16* __restrict__ weight_buffer,
                                           size_t total_elements,
                                           size_t zero_prefix,
                                           float bound,
                                           uint32_t seed)
{
	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	for (size_t idx = blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
	     idx < total_elements;
	     idx += stride)
	{
		const float value = (idx < zero_prefix) ? 0.0f : uniform_hash_value(idx, seed, bound);
		if (master_buffer)
		{
			master_buffer[idx] = value;
		}
		weight_buffer[idx] = __float2bfloat16(value);
	}
}

extern "C" CUDA_API void free_gpu(GpuPortion* gpu)
{
	if (!gpu)
		return;
	for (size_t i = 0; i < gpu->context_ptr; ++i)
	{
		if (gpu->d_context_window[i])
		{
			free_vram(gpu->d_context_window[i], gpu->stream[i]);
			gpu->d_context_window[i] = nullptr;
		}
		if (gpu->d_token_ids[i])
		{
			free_vram(gpu->d_token_ids[i], gpu->stream[i]);
			gpu->d_token_ids[i] = nullptr;
		}
		if (gpu->d_dx[i])
		{
			free_vram(gpu->d_dx[i], gpu->stream[i]);
			gpu->d_dx[i] = nullptr;
		}
		if (gpu->d_hidden_state[i])
		{
			free_vram(gpu->d_hidden_state[i], gpu->stream[i]);
			gpu->d_hidden_state[i] = nullptr;
		}
		if (gpu->d_loss_scalar[i])
		{
			free_vram(gpu->d_loss_scalar[i], gpu->stream[i]);
			gpu->d_loss_scalar[i] = nullptr;
		}
		if (gpu->h_pinned_loss[i])
		{
			cudaFreeHost(gpu->h_pinned_loss[i]);
			gpu->h_pinned_loss[i] = nullptr;
		}
	}
	gpu->context_elements = 0;
	gpu->token_count = 0;
	gpu->token_ids_active[0] = false;
	gpu->token_ids_active[1] = false;

	for (size_t i = 0; i < gpu->target_ptr; ++i)
	{
		if (gpu->d_target[i])
		{
			free_vram(gpu->d_target[i], gpu->stream[i]);
			gpu->d_target[i] = nullptr;
		}
	}
	gpu->target_elements = 0;

	for (size_t i = 0; i < gpu->context_ptr; ++i)
	{
		if (gpu->stream[i])
		{
			cudaError_t err = cudaStreamDestroy((cudaStream_t)gpu->stream[i]);
			if (err != cudaSuccess && err != cudaErrorCudartUnloading)
			{
				fprintf(stderr, "[CUDA] cudaStreamDestroy failed: %s\n", cudaGetErrorString(err));
			}
			gpu->stream[i] = nullptr;
		}
		if (gpu->compute_done[i])
		{
			cudaError_t err = cudaEventDestroy((cudaEvent_t)gpu->compute_done[i]);
			if (err != cudaSuccess && err != cudaErrorCudartUnloading)
			{
				fprintf(stderr, "[CUDA] cudaEventDestroy failed: %s\n", cudaGetErrorString(err));
			}
			gpu->compute_done[i] = nullptr;
		}
		if (gpu->loss_ready_event[i])
		{
			cudaError_t err = cudaEventDestroy((cudaEvent_t)gpu->loss_ready_event[i]);
			if (err != cudaSuccess && err != cudaErrorCudartUnloading)
			{
				fprintf(stderr, "[CUDA] cudaEventDestroy failed: %s\n", cudaGetErrorString(err));
			}
			gpu->loss_ready_event[i] = nullptr;
		}
		gpu->compute_done_recorded[i] = false;
	}
	gpu->is_allocated = false;
}

extern "C" CUDA_API void free_legacy_gpu_weights(GpuWeights* gpu)
{
	if (!gpu)
		return;
	if (gpu->d_weights)
	{
		cudaFree(gpu->d_weights);
		gpu->d_weights = nullptr;
	}
	if (gpu->d_bias)
	{
		cudaFree(gpu->d_bias);
		gpu->d_bias = nullptr;
	}
	if (gpu->d_weights_master)
	{
		cudaFree(gpu->d_weights_master);
		gpu->d_weights_master = nullptr;
	}
	if (gpu->d_bias_master)
	{
		cudaFree(gpu->d_bias_master);
		gpu->d_bias_master = nullptr;
	}
	if (gpu->d_weights_m)
	{
		free_vram(gpu->d_weights_m, 0);
		gpu->d_weights_m = nullptr;
	}
	if (gpu->d_weights_v)
	{
		free_vram(gpu->d_weights_v, 0);
		gpu->d_weights_v = nullptr;
	}
	if (gpu->d_bias_m)
	{
		free_vram(gpu->d_bias_m, 0);
		gpu->d_bias_m = nullptr;
	}
	if (gpu->d_bias_v)
	{
		free_vram(gpu->d_bias_v, 0);
		gpu->d_bias_v = nullptr;
	}
	gpu->weight_elements = 0;
	gpu->bias_elements = 0;
}

static void free_transformer_gradient_slots(GpuWeights* gpu)
{
	if (!gpu)
		return;
	void** grad_slots[] = {&gpu->query_gradient,
	                       &gpu->key_gradient,
	                       &gpu->value_gradient,
	                       &gpu->output_gradient,
	                       &gpu->gate_gradient,
	                       &gpu->up_gradient,
	                       &gpu->down_gradient,
	                       &gpu->attention_scale_gradient,
	                       &gpu->feedforward_scale_gradient};
	for (void** ptr : grad_slots)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	gpu->query_gradient_capacity = 0;
	gpu->key_gradient_capacity = 0;
	gpu->value_gradient_capacity = 0;
	gpu->output_gradient_capacity = 0;
	gpu->gate_gradient_capacity = 0;
	gpu->up_gradient_capacity = 0;
	gpu->down_gradient_capacity = 0;
	gpu->attention_scale_gradient_capacity = 0;
	gpu->feedforward_scale_gradient_capacity = 0;
}

extern "C" CUDA_API void free_gpu_weights(GpuWeights* gpu)
{
	if (!gpu)
		return;
	free_legacy_gpu_weights(gpu);

	// Free Transformer weights
	void** xform_weights[] = {&gpu->d_query_weights,
	                          &gpu->d_key_weights,
	                          &gpu->d_value_weights,
	                          &gpu->d_output_weights,
	                          &gpu->d_gate_weights,
	                          &gpu->d_up_weights,
	                          &gpu->d_down_weights,
	                          &gpu->d_query_master,
	                          &gpu->d_key_master,
	                          &gpu->d_value_master,
	                          &gpu->d_output_master,
	                          &gpu->d_gate_master,
	                          &gpu->d_up_master,
	                          &gpu->d_down_master,
	                          &gpu->d_query_m,
	                          &gpu->d_query_v,
	                          &gpu->d_key_m,
	                          &gpu->d_key_v,
	                          &gpu->d_value_m,
	                          &gpu->d_value_v,
	                          &gpu->d_output_m,
	                          &gpu->d_output_v,
	                          &gpu->d_gate_m,
	                          &gpu->d_gate_v,
	                          &gpu->d_up_m,
	                          &gpu->d_up_v,
	                          &gpu->d_down_m,
	                          &gpu->d_down_v,
	                          &gpu->attention_scale,
	                          &gpu->attention_scale_master,
	                          &gpu->attention_moment_first,
	                          &gpu->attention_moment_second,
	                          &gpu->feedforward_scale,
	                          &gpu->feedforward_scale_master,
	                          &gpu->feedforward_moment_first,
	                          &gpu->feedforward_moment_second};
	for (void** ptr : xform_weights)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	free_transformer_gradient_slots(gpu);

	free_expert_weights(gpu);

	gpu->transformer_dim = 0;
	gpu->transformer_ffn = 0;
	gpu->weight_elements = 0;
	gpu->bias_elements = 0;
	gpu->step_count = 0;
}

extern "C" CUDA_API void free_optimizer_states(GpuWeights* gpu)
{
	if (!gpu)
		return;
	void** opt_slots[] = {&gpu->d_query_master,
	                      &gpu->d_key_master,
	                      &gpu->d_value_master,
	                      &gpu->d_output_master,
	                      &gpu->d_gate_master,
	                      &gpu->d_up_master,
	                      &gpu->d_down_master,
	                      &gpu->d_query_m,
	                      &gpu->d_query_v,
	                      &gpu->d_key_m,
	                      &gpu->d_key_v,
	                      &gpu->d_value_m,
	                      &gpu->d_value_v,
	                      &gpu->d_output_m,
	                      &gpu->d_output_v,
	                      &gpu->d_gate_m,
	                      &gpu->d_gate_v,
	                      &gpu->d_up_m,
	                      &gpu->d_up_v,
	                      &gpu->d_down_m,
	                      &gpu->d_down_v,
	                      &gpu->attention_scale_master,
	                      &gpu->attention_moment_first,
	                      &gpu->attention_moment_second,
	                      &gpu->feedforward_scale_master,
	                      &gpu->feedforward_moment_first,
	                      &gpu->feedforward_moment_second,
	                      &gpu->d_router_master,
	                      &gpu->d_router_m,
	                      &gpu->d_router_v,
	                      &gpu->d_expert_gate_master,
	                      &gpu->d_expert_gate_m,
	                      &gpu->d_expert_gate_v,
	                      &gpu->d_expert_up_master,
	                      &gpu->d_expert_up_m,
	                      &gpu->d_expert_up_v,
	                      &gpu->d_expert_down_master,
	                      &gpu->d_expert_down_m,
	                      &gpu->d_expert_down_v,
	                      &gpu->router_gradient,
	                      &gpu->expert_gate_gradient,
	                      &gpu->expert_up_gradient,
	                      &gpu->expert_down_gradient};
	for (void** ptr : opt_slots)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	free_transformer_gradient_slots(gpu);
	gpu->router_gradient_capacity = 0;
	gpu->expert_gate_gradient_capacity = 0;
	gpu->expert_up_gradient_capacity = 0;
	gpu->expert_down_gradient_capacity = 0;
}

extern "C" CUDA_API void free_embedding_optimizer(GpuEmbeddings* gpu_emb)
{
	if (!gpu_emb)
		return;
	void** opt_slots[] = {&gpu_emb->d_table_master,
	                      &gpu_emb->d_m,
	                      &gpu_emb->d_v,
	                      &gpu_emb->final_scale_master,
	                      &gpu_emb->final_moment_first,
	                      &gpu_emb->final_moment_second,
	                      &gpu_emb->final_scale_gradient};
	for (void** ptr : opt_slots)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	gpu_emb->final_scale_gradient_capacity = 0;
}

static bool initialize_scale_vector(void** scale_bf16,
                                    void** scale_master,
                                    void** moment_first,
                                    void** moment_second,
                                    size_t elements,
                                    bool allocate_optimizer_states = true)
{
	auto release_partial = [&]()
	{
		void** slots[] = {scale_bf16, scale_master, moment_first, moment_second};
		for (void** ptr : slots)
		{
			if (*ptr)
			{
				cudaFree(*ptr);
				*ptr = nullptr;
			}
		}
	};
	release_partial();

	const size_t bf16_bytes = elements * sizeof(__nv_bfloat16);
	const size_t float_bytes = elements * sizeof(float);
	if (!CUDA_CHECK(cudaMalloc(scale_bf16, bf16_bytes)))
	{
		release_partial();
		return false;
	}
	if (allocate_optimizer_states)
	{
		if (!CUDA_CHECK(cudaMalloc(scale_master, float_bytes)) ||
		    !CUDA_CHECK(cudaMalloc(moment_first, float_bytes)) ||
		    !CUDA_CHECK(cudaMalloc(moment_second, float_bytes)) ||
		    !CUDA_CHECK(cudaMemset(*moment_first, 0, float_bytes)) ||
		    !CUDA_CHECK(cudaMemset(*moment_second, 0, float_bytes)))
		{
			release_partial();
			return false;
		}
	}

	constexpr int threads = 256;
	const int blocks = static_cast<int>((elements + threads - 1) / threads);
	cudaGetLastError();
	fill_scales_kernel<<<blocks, threads>>>(static_cast<float*>(*scale_master),
	                                        static_cast<__nv_bfloat16*>(*scale_bf16),
	                                        elements,
	                                        1.0f);
	if (!CUDA_CHECK(cudaGetLastError()))
	{
		release_partial();
		return false;
	}
	return true;
}

extern "C" CUDA_API bool allocate_gpu_embeddings(GpuEmbeddings* gpu_emb,
                                                 size_t vocab_size,
                                                 size_t embedding_dim,
                                                 bool allocate_optimizer_states)
{
	if (!gpu_emb || vocab_size == 0 || embedding_dim == 0)
		return false;

	// Free any previous allocations first before recording new dimensions
	free_gpu_embeddings(gpu_emb);

	gpu_emb->vocab_size = vocab_size;
	gpu_emb->embedding_dim = embedding_dim;
	size_t total_elements = vocab_size * embedding_dim;

	// 1. Allocate bf16 device table (fast Tensor Core / gather reads)
	if (!CUDA_CHECK(cudaMalloc(&gpu_emb->d_table, total_elements * sizeof(__nv_bfloat16))))
	{
		free_gpu_embeddings(gpu_emb);
		return false;
	}

	if (allocate_optimizer_states)
	{
		// 2. Allocate FP32 master table (high-precision accumulation)
		if (!CUDA_CHECK(cudaMalloc(&gpu_emb->d_table_master, total_elements * sizeof(float))))
		{
			free_gpu_embeddings(gpu_emb);
			return false;
		}

		// 3. Allocate AdamW moment buffers
		if (!CUDA_CHECK(cudaMalloc(&gpu_emb->d_m, total_elements * sizeof(float))) ||
		    !CUDA_CHECK(cudaMalloc(&gpu_emb->d_v, total_elements * sizeof(float))) ||
		    !CUDA_CHECK(cudaMemset(gpu_emb->d_m, 0, total_elements * sizeof(float))) ||
		    !CUDA_CHECK(cudaMemset(gpu_emb->d_v, 0, total_elements * sizeof(float))))
		{
			free_gpu_embeddings(gpu_emb);
			return false;
		}
	}

	// 4. Allocate learnable readout RMSNorm scale vector (initialized to 1.0f)
	if (!initialize_scale_vector(&gpu_emb->final_scale,
	                             &gpu_emb->final_scale_master,
	                             &gpu_emb->final_moment_first,
	                             &gpu_emb->final_moment_second,
	                             embedding_dim,
	                             allocate_optimizer_states))
	{
		free_gpu_embeddings(gpu_emb);
		return false;
	}

	// 5. Chaos initialization on GPU in [-1/sqrt(D), +1/sqrt(D)] with zero PAD row
	if (!randomize_embedding_table(gpu_emb, 1337U))
	{
		free_gpu_embeddings(gpu_emb);
		return false;
	}

	return true;
}

extern "C" CUDA_API bool randomize_embedding_table(GpuEmbeddings* embeddings, uint32_t seed)
{
	if (!embeddings || !embeddings->d_table || embeddings->vocab_size == 0 ||
	    embeddings->embedding_dim == 0)
	{
		return false;
	}

	const size_t total_elements = embeddings->vocab_size * embeddings->embedding_dim;
	const size_t float_bytes = total_elements * sizeof(float);
	if (embeddings->d_m && !CUDA_CHECK(cudaMemset(embeddings->d_m, 0, float_bytes)))
	{
		return false;
	}
	if (embeddings->d_v && !CUDA_CHECK(cudaMemset(embeddings->d_v, 0, float_bytes)))
	{
		return false;
	}

	if (embeddings->final_scale)
	{
		const size_t dim_bytes = embeddings->embedding_dim * sizeof(float);
		if (embeddings->final_moment_first &&
		    !CUDA_CHECK(cudaMemset(embeddings->final_moment_first, 0, dim_bytes)))
		{
			return false;
		}
		if (embeddings->final_moment_second &&
		    !CUDA_CHECK(cudaMemset(embeddings->final_moment_second, 0, dim_bytes)))
		{
			return false;
		}
		constexpr int scale_threads = 256;
		const int scale_blocks =
		    static_cast<int>((embeddings->embedding_dim + scale_threads - 1) / scale_threads);
		cudaGetLastError();
		fill_scales_kernel<<<scale_blocks, scale_threads>>>(
		    static_cast<float*>(embeddings->final_scale_master),
		    static_cast<__nv_bfloat16*>(embeddings->final_scale),
		    embeddings->embedding_dim,
		    1.0f);
		if (!CUDA_CHECK(cudaGetLastError()))
		{
			return false;
		}
	}

	const float bound = 1.0f / sqrtf(static_cast<float>(embeddings->embedding_dim));
	constexpr int threads = 256;
	const size_t raw_blocks = (total_elements + threads - 1) / threads;
	const int blocks = static_cast<int>(std::min<size_t>(raw_blocks, 4096U));
	cudaGetLastError();
	fill_weights_kernel<<<blocks, threads>>>(
	    static_cast<float*>(embeddings->d_table_master),
	    static_cast<__nv_bfloat16*>(embeddings->d_table),
	    total_elements,
	    embeddings->embedding_dim /* PAD row 0 */,
	    bound,
	    seed);
	return CUDA_CHECK(cudaGetLastError()) && CUDA_CHECK(cudaDeviceSynchronize());
}

extern "C" CUDA_API void free_gpu_embeddings(GpuEmbeddings* gpu_emb)
{
	if (!gpu_emb)
		return;
	void** emb_buffers[] = {&gpu_emb->d_table,
	                        &gpu_emb->d_table_master,
	                        &gpu_emb->d_m,
	                        &gpu_emb->d_v,
	                        &gpu_emb->final_scale,
	                        &gpu_emb->final_scale_master,
	                        &gpu_emb->final_moment_first,
	                        &gpu_emb->final_moment_second,
	                        &gpu_emb->final_scale_gradient};
	for (void** ptr : emb_buffers)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	gpu_emb->vocab_size = 0;
	gpu_emb->embedding_dim = 0;
	gpu_emb->active_vocab_size = 0;
	gpu_emb->final_scale_gradient_capacity = 0;
}

extern "C" CUDA_API bool upload_embeddings(const float* host_embeddings,
                                           GpuEmbeddings* gpu_embeddings,
                                           void* stream)
{
	if (!host_embeddings || !gpu_embeddings || !gpu_embeddings->d_table)
		return false;

	size_t total_elements = gpu_embeddings->vocab_size * gpu_embeddings->embedding_dim;
	if (total_elements == 0)
		return true;

	cudaStream_t cuda_stream = static_cast<cudaStream_t>(stream);
	if (!gpu_embeddings->d_table_master)
	{
		// Inference-only path: convert chunked FP32 -> BF16 on host and upload directly (zero master VRAM)
		constexpr size_t chunk_elems = 4ULL * 1024ULL * 1024ULL;
		std::vector<__nv_bfloat16> staging(std::min(total_elements, chunk_elems));
		__nv_bfloat16* dst_base = static_cast<__nv_bfloat16*>(gpu_embeddings->d_table);
		for (size_t offset = 0; offset < total_elements; offset += chunk_elems)
		{
			const size_t count = std::min(chunk_elems, total_elements - offset);
			for (size_t i = 0; i < count; ++i)
			{
				staging[i] = __float2bfloat16(host_embeddings[offset + i]);
			}
			if (!CUDA_CHECK(cudaMemcpy(dst_base + offset,
			                           staging.data(),
			                           count * sizeof(__nv_bfloat16),
			                           cudaMemcpyHostToDevice)))
			{
				return false;
			}
		}
		return true;
	}

	if (!CUDA_CHECK(cudaMemcpyAsync(gpu_embeddings->d_table_master,
	                                host_embeddings,
	                                total_elements * sizeof(float),
	                                cudaMemcpyHostToDevice,
	                                cuda_stream)))
	{
		return false;
	}

	int threads = 256;
	int blocks = static_cast<int>((total_elements + threads - 1) / threads);
	cudaGetLastError();
	float_to_bf16_array_kernel<<<blocks, threads, 0, cuda_stream>>>(
	    static_cast<const float*>(gpu_embeddings->d_table_master),
	    static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
	    total_elements);
	if (!CUDA_CHECK(cudaGetLastError()))
	{
		return false;
	}
	return CUDA_CHECK(cudaStreamSynchronize(cuda_stream));
}

extern "C" CUDA_API bool download_embeddings(float* host_embeddings,
                                             const GpuEmbeddings* gpu_embeddings)
{
	if (!host_embeddings || !gpu_embeddings || !gpu_embeddings->d_table_master)
		return false;

	size_t total_elements = gpu_embeddings->vocab_size * gpu_embeddings->embedding_dim;
	return CUDA_CHECK(cudaMemcpy(host_embeddings,
	                             gpu_embeddings->d_table_master,
	                             total_elements * sizeof(float),
	                             cudaMemcpyDeviceToHost));
}

static bool sync_scale_from_host(const float* host_scale,
                                 void* scale_master,
                                 void* scale_bf16,
                                 size_t elements)
{
	if (!host_scale || !scale_bf16 || elements == 0)
		return false;
	if (!scale_master)
	{
		std::vector<__nv_bfloat16> host_bf16(elements);
		for (size_t i = 0; i < elements; ++i)
		{
			host_bf16[i] = __float2bfloat16(host_scale[i]);
		}
		return CUDA_CHECK(cudaMemcpy(
		    scale_bf16, host_bf16.data(), elements * sizeof(__nv_bfloat16), cudaMemcpyHostToDevice));
	}
	if (!CUDA_CHECK(
	        cudaMemcpy(scale_master, host_scale, elements * sizeof(float), cudaMemcpyHostToDevice)))
	{
		return false;
	}
	constexpr int threads = 256;
	const int blocks = static_cast<int>((elements + threads - 1) / threads);
	float_to_bf16_array_kernel<<<blocks, threads>>>(
	    static_cast<const float*>(scale_master), static_cast<__nv_bfloat16*>(scale_bf16), elements);
	return CUDA_CHECK(cudaGetLastError());
}

extern "C" CUDA_API bool upload_norm_scales(const float* attention_scale,
                                            const float* feedforward_scale,
                                            GpuWeights* gpu,
                                            size_t hidden_dim)
{
	if (!gpu || hidden_dim == 0 || gpu->transformer_dim != hidden_dim)
		return false;
	if (attention_scale &&
	    !sync_scale_from_host(
	        attention_scale, gpu->attention_scale_master, gpu->attention_scale, hidden_dim))
	{
		return false;
	}
	if (feedforward_scale &&
	    !sync_scale_from_host(
	        feedforward_scale, gpu->feedforward_scale_master, gpu->feedforward_scale, hidden_dim))
	{
		return false;
	}
	return CUDA_CHECK(cudaDeviceSynchronize());
}

extern "C" CUDA_API bool download_norm_scales(float* attention_scale,
                                              float* feedforward_scale,
                                              const GpuWeights* gpu,
                                              size_t hidden_dim)
{
	if (!gpu || hidden_dim == 0 || gpu->transformer_dim != hidden_dim)
		return false;
	if (!CUDA_CHECK(cudaDeviceSynchronize()))
		return false;
	const size_t bytes = hidden_dim * sizeof(float);
	if (attention_scale && gpu->attention_scale_master &&
	    !CUDA_CHECK(cudaMemcpy(
	        attention_scale, gpu->attention_scale_master, bytes, cudaMemcpyDeviceToHost)))
	{
		return false;
	}
	if (feedforward_scale && gpu->feedforward_scale_master &&
	    !CUDA_CHECK(cudaMemcpy(
	        feedforward_scale, gpu->feedforward_scale_master, bytes, cudaMemcpyDeviceToHost)))
	{
		return false;
	}
	return true;
}

extern "C" CUDA_API bool upload_final_scale(const float* final_scale, GpuEmbeddings* gpu_emb)
{
	if (!final_scale || !gpu_emb || gpu_emb->embedding_dim == 0)
		return false;
	if (!gpu_emb->final_scale)
	{
		const bool alloc_opt = (gpu_emb->d_table_master != nullptr);
		if (!initialize_scale_vector(&gpu_emb->final_scale,
		                             &gpu_emb->final_scale_master,
		                             &gpu_emb->final_moment_first,
		                             &gpu_emb->final_moment_second,
		                             gpu_emb->embedding_dim,
		                             alloc_opt))
		{
			return false;
		}
	}
	return sync_scale_from_host(final_scale,
	                            gpu_emb->final_scale_master,
	                            gpu_emb->final_scale,
	                            gpu_emb->embedding_dim) &&
	       CUDA_CHECK(cudaDeviceSynchronize());
}

extern "C" CUDA_API bool download_final_scale(float* final_scale, const GpuEmbeddings* gpu_emb)
{
	if (!final_scale || !gpu_emb || !gpu_emb->final_scale_master || gpu_emb->embedding_dim == 0)
		return false;
	if (!CUDA_CHECK(cudaDeviceSynchronize()))
		return false;
	return CUDA_CHECK(cudaMemcpy(final_scale,
	                             gpu_emb->final_scale_master,
	                             gpu_emb->embedding_dim * sizeof(float),
	                             cudaMemcpyDeviceToHost));
}

extern "C" CUDA_API void free_gpu_activations(GpuActivations* gpu)
{
	if (!gpu)
		return;

	if (gpu->d_output)
	{
		free_vram(gpu->d_output, 0);
		gpu->d_output = nullptr;
	}

	if (gpu->d_loss)
	{
		free_vram(gpu->d_loss, 0);
		gpu->d_loss = nullptr;
	}

	if (gpu->d_inv_rms)
	{
		free_vram(gpu->d_inv_rms, 0);
		gpu->d_inv_rms = nullptr;
	}

	if (gpu->d_probs)
	{
		free_vram(gpu->d_probs, 0);
		gpu->d_probs = nullptr;
	}

	if (gpu->d_pred_id)
	{
		free_vram(gpu->d_pred_id, 0);
		gpu->d_pred_id = nullptr;
	}

	if (gpu->d_dz)
	{
		free_vram(gpu->d_dz, 0);
		gpu->d_dz = nullptr;
	}

	if (gpu->h_pinned_loss)
	{
		pinned_free(gpu->h_pinned_loss);
		gpu->h_pinned_loss = nullptr;
	}

	if (gpu->loss_event)
	{
		cudaEventDestroy((cudaEvent_t)gpu->loss_event);
		gpu->loss_event = nullptr;
	}

	// Free Transformer intermediate activations
	void** xform_acts[] = {&gpu->d_query,
	                       &gpu->d_key,
	                       &gpu->d_value,
	                       &gpu->d_attention_output,
	                       &gpu->d_intermediate_gate,
	                       &gpu->d_intermediate_up,
	                       &gpu->d_intermediate_swiglu,
	                       &gpu->d_ffn_output,
	                       &gpu->d_residual_mid,
	                       &gpu->d_residual_out,
	                       &gpu->d_normalized_attention,
	                       &gpu->d_normalized_feedforward,
	                       &gpu->d_attention_scale,
	                       &gpu->d_feedforward_scale,
	                       &gpu->d_router_logits,
	                       &gpu->d_expert_first,
	                       &gpu->d_expert_second,
	                       &gpu->d_weight_first,
	                       &gpu->d_weight_second,
	                       &gpu->d_expert_histogram};

	for (void** ptr : xform_acts)
	{
		if (*ptr)
		{
			free_vram(*ptr, 0);
			*ptr = nullptr;
		}
	}

	gpu->loss_pending = false;
	gpu->output_elements = 0;
	gpu->norm_scale_capacity = 0;
	gpu->vocab_elements = 0;
	gpu->xform_seq_elements = 0;
	gpu->xform_ffn_elements = 0;
	gpu->expert_sequence_capacity = 0;
	gpu->expert_count_capacity = 0;

	void** persistent_scratch[] = {&gpu->d_seq_logits,
	                               &gpu->d_dh_bf16,
	                               &gpu->d_grad_table,
	                               &gpu->d_bwd_scratch,
	                               &gpu->gradient_norm_squared};

	for (void** ptr : persistent_scratch)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}

	gpu->logits_capacity = 0;
	gpu->dh_capacity = 0;
	gpu->grad_table_capacity = 0;
	gpu->bwd_scratch_bytes = 0;
}

extern "C" CUDA_API void* pinned_alloc(size_t bytes)
{
	void* ptr = nullptr;
	cudaError_t err = cudaHostAlloc(&ptr, bytes, cudaHostAllocWriteCombined);
	if (err != cudaSuccess)
	{
		fprintf(
		    stderr, "[CUDA] pinned_alloc failed (%zu bytes): %s\n", bytes, cudaGetErrorString(err));
		return nullptr;
	}
	return ptr;
}

extern "C" CUDA_API void* allocate_readback_memory(size_t bytes)
{
	void* ptr = nullptr;
	cudaError_t err = cudaHostAlloc(&ptr, bytes, cudaHostAllocPortable);
	if (err != cudaSuccess)
	{
		fprintf(stderr,
		        "[CUDA] allocate_readback_memory failed (%zu bytes): %s\n",
		        bytes,
		        cudaGetErrorString(err));
		return nullptr;
	}
	return ptr;
}

extern "C" CUDA_API void pinned_free(void* ptr)
{
	if (ptr)
	{
		cudaError_t err = cudaFreeHost(ptr);
		if (err != cudaSuccess && err != cudaErrorCudartUnloading)
		{
			fprintf(stderr, "[CUDA] cudaFreeHost failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" CUDA_API void* allocate_device_memory(size_t bytes)
{
	void* ptr = nullptr;
	cudaError_t err = cudaMalloc(&ptr, bytes);
	if (err == cudaSuccess)
	{
		return ptr;
	}
	cudaGetLastError();
	size_t free_bytes = 0;
	size_t total_bytes = 0;
	if (cudaMemGetInfo(&free_bytes, &total_bytes) != cudaSuccess)
	{
		cudaGetLastError();
		free_bytes = 0;
		total_bytes = 0;
	}
	fprintf(stderr,
	        "[CUDA] OOM: cudaMalloc failed requesting %zu bytes (%zu MiB); "
	        "available=%zu bytes (%zu MiB), total=%zu bytes (%zu MiB): %s\n",
	        bytes,
	        bytes >> 20,
	        free_bytes,
	        free_bytes >> 20,
	        total_bytes,
	        total_bytes >> 20,
	        cudaGetErrorString(err));
	return nullptr;
}

extern "C" CUDA_API void free_device_memory(void* ptr)
{
	if (ptr)
	{
		cudaError_t err = cudaFree(ptr);
		if (err != cudaSuccess && err != cudaErrorCudartUnloading)
		{
			fprintf(stderr, "[CUDA] cudaFree failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" CUDA_API bool upload_device_buffer(void* dst, const void* src, size_t bytes)
{
	if (!dst || !src || bytes == 0)
		return false;
	return CUDA_CHECK(cudaMemcpy(dst, src, bytes, cudaMemcpyHostToDevice));
}

extern "C" CUDA_API bool download_device_buffer(void* dst, const void* src, size_t bytes)
{
	if (!dst || !src || bytes == 0)
		return false;
	return CUDA_CHECK(cudaMemcpy(dst, src, bytes, cudaMemcpyDeviceToHost));
}

extern "C" CUDA_API bool register_host_memory(void* ptr, size_t bytes)
{
	if (!ptr || bytes == 0)
		return false;
	return CUDA_CHECK(cudaHostRegister(ptr, bytes, cudaHostRegisterReadOnly));
}

extern "C" CUDA_API void unregister_host_memory(void* ptr)
{
	if (ptr)
		cudaHostUnregister(ptr);
}

extern "C" CUDA_API void* create_cuda_stream()
{
	cudaStream_t stream = nullptr;
	if (cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking) == cudaSuccess)
	{
		return stream;
	}
	return nullptr;
}

extern "C" CUDA_API void destroy_cuda_stream(void* stream)
{
	if (stream)
	{
		cudaError_t err = cudaStreamDestroy(static_cast<cudaStream_t>(stream));
		if (err != cudaSuccess && err != cudaErrorCudartUnloading)
		{
			fprintf(stderr, "[CUDA] cudaStreamDestroy failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" CUDA_API void sync_cuda_stream(void* stream)
{
	CUDA_CHECK(cudaStreamSynchronize(static_cast<cudaStream_t>(stream)));
}

extern "C" CUDA_API bool upload_device_buffer_async(void* dst,
                                                    const void* src,
                                                    size_t bytes,
                                                    void* stream)
{
	if (!dst || !src || bytes == 0)
		return false;
	return CUDA_CHECK(cudaMemcpyAsync(
	    dst, src, bytes, cudaMemcpyHostToDevice, static_cast<cudaStream_t>(stream)));
}

extern "C" CUDA_API bool download_device_buffer_async(void* dst,
                                                      const void* src,
                                                      size_t bytes,
                                                      void* stream)
{
	if (!dst || !src || bytes == 0)
		return false;
	return CUDA_CHECK(cudaMemcpyAsync(
	    dst, src, bytes, cudaMemcpyDeviceToHost, static_cast<cudaStream_t>(stream)));
}

extern "C" CUDA_API bool copy_device_buffer(void* dst, const void* src, size_t bytes, void* stream)
{
	if (!dst || !src || bytes == 0)
		return false;
	return CUDA_CHECK(cudaMemcpyAsync(
	    dst, src, bytes, cudaMemcpyDeviceToDevice, static_cast<cudaStream_t>(stream)));
}

static bool init_weight_matrix(void** d_w,
                               void** d_master,
                               void** d_m,
                               void** d_v,
                               size_t elements,
                               float bound,
                               uint32_t seed,
                               bool allocate_optimizer_states = true)
{
	auto release_partial = [&]()
	{
		if (*d_w)
		{
			cudaFree(*d_w);
			*d_w = nullptr;
		}
		if (*d_master)
		{
			cudaFree(*d_master);
			*d_master = nullptr;
		}
		if (*d_m)
		{
			cudaFree(*d_m);
			*d_m = nullptr;
		}
		if (*d_v)
		{
			cudaFree(*d_v);
			*d_v = nullptr;
		}
	};
	release_partial();

	const size_t bf16_bytes = elements * sizeof(__nv_bfloat16);
	const size_t float_bytes = elements * sizeof(float);
	if (!CUDA_CHECK(cudaMalloc(d_w, bf16_bytes)))
	{
		release_partial();
		return false;
	}
	if (allocate_optimizer_states)
	{
		if (!CUDA_CHECK(cudaMalloc(d_master, float_bytes)) ||
		    !CUDA_CHECK(cudaMalloc(d_m, float_bytes)) || !CUDA_CHECK(cudaMalloc(d_v, float_bytes)) ||
		    !CUDA_CHECK(cudaMemset(*d_m, 0, float_bytes)) ||
		    !CUDA_CHECK(cudaMemset(*d_v, 0, float_bytes)))
		{
			release_partial();
			return false;
		}
	}

	constexpr int threads = 256;
	const size_t raw_blocks = (elements + threads - 1) / threads;
	const int blocks = static_cast<int>(std::min<size_t>(raw_blocks, 4096U));
	cudaGetLastError();
	fill_weights_kernel<<<blocks, threads>>>(static_cast<float*>(*d_master),
	                                         static_cast<__nv_bfloat16*>(*d_w),
	                                         elements,
	                                         0U,
	                                         bound,
	                                         seed);
	if (!CUDA_CHECK(cudaGetLastError()))
	{
		release_partial();
		return false;
	}
	return true;
}

extern "C" CUDA_API bool allocate_transformer_weights(GpuWeights* gpu,
                                                      size_t hidden_dim,
                                                      size_t feedforward_dimension,
                                                      size_t transformer_layer_count,
                                                      uint32_t transformer_randomizer_seed,
                                                      bool allocate_optimizer_states)
{
	if (!gpu || hidden_dim == 0 || feedforward_dimension == 0 ||
	    transformer_layer_count == 0 || transformer_randomizer_seed == 0)
		return false;

	free_transformer_gradient_slots(gpu);
	gpu->transformer_dim = hidden_dim;
	gpu->transformer_ffn = feedforward_dimension;

	float residual_scale = (transformer_layer_count > 1)
	                           ? (1.0f / sqrtf(2.0f * static_cast<float>(transformer_layer_count)))
	                           : 1.0f;

	float bound = 1.0f / sqrtf(static_cast<float>(hidden_dim));
	float output_bound = bound * residual_scale;
	float down_bound =
	    (1.0f / sqrtf(static_cast<float>(feedforward_dimension))) * residual_scale;

	const size_t dd_elems = hidden_dim * hidden_dim;
	const size_t df_elems = hidden_dim * feedforward_dimension;
	const uint32_t base_seed = transformer_randomizer_seed * 17U;

	bool ok = init_weight_matrix(&gpu->d_query_weights,
	                             &gpu->d_query_master,
	                             &gpu->d_query_m,
	                             &gpu->d_query_v,
	                             dd_elems,
	                             bound,
	                             base_seed + 1U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_key_weights,
	                             &gpu->d_key_master,
	                             &gpu->d_key_m,
	                             &gpu->d_key_v,
	                             dd_elems,
	                             bound,
	                             base_seed + 2U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_value_weights,
	                             &gpu->d_value_master,
	                             &gpu->d_value_m,
	                             &gpu->d_value_v,
	                             dd_elems,
	                             bound,
	                             base_seed + 3U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_output_weights,
	                             &gpu->d_output_master,
	                             &gpu->d_output_m,
	                             &gpu->d_output_v,
	                             dd_elems,
	                             output_bound,
	                             base_seed + 4U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_gate_weights,
	                             &gpu->d_gate_master,
	                             &gpu->d_gate_m,
	                             &gpu->d_gate_v,
	                             df_elems,
	                             bound,
	                             base_seed + 5U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_up_weights,
	                             &gpu->d_up_master,
	                             &gpu->d_up_m,
	                             &gpu->d_up_v,
	                             df_elems,
	                             bound,
	                             base_seed + 6U,
	                             allocate_optimizer_states) &&
	          init_weight_matrix(&gpu->d_down_weights,
	                             &gpu->d_down_master,
	                             &gpu->d_down_m,
	                             &gpu->d_down_v,
	                             df_elems,
	                             down_bound,
	                             base_seed + 7U,
	                             allocate_optimizer_states) &&
	          initialize_scale_vector(&gpu->attention_scale,
	                                  &gpu->attention_scale_master,
	                                  &gpu->attention_moment_first,
	                                  &gpu->attention_moment_second,
	                                  hidden_dim,
	                                  allocate_optimizer_states) &&
	          initialize_scale_vector(&gpu->feedforward_scale,
	                                  &gpu->feedforward_scale_master,
	                                  &gpu->feedforward_moment_first,
	                                  &gpu->feedforward_moment_second,
	                                  hidden_dim,
	                                  allocate_optimizer_states);

	if (!ok || !CUDA_CHECK(cudaDeviceSynchronize()))
	{
		void** xform_weights[] = {&gpu->d_query_weights,
		                          &gpu->d_key_weights,
		                          &gpu->d_value_weights,
		                          &gpu->d_output_weights,
		                          &gpu->d_gate_weights,
		                          &gpu->d_up_weights,
		                          &gpu->d_down_weights,
		                          &gpu->d_query_master,
		                          &gpu->d_key_master,
		                          &gpu->d_value_master,
		                          &gpu->d_output_master,
		                          &gpu->d_gate_master,
		                          &gpu->d_up_master,
		                          &gpu->d_down_master,
		                          &gpu->d_query_m,
		                          &gpu->d_query_v,
		                          &gpu->d_key_m,
		                          &gpu->d_key_v,
		                          &gpu->d_value_m,
		                          &gpu->d_value_v,
		                          &gpu->d_output_m,
		                          &gpu->d_output_v,
		                          &gpu->d_gate_m,
		                          &gpu->d_gate_v,
		                          &gpu->d_up_m,
		                          &gpu->d_up_v,
		                          &gpu->d_down_m,
		                          &gpu->d_down_v,
		                          &gpu->attention_scale,
		                          &gpu->attention_scale_master,
		                          &gpu->attention_moment_first,
		                          &gpu->attention_moment_second,
		                          &gpu->feedforward_scale,
		                          &gpu->feedforward_scale_master,
		                          &gpu->feedforward_moment_first,
		                          &gpu->feedforward_moment_second};
		for (void** ptr : xform_weights)
		{
			if (*ptr)
			{
				cudaFree(*ptr);
				*ptr = nullptr;
			}
		}
		free_transformer_gradient_slots(gpu);
		gpu->transformer_dim = 0;
		gpu->transformer_ffn = 0;
		return false;
	}
	return true;
}

extern "C" CUDA_API bool allocate_expert_weights(GpuWeights* gpu,
                                                 size_t hidden_dim,
                                                 size_t feedforward_dimension,
                                                 size_t num_experts)
{
	if (!gpu || hidden_dim == 0 || feedforward_dimension == 0 || num_experts == 0)
		return false;

	free_expert_weights(gpu);
	gpu->enable_moe = true;
	gpu->expert_count = num_experts;
	gpu->transformer_dim = hidden_dim;
	gpu->transformer_ffn = feedforward_dimension;

	size_t router_elements = hidden_dim * num_experts;
	size_t ffn_expert_elements = num_experts * hidden_dim * feedforward_dimension;

	float bound = 1.0f / sqrtf(static_cast<float>(hidden_dim));

	bool ok = init_weight_matrix(&gpu->d_router_weights,
	                             &gpu->d_router_master,
	                             &gpu->d_router_m,
	                             &gpu->d_router_v,
	                             router_elements,
	                             bound,
	                             1337U) &&
	          init_weight_matrix(&gpu->d_expert_gate,
	                             &gpu->d_expert_gate_master,
	                             &gpu->d_expert_gate_m,
	                             &gpu->d_expert_gate_v,
	                             ffn_expert_elements,
	                             bound,
	                             1338U) &&
	          init_weight_matrix(&gpu->d_expert_up,
	                             &gpu->d_expert_up_master,
	                             &gpu->d_expert_up_m,
	                             &gpu->d_expert_up_v,
	                             ffn_expert_elements,
	                             bound,
	                             1339U) &&
	          init_weight_matrix(&gpu->d_expert_down,
	                             &gpu->d_expert_down_master,
	                             &gpu->d_expert_down_m,
	                             &gpu->d_expert_down_v,
	                             ffn_expert_elements,
	                             bound,
	                             1340U);

	if (!ok || !CUDA_CHECK(cudaDeviceSynchronize()))
	{
		free_expert_weights(gpu);
		return false;
	}
	return true;
}

extern "C" CUDA_API void free_expert_weights(GpuWeights* gpu)
{
	if (!gpu)
		return;

	void** moe_weights[] = {
	    &gpu->d_router_weights,   &gpu->d_router_master,      &gpu->d_router_m,
	    &gpu->d_router_v,         &gpu->d_expert_gate,        &gpu->d_expert_gate_master,
	    &gpu->d_expert_gate_m,    &gpu->d_expert_gate_v,      &gpu->d_expert_up,
	    &gpu->d_expert_up_master, &gpu->d_expert_up_m,        &gpu->d_expert_up_v,
	    &gpu->d_expert_down,      &gpu->d_expert_down_master, &gpu->d_expert_down_m,
	    &gpu->d_expert_down_v,    &gpu->router_gradient,      &gpu->expert_gate_gradient,
	    &gpu->expert_up_gradient, &gpu->expert_down_gradient};
	for (void** ptr : moe_weights)
	{
		if (*ptr)
		{
			cudaFree(*ptr);
			*ptr = nullptr;
		}
	}
	gpu->enable_moe = false;
	gpu->expert_count = 0;
	gpu->router_gradient_capacity = 0;
	gpu->expert_gate_gradient_capacity = 0;
	gpu->expert_up_gradient_capacity = 0;
	gpu->expert_down_gradient_capacity = 0;
}
