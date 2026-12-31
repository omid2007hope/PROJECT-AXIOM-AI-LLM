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
#include <cstdio>
#include <cuda_bf16.h>
#include <cuda_runtime.h>

#include "swiglu.cuh"

// BF16 SwiGLU forward: d_out[i] = SiLU(d_gate[i]) * d_up[i] (FP32 compute).
//   d_gate, d_up   -> input gate and up buffers
//   d_out          -> output buffer
//   total_elements -> element count
__global__ void swiglu_bf16_kernel(const __nv_bfloat16* __restrict__ d_gate,
                                   const __nv_bfloat16* __restrict__ d_up,
                                   __nv_bfloat16* __restrict__ d_out,
                                   size_t total_elements)
{
	size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float g = __bfloat162float(d_gate[idx]);
		float u = __bfloat162float(d_up[idx]);
		float silu_g = g / (1.0f + expf(-g));
		d_out[idx] = __float2bfloat16(silu_g * u);
	}
}

// SwiGLU backward: writes FP32 grad_up = dh * swish and grad_gate = dh * up * swish'(gate).
//   grad_output       -> BF16 upstream grad
//   gate, up          -> saved BF16 forward gate/up
//   grad_gate, grad_up -> FP32 output grads
//   total_elements    -> element count
__global__ static void swiglu_backward_kernel(const __nv_bfloat16* __restrict__ grad_output,
                                              const __nv_bfloat16* __restrict__ gate,
                                              const __nv_bfloat16* __restrict__ up,
                                              float* __restrict__ grad_gate,
                                              float* __restrict__ grad_up,
                                              size_t total_elements)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float dh = __bfloat162float(grad_output[idx]);
		float g = __bfloat162float(gate[idx]);
		float u = __bfloat162float(up[idx]);

		float sig = 1.0f / (1.0f + expf(-g));
		float swish = g * sig;
		float swish_prime = sig + g * sig * (1.0f - sig);

		grad_up[idx] = dh * swish;
		grad_gate[idx] = dh * u * swish_prime;
	}
}

// Launch swiglu_bf16_kernel (unchecked void wrapper).
//   d_gate, d_up   -> BF16 gate/up inputs
//   d_out          -> BF16 output
//   total_elements -> element count
//   stream         -> CUDA stream
extern "C" CUDA_API void launch_swiglu_bf16(
    const void* d_gate, const void* d_up, void* d_out, size_t total_elements, void* stream)
{
	if (!d_gate || !d_up || !d_out || total_elements == 0)
	{
		return;
	}
	int threads = 256;
	int blocks = static_cast<int>((total_elements + threads - 1) / threads);
	cudaGetLastError();
	swiglu_bf16_kernel<<<blocks, threads, 0, static_cast<cudaStream_t>(stream)>>>(
	    static_cast<const __nv_bfloat16*>(d_gate),
	    static_cast<const __nv_bfloat16*>(d_up),
	    static_cast<__nv_bfloat16*>(d_out),
	    total_elements);
	cudaError_t err = cudaGetLastError();
	if (err != cudaSuccess)
	{
		std::fprintf(stderr, "[CUDA] launch_swiglu_bf16 failed: %s\n", cudaGetErrorString(err));
	}
}

// Checked launcher for swiglu_bf16_kernel. Callers: forward_pass.cu, test_ai.cpp, test_forward_backward.cu.
//   gate, up       -> d_intermediate_{gate,up}
//   output         -> d_intermediate_swiglu
//   total_elements -> total_seq_ffn / ffn_dim
//   stream         -> s / 0
extern "C" CUDA_API bool swiglu_forward(
    const void* gate, const void* up, void* output, size_t total_elements, void* stream)
{
	if (!gate || !up || !output || total_elements == 0)
	{
		return false;
	}

	int threads = 256;
	int blocks = static_cast<int>((total_elements + threads - 1) / threads);
	cudaStream_t s = static_cast<cudaStream_t>(stream);

	swiglu_bf16_kernel<<<blocks, threads, 0, s>>>(static_cast<const __nv_bfloat16*>(gate),
	                                              static_cast<const __nv_bfloat16*>(up),
	                                              static_cast<__nv_bfloat16*>(output),
	                                              total_elements);

	return cudaGetLastError() == cudaSuccess;
}

// Checked launcher for swiglu_backward_kernel. Callers: backward_pass.cu, test_ai.cpp, test_loss.cu, test_forward_backward.cu.
//   grad_output       -> d_grad_bf16_temp / d_swi
//   gate, up          -> d_intermediate_{gate,up}
//   grad_gate, grad_up -> d_grad_{gate,up}_float
//   total_elements    -> total_seq_ffn
//   stream            -> s / 0
extern "C" CUDA_API bool swiglu_backward(const void* grad_output,
                                         const void* gate,
                                         const void* up,
                                         void* grad_gate,
                                         void* grad_up,
                                         size_t total_elements,
                                         void* stream)
{
	if (!grad_output || !gate || !up || !grad_gate || !grad_up || total_elements == 0)
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	int threads = 256;
	int blocks = static_cast<int>((total_elements + threads - 1) / threads);

	swiglu_backward_kernel<<<blocks, threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(grad_output),
	    static_cast<const __nv_bfloat16*>(gate),
	    static_cast<const __nv_bfloat16*>(up),
	    static_cast<float*>(grad_gate),
	    static_cast<float*>(grad_up),
	    total_elements);

	return cudaGetLastError() == cudaSuccess;
}
