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
#include <cstdint>
#include <cuda_bf16.h>
#include <cuda_runtime.h>

#include "../util/caching_allocator.cuh"
#include "../util/cuda_utils.cuh"
#include "moe_router.cuh"

// SiLU(x) = x / (1 + exp(-x)).
//   x -> input scalar
__device__ __forceinline__ float silu_activation(float x)
{
	return x / (1.0f + expf(-x));
}

// Derivative d/dx SiLU(x) = sig + x * sig * (1 - sig).
//   x -> input scalar
__device__ __forceinline__ float silu_derivative(float x)
{
	float sig = 1.0f / (1.0f + expf(-x));
	return sig + x * sig * (1.0f - sig);
}

// Per-token Top-2 softmax router (up to 16 experts); renormalizes top-2 weights and updates expert_histogram.
//   hidden_states    -> normalized_input (compute_mixture_experts)
//   router_weights   -> gpu_weights->d_router_weights
//   router_logits    -> d_router_logits (nullable, saved for backward)
//   expert_first/sec -> d_expert_{first,second} (top-2 IDs)
//   weight_first/sec -> d_weight_{first,second} (renormalized weights)
//   expert_histogram -> d_expert_histogram (nullable, zeroed before launch)
//   sequence_length  -> sequence_length
//   hidden_dim       -> embedding_dim
//   num_experts      -> gpu_weights->expert_count
__global__ static void top2_router_kernel(const __nv_bfloat16* __restrict__ hidden_states,
                                          const __nv_bfloat16* __restrict__ router_weights,
                                          float* __restrict__ router_logits,
                                          int32_t* __restrict__ expert_first,
                                          int32_t* __restrict__ expert_second,
                                          float* __restrict__ weight_first,
                                          float* __restrict__ weight_second,
                                          int32_t* __restrict__ expert_histogram,
                                          int sequence_length,
                                          int hidden_dim,
                                          int num_experts)
{
	int token_idx = blockIdx.x * blockDim.x + threadIdx.x;
	if (token_idx >= sequence_length)
		return;

	const __nv_bfloat16* x = hidden_states + token_idx * hidden_dim;
	float logits[16];
	int n = (num_experts > 16) ? 16 : num_experts;

	// 1. Compute dot product x . W_router[:, e]
	for (int e = 0; e < n; ++e)
	{
		float dot = 0.0f;
		for (int d = 0; d < hidden_dim; ++d)
		{
			dot += __bfloat162float(x[d]) * __bfloat162float(router_weights[d * num_experts + e]);
		}
		logits[e] = dot;
		if (router_logits)
		{
			router_logits[token_idx * num_experts + e] = dot;
		}
	}

	// 2. Softmax over experts
	float max_logit = logits[0];
	for (int e = 1; e < n; ++e)
	{
		if (logits[e] > max_logit)
		{
			max_logit = logits[e];
		}
	}

	float sum_exp = 0.0f;
	float probs[16];
	for (int e = 0; e < n; ++e)
	{
		probs[e] = expf(logits[e] - max_logit);
		sum_exp += probs[e];
	}
	float inv_sum = 1.0f / (sum_exp + 1e-9f);
	for (int e = 0; e < n; ++e)
	{
		probs[e] *= inv_sum;
	}

	// 3. Find top-1 and top-2
	int top1 = 0;
	float prob1 = probs[0];
	for (int e = 1; e < n; ++e)
	{
		if (probs[e] > prob1)
		{
			prob1 = probs[e];
			top1 = e;
		}
	}

	int top2 = (top1 == 0) ? 1 : 0;
	float prob2 = probs[top2];
	for (int e = 0; e < n; ++e)
	{
		if (e != top1 && probs[e] > prob2)
		{
			prob2 = probs[e];
			top2 = e;
		}
	}

	// 4. Renormalize top-2 weights
	float sum_top2 = prob1 + prob2 + 1e-9f;
	float w1 = prob1 / sum_top2;
	float w2 = prob2 / sum_top2;

	expert_first[token_idx] = top1;
	expert_second[token_idx] = top2;
	weight_first[token_idx] = w1;
	weight_second[token_idx] = w2;

	if (expert_histogram)
	{
		atomicAdd(&expert_histogram[top1], 1);
		atomicAdd(&expert_histogram[top2], 1);
	}
}

