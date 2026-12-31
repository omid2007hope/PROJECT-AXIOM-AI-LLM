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

#include <cstdio>
#include <cuda_bf16.h>
#include <cuda_runtime.h>

#include "rmsnorm.cuh"

// Butterfly warp-reduction sum across 32 lanes.
//   val -> lane-local value
__inline__ __device__ float warp_reduce_sum(float val)
{
#pragma unroll
	for (int offset = 16; offset > 0; offset >>= 1)
	{
		val += __shfl_xor_sync(0xffffffff, val, offset);
	}
	return val;
}

// Per-row BF16 RMSNorm: d_out = d_in * rsqrt(mean(x^2) + eps) * d_weight (1 block per token).
//   d_in       -> input [num_tokens * hidden_dim] (launch_rmsnorm_bf16)
//   d_weight   -> gamma scale [hidden_dim]
//   d_out      -> output [num_tokens * hidden_dim]
//   hidden_dim -> row width
//   eps        -> numerical stabilizer
__global__ void rmsnorm_bf16_kernel(const __nv_bfloat16* __restrict__ d_in,
                                    const __nv_bfloat16* __restrict__ d_weight,
                                    __nv_bfloat16* __restrict__ d_out,
                                    int hidden_dim,
                                    float eps)
{
	const size_t row_offset = static_cast<size_t>(blockIdx.x) * static_cast<size_t>(hidden_dim);
	int tid = threadIdx.x;

	const __nv_bfloat16* row_in = d_in + row_offset;
	__nv_bfloat16* row_out = d_out + row_offset;

	float sum_sq = 0.0f;
	for (int i = tid; i < hidden_dim; i += blockDim.x)
	{
		float v = __bfloat162float(row_in[i]);
		sum_sq += v * v;
	}
	sum_sq = warp_reduce_sum(sum_sq);

	__shared__ float s_warp_sums[32];
	int lane = tid & 31;
	int wid = tid >> 5;

	if (lane == 0)
		s_warp_sums[wid] = sum_sq;
	__syncthreads();

	if (wid == 0)
	{
		float block_sum = (tid < (blockDim.x >> 5)) ? s_warp_sums[lane] : 0.0f;
		block_sum = warp_reduce_sum(block_sum);
		if (tid == 0)
		{
			s_warp_sums[0] = rsqrtf(block_sum / static_cast<float>(hidden_dim) + eps);
		}
	}
	__syncthreads();

	float inv_rms = s_warp_sums[0];
	for (int i = tid; i < hidden_dim; i += blockDim.x)
	{
		float v = __bfloat162float(row_in[i]);
		float w = __bfloat162float(d_weight[i]);
		row_out[i] = __float2bfloat16(v * inv_rms * w);
	}
}

// In-place BF16 residual add (FP32 accum): d_residual[i] += d_proj[i].
//   d_residual     -> d_residual_stream (launch_residual_add_bf16)
//   d_proj         -> d_proj_tmp
//   total_elements -> hidden_dim
__global__ void residual_add_bf16_kernel(__nv_bfloat16* __restrict__ d_residual,
                                         const __nv_bfloat16* __restrict__ d_proj,
                                         int total_elements)
{
	int idx = blockIdx.x * blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float r = __bfloat162float(d_residual[idx]);
		float p = __bfloat162float(d_proj[idx]);
		d_residual[idx] = __float2bfloat16(r + p);
	}
}

// Launch rmsnorm_bf16_kernel (256 threads if hidden_dim >= 512, else 128).
//   d_in, d_weight, d_out -> BF16 input, gamma, output
//   num_tokens            -> gridDim.x
//   hidden_dim            -> row width
//   eps                   -> stabilizer
//   stream                -> CUDA stream
extern "C" CUDA_API void launch_rmsnorm_bf16(const void* d_in,
                                             const void* d_weight,
                                             void* d_out,
                                             int num_tokens,
                                             int hidden_dim,
                                             float eps,
                                             void* stream)
{
	if (!d_in || !d_weight || !d_out || num_tokens <= 0 || hidden_dim <= 0)
	{
		return;
	}
	int threads = (hidden_dim >= 512) ? 256 : 128;
	cudaGetLastError();
	rmsnorm_bf16_kernel<<<num_tokens, threads, 0, static_cast<cudaStream_t>(stream)>>>(
	    static_cast<const __nv_bfloat16*>(d_in),
	    static_cast<const __nv_bfloat16*>(d_weight),
	    static_cast<__nv_bfloat16*>(d_out),
	    hidden_dim,
	    eps);
	cudaError_t err = cudaGetLastError();
	if (err != cudaSuccess)
	{
		std::fprintf(stderr, "[CUDA] launch_rmsnorm_bf16 failed: %s\n", cudaGetErrorString(err));
	}
}

// Launch residual_add_bf16_kernel over hidden_dim elements.
//   d_residual_stream -> in/out BF16 residual buffer
//   d_proj_tmp        -> BF16 delta to add
//   hidden_dim        -> element count
//   stream            -> CUDA stream
extern "C" CUDA_API void launch_residual_add_bf16(void* d_residual_stream,
                                                  const void* d_proj_tmp,
                                                  int hidden_dim,
                                                  void* stream)
{
	if (!d_residual_stream || !d_proj_tmp || hidden_dim <= 0)
	{
		return;
	}
	int threads = 256;
	int blocks = (hidden_dim + threads - 1) / threads;
	cudaGetLastError();
	residual_add_bf16_kernel<<<blocks, threads, 0, static_cast<cudaStream_t>(stream)>>>(
	    static_cast<__nv_bfloat16*>(d_residual_stream),
	    static_cast<const __nv_bfloat16*>(d_proj_tmp),
	    hidden_dim);
	cudaError_t err = cudaGetLastError();
	if (err != cudaSuccess)
	{
		std::fprintf(stderr, "[CUDA] launch_residual_add_bf16 failed: %s\n", cudaGetErrorString(err));
	}
}
