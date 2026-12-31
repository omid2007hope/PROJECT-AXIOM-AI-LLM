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

#include <cmath>
#include <cstdint>
#include <cuda_bf16.h>
#include <cuda_runtime.h>

#include "../util/cuda_utils.cuh"
#include "paged_gqa.cuh"

// Write one token's K/V heads into paged cache via d_block_table[token_pos / KV_PAGE_BLOCK_SIZE].
//   d_k, d_v           -> input K/V vectors (launch_append_paged_kv)
//   d_k_cache, d_v_cache -> paged K/V pool buffers
//   d_block_table      -> logical-to-physical page table
//   token_pos          -> sequence position
//   num_kv_heads       -> KV head count (gridDim.x)
//   head_dim           -> width per head (blockDim.x)
__global__ void append_paged_kv_kernel(const __nv_bfloat16* __restrict__ d_k,
                                       const __nv_bfloat16* __restrict__ d_v,
                                       __nv_bfloat16* __restrict__ d_k_cache,
                                       __nv_bfloat16* __restrict__ d_v_cache,
                                       const int32_t* __restrict__ d_block_table,
                                       int token_pos,
                                       int num_kv_heads,
                                       int head_dim)
{
	int kv_head = blockIdx.x;
	int d = threadIdx.x;
	if (kv_head >= num_kv_heads || d >= head_dim)
		return;

	int logical_block = token_pos / KV_PAGE_BLOCK_SIZE;
	int block_offset = token_pos % KV_PAGE_BLOCK_SIZE;
	int physical_block = d_block_table[logical_block];

	size_t cache_idx =
	    ((static_cast<size_t>(physical_block) * KV_PAGE_BLOCK_SIZE + block_offset) * num_kv_heads +
	     kv_head) *
	        head_dim +
	    d;
	size_t src_idx = static_cast<size_t>(kv_head) * head_dim + d;

	d_k_cache[cache_idx] = d_k[src_idx];
	d_v_cache[cache_idx] = d_v[src_idx];
}