// Execute selected Top-2 SwiGLU experts per token (tiled over FFN dim) and write weighted sum to ffn_output.
//   hidden_states                 -> normalized_input (compute_mixture_experts)
//   expert_{gate,up,down}         -> gpu_weights->d_expert_*
//   expert_{first,second}         -> d_expert_{first,second}
//   weight_{first,second}         -> d_weight_{first,second}
//   ffn_output                    -> expert_output
//   sequence_length               -> sequence_length
//   hidden_dim                    -> embedding_dim
//   feedforward_network_dimension -> feedforward_network_dimension
//   num_experts                   -> gpu_weights->expert_count
__global__ static void moe_top2_dispatch_kernel(const __nv_bfloat16* __restrict__ hidden_states,
                                                const __nv_bfloat16* __restrict__ expert_gate,
                                                const __nv_bfloat16* __restrict__ expert_up,
                                                const __nv_bfloat16* __restrict__ expert_down,
                                                const int32_t* __restrict__ expert_first,
                                                const int32_t* __restrict__ expert_second,
                                                const float* __restrict__ weight_first,
                                                const float* __restrict__ weight_second,
                                                __nv_bfloat16* __restrict__ ffn_output,
                                                int sequence_length,
                                                int hidden_dim,
                                                int feedforward_network_dimension,
                                                int num_experts)
{
	int token_idx = blockIdx.x;
	if (token_idx >= sequence_length)
		return;

	constexpr int tile_size = 1024;
	__shared__ float s_h1[tile_size];
	__shared__ float s_h2[tile_size];

	int e1 = expert_first[token_idx];
	int e2 = expert_second[token_idx];
	float w1 = weight_first[token_idx];
	float w2 = weight_second[token_idx];

	const __nv_bfloat16* x_t = hidden_states + static_cast<size_t>(token_idx) * hidden_dim;
	__nv_bfloat16* out_t = ffn_output + static_cast<size_t>(token_idx) * hidden_dim;

	size_t df_offset1 = static_cast<size_t>(e1) * hidden_dim * feedforward_network_dimension;
	size_t fd_offset1 = static_cast<size_t>(e1) * feedforward_network_dimension * hidden_dim;
	const __nv_bfloat16* gate1 = expert_gate + df_offset1;
	const __nv_bfloat16* up1 = expert_up + df_offset1;
	const __nv_bfloat16* down1 = expert_down + fd_offset1;

	size_t df_offset2 = static_cast<size_t>(e2) * hidden_dim * feedforward_network_dimension;
	size_t fd_offset2 = static_cast<size_t>(e2) * feedforward_network_dimension * hidden_dim;
	const __nv_bfloat16* gate2 = expert_gate + df_offset2;
	const __nv_bfloat16* up2 = expert_up + df_offset2;
	const __nv_bfloat16* down2 = expert_down + fd_offset2;

	float register_accum[32] = {0.0f};
	const bool fits_registers = (hidden_dim <= static_cast<int>(blockDim.x) * 32);
	if (!fits_registers)
	{
		for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x)
		{
			out_t[d] = __float2bfloat16(0.0f);
		}
		__syncthreads();
	}

	for (int f_base = 0; f_base < feedforward_network_dimension; f_base += tile_size)
	{
		const int tile_limit = (f_base + tile_size <= feedforward_network_dimension)
		                           ? tile_size
		                           : (feedforward_network_dimension - f_base);

		for (int f_local = threadIdx.x; f_local < tile_limit; f_local += blockDim.x)
		{
			const int f = f_base + f_local;
			float g1 = 0.0f, u1 = 0.0f;
			float g2 = 0.0f, u2 = 0.0f;

			for (int d = 0; d < hidden_dim; ++d)
			{
				float x_val = __bfloat162float(x_t[d]);
				size_t idx = static_cast<size_t>(d) * feedforward_network_dimension + f;
				g1 += x_val * __bfloat162float(gate1[idx]);
				u1 += x_val * __bfloat162float(up1[idx]);
				g2 += x_val * __bfloat162float(gate2[idx]);
				u2 += x_val * __bfloat162float(up2[idx]);
			}

			s_h1[f_local] = silu_activation(g1) * u1;
			s_h2[f_local] = silu_activation(g2) * u2;
		}

		__syncthreads();

		if (fits_registers)
		{
			int slot = 0;
			for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x, ++slot)
			{
				float out1 = 0.0f;
				float out2 = 0.0f;
				for (int f_local = 0; f_local < tile_limit; ++f_local)
				{
					size_t down_idx = static_cast<size_t>(f_base + f_local) * hidden_dim + d;
					out1 += s_h1[f_local] * __bfloat162float(down1[down_idx]);
					out2 += s_h2[f_local] * __bfloat162float(down2[down_idx]);
				}
				register_accum[slot] += w1 * out1 + w2 * out2;
			}
		}
		else
		{
			for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x)
			{
				float out1 = 0.0f;
				float out2 = 0.0f;
				for (int f_local = 0; f_local < tile_limit; ++f_local)
				{
					size_t down_idx = static_cast<size_t>(f_base + f_local) * hidden_dim + d;
					out1 += s_h1[f_local] * __bfloat162float(down1[down_idx]);
					out2 += s_h2[f_local] * __bfloat162float(down2[down_idx]);
				}
				float prev = __bfloat162float(out_t[d]);
				out_t[d] = __float2bfloat16(prev + w1 * out1 + w2 * out2);
			}
		}

		__syncthreads();
	}

	if (fits_registers)
	{
		int slot = 0;
		for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x, ++slot)
		{
			out_t[d] = __float2bfloat16(register_accum[slot]);
		}
	}
}

