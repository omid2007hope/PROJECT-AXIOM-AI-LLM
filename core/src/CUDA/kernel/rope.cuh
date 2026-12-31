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

#ifndef ROPE_CUH
#define ROPE_CUH

#ifdef __CUDACC__
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#endif
#include <cstdint>

#include "../util/gpu_types.cuh"

#ifdef __cplusplus
extern "C"
{
#endif

	// Forward in-place BF16 RoPE with explicit per-token positions d_pos (nullable -> 0..num_tokens-1).
	CUDA_API void launch_rope_inplace_bf16(void* d_q,
	                                       void* d_k,
	                                       const int32_t* d_pos,
	                                       int num_tokens,
	                                       int num_q_heads,
	                                       int num_kv_heads,
	                                       int head_dim,
	                                       float rope_theta,
	                                       void* stream);

	// Forward in-place BF16 RoPE for 1 token at token_position (caller: forward_pass.cu).
	CUDA_API void rotate_single_position(void* d_q,
	                                     void* d_k,
	                                     int token_position,
	                                     int num_q_heads,
	                                     int num_kv_heads,
	                                     int head_dim,
	                                     float rope_theta,
	                                     void* stream);

	// Forward in-place BF16 RoPE for positions 0..num_tokens-1 (caller: forward_pass.cu).
	CUDA_API void launch_rope_sequence(void* d_q,
	                                   void* d_k,
	                                   int num_tokens,
	                                   int num_heads,
	                                   int head_dim,
	                                   float rope_theta,
	                                   void* stream);

	// Forward in-place BF16 RoPE for positions base_position..base_position+num_tokens-1.
	CUDA_API void launch_rope_offset(void* d_q,
	                                 void* d_k,
	                                 int base_position,
	                                 int num_tokens,
	                                 int num_heads,
	                                 int head_dim,
	                                 float rope_theta,
	                                 void* stream);

	// Inverse in-place FP32 RoPE on Q/K grads for positions 0..num_tokens-1 (caller: backward_pass.cu).
	CUDA_API void launch_rope_backward(void* d_grad_q,
	                                   void* d_grad_k,
	                                   int num_tokens,
	                                   int num_heads,
	                                   int head_dim,
	                                   float rope_theta,
	                                   void* stream);

#ifdef __cplusplus
}
#endif

#endif // ROPE_CUH