// Single-token paged GQA decode attention (4 warps/head, online softmax merged in smem, head_dim <= 256).
//   d_q                -> single-token query (launch_paged_gqa_decode)
//   d_k_cache, d_v_cache -> paged K/V pool buffers
//   d_block_table      -> logical-to-physical page table
//   d_attn_out         -> output [num_q_heads * head_dim]
//   seq_len            -> valid context length
//   num_q_heads        -> query head count (gridDim.x)
//   num_kv_heads       -> KV head count
//   head_dim           -> width per head (<= 256)
//   scale              -> 1/sqrt(head_dim)
__global__ void paged_gqa_decode_kernel(const __nv_bfloat16* __restrict__ d_q,
                                        const __nv_bfloat16* __restrict__ d_k_cache,
                                        const __nv_bfloat16* __restrict__ d_v_cache,
                                        const int32_t* __restrict__ d_block_table,
                                        __nv_bfloat16* __restrict__ d_attn_out,
                                        int seq_len,
                                        int num_q_heads,
                                        int num_kv_heads,
                                        int head_dim,
                                        float scale)
{
	if (seq_len <= 0 || head_dim <= 0 || head_dim > 256)
		return;

	constexpr int warps_per_block = 4;
	__shared__ float shared_query[256];
	__shared__ float shared_warp_max[warps_per_block];
	__shared__ float shared_warp_sum[warps_per_block];
	__shared__ float shared_warp_out[warps_per_block][256];

	const int q_head = blockIdx.x;
	const int tid = threadIdx.x;
	const int warp_id = tid >> 5;
	const int lane = tid & 31;
	const int gqa_ratio = num_q_heads / num_kv_heads;
	const int kv_head = q_head / gqa_ratio;

	const __nv_bfloat16* q_vec = d_q + static_cast<size_t>(q_head) * head_dim;
	for (int d = tid; d < head_dim; d += blockDim.x)
	{
		shared_query[d] = __bfloat162float(q_vec[d]);
	}
	__syncthreads();

	float acc[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
	float warp_max = -1e30f;
	float warp_sum = 0.0f;
	const int num_chunks = (head_dim + 31) >> 5;

	for (int t = warp_id; t < seq_len; t += warps_per_block)
	{
		const int phys_block = d_block_table[t / KV_PAGE_BLOCK_SIZE];
		const int offset = t % KV_PAGE_BLOCK_SIZE;
		const size_t kv_base =
		    ((static_cast<size_t>(phys_block) * KV_PAGE_BLOCK_SIZE + offset) * num_kv_heads +
		     kv_head) *
		    head_dim;
		const __nv_bfloat16* k_vec = d_k_cache + kv_base;
		const __nv_bfloat16* v_vec = d_v_cache + kv_base;

		float dot = 0.0f;
		for (int c = 0; c < num_chunks; ++c)
		{
			const int d = c * 32 + lane;
			if (d < head_dim)
			{
				dot += shared_query[d] * __bfloat162float(k_vec[d]);
			}
		}
#pragma unroll
		for (int sh = 16; sh > 0; sh >>= 1)
		{
			dot += __shfl_xor_sync(0xffffffff, dot, sh);
		}

		const float score = dot * scale;
		const float new_max = fmaxf(warp_max, score);
		const float exp_prev = (warp_sum > 0.0f) ? expf(warp_max - new_max) : 0.0f;
		const float exp_curr = expf(score - new_max);
		warp_sum = warp_sum * exp_prev + exp_curr;
		warp_max = new_max;

		for (int c = 0; c < num_chunks; ++c)
		{
			const int d = c * 32 + lane;
			if (d < head_dim)
			{
				acc[c] = acc[c] * exp_prev + exp_curr * __bfloat162float(v_vec[d]);
			}
		}
	}

	if (lane == 0)
	{
		shared_warp_max[warp_id] = warp_max;
		shared_warp_sum[warp_id] = warp_sum;
	}
	for (int c = 0; c < num_chunks; ++c)
	{
		const int d = c * 32 + lane;
		if (d < head_dim)
		{
			shared_warp_out[warp_id][d] = acc[c];
		}
	}
	__syncthreads();

	for (int d = tid; d < head_dim; d += blockDim.x)
	{
		float global_max = -1e30f;
#pragma unroll
		for (int w = 0; w < warps_per_block; ++w)
		{
			if (shared_warp_sum[w] > 0.0f && shared_warp_max[w] > global_max)
			{
				global_max = shared_warp_max[w];
			}
		}
		float total_sum = 0.0f;
		float merged = 0.0f;
#pragma unroll
		for (int w = 0; w < warps_per_block; ++w)
		{
			if (shared_warp_sum[w] > 0.0f)
			{
				const float factor = expf(shared_warp_max[w] - global_max);
				total_sum += shared_warp_sum[w] * factor;
				merged += shared_warp_out[w][d] * factor;
			}
		}
		d_attn_out[static_cast<size_t>(q_head) * head_dim + d] =
		    __float2bfloat16(merged / (total_sum + 1e-8f));
	}
}

// Causal paged MHA over block_table with online softmax (head_dim <= 64, 1 thread per query-head pair).
//   query                    -> query [query_length * hidden_dimension] (paged_causal_attention)
//   key_blocks, value_blocks -> cache->d_{key,value}_blocks
//   block_table              -> d_block_table
//   output                   -> output [query_length * hidden_dimension]
//   query_length             -> number of query tokens
//   context_length           -> total cached KV tokens
//   block_size               -> cache->block_size
//   hidden_dimension         -> hidden_dim
//   num_heads                -> head count
//   head_dimension           -> hidden_dim / num_heads (<= 64)
//   scale                    -> 1.0f / sqrtf(head_dim)
__global__ static void paged_causal_attention_kernel(const __nv_bfloat16* __restrict__ query,
                                                     const __nv_bfloat16* __restrict__ key_blocks,
                                                     const __nv_bfloat16* __restrict__ value_blocks,
                                                     const int* __restrict__ block_table,
                                                     __nv_bfloat16* __restrict__ output,
                                                     size_t query_length,
                                                     size_t context_length,
                                                     size_t block_size,
                                                     size_t hidden_dimension,
                                                     size_t num_heads,
                                                     size_t head_dimension,
                                                     float scale)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	size_t total_queries = query_length * num_heads;
	if (idx >= total_queries || context_length == 0)
		return;

	size_t q_idx = idx / num_heads;
	size_t h = idx % num_heads;
	size_t head_offset = h * head_dimension;

	const __nv_bfloat16* q_vec = query + q_idx * hidden_dimension + head_offset;
	size_t prefix_offset = (context_length > query_length) ? (context_length - query_length) : 0;
	size_t max_attend_j = prefix_offset + q_idx;
	if (max_attend_j >= context_length)
	{
		max_attend_j = context_length - 1;
	}

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	float accumulator[64] = {0.0f};

	for (size_t j = 0; j <= max_attend_j; ++j)
	{
		size_t logical_block = j / block_size;
		int physical_block = block_table[logical_block];
		if (physical_block < 0)
			continue;
		size_t token_offset = j % block_size;

		size_t block_stride = physical_block * (block_size * hidden_dimension) +
		                      token_offset * hidden_dimension + head_offset;
		const __nv_bfloat16* k_vec = key_blocks + block_stride;

		float dot = 0.0f;
		for (size_t d = 0; d < head_dimension && d < 64; ++d)
		{
			dot += __bfloat162float(q_vec[d]) * __bfloat162float(k_vec[d]);
		}
		float score = dot * scale;

		float new_max = fmaxf(max_score, score);
		float exp_prev = expf(max_score - new_max);
		float exp_curr = expf(score - new_max);

		sum_exp = sum_exp * exp_prev + exp_curr;
		max_score = new_max;

		const __nv_bfloat16* v_vec = value_blocks + block_stride;
		for (size_t d = 0; d < head_dimension && d < 64; ++d)
		{
			accumulator[d] = accumulator[d] * exp_prev + exp_curr * __bfloat162float(v_vec[d]);
		}
	}

	float inv_sum = 1.0f / (sum_exp > 1e-12f ? sum_exp : 1.0f);
	__nv_bfloat16* out_vec = output + q_idx * hidden_dimension + head_offset;
	for (size_t d = 0; d < head_dimension && d < 64; ++d)
	{
		float val = accumulator[d] * inv_sum;
		out_vec[d] = __float2bfloat16(val);
	}
}