// Analytical Top-2 MoE backward: computes grad_in and atomicAdds expert & router grads scaled by gradient_scale.
//   grad_out                      -> upstream_gradient (backward_mixture_experts)
//   norm_in                       -> normalized_input
//   router_weights                -> gpu_weights->d_router_weights
//   expert_{gate,up,down}         -> gpu_weights->d_expert_*
//   router_logits                 -> d_router_logits (nullable)
//   expert_{first,second}         -> d_expert_{first,second}
//   weight_{first,second}         -> d_weight_{first,second}
//   grad_in                       -> input_gradient
//   router_grad                   -> gpu_weights->router_gradient (nullable)
//   {gate,up,down}_grad           -> gpu_weights->expert_*_gradient
//   sequence_length               -> sequence_length
//   hidden_dim                    -> embedding_dim
//   feedforward_network_dimension -> feedforward_network_dimension
//   num_experts                   -> gpu_weights->expert_count
//   gradient_scale                -> gradient_scale
__global__ static void moe_top2_backward_kernel(const float* __restrict__ grad_out,
                                                const __nv_bfloat16* __restrict__ norm_in,
                                                const __nv_bfloat16* __restrict__ router_weights,
                                                const __nv_bfloat16* __restrict__ expert_gate,
                                                const __nv_bfloat16* __restrict__ expert_up,
                                                const __nv_bfloat16* __restrict__ expert_down,
                                                const float* __restrict__ router_logits,
                                                const int32_t* __restrict__ expert_first,
                                                const int32_t* __restrict__ expert_second,
                                                const float* __restrict__ weight_first,
                                                const float* __restrict__ weight_second,
                                                float* __restrict__ grad_in,
                                                float* __restrict__ router_grad,
                                                float* __restrict__ gate_grad,
                                                float* __restrict__ up_grad,
                                                float* __restrict__ down_grad,
                                                int sequence_length,
                                                int hidden_dim,
                                                int feedforward_network_dimension,
                                                int num_experts,
                                                float gradient_scale)
{
	int token_idx = blockIdx.x;
	if (token_idx >= sequence_length)
		return;

	constexpr int tile_size = 512;
	__shared__ float s_dg1[tile_size];
	__shared__ float s_du1[tile_size];
	__shared__ float s_dg2[tile_size];
	__shared__ float s_du2[tile_size];
	__shared__ float s_dot_out1[256];
	__shared__ float s_dot_out2[256];

	const int e1 = expert_first[token_idx];
	const int e2 = expert_second[token_idx];
	const float w1 = weight_first[token_idx];
	const float w2 = weight_second[token_idx];

	const __nv_bfloat16* x_t = norm_in + static_cast<size_t>(token_idx) * hidden_dim;
	const float* dy_t = grad_out + static_cast<size_t>(token_idx) * hidden_dim;
	float* dx_t = grad_in + static_cast<size_t>(token_idx) * hidden_dim;

	const size_t df_stride = static_cast<size_t>(hidden_dim) * feedforward_network_dimension;
	const size_t fd_stride = static_cast<size_t>(feedforward_network_dimension) * hidden_dim;
	const __nv_bfloat16* gate1 = expert_gate + static_cast<size_t>(e1) * df_stride;
	const __nv_bfloat16* up1 = expert_up + static_cast<size_t>(e1) * df_stride;
	const __nv_bfloat16* down1 = expert_down + static_cast<size_t>(e1) * fd_stride;
	const __nv_bfloat16* gate2 = expert_gate + static_cast<size_t>(e2) * df_stride;
	const __nv_bfloat16* up2 = expert_up + static_cast<size_t>(e2) * df_stride;
	const __nv_bfloat16* down2 = expert_down + static_cast<size_t>(e2) * fd_stride;

	float* g_gate1 = gate_grad + static_cast<size_t>(e1) * df_stride;
	float* g_up1 = up_grad + static_cast<size_t>(e1) * df_stride;
	float* g_down1 = down_grad + static_cast<size_t>(e1) * fd_stride;
	float* g_gate2 = gate_grad + static_cast<size_t>(e2) * df_stride;
	float* g_up2 = up_grad + static_cast<size_t>(e2) * df_stride;
	float* g_down2 = down_grad + static_cast<size_t>(e2) * fd_stride;

	for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x)
	{
		dx_t[d] = 0.0f;
	}
	float local_dw1 = 0.0f;
	float local_dw2 = 0.0f;
	__syncthreads();

	for (int f_base = 0; f_base < feedforward_network_dimension; f_base += tile_size)
	{
		const int tile_limit = (f_base + tile_size <= feedforward_network_dimension)
		                           ? tile_size
		                           : (feedforward_network_dimension - f_base);

		for (int f_local = threadIdx.x; f_local < tile_limit; f_local += blockDim.x)
		{
			const int f = f_base + f_local;
			float g1 = 0.0f, u1 = 0.0f, g2 = 0.0f, u2 = 0.0f;
			for (int d = 0; d < hidden_dim; ++d)
			{
				float xv = __bfloat162float(x_t[d]);
				size_t idx = static_cast<size_t>(d) * feedforward_network_dimension + f;
				g1 += xv * __bfloat162float(gate1[idx]);
				u1 += xv * __bfloat162float(up1[idx]);
				g2 += xv * __bfloat162float(gate2[idx]);
				u2 += xv * __bfloat162float(up2[idx]);
			}
			const float h1 = silu_activation(g1) * u1;
			const float h2 = silu_activation(g2) * u2;

			float dh1 = 0.0f, dh2 = 0.0f;
			for (int d = 0; d < hidden_dim; ++d)
			{
				const float dy = dy_t[d];
				size_t down_idx = static_cast<size_t>(f) * hidden_dim + d;
				dh1 += dy * __bfloat162float(down1[down_idx]);
				dh2 += dy * __bfloat162float(down2[down_idx]);
				atomicAdd(&g_down1[down_idx], (w1 * h1 * dy) * gradient_scale);
				atomicAdd(&g_down2[down_idx], (w2 * h2 * dy) * gradient_scale);
			}

			local_dw1 += h1 * dh1;
			local_dw2 += h2 * dh2;

			const float eff_dh1 = w1 * dh1;
			const float eff_dh2 = w2 * dh2;
			s_dg1[f_local] = eff_dh1 * u1 * silu_derivative(g1);
			s_du1[f_local] = eff_dh1 * silu_activation(g1);
			s_dg2[f_local] = eff_dh2 * u2 * silu_derivative(g2);
			s_du2[f_local] = eff_dh2 * silu_activation(g2);
		}
		__syncthreads();

		for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x)
		{
			const float xv = __bfloat162float(x_t[d]);
			float dx_acc = 0.0f;
			for (int f_local = 0; f_local < tile_limit; ++f_local)
			{
				const int f = f_base + f_local;
				const size_t idx = static_cast<size_t>(d) * feedforward_network_dimension + f;
				const float dg1 = s_dg1[f_local];
				const float du1 = s_du1[f_local];
				const float dg2 = s_dg2[f_local];
				const float du2 = s_du2[f_local];

				dx_acc += dg1 * __bfloat162float(gate1[idx]) + du1 * __bfloat162float(up1[idx]) +
				          dg2 * __bfloat162float(gate2[idx]) + du2 * __bfloat162float(up2[idx]);

				atomicAdd(&g_gate1[idx], (xv * dg1) * gradient_scale);
				atomicAdd(&g_up1[idx], (xv * du1) * gradient_scale);
				atomicAdd(&g_gate2[idx], (xv * dg2) * gradient_scale);
				atomicAdd(&g_up2[idx], (xv * du2) * gradient_scale);
			}
			dx_t[d] += dx_acc;
		}
		__syncthreads();
	}

	s_dot_out1[threadIdx.x] = local_dw1;
	s_dot_out2[threadIdx.x] = local_dw2;
	__syncthreads();
	for (int stride = blockDim.x >> 1; stride > 0; stride >>= 1)
	{
		if (threadIdx.x < stride)
		{
			s_dot_out1[threadIdx.x] += s_dot_out1[threadIdx.x + stride];
			s_dot_out2[threadIdx.x] += s_dot_out2[threadIdx.x + stride];
		}
		__syncthreads();
	}

	if (router_logits != nullptr && router_grad != nullptr)
	{
		const int n = (num_experts > 16) ? 16 : num_experts;
		const float* logits_t = router_logits + static_cast<size_t>(token_idx) * num_experts;
		float max_l = logits_t[0];
		for (int e = 1; e < n; ++e)
		{
			max_l = fmaxf(max_l, logits_t[e]);
		}
		float probs[16];
		float sum_exp = 0.0f;
		for (int e = 0; e < n; ++e)
		{
			probs[e] = expf(logits_t[e] - max_l);
			sum_exp += probs[e];
		}
		const float inv_sum = 1.0f / (sum_exp + 1e-9f);
		for (int e = 0; e < n; ++e)
		{
			probs[e] *= inv_sum;
		}
		const float p1 = probs[e1];
		const float p2 = probs[e2];
		const float sum12 = p1 + p2 + 1e-9f;
		const float dw1 = s_dot_out1[0];
		const float dw2 = s_dot_out2[0];
		const float dp1 = (dw1 * p2 - dw2 * p2) / (sum12 * sum12);
		const float dp2 = (dw2 * p1 - dw1 * p1) / (sum12 * sum12);
		const float dot_dp = p1 * dp1 + p2 * dp2;

		float dlogits[16];
		for (int e = 0; e < n; ++e)
		{
			float dp_e = (e == e1) ? dp1 : ((e == e2) ? dp2 : 0.0f);
			dlogits[e] = probs[e] * (dp_e - dot_dp);
		}

		for (int d = threadIdx.x; d < hidden_dim; d += blockDim.x)
		{
			const float xv = __bfloat162float(x_t[d]);
			float dx_router = 0.0f;
			for (int e = 0; e < n; ++e)
			{
				const size_t r_idx = static_cast<size_t>(d) * num_experts + e;
				if (router_weights != nullptr)
				{
					dx_router += dlogits[e] * __bfloat162float(router_weights[r_idx]);
				}
				atomicAdd(&router_grad[r_idx], (xv * dlogits[e]) * gradient_scale);
			}
			dx_t[d] += dx_router;
		}
	}
}

