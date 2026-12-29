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

#ifndef PAGED_GQA_CUH
#define PAGED_GQA_CUH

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

	constexpr int KV_PAGE_BLOCK_SIZE = static_cast<int>(AXIOM_PAGED_BLOCK_SIZE);

	// Append one token's K/V heads into paged cache via d_block_table.
	CUDA_API void launch_append_paged_kv(const void* d_k,
	                                     const void* d_v,
	                                     void* d_k_cache,
	                                     void* d_v_cache,
	                                     const int32_t* d_block_table,
	                                     int token_pos,
	                                     int num_kv_heads,
	                                     int head_dim,
	                                     void* stream);

	// Single-token paged GQA decode attention (head_dim <= 256).
	CUDA_API void launch_paged_gqa_decode(const void* d_q,
	                                      const void* d_k_cache,
	                                      const void* d_v_cache,
	                                      const int32_t* d_block_table,
	                                      void* d_attn_out,
	                                      int seq_len,
	                                      int num_q_heads,
	                                      int num_kv_heads,
	                                      int head_dim,
	                                      float scale,
	                                      void* stream);

	// Allocate zeroed K/V page blocks and block_table (caller: paged_cache.cpp).
	CUDA_API bool allocate_paged_cache(GpuPagedCache* cache,
	                                   size_t total_blocks,
	                                   size_t block_size,
	                                   size_t hidden_dim,
	                                   size_t num_heads);

	// Free paged K/V cache buffers and reset metadata (caller: paged_cache.cpp).
	CUDA_API void free_paged_cache(GpuPagedCache* cache);

	// Async D2D copy of valid_tokens from src_block to dst_block (caller: paged_cache.cpp).
	CUDA_API bool copy_physical_block(const GpuPagedCache* cache,
	                                  int src_block,
	                                  int dst_block,
	                                  size_t valid_tokens,
	                                  void* stream);

	// Copy one token's K/V vectors into physical_block[block_offset] (caller: paged_cache.cpp).
	CUDA_API bool append_paged_kv(const GpuPagedCache* cache,
	                              int physical_block,
	                              size_t block_offset,
	                              const void* key_vec,
	                              const void* val_vec,
	                              void* stream);

	// Causal paged MHA over block_table, head_dim <= 64 (caller: paged_cache.cpp).
	CUDA_API bool paged_causal_attention(const void* query,
	                                     const GpuPagedCache* cache,
	                                     const int* d_block_table,
	                                     void* output,
	                                     size_t query_length,
	                                     size_t context_length,
	                                     size_t hidden_dim,
	                                     size_t num_heads,
	                                     void* stream);

#ifdef __cplusplus
}
#endif

#endif // PAGED_GQA_CUH