// Launch append_paged_kv_kernel with grid=num_kv_heads, block=head_dim.
//   d_k, d_v             -> input K/V vectors
//   d_k_cache, d_v_cache -> paged K/V pool buffers
//   d_block_table        -> logical-to-physical page table
//   token_pos            -> sequence position
//   num_kv_heads         -> KV head count
//   head_dim             -> width per head
//   stream               -> CUDA stream
extern "C" CUDA_API void launch_append_paged_kv(const void* d_k,
                                                const void* d_v,
                                                void* d_k_cache,
                                                void* d_v_cache,
                                                const int32_t* d_block_table,
                                                int token_pos,
                                                int num_kv_heads,
                                                int head_dim,
                                                void* stream)
{
	append_paged_kv_kernel<<<num_kv_heads, head_dim, 0, static_cast<cudaStream_t>(stream)>>>(
	    static_cast<const __nv_bfloat16*>(d_k),
	    static_cast<const __nv_bfloat16*>(d_v),
	    static_cast<__nv_bfloat16*>(d_k_cache),
	    static_cast<__nv_bfloat16*>(d_v_cache),
	    d_block_table,
	    token_pos,
	    num_kv_heads,
	    head_dim);
}

// Launch paged_gqa_decode_kernel with grid=num_q_heads, block=128 (head_dim <= 256).
//   d_q                  -> query vector
//   d_k_cache, d_v_cache -> paged K/V pool buffers
//   d_block_table        -> logical-to-physical page table
//   d_attn_out           -> output buffer
//   seq_len              -> valid context length
//   num_q_heads          -> query head count
//   num_kv_heads         -> KV head count
//   head_dim             -> width per head (<= 256)
//   scale                -> attention scale
//   stream               -> CUDA stream
extern "C" CUDA_API void launch_paged_gqa_decode(const void* d_q,
                                                 const void* d_k_cache,
                                                 const void* d_v_cache,
                                                 const int32_t* d_block_table,
                                                 void* d_attn_out,
                                                 int seq_len,
                                                 int num_q_heads,
                                                 int num_kv_heads,
                                                 int head_dim,
                                                 float scale,
                                                 void* stream)
{
	if (seq_len <= 0 || num_q_heads <= 0 || num_kv_heads <= 0 || head_dim <= 0 || head_dim > 256)
		return;
	paged_gqa_decode_kernel<<<num_q_heads, 128, 0, static_cast<cudaStream_t>(stream)>>>(
	    static_cast<const __nv_bfloat16*>(d_q),
	    static_cast<const __nv_bfloat16*>(d_k_cache),
	    static_cast<const __nv_bfloat16*>(d_v_cache),
	    d_block_table,
	    static_cast<__nv_bfloat16*>(d_attn_out),
	    seq_len,
	    num_q_heads,
	    num_kv_heads,
	    head_dim,
	    scale);
}