// In-place BF16 add (FP32 accum): dst[i] += src[i] (MoE residual add).
//   dst            -> hidden_states (forward_mixture_experts)
//   src            -> gpu_activations->d_ffn_output
//   total_elements -> sequence_length * embedding_dim
__global__ static void moe_tensor_add_inplace_kernel(__nv_bfloat16* __restrict__ dst,
                                                     const __nv_bfloat16* __restrict__ src,
                                                     size_t total_elements)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float d = __bfloat162float(dst[idx]);
		float s = __bfloat162float(src[idx]);
		dst[idx] = __float2bfloat16(d + s);
	}
}

// Allocate router buffers, reset histogram, run top2_router_kernel + moe_top2_dispatch_kernel -> expert_output.
// Callers: forward_pass.cu (transformer_forward_block, forward_trained_step), forward_mixture_experts, test_ai.cpp.
//   normalized_input              -> d_normalized_feedforward / hidden_states / d_in
//   expert_output                 -> d_ffn_output / d_out
//   gpu_weights                   -> &layer_weights[l] / &large_moe_ai.gpu_weights
//   gpu_activations               -> &layer_activations[l] / scratch
//   sequence_length               -> sequence_length / 1
//   embedding_dim                 -> embedding_dim / hidden_dim
//   feedforward_network_dimension -> ffn_dim
//   stream                        -> s / stream
extern "C" CUDA_API bool compute_mixture_experts(const void* normalized_input,
                                                 void* expert_output,
                                                 const GpuWeights* gpu_weights,
                                                 GpuActivations* gpu_activations,
                                                 size_t sequence_length,
                                                 size_t embedding_dim,
                                                 size_t feedforward_network_dimension,
                                                 void* stream)
{
	if (!normalized_input || !expert_output || !gpu_weights || !gpu_activations ||
	    sequence_length == 0 || embedding_dim == 0 || feedforward_network_dimension == 0 ||
	    !gpu_weights->d_router_weights || gpu_weights->expert_count == 0)
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	size_t num_experts = gpu_weights->expert_count;

	if (!gpu_activations->d_router_logits ||
	    gpu_activations->expert_sequence_capacity < sequence_length ||
	    gpu_activations->expert_count_capacity < num_experts)
	{
		void** moe_buffers[] = {&gpu_activations->d_router_logits,
		                        &gpu_activations->d_expert_first,
		                        &gpu_activations->d_expert_second,
		                        &gpu_activations->d_weight_first,
		                        &gpu_activations->d_weight_second,
		                        &gpu_activations->d_expert_histogram};
		for (void** ptr : moe_buffers)
		{
			if (*ptr)
			{
				free_vram(*ptr, s);
				*ptr = nullptr;
			}
		}

		gpu_activations->d_router_logits =
		    allocate_vram(sequence_length * num_experts * sizeof(float), s);
		gpu_activations->d_expert_first = allocate_vram(sequence_length * sizeof(int32_t), s);
		gpu_activations->d_expert_second = allocate_vram(sequence_length * sizeof(int32_t), s);
		gpu_activations->d_weight_first = allocate_vram(sequence_length * sizeof(float), s);
		gpu_activations->d_weight_second = allocate_vram(sequence_length * sizeof(float), s);
		gpu_activations->d_expert_histogram = allocate_vram(num_experts * sizeof(int32_t), s);
		gpu_activations->expert_sequence_capacity = sequence_length;
		gpu_activations->expert_count_capacity = num_experts;
	}

	if (!gpu_activations->d_router_logits || !gpu_activations->d_expert_first ||
	    !gpu_activations->d_expert_second || !gpu_activations->d_weight_first ||
	    !gpu_activations->d_weight_second || !gpu_activations->d_expert_histogram)
	{
		return false;
	}

	// Reset histogram on every forward invocation
	if (s != nullptr)
	{
		if (!CUDA_CHECK(cudaMemsetAsync(
		        gpu_activations->d_expert_histogram, 0, num_experts * sizeof(int32_t), s)))
		{
			return false;
		}
	}
	else if (!CUDA_CHECK(
	             cudaMemset(gpu_activations->d_expert_histogram, 0, num_experts * sizeof(int32_t))))
	{
		return false;
	}

	int router_threads = 128;
	int router_blocks = static_cast<int>((sequence_length + router_threads - 1) / router_threads);
	top2_router_kernel<<<router_blocks, router_threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(normalized_input),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_router_weights),
	    static_cast<float*>(gpu_activations->d_router_logits),
	    static_cast<int32_t*>(gpu_activations->d_expert_first),
	    static_cast<int32_t*>(gpu_activations->d_expert_second),
	    static_cast<float*>(gpu_activations->d_weight_first),
	    static_cast<float*>(gpu_activations->d_weight_second),
	    static_cast<int32_t*>(gpu_activations->d_expert_histogram),
	    static_cast<int>(sequence_length),
	    static_cast<int>(embedding_dim),
	    static_cast<int>(num_experts));

	moe_top2_dispatch_kernel<<<static_cast<int>(sequence_length), 256, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(normalized_input),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_gate),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_up),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_down),
	    static_cast<const int32_t*>(gpu_activations->d_expert_first),
	    static_cast<const int32_t*>(gpu_activations->d_expert_second),
	    static_cast<const float*>(gpu_activations->d_weight_first),
	    static_cast<const float*>(gpu_activations->d_weight_second),
	    static_cast<__nv_bfloat16*>(expert_output),
	    static_cast<int>(sequence_length),
	    static_cast<int>(embedding_dim),
	    static_cast<int>(feedforward_network_dimension),
	    static_cast<int>(num_experts));

	return CUDA_CHECK(cudaGetLastError());
}

// Run compute_mixture_experts and add result into hidden_states in-place. Caller: ai.cpp (AI::forward_mixture_experts).
//   hidden_states                 -> device hidden buffer
//   gpu_weights                   -> &layer_weights[l]
//   gpu_activations               -> &layer_activations[l]
//   sequence_length               -> sequence_length
//   embedding_dim                 -> hidden_dim
//   feedforward_network_dimension -> ffn_dim
//   stream                        -> stream / 0
extern "C" CUDA_API bool forward_mixture_experts(void* hidden_states,
                                                 const GpuWeights* gpu_weights,
                                                 GpuActivations* gpu_activations,
                                                 size_t sequence_length,
                                                 size_t embedding_dim,
                                                 size_t feedforward_network_dimension,
                                                 void* stream)
{
	if (!hidden_states || !gpu_weights || !gpu_activations || sequence_length == 0 ||
	    embedding_dim == 0)
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	size_t total_seq_dim = sequence_length * embedding_dim;

	if (!gpu_activations->d_ffn_output || gpu_activations->xform_seq_elements < total_seq_dim)
	{
		if (gpu_activations->d_ffn_output)
		{
			free_vram(gpu_activations->d_ffn_output, s);
		}
		gpu_activations->d_ffn_output = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		if (gpu_activations->d_ffn_output && gpu_activations->xform_seq_elements == 0)
		{
			gpu_activations->xform_seq_elements = total_seq_dim;
		}
	}
	if (!gpu_activations->d_ffn_output)
	{
		return false;
	}

	if (!compute_mixture_experts(hidden_states,
	                             gpu_activations->d_ffn_output,
	                             gpu_weights,
	                             gpu_activations,
	                             sequence_length,
	                             embedding_dim,
	                             feedforward_network_dimension,
	                             stream))
	{
		return false;
	}

	int add_threads = 256;
	int add_blocks = static_cast<int>((total_seq_dim + add_threads - 1) / add_threads);
	moe_tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
	    static_cast<__nv_bfloat16*>(hidden_states),
	    static_cast<const __nv_bfloat16*>(gpu_activations->d_ffn_output),
	    total_seq_dim);

	return CUDA_CHECK(cudaGetLastError());
}