// Allocate zeroed K/V page blocks and block_table (filled with 0xFF). Caller: paged_cache.cpp.
//   cache        -> &gpu_paged_cache
//   total_blocks -> physical page count
//   block_size   -> tokens per page
//   hidden_dim   -> embedding width
//   num_heads    -> head count
extern "C" CUDA_API bool allocate_paged_cache(GpuPagedCache* cache,
                                              size_t total_blocks,
                                              size_t block_size,
                                              size_t hidden_dim,
                                              size_t num_heads)
{
	if (!cache || total_blocks == 0 || block_size == 0 || hidden_dim == 0 || num_heads == 0)
		return false;

	free_paged_cache(cache);

	cache->total_blocks = total_blocks;
	cache->block_size = block_size;
	cache->hidden_dimension = hidden_dim;
	cache->num_heads = num_heads;

	size_t block_elements = block_size * hidden_dim;
	size_t total_elements = total_blocks * block_elements;
	size_t buffer_bytes = total_elements * sizeof(__nv_bfloat16);

	if (!CUDA_CHECK(cudaMalloc(&cache->d_key_blocks, buffer_bytes)))
	{
		free_paged_cache(cache);
		return false;
	}
	if (!CUDA_CHECK(cudaMalloc(&cache->d_value_blocks, buffer_bytes)))
	{
		free_paged_cache(cache);
		return false;
	}

	size_t max_blocks = total_blocks > 0 ? total_blocks : (AXIOM_CONTEXT_WINDOW / 16);
	size_t table_bytes = max_blocks * sizeof(int);
	if (!CUDA_CHECK(cudaMalloc(&cache->d_block_table, table_bytes)))
	{
		free_paged_cache(cache);
		return false;
	}

	if (!CUDA_CHECK(cudaMemset(cache->d_key_blocks, 0, buffer_bytes)) ||
	    !CUDA_CHECK(cudaMemset(cache->d_value_blocks, 0, buffer_bytes)) ||
	    !CUDA_CHECK(cudaMemset(cache->d_block_table, 0xFF, table_bytes)))
	{
		free_paged_cache(cache);
		return false;
	}

	return true;
}

// Free K/V block buffers and block_table; zeroes metadata. Callers: paged_cache.cpp, allocate_paged_cache.
//   cache -> &gpu_paged_cache
extern "C" CUDA_API void free_paged_cache(GpuPagedCache* cache)
{
	if (!cache)
		return;

	if (cache->d_key_blocks)
	{
		cudaFree(cache->d_key_blocks);
		cache->d_key_blocks = nullptr;
	}
	if (cache->d_value_blocks)
	{
		cudaFree(cache->d_value_blocks);
		cache->d_value_blocks = nullptr;
	}
	if (cache->d_block_table)
	{
		cudaFree(cache->d_block_table);
		cache->d_block_table = nullptr;
	}

	cache->total_blocks = 0;
	cache->block_size = 0;
	cache->hidden_dimension = 0;
	cache->num_heads = 0;
}

// Async D2D copy of valid_tokens from src_block to dst_block in both K and V caches. Caller: paged_cache.cpp.
//   cache              -> &gpu_paged_cache
//   src_block/dst_block -> physical block indices
//   valid_tokens       -> tokens to copy (clamped to block_size)
//   stream             -> CUDA stream
extern "C" CUDA_API bool copy_physical_block(
    const GpuPagedCache* cache, int src_block, int dst_block, size_t valid_tokens, void* stream)
{
	if (!cache || !cache->d_key_blocks || !cache->d_value_blocks)
		return false;
	if (src_block < 0 || dst_block < 0)
		return false;
	if (static_cast<size_t>(src_block) >= cache->total_blocks ||
	    static_cast<size_t>(dst_block) >= cache->total_blocks)
		return false;

	if (valid_tokens == 0)
		return true;
	if (valid_tokens > cache->block_size)
		valid_tokens = cache->block_size;

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	size_t block_elements = cache->block_size * cache->hidden_dimension;
	size_t copy_elements = valid_tokens * cache->hidden_dimension;
	size_t copy_bytes = copy_elements * sizeof(__nv_bfloat16);

	__nv_bfloat16* k_base = static_cast<__nv_bfloat16*>(cache->d_key_blocks);
	__nv_bfloat16* v_base = static_cast<__nv_bfloat16*>(cache->d_value_blocks);

	const __nv_bfloat16* src_k = k_base + static_cast<size_t>(src_block) * block_elements;
	__nv_bfloat16* dst_k = k_base + static_cast<size_t>(dst_block) * block_elements;

	const __nv_bfloat16* src_v = v_base + static_cast<size_t>(src_block) * block_elements;
	__nv_bfloat16* dst_v = v_base + static_cast<size_t>(dst_block) * block_elements;

	if (!CUDA_CHECK(cudaMemcpyAsync(dst_k, src_k, copy_bytes, cudaMemcpyDeviceToDevice, s)) ||
	    !CUDA_CHECK(cudaMemcpyAsync(dst_v, src_v, copy_bytes, cudaMemcpyDeviceToDevice, s)))
	{
		return false;
	}

	return true;
}