// Ensure FP32 expert/router grad buffers exist and launch moe_top2_backward_kernel. Callers: backward_pass.cu, test_ai.cpp.
//   upstream_gradient             -> grad_output / d_up
//   input_gradient                -> grad_input / d_dx
//   normalized_input              -> d_normalized_feedforward / d_in
//   gpu_weights                   -> gpu_weights
//   gpu_activations               -> gpu_activations
//   sequence_length               -> S / sequence_length
//   embedding_dim                 -> D / hidden_dim
//   feedforward_network_dimension -> F / ffn_dim
//   gradient_scale                -> gradient_scale
//   stream                        -> s / stream
extern "C" CUDA_API bool backward_mixture_experts(const void* upstream_gradient,
                                                  void* input_gradient,
                                                  const void* normalized_input,
                                                  GpuWeights* gpu_weights,
                                                  const GpuActivations* gpu_activations,
                                                  size_t sequence_length,
                                                  size_t embedding_dim,
                                                  size_t feedforward_network_dimension,
                                                  float gradient_scale,
                                                  void* stream)
{
	if (!upstream_gradient || !input_gradient || !normalized_input || !gpu_weights ||
	    !gpu_activations || sequence_length == 0 || embedding_dim == 0 ||
	    feedforward_network_dimension == 0 || gpu_weights->expert_count == 0)
	{
		return false;
	}

	const size_t num_experts = gpu_weights->expert_count;
	const size_t router_elems = embedding_dim * num_experts;
	const size_t expert_elems = num_experts * embedding_dim * feedforward_network_dimension;
	cudaStream_t s = static_cast<cudaStream_t>(stream);

	auto ensure_grad = [&](void** slot, size_t elems) -> bool
	{
		if (!*slot)
		{
			if (!CUDA_CHECK(cudaMalloc(slot, elems * sizeof(float))) ||
			    !CUDA_CHECK(cudaMemsetAsync(*slot, 0, elems * sizeof(float), s)))
			{
				return false;
			}
		}
		return true;
	};
	if (!ensure_grad(&gpu_weights->router_gradient, router_elems) ||
	    !ensure_grad(&gpu_weights->expert_gate_gradient, expert_elems) ||
	    !ensure_grad(&gpu_weights->expert_up_gradient, expert_elems) ||
	    !ensure_grad(&gpu_weights->expert_down_gradient, expert_elems))
	{
		return false;
	}

	moe_top2_backward_kernel<<<static_cast<int>(sequence_length), 256, 0, s>>>(
	    static_cast<const float*>(upstream_gradient),
	    static_cast<const __nv_bfloat16*>(normalized_input),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_router_weights),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_gate),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_up),
	    static_cast<const __nv_bfloat16*>(gpu_weights->d_expert_down),
	    static_cast<const float*>(gpu_activations->d_router_logits),
	    static_cast<const int32_t*>(gpu_activations->d_expert_first),
	    static_cast<const int32_t*>(gpu_activations->d_expert_second),
	    static_cast<const float*>(gpu_activations->d_weight_first),
	    static_cast<const float*>(gpu_activations->d_weight_second),
	    static_cast<float*>(input_gradient),
	    static_cast<float*>(gpu_weights->router_gradient),
	    static_cast<float*>(gpu_weights->expert_gate_gradient),
	    static_cast<float*>(gpu_weights->expert_up_gradient),
	    static_cast<float*>(gpu_weights->expert_down_gradient),
	    static_cast<int>(sequence_length),
	    static_cast<int>(embedding_dim),
	    static_cast<int>(feedforward_network_dimension),
	    static_cast<int>(num_experts),
	    gradient_scale);

	return CUDA_CHECK(cudaGetLastError());
}