// Copy one token's K/V vectors (host or device ptr) into physical_block[block_offset]. Caller: paged_cache.cpp.
//   cache          -> &gpu_paged_cache
//   physical_block -> target physical block index
//   block_offset   -> token slot within block
//   key_vec/val_vec -> source K/V vector (host or device)
//   stream         -> CUDA stream (nullable -> sync copy)
extern "C" CUDA_API bool append_paged_kv(const GpuPagedCache* cache,
                                         int physical_block,
                                         size_t block_offset,
                                         const void* key_vec,
                                         const void* val_vec,
                                         void* stream)
{
	if (!cache || !cache->d_key_blocks || !cache->d_value_blocks)
		return false;
	if (physical_block < 0 || static_cast<size_t>(physical_block) >= cache->total_blocks)
		return false;
	if (block_offset >= cache->block_size || !key_vec || !val_vec)
		return false;

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	size_t block_elements = cache->block_size * cache->hidden_dimension;
	size_t element_offset =
	    static_cast<size_t>(physical_block) * block_elements + block_offset * cache->hidden_dimension;
	size_t copy_bytes = cache->hidden_dimension * sizeof(__nv_bfloat16);

	__nv_bfloat16* k_base = static_cast<__nv_bfloat16*>(cache->d_key_blocks);
	__nv_bfloat16* v_base = static_cast<__nv_bfloat16*>(cache->d_value_blocks);

	if (s != nullptr)
	{
		return CUDA_CHECK(cudaMemcpyAsync(
		           k_base + element_offset, key_vec, copy_bytes, cudaMemcpyDefault, s)) &&
		       CUDA_CHECK(cudaMemcpyAsync(
		           v_base + element_offset, val_vec, copy_bytes, cudaMemcpyDefault, s));
	}
	return CUDA_CHECK(
	           cudaMemcpy(k_base + element_offset, key_vec, copy_bytes, cudaMemcpyDefault)) &&
	       CUDA_CHECK(cudaMemcpy(v_base + element_offset, val_vec, copy_bytes, cudaMemcpyDefault));
}

// Launch paged_causal_attention_kernel over cache (head_dim <= 64). Caller: paged_cache.cpp.
//   query          -> d_q
//   cache          -> &gpu_paged_cache
//   d_block_table  -> logical-to-physical page table
//   output         -> output buffer
//   query_length   -> number of query tokens
//   context_length -> total cached KV tokens
//   hidden_dim     -> embedding width
//   num_heads      -> head count
//   stream         -> CUDA stream
extern "C" CUDA_API bool paged_causal_attention(const void* query,
                                                const GpuPagedCache* cache,
                                                const int* d_block_table,
                                                void* output,
                                                size_t query_length,
                                                size_t context_length,
                                                size_t hidden_dim,
                                                size_t num_heads,
                                                void* stream)
{
	if (!query || !cache || !cache->d_key_blocks || !cache->d_value_blocks || !d_block_table ||
	    !output || query_length == 0 || context_length == 0 || hidden_dim == 0 || num_heads == 0)
		return false;

	size_t head_dim = hidden_dim / num_heads;
	if (head_dim == 0 || head_dim > 64)
		return false;

	float scale = 1.0f / sqrtf(static_cast<float>(head_dim));
	size_t total_queries = query_length * num_heads;
	int threads = 128;
	int blocks = static_cast<int>((total_queries + threads - 1) / threads);
	cudaStream_t s = static_cast<cudaStream_t>(stream);

	paged_causal_attention_kernel<<<blocks, threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(query),
	    static_cast<const __nv_bfloat16*>(cache->d_key_blocks),
	    static_cast<const __nv_bfloat16*>(cache->d_value_blocks),
	    d_block_table,
	    static_cast<__nv_bfloat16*>(output),
	    query_length,
	    context_length,
	    cache->block_size,
	    hidden_dim,
	    num_heads,
	    head_dim,
	    scale);

	return CUDA_CHECK(cudaGetLastError());
}