// Copy d_expert_histogram [num_experts] from GPU to host. Caller: ai.cpp (AI::forward_mixture_experts).
//   gpu_activations -> &layer_activations[l]
//   h_histogram     -> host int32_t[num_experts]
//   num_experts     -> expert_count
extern "C" CUDA_API bool download_expert_counts(const GpuActivations* gpu_activations,
                                                int32_t* h_histogram,
                                                size_t num_experts)
{
	if (!gpu_activations || !gpu_activations->d_expert_histogram || !h_histogram ||
	    num_experts == 0)
	{
		return false;
	}
	return CUDA_CHECK(cudaMemcpy(h_histogram,
	                             gpu_activations->d_expert_histogram,
	                             num_experts * sizeof(int32_t),
	                             cudaMemcpyDeviceToHost));
}

// Zero d_expert_histogram [num_experts] on stream (sync cudaMemset if stream == null).
//   gpu_activations -> GpuActivations holding d_expert_histogram
//   num_experts     -> expert_count
//   stream          -> stream or nullptr
extern "C" CUDA_API bool reset_expert_histogram(GpuActivations* gpu_activations,
                                                size_t num_experts,
                                                void* stream)
{
	if (!gpu_activations || !gpu_activations->d_expert_histogram || num_experts == 0)
	{
		return false;
	}
	cudaStream_t s = (cudaStream_t)stream;
	if (s)
	{
		return CUDA_CHECK(cudaMemsetAsync(
		    gpu_activations->d_expert_histogram, 0, num_experts * sizeof(int32_t), s));
	}
	else
	{
		return CUDA_CHECK(
		    cudaMemset(gpu_activations->d_expert_histogram, 0, num_experts * sizeof(int32_t)));
	}
}
