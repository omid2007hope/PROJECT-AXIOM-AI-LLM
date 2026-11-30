// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90c UrhG.
 */

#include <algorithm>
#include <cmath>
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#include <mma.h>

#include "../util/caching_allocator.cuh"
#include "../util/cuda_utils.cuh"
#include "../../../include/shared_params.h"
#include "backward_pass.cuh"
#include "forward_pass.cuh"
#include "rope.cuh"
#include "swiglu.cuh"

static bool is_stream_capturing(cudaStream_t stream) {
	if (!stream)
		return false;
	cudaStreamCaptureStatus capture_status = cudaStreamCaptureStatusNone;
	cudaError_t err = cudaStreamIsCapturing(stream, &capture_status);
	if (err != cudaSuccess) {
		cudaGetLastError();
		return false;
	}
	return capture_status != cudaStreamCaptureStatusNone;
}

static bool record_loss_event(GpuActivations* act, cudaStream_t stream) {
	if (!act || is_stream_capturing(stream))
		return true;
	if (!act->loss_event) {
		if (!CUDA_CHECK(cudaEventCreateWithFlags(
			    reinterpret_cast<cudaEvent_t*>(&act->loss_event), cudaEventDisableTiming))) {
			return false;
		}
	}
	if (act->loss_event) {
		return CUDA_CHECK(
			cudaEventRecord(reinterpret_cast<cudaEvent_t>(act->loss_event), stream));
	}
	return true;
}

static bool ensure_device_buffer(void** ptr,
				 size_t* capacity,
				 size_t required_items,
				 size_t item_bytes) {
	if (!ptr || !capacity || required_items == 0 || item_bytes == 0)
		return false;
	if (*ptr != nullptr && *capacity >= required_items)
		return true;
	if (*ptr != nullptr) {
		cudaFree(*ptr);
		*ptr = nullptr;
		*capacity = 0;
	}
	if (!CUDA_CHECK(cudaMalloc(ptr, required_items * item_bytes)))
		return false;
	*capacity = required_items;
	return true;
}

// =============================================================================
// =============================================================================
// Milestone 3: Discrete Autoregressive Token Classification Backward Pass
//
// 1. Cross-Entropy Loss: L = -log(P_{target})
// 2. Exact bounded logit gradient: dL/dz_i = P_i - 1[i == target]  in [-1.0, +1.0]
// 3. RMSNorm backpropagation scaling: dx_j = inv_rms * (dL/d_x_hat_j)
// =============================================================================

__global__ static void compute_loss_and_dz_kernel(
	const float* __restrict__ probs, const __nv_bfloat16* __restrict__ y,
	const __nv_bfloat16* __restrict__ target, const __nv_bfloat16* __restrict__ emb_table,
	float* __restrict__ dz,
	float* __restrict__ loss, // telemetry block, see TelemetrySlot
	size_t out_dim, size_t vocab_size, size_t emb_dim, bool is_token_training,
	float inv_temp = 1.0f) {

	size_t row = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	// Output activation health: necrosis (|y| ~ 0), saturation (y^2) and NaN/Inf
	if (row < out_dim) {
		float activation = __bfloat162float(y[row]);
		if (!isfinite(activation)) {
			atomicAdd(&loss[telemetry_nonfinite], 1.0f);
		} else {
			if (fabsf(activation) < 1e-6f) {
				atomicAdd(&loss[telemetry_dead_output], 1.0f);
			}
			atomicAdd(&loss[telemetry_activation_square], activation * activation);
		}
	}

	if (is_token_training && probs != nullptr) {
		uint32_t target_tok_id = *reinterpret_cast<const uint32_t*>(target);
		if (target_tok_id >= vocab_size) {
			if (row == 0) {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
			if (row < out_dim) {
				dz[row] = 0.0f;
			}
			return;
		}

		if (row == 0) {
			float p_target = probs[target_tok_id];
			float ce_loss = -logf(fmaxf(p_target, 1e-35f));
			if (isfinite(ce_loss)) {
				atomicAdd(&loss[telemetry_loss], ce_loss);
			} else {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
		}

		if (row < out_dim) {
			float dz_val = 0.0f;
			if (emb_table != nullptr && emb_dim == out_dim) {
				float expected_embedding = 0.0f;
				for (size_t v = 0; v < vocab_size; ++v) {
					float prob_v = probs[v];
					expected_embedding +=
						prob_v * __bfloat162float(emb_table[v * emb_dim + row]);
				}
				float target_embedding =
					__bfloat162float(emb_table[target_tok_id * emb_dim + row]);
				dz_val = inv_temp * (expected_embedding - target_embedding);
			} else {
				if (row < vocab_size) {
					dz_val = probs[row] - (row == target_tok_id ? 1.0f : 0.0f);
				}
			}

			if (isfinite(dz_val)) {
				atomicAdd(&loss[telemetry_gradient_square], dz_val * dz_val);
			} else {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
				dz_val = 0.0f;
			}
			dz_val = fmaxf(-10.0f, fminf(10.0f, dz_val));
			dz[row] = dz_val;
		}
	} else {
		if (row < out_dim) {
			float y_val = __bfloat162float(y[row]);
			float t_val = __bfloat162float(target[row]);
			float dy = y_val - t_val;
			if (isfinite(dy)) {
				atomicAdd(&loss[telemetry_gradient_square], dy * dy);
			} else {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
				dy = 0.0f;
			}
			float dz_val = fmaxf(-1.0f, fminf(1.0f, dy));
			dz[row] = dz_val;

			if (row == 0) {
				float mse_loss = 0.0f;
				for (size_t r = 0; r < out_dim; ++r) {
					float y_r = __bfloat162float(y[r]);
					float t_r = __bfloat162float(target[r]);
					float d = y_r - t_r;
					if (isfinite(d)) {
						mse_loss += 0.5f * d * d;
					}
				}
				atomicAdd(&loss[telemetry_loss], mse_loss);
			}
		}
	}
}

__device__ __forceinline__ uint32_t resolve_target_token(size_t s,
							     size_t S,
							     const uint32_t* token_ids,
							     const __nv_bfloat16* target) {
	return (s + 1 < S && token_ids != nullptr)
		       ? token_ids[s + 1]
		       : (target ? *reinterpret_cast<const uint32_t*>(target) : 0U);
}

__device__ static float compute_softmax_stats(const __nv_bfloat16* row,
					      size_t vocab_size,
					      float inv_temp,
					      float* out_inv_sum) {
	__shared__ float s_max[32];
	__shared__ float s_sum[32];

	float local_max = -1e30f;
	float local_sum = 0.0f;

	auto accumulate_logit = [&](float raw_val) {
		if (!isfinite(raw_val)) {
			return;
		}
		float scaled = raw_val * inv_temp;
		if (scaled > local_max) {
			if (local_sum > 0.0f) {
				local_sum = local_sum * __expf(fmaxf(-50.0f, local_max - scaled)) + 1.0f;
			} else {
				local_sum = 1.0f;
			}
			local_max = scaled;
		} else {
			local_sum += __expf(fmaxf(-50.0f, scaled - local_max));
		}
	};

	const bool aligned_16 = ((reinterpret_cast<uintptr_t>(row) & 15U) == 0U);
	size_t vec_count = aligned_16 ? (vocab_size >> 3) : 0U;
	const uint4* vec_row = reinterpret_cast<const uint4*>(row);
	for (size_t idx = threadIdx.x; idx < vec_count; idx += blockDim.x) {
		uint4 chunk = vec_row[idx];
		float2 p0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.x));
		float2 p1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.y));
		float2 p2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.z));
		float2 p3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.w));
		accumulate_logit(p0.x);
		accumulate_logit(p0.y);
		accumulate_logit(p1.x);
		accumulate_logit(p1.y);
		accumulate_logit(p2.x);
		accumulate_logit(p2.y);
		accumulate_logit(p3.x);
		accumulate_logit(p3.y);
	}
	for (size_t v = (vec_count << 3) + threadIdx.x; v < vocab_size; v += blockDim.x) {
		accumulate_logit(__bfloat162float(row[v]));
	}

	for (int offset = 16; offset > 0; offset >>= 1) {
		float other_max = __shfl_down_sync(0xffffffff, local_max, offset);
		float other_sum = __shfl_down_sync(0xffffffff, local_sum, offset);
		if (other_sum > 0.0f) {
			float merged_max = fmaxf(local_max, other_max);
			float left_term =
				(local_sum > 0.0f) ? (local_sum * expf(fmaxf(-50.0f, local_max - merged_max))) : 0.0f;
			float right_term = other_sum * expf(fmaxf(-50.0f, other_max - merged_max));
			local_max = merged_max;
			local_sum = left_term + right_term;
		}
	}

	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0) {
		s_max[wid] = local_max;
		s_sum[wid] = local_sum;
	}
	__syncthreads();

	if (wid == 0) {
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_max = (lane < num_warps) ? s_max[lane] : -1e30f;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		for (int offset = 16; offset > 0; offset >>= 1) {
			float other_max = __shfl_down_sync(0xffffffff, warp_max, offset);
			float other_sum = __shfl_down_sync(0xffffffff, warp_sum, offset);
			if (other_sum > 0.0f) {
				float merged_max = fmaxf(warp_max, other_max);
				float left_term =
					(warp_sum > 0.0f)
						? (warp_sum * expf(fmaxf(-50.0f, warp_max - merged_max)))
						: 0.0f;
				float right_term = other_sum * expf(fmaxf(-50.0f, other_max - merged_max));
				warp_max = merged_max;
				warp_sum = left_term + right_term;
			}
		}
		if (lane == 0) {
			s_max[0] = warp_max;
			s_sum[0] = (warp_sum > 1e-12f && isfinite(warp_sum)) ? warp_sum : 1.0f;
		}
	}
	__syncthreads();

	*out_inv_sum = 1.0f / s_sum[0];
	return s_max[0];
}

__device__ static size_t count_valid_targets(size_t S,
					     size_t vocab_size,
					     const uint32_t* token_ids,
					     const __nv_bfloat16* target) {
	__shared__ uint32_t s_valid[32];
	uint32_t local_valid = 0;
	for (size_t k = threadIdx.x; k < S; k += blockDim.x) {
		uint32_t tok = resolve_target_token(k, S, token_ids, target);
		if (tok != 0 && tok < vocab_size) {
			++local_valid;
		}
	}
	for (int offset = 16; offset > 0; offset >>= 1) {
		local_valid += __shfl_down_sync(0xffffffff, local_valid, offset);
	}
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0) {
		s_valid[wid] = local_valid;
	}
	__syncthreads();
	if (wid == 0) {
		int num_warps = (blockDim.x + 31) >> 5;
		uint32_t warp_valid = (lane < num_warps) ? s_valid[lane] : 0U;
		for (int offset = 16; offset > 0; offset >>= 1) {
			warp_valid += __shfl_down_sync(0xffffffff, warp_valid, offset);
		}
		if (lane == 0) {
			s_valid[0] = warp_valid;
		}
	}
	__syncthreads();
	return static_cast<size_t>(s_valid[0]);
}

__global__ static void compute_cross_entropy_and_dz_kernel(
	__nv_bfloat16* __restrict__ logits_and_grad,
	const uint32_t* __restrict__ token_ids,
	const __nv_bfloat16* __restrict__ target,
	float* __restrict__ loss,
	size_t S,
	size_t vocab_size,
	float inv_temp) {

	size_t s = blockIdx.x;
	if (s >= S)
		return;

	__nv_bfloat16* row = logits_and_grad + s * vocab_size;
	uint32_t target_tok_id = resolve_target_token(s, S, token_ids, target);
	if (target_tok_id == 0 || target_tok_id >= vocab_size) {
		for (size_t v = threadIdx.x; v < vocab_size; v += blockDim.x) {
			row[v] = __float2bfloat16(0.0f);
		}
		return;
	}

	size_t valid_count = count_valid_targets(S, vocab_size, token_ids, target);
	float seq_scale = 1.0f / static_cast<float>(valid_count > 0 ? valid_count : (S > 0 ? S : 1));
	float inv_sum = 1.0f;
	float scaled_max = compute_softmax_stats(row, vocab_size, inv_temp, &inv_sum);

	auto compute_logit_gradient = [&](size_t vocab_idx, float val) -> float {
		float exp_val = __expf(fmaxf(-50.0f, fminf(50.0f, val * inv_temp - scaled_max)));
		float prob = exp_val * inv_sum;

		if (vocab_idx == target_tok_id && loss) {
			float ce_loss = -logf(fmaxf(prob, 1e-35f));
			if (isfinite(ce_loss)) {
				atomicAdd(&loss[telemetry_loss], ce_loss * seq_scale);
			} else {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
		}

		float target_indicator = (vocab_idx == target_tok_id) ? 1.0f : 0.0f;
		float dz = seq_scale * inv_temp * (prob - target_indicator);
		if (!isfinite(dz)) {
			if (loss) {
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
			dz = 0.0f;
		}
		return fmaxf(-10.0f, fminf(10.0f, dz));
	};

	const bool aligned_16 = ((reinterpret_cast<uintptr_t>(row) & 15U) == 0U);
	const size_t vec_count = aligned_16 ? (vocab_size >> 3) : 0U;
	uint4* vec_row = reinterpret_cast<uint4*>(row);
	for (size_t idx = threadIdx.x; idx < vec_count; idx += blockDim.x) {
		const size_t v_base = idx << 3;
		uint4 chunk = vec_row[idx];
		float2 p0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.x));
		float2 p1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.y));
		float2 p2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.z));
		float2 p3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&chunk.w));

		float2 g0 = make_float2(compute_logit_gradient(v_base + 0U, p0.x),
					compute_logit_gradient(v_base + 1U, p0.y));
		float2 g1 = make_float2(compute_logit_gradient(v_base + 2U, p1.x),
					compute_logit_gradient(v_base + 3U, p1.y));
		float2 g2 = make_float2(compute_logit_gradient(v_base + 4U, p2.x),
					compute_logit_gradient(v_base + 5U, p2.y));
		float2 g3 = make_float2(compute_logit_gradient(v_base + 6U, p3.x),
					compute_logit_gradient(v_base + 7U, p3.y));

		uint4 out_chunk;
		*reinterpret_cast<__nv_bfloat162*>(&out_chunk.x) = __float22bfloat162_rn(g0);
		*reinterpret_cast<__nv_bfloat162*>(&out_chunk.y) = __float22bfloat162_rn(g1);
		*reinterpret_cast<__nv_bfloat162*>(&out_chunk.z) = __float22bfloat162_rn(g2);
		*reinterpret_cast<__nv_bfloat162*>(&out_chunk.w) = __float22bfloat162_rn(g3);
		vec_row[idx] = out_chunk;
	}
	for (size_t v = (vec_count << 3) + threadIdx.x; v < vocab_size; v += blockDim.x) {
		row[v] = __float2bfloat16(compute_logit_gradient(v, __bfloat162float(row[v])));
	}
}

__global__ static void evaluate_sequence_ce_kernel(
	const __nv_bfloat16* __restrict__ logits,
	const uint32_t* __restrict__ token_ids,
	const __nv_bfloat16* __restrict__ target,
	float* __restrict__ out_sum_and_count,
	size_t S,
	size_t vocab_size,
	float inv_temp) {

	size_t s = blockIdx.x;
	if (s >= S)
		return;

	uint32_t target_tok_id = resolve_target_token(s, S, token_ids, target);
	if (target_tok_id == 0 || target_tok_id >= vocab_size)
		return;

	const __nv_bfloat16* row = logits + s * vocab_size;
	float inv_sum = 1.0f;
	float scaled_max = compute_softmax_stats(row, vocab_size, inv_temp, &inv_sum);

	if (threadIdx.x == 0) {
		float val = __bfloat162float(row[target_tok_id]);
		float exp_val = expf(fmaxf(-50.0f, fminf(50.0f, val * inv_temp - scaled_max)));
		float prob = exp_val * inv_sum;
		float ce_loss = -logf(fmaxf(prob, 1e-35f));
		if (isfinite(ce_loss)) {
			atomicAdd(&out_sum_and_count[0], ce_loss);
			atomicAdd(&out_sum_and_count[1], 1.0f);
		}
	}
}

__global__ static void measure_output_telemetry_kernel(
	const __nv_bfloat16* __restrict__ y,
	float* __restrict__ loss,
	size_t out_dim) {
	if (!y || !loss || out_dim == 0)
		return;

	float local_dead = 0.0f;
	float local_act_sq = 0.0f;
	float local_nf = 0.0f;

	for (size_t i = threadIdx.x; i < out_dim; i += blockDim.x) {
		float activation = __bfloat162float(y[i]);
		if (!isfinite(activation)) {
			local_nf += 1.0f;
		} else {
			if (fabsf(activation) < 1e-6f) {
				local_dead += 1.0f;
			}
			local_act_sq += activation * activation;
		}
	}

	for (int offset = 16; offset > 0; offset /= 2) {
		local_dead += __shfl_down_sync(0xffffffff, local_dead, offset);
		local_act_sq += __shfl_down_sync(0xffffffff, local_act_sq, offset);
		local_nf += __shfl_down_sync(0xffffffff, local_nf, offset);
	}

	__shared__ float s_dead[8];
	__shared__ float s_act[8];
	__shared__ float s_nf[8];
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0 && wid < 8) {
		s_dead[wid] = local_dead;
		s_act[wid] = local_act_sq;
		s_nf[wid] = local_nf;
	}
	__syncthreads();

	if (threadIdx.x == 0) {
		float d_sum = 0.0f, a_sum = 0.0f, nf_sum = 0.0f;
		int warps = (blockDim.x + 31) / 32;
		for (int w = 0; w < warps && w < 8; ++w) {
			d_sum += s_dead[w];
			a_sum += s_act[w];
			nf_sum += s_nf[w];
		}
		if (d_sum > 0.0f) atomicAdd(&loss[telemetry_dead_output], d_sum);
		if (a_sum > 0.0f) atomicAdd(&loss[telemetry_activation_square], a_sum);
		if (nf_sum > 0.0f) atomicAdd(&loss[telemetry_nonfinite], nf_sum);
	}
}

__global__ static void scale_dh_to_dx_kernel(
	const __nv_bfloat16* __restrict__ dh,
	float* __restrict__ dx,
	size_t total_elements,
	float scale = 1.0f) {

	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < total_elements) {
		float val = __bfloat162float(dh[i]) * scale;
		val = isfinite(val) ? fmaxf(-10.0f, fminf(10.0f, val)) : 0.0f;
		dx[i] = val;
	}
}

__global__ static void backward_pass_kernel(
	float* __restrict__ W_master, __nv_bfloat16* __restrict__ W, float* __restrict__ b_master,
	__nv_bfloat16* __restrict__ b, const __nv_bfloat16* __restrict__ x,
	const float* __restrict__ dz_vector, size_t in_dim, size_t out_dim, float learning_rate) {

	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (i < out_dim * in_dim) {
		size_t row = i / in_dim;
		size_t col = i % in_dim;

		float dz = dz_vector[row];

		float x_val = __bfloat162float(x[col]);
		if (isnan(x_val) || isinf(x_val)) {
			x_val = 0.0f;
		}

		float weight_lr = learning_rate;

		float w_val = W_master[i] - weight_lr * dz * x_val;
		if (isfinite(w_val)) {
			w_val = fmaxf(-10.0f, fminf(10.0f, w_val));
			W_master[i] = w_val;
			W[i] = __float2bfloat16(w_val);
		}

		if (col == 0) {
			float b_val = b_master[row] - learning_rate * dz;
			if (isfinite(b_val)) {
				b_val = fmaxf(-10.0f, fminf(10.0f, b_val));
				b_master[row] = b_val;
				b[row] = __float2bfloat16(b_val);
			}
		}
	}
}

// Phase 6.2: Fused AdamW Kernel in CUDA
__global__ static void backward_pass_adamw_kernel(
	float* __restrict__ W_master, __nv_bfloat16* __restrict__ W, float* __restrict__ W_m,
	float* __restrict__ W_v, float* __restrict__ b_master, __nv_bfloat16* __restrict__ b,
	float* __restrict__ b_m, float* __restrict__ b_v, const __nv_bfloat16* __restrict__ x,
	const float* __restrict__ dz_vector, size_t in_dim, size_t out_dim, float learning_rate,
	float inverse_bias_one, float inverse_bias_two, float beta1, float beta2, float eps,
	float weight_decay) {

	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (i < out_dim * in_dim) {
		size_t row = i / in_dim;
		size_t col = i % in_dim;

		float dz = dz_vector[row];

		float x_val = __bfloat162float(x[col]);
		if (isnan(x_val) || isinf(x_val)) {
			x_val = 0.0f;
		}

		float in_dim_f = static_cast<float>(in_dim > 0 ? in_dim : 1);
		float weight_lr = learning_rate / sqrtf(in_dim_f);
		float current_weight = W_master[i];

		if (W_m != nullptr && W_v != nullptr) {
			float weight_grad = dz * x_val;
			if (!isfinite(weight_grad))
				weight_grad = 0.0f;
			weight_grad = fmaxf(-1.0f, fminf(1.0f, weight_grad));

			float mom = beta1 * W_m[i] + (1.0f - beta1) * weight_grad;
			float var = beta2 * W_v[i] + (1.0f - beta2) * weight_grad * weight_grad;
			W_m[i] = mom;
			W_v[i] = var;

			float mom_hat = mom * inverse_bias_one;
			float var_hat = var * inverse_bias_two;

			float update = mom_hat / (sqrtf(var_hat) + eps) + weight_decay * current_weight;
			float w_val = current_weight - weight_lr * update;

			if (isfinite(w_val)) {
				w_val = fmaxf(-10.0f, fminf(10.0f, w_val));
				W_master[i] = w_val;
				W[i] = __float2bfloat16(w_val);
			}
		} else {
			float update = dz * x_val + weight_decay * current_weight;
			float w_val = current_weight - weight_lr * update;

			if (isfinite(w_val)) {
				w_val = fmaxf(-10.0f, fminf(10.0f, w_val));
				W_master[i] = w_val;
				W[i] = __float2bfloat16(w_val);
			}
		}

		if (col == 0) {
			float out_dim_f = static_cast<float>(out_dim > 0 ? out_dim : 1);
			float rms_floor = 1.0f / sqrtf(out_dim_f);
			float bg = dz;
			float bm = beta1 * b_m[row] + (1.0f - beta1) * bg;
			float bv = beta2 * b_v[row] + (1.0f - beta2) * bg * bg;
			b_m[row] = bm;
			b_v[row] = bv;

			float bm_hat = bm * inverse_bias_one;
			float bv_hat = bv * inverse_bias_two;
			float current_bias = b_master[row];
			float b_update =
				bm_hat / (sqrtf(bv_hat) + rms_floor + eps) + weight_decay * current_bias;
			float b_val = current_bias - learning_rate * b_update;

			if (isfinite(b_val)) {
				b_val = fmaxf(-10.0f, fminf(10.0f, b_val));
				b_master[row] = b_val;
				b[row] = __float2bfloat16(b_val);
			}
		}
	}
}

__global__ static void compute_input_gradient(const float* __restrict__ W_master,
											  const float* __restrict__ dz_vector,
											  float* __restrict__ dx_out, size_t in_dim,
											  size_t out_dim) {
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (j < in_dim) {
		float grad_j = 0.0f;
		for (size_t row = 0; row < out_dim; ++row) {
			grad_j += dz_vector[row] * W_master[row * in_dim + j];
		}
		dx_out[j] = isfinite(grad_j) ? grad_j : 0.0f;
	}
}

__global__ static void backward_rms_norm(const __nv_bfloat16* __restrict__ x_hat,
										 const float* __restrict__ inv_rms_ptr,
										 float* __restrict__ dx_inout,
										 size_t S,
										 size_t D) {
	size_t s = blockIdx.x;
	if (s >= S)
		return;

	size_t offset = s * D;
	__shared__ float s_sum[32];
	float dot_sum = 0.0f;

	for (size_t k = threadIdx.x; k < D; k += blockDim.x) {
		float g_k = dx_inout[offset + k];
		float x_k = __bfloat162float(x_hat[offset + k]);
		if (isfinite(g_k) && isfinite(x_k)) {
			dot_sum += g_k * x_k;
		}
	}

	for (int shift = 16; shift > 0; shift /= 2) {
		dot_sum += __shfl_down_sync(0xffffffff, dot_sum, shift);
	}

	int lane = threadIdx.x % 32;
	int wid = threadIdx.x / 32;
	if (lane == 0) {
		s_sum[wid] = dot_sum;
	}
	__syncthreads();

	if (wid == 0) {
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		for (int shift = 16; shift > 0; shift /= 2) {
			warp_sum += __shfl_down_sync(0xffffffff, warp_sum, shift);
		}
		if (lane == 0) {
			s_sum[0] = warp_sum / static_cast<float>(D > 0 ? D : 1);
		}
	}
	__syncthreads();

	float mean_dot = s_sum[0];
	float inv_rms = (inv_rms_ptr && isfinite(inv_rms_ptr[s])) ? inv_rms_ptr[s] : 1.0f;

	for (size_t j = threadIdx.x; j < D; j += blockDim.x) {
		float g_j = dx_inout[offset + j];
		float x_j = __bfloat162float(x_hat[offset + j]);
		float dx_j = inv_rms * (g_j - x_j * mean_dot);
		dx_j = isfinite(dx_j) ? fmaxf(-10.0f, fminf(10.0f, dx_j)) : 0.0f;
		dx_inout[offset + j] = dx_j;
	}
}

__global__ static void update_output_head(const float* __restrict__ probs,
										  const __nv_bfloat16* __restrict__ y,
										  const __nv_bfloat16* __restrict__ target,
										  float* __restrict__ table_master,
										  __nv_bfloat16* __restrict__ table, size_t vocab_size,
										  size_t emb_dim, float learning_rate, float seq_scale = 1.0f) {
	size_t v = blockIdx.x;
	if (v == 0 || v >= vocab_size) {
		return;
	}

	uint32_t target_tok_id = *reinterpret_cast<const uint32_t*>(target);
	if (target_tok_id >= vocab_size) {
		return;
	}

	float p = probs[v];
	if (p <= 1e-35f && v != target_tok_id) {
		return;
	}

	float grad_logit = (p - (v == target_tok_id ? 1.0f : 0.0f)) * seq_scale;
	float emb_dim_f = static_cast<float>(emb_dim > 0 ? emb_dim : 1);
	float head_lr = learning_rate / sqrtf(emb_dim_f);
	constexpr float bound_limit = 2.0f;
	size_t row_offset = v * emb_dim;

	__shared__ float s_y_sq[32];
	float local_y_sq = 0.0f;
	for (size_t d = threadIdx.x; d < emb_dim; d += blockDim.x) {
		float y_val = __bfloat162float(y[d]);
		if (isfinite(y_val)) {
			local_y_sq += y_val * y_val;
		}
	}
	for (int offset = 16; offset > 0; offset /= 2) {
		local_y_sq += __shfl_down_sync(0xffffffff, local_y_sq, offset);
	}
	int lane = threadIdx.x % 32;
	int wid = threadIdx.x / 32;
	if (lane == 0) {
		s_y_sq[wid] = local_y_sq;
	}
	__syncthreads();
	if (wid == 0) {
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sq = (lane < num_warps) ? s_y_sq[lane] : 0.0f;
		for (int offset = 16; offset > 0; offset /= 2) {
			warp_sq += __shfl_down_sync(0xffffffff, warp_sq, offset);
		}
		if (lane == 0) {
			float mean_y_sq = warp_sq / emb_dim_f;
			s_y_sq[0] = fmaxf(1.0f, sqrtf(mean_y_sq));
		}
	}
	__syncthreads();
	float rms_y = s_y_sq[0];

	constexpr float token_weight_decay = 0.01f;

	for (size_t d = threadIdx.x; d < emb_dim; d += blockDim.x) {
		float y_val = __bfloat162float(y[d]);
		if (isfinite(y_val)) {
			float norm_y = y_val / rms_y;
			float grad_e = fmaxf(-10.0f, fminf(10.0f, grad_logit * norm_y));
			size_t table_idx = row_offset + d;
			float cur_val = table_master[table_idx];
			float new_val = cur_val - head_lr * (grad_e + token_weight_decay * cur_val);
			if (isfinite(new_val)) {
				new_val = fmaxf(-bound_limit, fminf(bound_limit, new_val));
				table_master[table_idx] = new_val;
				table[table_idx] = __float2bfloat16(new_val);
			}
		}
	}
}

// Phase 5: Backward Scatter Kernel & Input Gradient Calculation
__global__ static void backward_scatter_embeddings_kernel(
	const uint32_t* __restrict__ token_ids, float* __restrict__ table_master,
	const float* __restrict__ dx_in, size_t num_tokens, size_t embedding_dim, size_t vocab_size,
	float learning_rate, bool update_table) {

	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (j < in_dim && update_table) {
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];

		// PAD (ID 0) is a fixed zero vector and never learns
		if (tok_id != 0 && tok_id < vocab_size) {
			size_t table_idx = tok_id * embedding_dim + dim_idx;
			float eff_lr =
				learning_rate * rsqrtf(static_cast<float>(embedding_dim > 0 ? embedding_dim : 1));
			float delta = -eff_lr * dx_in[j];
			if (isfinite(delta)) {
				atomicAdd(&table_master[table_idx], delta);
			}
		}
	}
}

__global__ static void sync_scattered_embeddings(const uint32_t* __restrict__ token_ids,
												 float* __restrict__ table_master,
												 __nv_bfloat16* __restrict__ table,
												 size_t num_tokens, size_t embedding_dim,
												 size_t vocab_size) {
	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (j < in_dim) {
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];

		if (tok_id != 0 && tok_id < vocab_size) {
			constexpr float bound_limit = 2.0f;
			size_t table_idx = tok_id * embedding_dim + dim_idx;
			float val = table_master[table_idx];
			if (!isfinite(val)) {
				val = 0.0f;
				table_master[table_idx] = val;
			} else if (val > bound_limit) {
				val = bound_limit;
				table_master[table_idx] = val;
			} else if (val < -bound_limit) {
				val = -bound_limit;
				table_master[table_idx] = val;
			}
			table[table_idx] = __float2bfloat16(val);
		}
	}
}

__global__ static void accumulate_scatter_grad_kernel(
	const uint32_t* __restrict__ token_ids,
	float* __restrict__ grad_table,
	const float* __restrict__ dx_in,
	size_t num_tokens,
	size_t embedding_dim,
	size_t vocab_size) {
	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (j < in_dim) {
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];
		if (tok_id != 0 && tok_id < vocab_size) {
			float g = dx_in[j];
			if (isfinite(g)) {
				atomicAdd(&grad_table[tok_id * embedding_dim + dim_idx], g);
			}
		}
	}
}

__device__ static void accumulate_block_grad_sq(float g_sq, float* __restrict__ telemetry_grad_sq) {
	if (!telemetry_grad_sq)
		return;
	for (int offset = 16; offset > 0; offset /= 2) {
		g_sq += __shfl_down_sync(0xffffffff, g_sq, offset);
	}
	__shared__ float s_sq[8];
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0 && wid < 8) {
		s_sq[wid] = g_sq;
	}
	__syncthreads();
	if (threadIdx.x == 0) {
		float block_sq = 0.0f;
		int warps = (blockDim.x + 31) / 32;
		for (int w = 0; w < warps && w < 8; ++w) {
			block_sq += s_sq[w];
		}
		if (block_sq > 0.0f && isfinite(block_sq)) {
			atomicAdd(telemetry_grad_sq, block_sq);
		}
	}
}

static void compute_bias_scales(uint64_t step,
				float beta_one,
				float beta_two,
				float& inverse_bias_one,
				float& inverse_bias_two) {
	const double step_value = static_cast<double>(step > 0 ? step : 1);
	const float correction_one =
		static_cast<float>(1.0 - std::pow(static_cast<double>(beta_one), step_value));
	const float correction_two =
		static_cast<float>(1.0 - std::pow(static_cast<double>(beta_two), step_value));
	inverse_bias_one = (correction_one > 1e-7f) ? (1.0f / correction_one) : 1.0f;
	inverse_bias_two = (correction_two > 1e-7f) ? (1.0f / correction_two) : 1.0f;
}

__global__ static void fused_matrix_adamw_kernel(
	float* __restrict__ W_master, __nv_bfloat16* __restrict__ W, float* __restrict__ W_m,
	float* __restrict__ W_v, const float* __restrict__ grad_W, size_t total_elements,
	float learning_rate, float inverse_bias_one, float inverse_bias_two, float beta1, float beta2,
	float eps, float weight_decay, size_t start_element = 0,
	float* __restrict__ telemetry_grad_sq = nullptr) {

	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	const float one_minus_b1 = 1.0f - beta1;
	const float one_minus_b2 = 1.0f - beta2;
	float g_sq = 0.0f;

	for (size_t idx = start_element + blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
		 idx < total_elements; idx += stride) {
		float g = grad_W[idx];
		if (!isfinite(g))
			g = 0.0f;
		g_sq += g * g;
		g = fmaxf(-100.0f, fminf(100.0f, g));

		float m = beta1 * W_m[idx] + one_minus_b1 * g;
		float v = beta2 * W_v[idx] + one_minus_b2 * g * g;
		W_m[idx] = m;
		W_v[idx] = v;

		float m_hat = m * inverse_bias_one;
		float v_hat = v * inverse_bias_two;

		float current_w = W_master[idx];
		float update = m_hat / (sqrtf(v_hat) + eps);
		float w_val = current_w - learning_rate * (update + weight_decay * current_w);

		if (isfinite(w_val)) {
			w_val = fmaxf(-2.0f, fminf(2.0f, w_val));
			W_master[idx] = w_val;
			W[idx] = __float2bfloat16(w_val);
		}
	}
	accumulate_block_grad_sq(g_sq, telemetry_grad_sq);
}

__global__ static void fused_matrix_sgd_kernel(
	float* __restrict__ W_master, __nv_bfloat16* __restrict__ W, const float* __restrict__ grad_W,
	size_t total_elements, size_t in_dim, float learning_rate, float weight_decay,
	size_t start_element = 0,
	float* __restrict__ telemetry_grad_sq = nullptr) {

	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	const float eff_lr = learning_rate * rsqrtf(static_cast<float>(in_dim > 0 ? in_dim : 1));
	float g_sq = 0.0f;

	for (size_t idx = start_element + blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
		 idx < total_elements; idx += stride) {
		float g = grad_W[idx];
		if (!isfinite(g))
			g = 0.0f;
		g_sq += g * g;
		g = fmaxf(-100.0f, fminf(100.0f, g));

		float current_w = W_master[idx];
		float w_val = current_w - eff_lr * (g + weight_decay * current_w);
		if (isfinite(w_val)) {
			w_val = fmaxf(-2.0f, fminf(2.0f, w_val));
			W_master[idx] = w_val;
			W[idx] = __float2bfloat16(w_val);
		}
	}
	accumulate_block_grad_sq(g_sq, telemetry_grad_sq);
}

static bool apply_embedding_optimizer(GpuEmbeddings* gpu_embeddings,
				      const float* d_grad_E,
				      size_t vocab_sz,
				      size_t emb_dim,
				      float learning_rate,
				      uint64_t step_count,
				      bool use_adamw,
				      float* telemetry_grad_sq,
				      cudaStream_t stream) {
	if (!gpu_embeddings || !d_grad_E || vocab_sz <= 1 || emb_dim == 0)
		return true;

	size_t grad_e_elements = vocab_sz * emb_dim;
	size_t active_elements = grad_e_elements - emb_dim;
	constexpr int e_threads = 256;
	int e_blocks =
		static_cast<int>(std::min<size_t>((active_elements + e_threads - 1) / e_threads, 2048U));
	constexpr float e_beta1 = 0.9f;
	constexpr float e_beta2 = 0.999f;
	constexpr float e_eps = 1e-8f;
	constexpr float e_weight_decay = 0.01f;

	if (use_adamw && gpu_embeddings->d_m && gpu_embeddings->d_v) {
		float inverse_bias_one = 1.0f;
		float inverse_bias_two = 1.0f;
		compute_bias_scales(step_count, e_beta1, e_beta2, inverse_bias_one, inverse_bias_two);
		fused_matrix_adamw_kernel<<<e_blocks, e_threads, 0, stream>>>(
			static_cast<float*>(gpu_embeddings->d_table_master),
			static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
			static_cast<float*>(gpu_embeddings->d_m),
			static_cast<float*>(gpu_embeddings->d_v),
			d_grad_E,
			grad_e_elements,
			learning_rate,
			inverse_bias_one,
			inverse_bias_two,
			e_beta1,
			e_beta2,
			e_eps,
			e_weight_decay,
			emb_dim /* skip PAD row 0 */,
			telemetry_grad_sq);
	} else {
		fused_matrix_sgd_kernel<<<e_blocks, e_threads, 0, stream>>>(
			static_cast<float*>(gpu_embeddings->d_table_master),
			static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
			d_grad_E,
			grad_e_elements,
			emb_dim,
			learning_rate,
			e_weight_decay,
			emb_dim /* skip PAD row 0 */,
			telemetry_grad_sq);
	}
	return CUDA_CHECK(cudaGetLastError());
}

extern "C" CUDA_API bool backward_scatter_embeddings(
	const GpuPortion* gpu_portion,
	GpuEmbeddings* gpu_embeddings,
	const void* d_dx,
	size_t num_tokens,
	size_t embedding_dim,
	float learning_rate,
	int buffer_index,
	void* stream,
	GpuActivations* gpu_activations,
	const GpuWeights* gpu_weights,
	bool apply_adamw) {

	if (!gpu_portion || !gpu_embeddings || !gpu_embeddings->d_table ||
		!gpu_embeddings->d_table_master || !d_dx || buffer_index < 0 || buffer_index >= 2 ||
		!gpu_portion->d_token_ids[buffer_index] || num_tokens == 0 || embedding_dim == 0) {
		return false;
	}

	cudaStream_t s = stream ? static_cast<cudaStream_t>(stream)
							: static_cast<cudaStream_t>(gpu_portion->stream[buffer_index]);
	size_t input_dim = num_tokens * embedding_dim;
	int threads = 256;
	int blocks = static_cast<int>((input_dim + threads - 1) / threads);

	if (apply_adamw && gpu_activations && gpu_activations->d_grad_table && gpu_weights) {
		size_t vocab_sz = (gpu_embeddings->active_vocab_size > 0)
					  ? gpu_embeddings->active_vocab_size
					  : gpu_embeddings->vocab_size;
		size_t needed_elems = vocab_sz * embedding_dim;
		if (gpu_activations->grad_table_capacity >= needed_elems) {
			accumulate_scatter_grad_kernel<<<blocks, threads, 0, s>>>(
				static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
				static_cast<float*>(gpu_activations->d_grad_table),
				static_cast<const float*>(d_dx),
				num_tokens,
				embedding_dim,
				vocab_sz);
			if (!CUDA_CHECK(cudaGetLastError()))
				return false;

			float* grad_sq_slot =
				gpu_activations->d_loss
					? (static_cast<float*>(gpu_activations->d_loss) + telemetry_gradient_square)
					: nullptr;
			if (!apply_embedding_optimizer(
					gpu_embeddings,
					static_cast<const float*>(gpu_activations->d_grad_table),
					vocab_sz,
					embedding_dim,
					learning_rate,
					gpu_weights->step_count,
					true,
					grad_sq_slot,
					s)) {
				return false;
			}
			if (!record_loss_event(gpu_activations, s)) {
				return false;
			}
			if (!is_stream_capturing(s) && gpu_portion->compute_done[buffer_index]) {
				const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
				return CUDA_CHECK(cudaEventRecord(
					static_cast<cudaEvent_t>(gpu_portion->compute_done[buffer_index]), s));
			}
			return true;
		}
	}

	bool update_table = true;
	backward_scatter_embeddings_kernel<<<blocks, threads, 0, s>>>(
		static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		static_cast<float*>(gpu_embeddings->d_table_master), static_cast<const float*>(d_dx),
		num_tokens, embedding_dim, gpu_embeddings->vocab_size, learning_rate, update_table);

	sync_scattered_embeddings<<<blocks, threads, 0, s>>>(
		static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		static_cast<float*>(gpu_embeddings->d_table_master),
		static_cast<__nv_bfloat16*>(gpu_embeddings->d_table), num_tokens, embedding_dim,
		gpu_embeddings->vocab_size);

	if (!CUDA_CHECK(cudaGetLastError())) {
		return false;
	}
	if (!record_loss_event(gpu_activations, s)) {
		return false;
	}
	if (!is_stream_capturing(s) && gpu_portion->compute_done[buffer_index]) {
		const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
		return CUDA_CHECK(cudaEventRecord(
			static_cast<cudaEvent_t>(gpu_portion->compute_done[buffer_index]), s));
	}
	return true;
}

extern "C" CUDA_API bool backward_pass_with_embeddings(
	const GpuPortion* gpu_portion, GpuEmbeddings* gpu_embeddings, GpuWeights* gpu_weights,
	const GpuActivations* gpu_activations, size_t input_dim, size_t output_dim, float learning_rate,
	int buffer_index, bool use_adamw, bool scatter_embeddings, bool defer_embedding_update) {

	// Safe Guard
	if (!gpu_portion || !gpu_weights || !gpu_activations || buffer_index < 0 || buffer_index >= 2 ||
		!gpu_portion->d_context_window[buffer_index] || !gpu_portion->d_target[buffer_index] ||
		!gpu_activations->d_output || !gpu_activations->d_loss || input_dim == 0 ||
		output_dim == 0) {
		return false;
	}

	bool is_transformer_readout = (gpu_weights->d_query_weights != nullptr && input_dim > output_dim);
	if (!is_transformer_readout &&
		(!gpu_weights->d_weights || !gpu_weights->d_bias || !gpu_weights->d_weights_master ||
		 !gpu_weights->d_bias_master)) {
		return false;
	}

	cudaStream_t stream = (cudaStream_t)gpu_portion->stream[buffer_index];
	gpu_weights->step_count += 1;

	// Lazy allocation of AdamW weight & bias momentum & variance buffers if requested
	if (!is_transformer_readout && use_adamw &&
		(!gpu_weights->d_bias_m || !gpu_weights->d_bias_v || !gpu_weights->d_weights_m ||
		 !gpu_weights->d_weights_v)) {
		size_t b_elems = output_dim;
		if (!gpu_weights->d_bias_m)
			gpu_weights->d_bias_m = allocate_vram(b_elems * sizeof(float), stream);
		if (!gpu_weights->d_bias_v)
			gpu_weights->d_bias_v = allocate_vram(b_elems * sizeof(float), stream);
		if (gpu_weights->d_bias_m && gpu_weights->d_bias_v) {
			cudaMemsetAsync(gpu_weights->d_bias_m, 0, b_elems * sizeof(float), stream);
			cudaMemsetAsync(gpu_weights->d_bias_v, 0, b_elems * sizeof(float), stream);
			gpu_weights->bias_elements = b_elems;
		}

		size_t w_elems = input_dim * output_dim;
		if (!gpu_weights->d_weights_m)
			gpu_weights->d_weights_m = allocate_vram(w_elems * sizeof(float), stream);
		if (!gpu_weights->d_weights_v)
			gpu_weights->d_weights_v = allocate_vram(w_elems * sizeof(float), stream);
		if (gpu_weights->d_weights_m && gpu_weights->d_weights_v) {
			cudaMemsetAsync(gpu_weights->d_weights_m, 0, w_elems * sizeof(float), stream);
			cudaMemsetAsync(gpu_weights->d_weights_v, 0, w_elems * sizeof(float), stream);
			gpu_weights->weight_elements = w_elems;
		}
	}

	// Milestone 3: Lazy allocation of dz gradient buffer
	GpuActivations* non_const_act = const_cast<GpuActivations*>(gpu_activations);
	if (!non_const_act->d_dz) {
		non_const_act->d_dz = allocate_vram(output_dim * sizeof(float), stream);
		if (!non_const_act->d_dz)
			return false;
	}

	bool is_token_training = gpu_portion->token_ids_active[buffer_index];
	size_t vocab_sz =
		(gpu_embeddings && gpu_embeddings->d_table)
			? (gpu_embeddings->active_vocab_size > 0 ? gpu_embeddings->active_vocab_size
													 : gpu_embeddings->vocab_size)
			: output_dim;
	size_t emb_dim =
		(gpu_embeddings && gpu_embeddings->d_table) ? gpu_embeddings->embedding_dim : output_dim;
	const __nv_bfloat16* emb_tbl = (gpu_embeddings && gpu_embeddings->d_table)
									   ? static_cast<const __nv_bfloat16*>(gpu_embeddings->d_table)
									   : nullptr;

	float inv_temp = (gpu_embeddings && gpu_embeddings->temperature > 1e-4f)
						 ? (1.0f / gpu_embeddings->temperature)
						 : 1.0f;

	GpuPortion* non_const_gpu = const_cast<GpuPortion*>(gpu_portion);
	bool has_embeddings = gpu_portion->token_ids_active[buffer_index] && gpu_embeddings &&
						  gpu_embeddings->d_table_master && gpu_embeddings->d_table;

	if (is_transformer_readout && is_token_training && emb_tbl != nullptr) {
		measure_output_telemetry_kernel<<<1, 256, 0, stream>>>(
			static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
			static_cast<float*>(non_const_act->d_loss), output_dim);
		if (!CUDA_CHECK(cudaGetLastError()))
			return false;

		size_t sequence_length =
			gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);
		size_t logits_count = sequence_length * vocab_sz;

		if (!non_const_gpu->d_dx[buffer_index]) {
			non_const_gpu->d_dx[buffer_index] = allocate_vram(input_dim * sizeof(float), stream);
			if (!non_const_gpu->d_dx[buffer_index])
				return false;
		}

		if (!ensure_device_buffer(&non_const_act->d_seq_logits, &non_const_act->logits_capacity,
								  logits_count, sizeof(__nv_bfloat16))) {
			return false;
		}

		if (!batched_gemm_multiply(gpu_portion->d_context_window[buffer_index], emb_tbl,
								  non_const_act->d_seq_logits, static_cast<int>(sequence_length),
								  static_cast<int>(vocab_sz), static_cast<int>(emb_dim), false,
								  true, stream)) {
			return false;
		}

		float logit_scale = inv_temp;
		int grid_s = static_cast<int>(sequence_length);
		int threads_v = 1024;
		compute_cross_entropy_and_dz_kernel<<<grid_s, threads_v, 0, stream>>>(
			static_cast<__nv_bfloat16*>(non_const_act->d_seq_logits),
			static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
			static_cast<float*>(non_const_act->d_loss), sequence_length, vocab_sz, logit_scale);

		if (!CUDA_CHECK(cudaGetLastError())) {
			return false;
		}

		size_t dh_elements = sequence_length * emb_dim;
		if (!ensure_device_buffer(&non_const_act->d_dh_bf16, &non_const_act->dh_capacity,
								  dh_elements, sizeof(__nv_bfloat16))) {
			return false;
		}

		if (!batched_gemm_multiply(non_const_act->d_seq_logits, emb_tbl, non_const_act->d_dh_bf16,
								  static_cast<int>(sequence_length), static_cast<int>(emb_dim),
								  static_cast<int>(vocab_sz), false, false, stream)) {
			return false;
		}

		// Fix 1: Accumulate output embedding head gradient across ALL S positions via Tensor Cores
		if (has_embeddings && vocab_sz > 1) {
			size_t grad_e_elements = vocab_sz * emb_dim;
			if (!ensure_device_buffer(&non_const_act->d_grad_table,
									  &non_const_act->grad_table_capacity, grad_e_elements,
									  sizeof(float))) {
				return false;
			}

			if (!multiply_transpose_left(non_const_act->d_seq_logits,
										 gpu_portion->d_context_window[buffer_index],
										 static_cast<float*>(non_const_act->d_grad_table),
										 static_cast<int>(vocab_sz),
										 static_cast<int>(emb_dim),
										 static_cast<int>(sequence_length),
										 stream)) {
				return false;
			}

			if (!defer_embedding_update) {
				float* grad_sq_slot =
					non_const_act->d_loss
						? (static_cast<float*>(non_const_act->d_loss) + telemetry_gradient_square)
						: nullptr;
				if (!apply_embedding_optimizer(
						gpu_embeddings, static_cast<const float*>(non_const_act->d_grad_table),
						vocab_sz, emb_dim, learning_rate, gpu_weights->step_count, use_adamw,
						grad_sq_slot, stream)) {
					return false;
				}
			}
		}

		int dx_threads = 256;
		int dx_blocks = static_cast<int>((dh_elements + dx_threads - 1) / dx_threads);
		scale_dh_to_dx_kernel<<<dx_blocks, dx_threads, 0, stream>>>(
			static_cast<const __nv_bfloat16*>(non_const_act->d_dh_bf16),
			static_cast<float*>(non_const_gpu->d_dx[buffer_index]), dh_elements, 1.0f);

		// Fix 3: Backpropagate through readout RMSNorm before transformer_backward_block
		if (gpu_activations->d_inv_rms) {
			int norm_threads =
				static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, emb_dim)));
			backward_rms_norm<<<static_cast<int>(sequence_length), norm_threads, 0, stream>>>(
				static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
				static_cast<const float*>(gpu_activations->d_inv_rms),
				static_cast<float*>(non_const_gpu->d_dx[buffer_index]), sequence_length, emb_dim);
			if (!CUDA_CHECK(cudaGetLastError())) {
				return false;
			}
		}

		size_t final_token_offset = (sequence_length > 0 ? sequence_length - 1 : 0) * emb_dim;
		if (!CUDA_CHECK(cudaMemcpyAsync(
				non_const_act->d_dz,
				static_cast<float*>(non_const_gpu->d_dx[buffer_index]) + final_token_offset,
				output_dim * sizeof(float), cudaMemcpyDeviceToDevice, stream))) {
			return false;
		}
	} else {
		int dz_threads = 256;
		int dz_blocks = static_cast<int>((output_dim + dz_threads - 1) / dz_threads);
		compute_loss_and_dz_kernel<<<dz_blocks, dz_threads, 0, stream>>>(
			static_cast<const float*>(gpu_activations->d_probs),
			static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
			static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]), emb_tbl,
			static_cast<float*>(non_const_act->d_dz), static_cast<float*>(non_const_act->d_loss),
			output_dim, vocab_sz, emb_dim, is_token_training, inv_temp);

		if (!CUDA_CHECK(cudaGetLastError()))
			return false;

		if (is_transformer_readout) {
			if (!non_const_gpu->d_dx[buffer_index]) {
				non_const_gpu->d_dx[buffer_index] = allocate_vram(input_dim * sizeof(float), stream);
				if (!non_const_gpu->d_dx[buffer_index])
					return false;
			}
			size_t final_token_offset = input_dim - output_dim;
			cudaMemsetAsync(non_const_gpu->d_dx[buffer_index], 0, input_dim * sizeof(float), stream);
			cudaMemcpyAsync(static_cast<float*>(non_const_gpu->d_dx[buffer_index]) + final_token_offset,
							non_const_act->d_dz, output_dim * sizeof(float),
							cudaMemcpyDeviceToDevice, stream);
		} else if (has_embeddings || non_const_gpu->d_dx[buffer_index]) {
			if (!non_const_gpu->d_dx[buffer_index]) {
				non_const_gpu->d_dx[buffer_index] = allocate_vram(input_dim * sizeof(float), stream);
				if (!non_const_gpu->d_dx[buffer_index])
					return false;
			}
			int dx_threads = 256;
			int dx_blocks = static_cast<int>((input_dim + dx_threads - 1) / dx_threads);
			compute_input_gradient<<<dx_blocks, dx_threads, 0, stream>>>(
				static_cast<const float*>(gpu_weights->d_weights_master),
				static_cast<const float*>(non_const_act->d_dz),
				static_cast<float*>(non_const_gpu->d_dx[buffer_index]), input_dim, output_dim);

			if (gpu_embeddings && gpu_embeddings->d_table) {
				size_t emb_dim_sz =
					gpu_embeddings->embedding_dim > 0 ? gpu_embeddings->embedding_dim : AXIOM_TOKEN_DIM;
				size_t num_tok = gpu_portion->token_count > 0 ? gpu_portion->token_count
															  : (input_dim / emb_dim_sz);
				int norm_threads =
					static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, emb_dim_sz)));
				backward_rms_norm<<<static_cast<int>(num_tok), norm_threads, 0, stream>>>(
					static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
					static_cast<const float*>(gpu_activations->d_inv_rms),
					static_cast<float*>(non_const_gpu->d_dx[buffer_index]), num_tok, emb_dim_sz);
			}
			if (!CUDA_CHECK(cudaGetLastError()))
				return false;
		}
	}

	// Phase 4: Fused AdamW weight and bias update
	if (!is_transformer_readout && output_dim > 0 && input_dim > 0) {
		Grid grid(input_dim * output_dim);

		if (use_adamw && gpu_weights->d_bias_m && gpu_weights->d_bias_v) {
			constexpr float beta1 = 0.9f;
			constexpr float beta2 = 0.999f;
			constexpr float eps = 1e-8f;
			constexpr float weight_decay = 1e-5f;
			float inverse_bias_one = 1.0f;
			float inverse_bias_two = 1.0f;
			compute_bias_scales(gpu_weights->step_count, beta1, beta2, inverse_bias_one,
								inverse_bias_two);

			backward_pass_adamw_kernel<<<grid.block, grid.thread, grid.index, stream>>>(
				static_cast<float*>(gpu_weights->d_weights_master),
				static_cast<__nv_bfloat16*>(gpu_weights->d_weights),
				static_cast<float*>(gpu_weights->d_weights_m),
				static_cast<float*>(gpu_weights->d_weights_v),
				static_cast<float*>(gpu_weights->d_bias_master),
				static_cast<__nv_bfloat16*>(gpu_weights->d_bias),
				static_cast<float*>(gpu_weights->d_bias_m), static_cast<float*>(gpu_weights->d_bias_v),
				static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
				static_cast<const float*>(non_const_act->d_dz), input_dim, output_dim, learning_rate,
				inverse_bias_one, inverse_bias_two, beta1, beta2, eps, weight_decay);
		} else {
			backward_pass_kernel<<<grid.block, grid.thread, grid.index, stream>>>(
				static_cast<float*>(gpu_weights->d_weights_master),
				static_cast<__nv_bfloat16*>(gpu_weights->d_weights),
				static_cast<float*>(gpu_weights->d_bias_master),
				static_cast<__nv_bfloat16*>(gpu_weights->d_bias),
				static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
				static_cast<const float*>(non_const_act->d_dz), input_dim, output_dim, learning_rate);
		}

		if (!CUDA_CHECK(cudaGetLastError()))
			return false;
	}

	// Phase 5: Output Head & Backward Scatter Kernel for learnable embedding matrix
	if (has_embeddings) {
		if (!is_transformer_readout && is_token_training && gpu_activations->d_probs &&
			emb_dim == output_dim && vocab_sz > 0) {
			int head_threads = 256;
			int head_blocks = static_cast<int>(vocab_sz);
			update_output_head<<<head_blocks, head_threads, 0, stream>>>(
				static_cast<const float*>(gpu_activations->d_probs),
				static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
				static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
				static_cast<float*>(gpu_embeddings->d_table_master),
				static_cast<__nv_bfloat16*>(gpu_embeddings->d_table), vocab_sz, emb_dim,
				learning_rate, 1.0f);
		}

		if (scatter_embeddings && !is_transformer_readout) {

		size_t num_tok =
			gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);
		int threads = 256;
		int blocks = static_cast<int>((input_dim + threads - 1) / threads);
		bool update_table = true;

		backward_scatter_embeddings_kernel<<<blocks, threads, 0, stream>>>(
			static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			static_cast<float*>(gpu_embeddings->d_table_master),
			static_cast<const float*>(non_const_gpu->d_dx[buffer_index]), num_tok, emb_dim,
			gpu_embeddings->vocab_size, learning_rate, update_table);

		sync_scattered_embeddings<<<blocks, threads, 0, stream>>>(
			static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			static_cast<float*>(gpu_embeddings->d_table_master),
			static_cast<__nv_bfloat16*>(gpu_embeddings->d_table), num_tok, emb_dim,
			gpu_embeddings->vocab_size);

		if (!CUDA_CHECK(cudaGetLastError()))
			return false;
		}
	}

	if (!record_loss_event(non_const_act, stream)) {
		return false;
	}

	// Releases the next step's forward pass (deferred to backward_scatter_embeddings in transformer mode)
	if (!defer_embedding_update && !is_stream_capturing(stream) &&
		gpu_portion->compute_done[buffer_index]) {
		const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
		return CUDA_CHECK(
			cudaEventRecord((cudaEvent_t)gpu_portion->compute_done[buffer_index], stream));
	}
	return true;
}

extern "C" CUDA_API bool backward_pass(const GpuPortion* gpu_portion, GpuWeights* gpu_weights,
									   const GpuActivations* gpu_activations, size_t input_dim,
									   size_t output_dim, float learning_rate, int buffer_index) {
	return backward_pass_with_embeddings(gpu_portion, nullptr, gpu_weights, gpu_activations,
										 input_dim, output_dim, learning_rate, buffer_index, false,
										 true, false);
}

extern "C" CUDA_API bool evaluate_sequence_loss(const GpuPortion* gpu_portion,
						const GpuEmbeddings* gpu_embeddings,
						GpuActivations* gpu_activations,
						size_t sequence_length,
						size_t embedding_dim,
						int buffer_index,
						double* out_loss) {
	if (!gpu_portion || !gpu_embeddings || !gpu_activations || !out_loss || buffer_index < 0 ||
		buffer_index >= 2 || sequence_length == 0 || embedding_dim == 0 ||
		!gpu_portion->d_context_window[buffer_index] || !gpu_embeddings->d_table) {
		return false;
	}

	*out_loss = 0.0;
	cudaStream_t stream = static_cast<cudaStream_t>(gpu_portion->stream[buffer_index]);
	size_t vocab_sz = (gpu_embeddings->active_vocab_size > 0) ? gpu_embeddings->active_vocab_size
															  : gpu_embeddings->vocab_size;
	if (vocab_sz == 0) {
		return false;
	}

	size_t logits_count = sequence_length * vocab_sz;
	if (!ensure_device_buffer(&gpu_activations->d_seq_logits, &gpu_activations->logits_capacity,
							  logits_count, sizeof(__nv_bfloat16))) {
		return false;
	}

	if (!batched_gemm_multiply(gpu_portion->d_context_window[buffer_index],
							   gpu_embeddings->d_table, gpu_activations->d_seq_logits,
							   static_cast<int>(sequence_length), static_cast<int>(vocab_sz),
							   static_cast<int>(embedding_dim), false, true, stream)) {
		return false;
	}

	float inv_temp =
		(gpu_embeddings->temperature > 1e-4f) ? (1.0f / gpu_embeddings->temperature) : 1.0f;
	float logit_scale = inv_temp;

	float* d_accum = static_cast<float*>(allocate_vram(2U * sizeof(float), stream));
	if (!d_accum) {
		return false;
	}
	if (!CUDA_CHECK(cudaMemsetAsync(d_accum, 0, 2U * sizeof(float), stream))) {
		free_vram(d_accum, stream);
		return false;
	}

	evaluate_sequence_ce_kernel<<<static_cast<int>(sequence_length), 1024, 0, stream>>>(
		static_cast<const __nv_bfloat16*>(gpu_activations->d_seq_logits),
		static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]), d_accum,
		sequence_length, vocab_sz, logit_scale);
	if (!CUDA_CHECK(cudaGetLastError())) {
		free_vram(d_accum, stream);
		return false;
	}

	float h_accum[2] = {0.0f, 0.0f};
	if (!CUDA_CHECK(cudaMemcpyAsync(h_accum, d_accum, 2U * sizeof(float), cudaMemcpyDeviceToHost,
									stream)) ||
		!CUDA_CHECK(cudaStreamSynchronize(stream))) {
		free_vram(d_accum, stream);
		return false;
	}

	free_vram(d_accum, stream);
	if (h_accum[1] > 0.0f && isfinite(h_accum[0])) {
		*out_loss = static_cast<double>(h_accum[0]) / static_cast<double>(h_accum[1]);
	}
	return true;
}


// =============================================================================
// Phase 3: Multi-Head Attention, SwiGLU & Transformer Backward Block
// =============================================================================

__global__ static void attention_backward_query(
	const __nv_bfloat16* __restrict__ grad_output,
	const __nv_bfloat16* __restrict__ query,
	const __nv_bfloat16* __restrict__ key,
	const __nv_bfloat16* __restrict__ value,
	float* __restrict__ grad_query,
	float* __restrict__ log_sum_exp,
	float* __restrict__ delta_buffer,
	size_t sequence_length,
	size_t embedding_dim,
	size_t head_dim,
	float scale) {
	constexpr size_t query_tile = 4;
	constexpr size_t key_tile = 32;

	__shared__ __nv_bfloat16 shared_key[key_tile][64];
	__shared__ __nv_bfloat16 shared_value[key_tile][64];

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * head_dim;
	const size_t block_q_start = static_cast<size_t>(blockIdx.x) * query_tile;
	const size_t q_row = block_q_start + static_cast<size_t>(warp_id);

	float q0 = 0.0f, q1 = 0.0f;
	float do0 = 0.0f, do1 = 0.0f;
	if (q_row < sequence_length) {
		const size_t row_base = q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim) {
			q0 = __bfloat162float(query[row_base + lane]);
			do0 = __bfloat162float(grad_output[row_base + lane]);
		}
		if (static_cast<size_t>(lane + 32) < head_dim) {
			q1 = __bfloat162float(query[row_base + lane + 32]);
			do1 = __bfloat162float(grad_output[row_base + lane + 32]);
		}
	}

	const size_t max_q_in_block =
		(block_q_start + query_tile - 1 < sequence_length)
			? (block_q_start + query_tile - 1)
			: (sequence_length - 1);

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	float weighted_dp = 0.0f;

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile) {
		const size_t tile_len =
			(kv_start + key_tile <= sequence_length) ? key_tile : (sequence_length - kv_start);
#pragma unroll
		for (size_t step = 0; step < key_tile; step += 4) {
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len) {
				const size_t base_idx = (kv_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim) {
					shared_key[local_row][lane] = key[base_idx + lane];
					shared_value[local_row][lane] = value[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					shared_key[local_row][lane + 32] = key[base_idx + lane + 32];
					shared_value[local_row][lane + 32] = value[base_idx + lane + 32];
				}
			}
		}
		__syncthreads();

		if (q_row < sequence_length) {
			const size_t causal_end =
				(q_row >= kv_start)
					? ((q_row - kv_start + 1 < tile_len) ? (q_row - kv_start + 1) : tile_len)
					: 0;
			for (size_t k_idx = 0; k_idx < causal_end; ++k_idx) {
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim) {
					dot += q0 * __bfloat162float(shared_key[k_idx][lane]);
					dp += do0 * __bfloat162float(shared_value[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					dot += q1 * __bfloat162float(shared_key[k_idx][lane + 32]);
					dp += do1 * __bfloat162float(shared_value[k_idx][lane + 32]);
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1) {
					dot += __shfl_xor_sync(0xffffffff, dot, offset);
					dp += __shfl_xor_sync(0xffffffff, dp, offset);
				}

				const float score = dot * scale;
				const float new_max = fmaxf(max_score, score);
				const float exp_prev = (sum_exp > 0.0f) ? expf(max_score - new_max) : 0.0f;
				const float exp_curr = expf(score - new_max);
				sum_exp = sum_exp * exp_prev + exp_curr;
				weighted_dp = weighted_dp * exp_prev + exp_curr * dp;
				max_score = new_max;
			}
		}
		__syncthreads();
	}

	const float safe_sum = (sum_exp > 1e-12f) ? sum_exp : 1.0f;
	const float lse_val = max_score + logf(safe_sum);
	const float delta_val = weighted_dp / safe_sum;

	if (q_row < sequence_length && lane == 0) {
		log_sum_exp[head_index * sequence_length + q_row] = lse_val;
		delta_buffer[head_index * sequence_length + q_row] = delta_val;
	}

	float dq0 = 0.0f;
	float dq1 = 0.0f;

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile) {
		const size_t tile_len =
			(kv_start + key_tile <= sequence_length) ? key_tile : (sequence_length - kv_start);
#pragma unroll
		for (size_t step = 0; step < key_tile; step += 4) {
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len) {
				const size_t base_idx = (kv_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim) {
					shared_key[local_row][lane] = key[base_idx + lane];
					shared_value[local_row][lane] = value[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					shared_key[local_row][lane + 32] = key[base_idx + lane + 32];
					shared_value[local_row][lane + 32] = value[base_idx + lane + 32];
				}
			}
		}
		__syncthreads();

		if (q_row < sequence_length) {
			const size_t causal_end =
				(q_row >= kv_start)
					? ((q_row - kv_start + 1 < tile_len) ? (q_row - kv_start + 1) : tile_len)
					: 0;
			for (size_t k_idx = 0; k_idx < causal_end; ++k_idx) {
				float k0_val = 0.0f;
				float k1_val = 0.0f;
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim) {
					k0_val = __bfloat162float(shared_key[k_idx][lane]);
					dot += q0 * k0_val;
					dp += do0 * __bfloat162float(shared_value[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					k1_val = __bfloat162float(shared_key[k_idx][lane + 32]);
					dot += q1 * k1_val;
					dp += do1 * __bfloat162float(shared_value[k_idx][lane + 32]);
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1) {
					dot += __shfl_xor_sync(0xffffffff, dot, offset);
					dp += __shfl_xor_sync(0xffffffff, dp, offset);
				}

				const float prob = expf(dot * scale - lse_val);
				const float ds = prob * (dp - delta_val) * scale;
				dq0 += ds * k0_val;
				dq1 += ds * k1_val;
			}
		}
		__syncthreads();
	}

	if (q_row < sequence_length) {
		float* dq_vec = grad_query + q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim) {
			dq_vec[lane] = dq0;
		}
		if (static_cast<size_t>(lane + 32) < head_dim) {
			dq_vec[lane + 32] = dq1;
		}
	}
}

__global__ static void attention_backward_keys(
	const __nv_bfloat16* __restrict__ grad_output,
	const __nv_bfloat16* __restrict__ query,
	const __nv_bfloat16* __restrict__ key,
	const __nv_bfloat16* __restrict__ value,
	const float* __restrict__ log_sum_exp,
	const float* __restrict__ delta_buffer,
	float* __restrict__ grad_key,
	float* __restrict__ grad_value,
	size_t sequence_length,
	size_t embedding_dim,
	size_t head_dim,
	float scale) {
	constexpr size_t key_tile = 4;
	constexpr size_t query_tile = 32;

	__shared__ __nv_bfloat16 shared_query[query_tile][64];
	__shared__ __nv_bfloat16 shared_grad_out[query_tile][64];
	__shared__ float shared_lse[query_tile];
	__shared__ float shared_delta[query_tile];

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * head_dim;
	const size_t block_kv_start = static_cast<size_t>(blockIdx.x) * key_tile;
	const size_t kv_row = block_kv_start + static_cast<size_t>(warp_id);

	float k0 = 0.0f, k1 = 0.0f;
	float v0 = 0.0f, v1 = 0.0f;
	if (kv_row < sequence_length) {
		const size_t row_base = kv_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim) {
			k0 = __bfloat162float(key[row_base + lane]);
			v0 = __bfloat162float(value[row_base + lane]);
		}
		if (static_cast<size_t>(lane + 32) < head_dim) {
			k1 = __bfloat162float(key[row_base + lane + 32]);
			v1 = __bfloat162float(value[row_base + lane + 32]);
		}
	}

	float dk0 = 0.0f, dk1 = 0.0f;
	float dv0 = 0.0f, dv1 = 0.0f;

	for (size_t q_start = block_kv_start; q_start < sequence_length; q_start += query_tile) {
		const size_t tile_len =
			(q_start + query_tile <= sequence_length) ? query_tile : (sequence_length - q_start);
#pragma unroll
		for (size_t step = 0; step < query_tile; step += 4) {
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len) {
				const size_t base_idx = (q_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim) {
					shared_query[local_row][lane] = query[base_idx + lane];
					shared_grad_out[local_row][lane] = grad_output[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					shared_query[local_row][lane + 32] = query[base_idx + lane + 32];
					shared_grad_out[local_row][lane + 32] = grad_output[base_idx + lane + 32];
				}
			}
		}
		if (static_cast<size_t>(threadIdx.x) < tile_len) {
			const size_t stat_idx = head_index * sequence_length + q_start + threadIdx.x;
			shared_lse[threadIdx.x] = log_sum_exp[stat_idx];
			shared_delta[threadIdx.x] = delta_buffer[stat_idx];
		}
		__syncthreads();

		if (kv_row < sequence_length) {
			const size_t q_begin = (kv_row > q_start) ? (kv_row - q_start) : 0;
			for (size_t q_idx = q_begin; q_idx < tile_len; ++q_idx) {
				float q0_val = 0.0f, q1_val = 0.0f;
				float do0_val = 0.0f, do1_val = 0.0f;
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim) {
					q0_val = __bfloat162float(shared_query[q_idx][lane]);
					do0_val = __bfloat162float(shared_grad_out[q_idx][lane]);
					dot += q0_val * k0;
					dp += do0_val * v0;
				}
				if (static_cast<size_t>(lane + 32) < head_dim) {
					q1_val = __bfloat162float(shared_query[q_idx][lane + 32]);
					do1_val = __bfloat162float(shared_grad_out[q_idx][lane + 32]);
					dot += q1_val * k1;
					dp += do1_val * v1;
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1) {
					dot += __shfl_xor_sync(0xffffffff, dot, offset);
					dp += __shfl_xor_sync(0xffffffff, dp, offset);
				}

				const float prob = expf(dot * scale - shared_lse[q_idx]);
				const float ds = prob * (dp - shared_delta[q_idx]) * scale;
				dv0 += prob * do0_val;
				dv1 += prob * do1_val;
				dk0 += ds * q0_val;
				dk1 += ds * q1_val;
			}
		}
		__syncthreads();
	}

	if (kv_row < sequence_length) {
		const size_t out_base = kv_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim) {
			grad_key[out_base + lane] = dk0;
			grad_value[out_base + lane] = dv0;
		}
		if (static_cast<size_t>(lane + 32) < head_dim) {
			grad_key[out_base + lane + 32] = dk1;
			grad_value[out_base + lane + 32] = dv1;
		}
	}
}

__device__ __forceinline__ void load_head_tile(const __nv_bfloat16* __restrict__ source,
					       __nv_bfloat16 destination[][72],
					       size_t row_start,
					       size_t row_count,
					       size_t sequence_length,
					       size_t embedding_dim,
					       size_t head_offset) {
	const size_t total_chunks = row_count * 8U;
	for (size_t chunk = threadIdx.x; chunk < total_chunks; chunk += blockDim.x) {
		const size_t local_row = chunk >> 3;
		const size_t col = (chunk & 7U) << 3;
		const size_t global_row = row_start + local_row;
		uint4 value = make_uint4(0U, 0U, 0U, 0U);
		if (global_row < sequence_length) {
			value = *reinterpret_cast<const uint4*>(
				source + global_row * embedding_dim + head_offset + col);
		}
		*reinterpret_cast<uint4*>(&destination[local_row][col]) = value;
	}
}

__global__ static void tensor_backward_query(const __nv_bfloat16* __restrict__ grad_output,
					     const __nv_bfloat16* __restrict__ query,
					     const __nv_bfloat16* __restrict__ key,
					     const __nv_bfloat16* __restrict__ value,
					     float* __restrict__ grad_query,
					     float* __restrict__ log_sum_exp,
					     float* __restrict__ delta_buffer,
					     size_t sequence_length,
					     size_t embedding_dim,
					     float scale) {
#if defined(__CUDA_ARCH__) && __CUDA_ARCH__ >= 800
	using namespace nvcuda::wmma;
	constexpr size_t query_tile = 64;
	constexpr size_t key_tile = 32;

	__shared__ __nv_bfloat16 shared_k[key_tile][72];
	__shared__ __nv_bfloat16 shared_v[key_tile][72];
	union WarpScratch {
		float scores[16][36];
		__nv_bfloat16 ds[16][40];
	};
	__shared__ union {
		__nv_bfloat16 q_init[query_tile][72];
		WarpScratch warps[4];
	} shared_a;
	__shared__ union {
		__nv_bfloat16 do_init[query_tile][72];
		float dp[4][16][36];
	} shared_b;

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t warp_row = static_cast<size_t>(warp_id) * 16U;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * 64U;
	const size_t block_q_start = static_cast<size_t>(blockIdx.x) * query_tile;

	load_head_tile(query, shared_a.q_init, block_q_start, query_tile, sequence_length,
		       embedding_dim, head_offset);
	load_head_tile(grad_output, shared_b.do_init, block_q_start, query_tile, sequence_length,
		       embedding_dim, head_offset);
	__syncthreads();

	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> q_frag[4];
	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> do_frag[4];
#pragma unroll
	for (int k_sub = 0; k_sub < 4; ++k_sub) {
		load_matrix_sync(q_frag[k_sub], &shared_a.q_init[warp_row][k_sub * 16], 72);
		load_matrix_sync(do_frag[k_sub], &shared_b.do_init[warp_row][k_sub * 16], 72);
	}
	__syncthreads();

	float max_score[16];
	float sum_exp[16];
	float weighted_dp[16];
#pragma unroll
	for (int r = 0; r < 16; ++r) {
		max_score[r] = -1e30f;
		sum_exp[r] = 0.0f;
		weighted_dp[r] = 0.0f;
	}

	const size_t max_q_in_block =
		(block_q_start + query_tile - 1 < sequence_length)
			? (block_q_start + query_tile - 1)
			: (sequence_length - 1);

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile) {
		load_head_tile(key, shared_k, kv_start, key_tile, sequence_length, embedding_dim,
			       head_offset);
		load_head_tile(value, shared_v, kv_start, key_tile, sequence_length, embedding_dim,
			       head_offset);
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub) {
			fragment<accumulator, 16, 16, 16, float> s_acc;
			fragment<accumulator, 16, 16, 16, float> dp_acc;
			fill_fragment(s_acc, 0.0f);
			fill_fragment(dp_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub) {
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> k_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> v_frag;
				load_matrix_sync(k_frag, &shared_k[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(v_frag, &shared_v[n_sub * 16][k_sub * 16], 72);
				mma_sync(s_acc, q_frag[k_sub], k_frag, s_acc);
				mma_sync(dp_acc, do_frag[k_sub], v_frag, dp_acc);
			}
			store_matrix_sync(&shared_a.warps[warp_id].scores[0][n_sub * 16], s_acc, 36,
					  mem_row_major);
			store_matrix_sync(&shared_b.dp[warp_id][0][n_sub * 16], dp_acc, 36,
					  mem_row_major);
		}
		__syncwarp();

		const size_t kv_col = kv_start + static_cast<size_t>(lane);
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
			if (q_row >= sequence_length || q_row < kv_start) {
				continue;
			}
			const bool valid = (kv_col <= q_row);
			const float val = valid ? (shared_a.warps[warp_id].scores[r][lane] * scale)
						: -1e30f;
			const float dp_val = valid ? shared_b.dp[warp_id][r][lane] : 0.0f;
			float tile_max = val;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1) {
				tile_max = fmaxf(tile_max,
						 __shfl_xor_sync(0xffffffff, tile_max, offset));
			}
			const float new_max = fmaxf(max_score[r], tile_max);
			const float exp_prev =
				(sum_exp[r] > 0.0f) ? __expf(max_score[r] - new_max) : 0.0f;
			const float prob = valid ? __expf(val - new_max) : 0.0f;
			float tile_sum = prob;
			float tile_wdp = prob * dp_val;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1) {
				tile_sum += __shfl_xor_sync(0xffffffff, tile_sum, offset);
				tile_wdp += __shfl_xor_sync(0xffffffff, tile_wdp, offset);
			}
			sum_exp[r] = sum_exp[r] * exp_prev + tile_sum;
			weighted_dp[r] = weighted_dp[r] * exp_prev + tile_wdp;
			max_score[r] = new_max;
		}
		__syncthreads();
	}

	float lse[16];
	float delta[16];
#pragma unroll
	for (int r = 0; r < 16; ++r) {
		const float safe_sum = (sum_exp[r] > 1e-12f) ? sum_exp[r] : 1.0f;
		lse[r] = max_score[r] + logf(safe_sum);
		delta[r] = weighted_dp[r] / safe_sum;
		const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
		if (lane == 0 && q_row < sequence_length) {
			log_sum_exp[head_index * sequence_length + q_row] = lse[r];
			delta_buffer[head_index * sequence_length + q_row] = delta[r];
		}
	}

	fragment<accumulator, 16, 16, 16, float> dq_acc[4];
#pragma unroll
	for (int d_sub = 0; d_sub < 4; ++d_sub) {
		fill_fragment(dq_acc[d_sub], 0.0f);
	}

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile) {
		load_head_tile(key, shared_k, kv_start, key_tile, sequence_length, embedding_dim,
			       head_offset);
		load_head_tile(value, shared_v, kv_start, key_tile, sequence_length, embedding_dim,
			       head_offset);
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub) {
			fragment<accumulator, 16, 16, 16, float> s_acc;
			fragment<accumulator, 16, 16, 16, float> dp_acc;
			fill_fragment(s_acc, 0.0f);
			fill_fragment(dp_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub) {
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> k_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> v_frag;
				load_matrix_sync(k_frag, &shared_k[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(v_frag, &shared_v[n_sub * 16][k_sub * 16], 72);
				mma_sync(s_acc, q_frag[k_sub], k_frag, s_acc);
				mma_sync(dp_acc, do_frag[k_sub], v_frag, dp_acc);
			}
			store_matrix_sync(&shared_a.warps[warp_id].scores[0][n_sub * 16], s_acc, 36,
					  mem_row_major);
			store_matrix_sync(&shared_b.dp[warp_id][0][n_sub * 16], dp_acc, 36,
					  mem_row_major);
		}
		__syncwarp();

		float ds_reg[16];
		const size_t kv_col = kv_start + static_cast<size_t>(lane);
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
			if (q_row < sequence_length && kv_col <= q_row) {
				const float prob = __expf(
					shared_a.warps[warp_id].scores[r][lane] * scale - lse[r]);
				ds_reg[r] = prob * (shared_b.dp[warp_id][r][lane] - delta[r]) *
					    scale;
			} else {
				ds_reg[r] = 0.0f;
			}
		}
		__syncwarp();

#pragma unroll
		for (int r = 0; r < 16; ++r) {
			shared_a.warps[warp_id].ds[r][lane] = __float2bfloat16(ds_reg[r]);
		}
		__syncwarp();

		fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> ds_frag[2];
		load_matrix_sync(ds_frag[0], &shared_a.warps[warp_id].ds[0][0], 40);
		load_matrix_sync(ds_frag[1], &shared_a.warps[warp_id].ds[0][16], 40);

#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub) {
			fragment<matrix_b, 16, 16, 16, __nv_bfloat16, row_major> k_row_frag;
			load_matrix_sync(k_row_frag, &shared_k[0][d_sub * 16], 72);
			mma_sync(dq_acc[d_sub], ds_frag[0], k_row_frag, dq_acc[d_sub]);
			load_matrix_sync(k_row_frag, &shared_k[16][d_sub * 16], 72);
			mma_sync(dq_acc[d_sub], ds_frag[1], k_row_frag, dq_acc[d_sub]);
		}
		__syncthreads();
	}

	const size_t warp_q_start = block_q_start + warp_row;
	if (warp_q_start + 16U <= sequence_length) {
		float* dq_base = grad_query + warp_q_start * embedding_dim + head_offset;
#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub) {
			store_matrix_sync(dq_base + d_sub * 16, dq_acc[d_sub],
					  static_cast<unsigned int>(embedding_dim), mem_row_major);
		}
	} else if (warp_q_start < sequence_length) {
		store_matrix_sync(&shared_a.warps[warp_id].scores[0][0], dq_acc[0], 36,
				  mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].scores[0][16], dq_acc[1], 36,
				  mem_row_major);
		store_matrix_sync(&shared_b.dp[warp_id][0][0], dq_acc[2], 36, mem_row_major);
		store_matrix_sync(&shared_b.dp[warp_id][0][16], dq_acc[3], 36, mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t q_row = warp_q_start + static_cast<size_t>(r);
			if (q_row < sequence_length) {
				float* dq_vec = grad_query + q_row * embedding_dim + head_offset;
				dq_vec[lane] = shared_a.warps[warp_id].scores[r][lane];
				dq_vec[lane + 32] = shared_b.dp[warp_id][r][lane];
			}
		}
	}
#endif
}

__global__ static void tensor_backward_keys(const __nv_bfloat16* __restrict__ grad_output,
					    const __nv_bfloat16* __restrict__ query,
					    const __nv_bfloat16* __restrict__ key,
					    const __nv_bfloat16* __restrict__ value,
					    const float* __restrict__ log_sum_exp,
					    const float* __restrict__ delta_buffer,
					    float* __restrict__ grad_key,
					    float* __restrict__ grad_value,
					    size_t sequence_length,
					    size_t embedding_dim,
					    float scale) {
#if defined(__CUDA_ARCH__) && __CUDA_ARCH__ >= 800
	using namespace nvcuda::wmma;
	constexpr size_t key_tile = 64;
	constexpr size_t query_tile = 32;

	__shared__ __nv_bfloat16 shared_q[query_tile][72];
	__shared__ __nv_bfloat16 shared_do[query_tile][72];
	__shared__ float shared_lse[query_tile];
	__shared__ float shared_delta[query_tile];
	union WarpKeyScratch {
		float vals[16][36];
		__nv_bfloat16 bf16[16][40];
	};
	__shared__ union {
		__nv_bfloat16 k_init[key_tile][72];
		WarpKeyScratch warps[4];
	} shared_a;
	__shared__ union {
		__nv_bfloat16 v_init[key_tile][72];
		WarpKeyScratch warps[4];
	} shared_b;

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t warp_row = static_cast<size_t>(warp_id) * 16U;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * 64U;
	const size_t block_kv_start = static_cast<size_t>(blockIdx.x) * key_tile;

	load_head_tile(key, shared_a.k_init, block_kv_start, key_tile, sequence_length,
		       embedding_dim, head_offset);
	load_head_tile(value, shared_b.v_init, block_kv_start, key_tile, sequence_length,
		       embedding_dim, head_offset);
	__syncthreads();

	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> k_frag[4];
	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> v_frag[4];
#pragma unroll
	for (int k_sub = 0; k_sub < 4; ++k_sub) {
		load_matrix_sync(k_frag[k_sub], &shared_a.k_init[warp_row][k_sub * 16], 72);
		load_matrix_sync(v_frag[k_sub], &shared_b.v_init[warp_row][k_sub * 16], 72);
	}
	__syncthreads();

	fragment<accumulator, 16, 16, 16, float> dk_acc[4];
	fragment<accumulator, 16, 16, 16, float> dv_acc[4];
#pragma unroll
	for (int d_sub = 0; d_sub < 4; ++d_sub) {
		fill_fragment(dk_acc[d_sub], 0.0f);
		fill_fragment(dv_acc[d_sub], 0.0f);
	}

	for (size_t q_start = block_kv_start; q_start < sequence_length; q_start += query_tile) {
		load_head_tile(query, shared_q, q_start, query_tile, sequence_length, embedding_dim,
			       head_offset);
		load_head_tile(grad_output, shared_do, q_start, query_tile, sequence_length,
			       embedding_dim, head_offset);
		if (threadIdx.x < static_cast<int>(query_tile)) {
			const size_t q_idx = q_start + static_cast<size_t>(threadIdx.x);
			if (q_idx < sequence_length) {
				const size_t stat_idx = head_index * sequence_length + q_idx;
				shared_lse[threadIdx.x] = log_sum_exp[stat_idx];
				shared_delta[threadIdx.x] = delta_buffer[stat_idx];
			} else {
				shared_lse[threadIdx.x] = 0.0f;
				shared_delta[threadIdx.x] = 0.0f;
			}
		}
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub) {
			fragment<accumulator, 16, 16, 16, float> st_acc;
			fragment<accumulator, 16, 16, 16, float> dpt_acc;
			fill_fragment(st_acc, 0.0f);
			fill_fragment(dpt_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub) {
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> q_col_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> do_col_frag;
				load_matrix_sync(q_col_frag, &shared_q[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(do_col_frag, &shared_do[n_sub * 16][k_sub * 16],
						 72);
				mma_sync(st_acc, k_frag[k_sub], q_col_frag, st_acc);
				mma_sync(dpt_acc, v_frag[k_sub], do_col_frag, dpt_acc);
			}
			store_matrix_sync(&shared_a.warps[warp_id].vals[0][n_sub * 16], st_acc, 36,
					  mem_row_major);
			store_matrix_sync(&shared_b.warps[warp_id].vals[0][n_sub * 16], dpt_acc, 36,
					  mem_row_major);
		}
		__syncwarp();

		float p_reg[16];
		float ds_reg[16];
		const size_t q_pos = q_start + static_cast<size_t>(lane);
		const float lse_val = shared_lse[lane];
		const float delta_val = shared_delta[lane];
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t kv_row = block_kv_start + warp_row + static_cast<size_t>(r);
			if (kv_row < sequence_length && q_pos < sequence_length &&
			    kv_row <= q_pos) {
				const float prob = __expf(
					shared_a.warps[warp_id].vals[r][lane] * scale - lse_val);
				p_reg[r] = prob;
				ds_reg[r] = prob *
					    (shared_b.warps[warp_id].vals[r][lane] - delta_val) *
					    scale;
			} else {
				p_reg[r] = 0.0f;
				ds_reg[r] = 0.0f;
			}
		}
		__syncwarp();

#pragma unroll
		for (int r = 0; r < 16; ++r) {
			shared_a.warps[warp_id].bf16[r][lane] = __float2bfloat16(p_reg[r]);
			shared_b.warps[warp_id].bf16[r][lane] = __float2bfloat16(ds_reg[r]);
		}
		__syncwarp();

		fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> pt_frag[2];
		fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> dst_frag[2];
		load_matrix_sync(pt_frag[0], &shared_a.warps[warp_id].bf16[0][0], 40);
		load_matrix_sync(pt_frag[1], &shared_a.warps[warp_id].bf16[0][16], 40);
		load_matrix_sync(dst_frag[0], &shared_b.warps[warp_id].bf16[0][0], 40);
		load_matrix_sync(dst_frag[1], &shared_b.warps[warp_id].bf16[0][16], 40);

#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub) {
			fragment<matrix_b, 16, 16, 16, __nv_bfloat16, row_major> do_row_frag;
			load_matrix_sync(do_row_frag, &shared_do[0][d_sub * 16], 72);
			mma_sync(dv_acc[d_sub], pt_frag[0], do_row_frag, dv_acc[d_sub]);
			load_matrix_sync(do_row_frag, &shared_do[16][d_sub * 16], 72);
			mma_sync(dv_acc[d_sub], pt_frag[1], do_row_frag, dv_acc[d_sub]);

			fragment<matrix_b, 16, 16, 16, __nv_bfloat16, row_major> q_row_frag;
			load_matrix_sync(q_row_frag, &shared_q[0][d_sub * 16], 72);
			mma_sync(dk_acc[d_sub], dst_frag[0], q_row_frag, dk_acc[d_sub]);
			load_matrix_sync(q_row_frag, &shared_q[16][d_sub * 16], 72);
			mma_sync(dk_acc[d_sub], dst_frag[1], q_row_frag, dk_acc[d_sub]);
		}
		__syncthreads();
	}

	const size_t warp_kv_start = block_kv_start + warp_row;
	if (warp_kv_start + 16U <= sequence_length) {
		float* dk_base = grad_key + warp_kv_start * embedding_dim + head_offset;
		float* dv_base = grad_value + warp_kv_start * embedding_dim + head_offset;
#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub) {
			store_matrix_sync(dk_base + d_sub * 16, dk_acc[d_sub],
					  static_cast<unsigned int>(embedding_dim), mem_row_major);
			store_matrix_sync(dv_base + d_sub * 16, dv_acc[d_sub],
					  static_cast<unsigned int>(embedding_dim), mem_row_major);
		}
	} else if (warp_kv_start < sequence_length) {
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][0], dk_acc[0], 36,
				  mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][16], dk_acc[1], 36,
				  mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][0], dk_acc[2], 36,
				  mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][16], dk_acc[3], 36,
				  mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t kv_row = warp_kv_start + static_cast<size_t>(r);
			if (kv_row < sequence_length) {
				float* dk_vec = grad_key + kv_row * embedding_dim + head_offset;
				dk_vec[lane] = shared_a.warps[warp_id].vals[r][lane];
				dk_vec[lane + 32] = shared_b.warps[warp_id].vals[r][lane];
			}
		}
		__syncwarp();
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][0], dv_acc[0], 36,
				  mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][16], dv_acc[1], 36,
				  mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][0], dv_acc[2], 36,
				  mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][16], dv_acc[3], 36,
				  mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r) {
			const size_t kv_row = warp_kv_start + static_cast<size_t>(r);
			if (kv_row < sequence_length) {
				float* dv_vec = grad_value + kv_row * embedding_dim + head_offset;
				dv_vec[lane] = shared_a.warps[warp_id].vals[r][lane];
				dv_vec[lane + 32] = shared_b.warps[warp_id].vals[r][lane];
			}
		}
	}
#endif
}

extern "C" CUDA_API bool fused_causal_backward(const void* grad_output, const void* query,
											   const void* key, const void* value, void* grad_query,
											   void* grad_key, void* grad_value,
											   size_t sequence_length, size_t embedding_dim,
											   size_t num_heads, void* stream) {
	if (!grad_output || !query || !key || !value || !grad_query || !grad_key || !grad_value ||
		sequence_length == 0 || embedding_dim == 0 || num_heads == 0 ||
		(embedding_dim % num_heads) != 0) {
		return false;
	}

	size_t head_dim = embedding_dim / num_heads;
	if (head_dim == 0 || head_dim > 64) {
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;
	const size_t stats_elements = sequence_length * num_heads;
	float* d_stats = static_cast<float*>(allocate_vram(2U * stats_elements * sizeof(float), s));
	if (!d_stats) {
		return false;
	}
	float* d_lse = d_stats;
	float* d_delta = d_stats + stats_elements;

	const float scale = 1.0f / sqrtf(static_cast<float>(head_dim));
	const bool aligned_16 =
		(((reinterpret_cast<uintptr_t>(grad_output) | reinterpret_cast<uintptr_t>(query) |
		   reinterpret_cast<uintptr_t>(key) | reinterpret_cast<uintptr_t>(value) |
		   reinterpret_cast<uintptr_t>(grad_query) | reinterpret_cast<uintptr_t>(grad_key) |
		   reinterpret_cast<uintptr_t>(grad_value)) &
		  15U) == 0U);

	if (head_dim == 64 && aligned_16) {
		dim3 grid(static_cast<unsigned int>((sequence_length + 63U) / 64U),
			  static_cast<unsigned int>(num_heads));
		dim3 block(128);

		tensor_backward_query<<<grid, block, 0, s>>>(
			static_cast<const __nv_bfloat16*>(grad_output),
			static_cast<const __nv_bfloat16*>(query),
			static_cast<const __nv_bfloat16*>(key),
			static_cast<const __nv_bfloat16*>(value),
			static_cast<float*>(grad_query),
			d_lse,
			d_delta,
			sequence_length,
			embedding_dim,
			scale);

		tensor_backward_keys<<<grid, block, 0, s>>>(
			static_cast<const __nv_bfloat16*>(grad_output),
			static_cast<const __nv_bfloat16*>(query),
			static_cast<const __nv_bfloat16*>(key),
			static_cast<const __nv_bfloat16*>(value),
			d_lse,
			d_delta,
			static_cast<float*>(grad_key),
			static_cast<float*>(grad_value),
			sequence_length,
			embedding_dim,
			scale);

		free_vram(d_stats, s);
		return CUDA_CHECK(cudaGetLastError());
	}

	dim3 grid(static_cast<unsigned int>((sequence_length + 3) / 4),
			  static_cast<unsigned int>(num_heads));
	dim3 block(128);

	attention_backward_query<<<grid, block, 0, s>>>(
		static_cast<const __nv_bfloat16*>(grad_output),
		static_cast<const __nv_bfloat16*>(query),
		static_cast<const __nv_bfloat16*>(key),
		static_cast<const __nv_bfloat16*>(value),
		static_cast<float*>(grad_query),
		d_lse,
		d_delta,
		sequence_length,
		embedding_dim,
		head_dim,
		scale);

	attention_backward_keys<<<grid, block, 0, s>>>(
		static_cast<const __nv_bfloat16*>(grad_output),
		static_cast<const __nv_bfloat16*>(query),
		static_cast<const __nv_bfloat16*>(key),
		static_cast<const __nv_bfloat16*>(value),
		d_lse,
		d_delta,
		static_cast<float*>(grad_key),
		static_cast<float*>(grad_value),
		sequence_length,
		embedding_dim,
		head_dim,
		scale);

	free_vram(d_stats, s);
	return CUDA_CHECK(cudaGetLastError());
}

__device__ __forceinline__ float clamp_finite_grad(float value) {
	return isfinite(value) ? fmaxf(-10.0f, fminf(10.0f, value)) : 0.0f;
}

__global__ static void add_residual_gradient(float* __restrict__ d_target,
											 const float* __restrict__ d_source,
											 size_t total_elements) {
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements) {
		float sum = clamp_finite_grad(d_target[idx]) + clamp_finite_grad(d_source[idx]);
		d_target[idx] = clamp_finite_grad(sum);
	}
}

__global__ static void sum_three_gradients(float* __restrict__ target_and_first,
										   const float* __restrict__ second_source,
										   const float* __restrict__ third_source,
										   size_t total_elements) {
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements) {
		float sum = clamp_finite_grad(target_and_first[idx]) +
					clamp_finite_grad(second_source[idx]) +
					clamp_finite_grad(third_source[idx]);
		target_and_first[idx] = clamp_finite_grad(sum);
	}
}

__global__ static void float_to_bf16_grad_kernel(const float* __restrict__ src,
												 __nv_bfloat16* __restrict__ dst,
												 size_t total_elements,
												 bool clamp_range) {
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements) {
		float val = src[idx];
		if (!isfinite(val)) {
			val = 0.0f;
		} else if (clamp_range) {
			val = fmaxf(-10.0f, fminf(10.0f, val));
		}
		dst[idx] = __float2bfloat16(val);
	}
}

#ifdef AXIOM_DEBUG_PROBES
__global__ static void probe_l1_kernel(const float* __restrict__ data, size_t n, float* __restrict__ out) {
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	float local_sum = 0.0f;
	for (size_t i = idx; i < n; i += (size_t)gridDim.x * blockDim.x) {
		float val = data[i];
		if (isfinite(val)) local_sum += fabsf(val);
	}
	for (int offset = 16; offset > 0; offset /= 2) {
		local_sum += __shfl_down_sync(0xffffffff, local_sum, offset);
	}
	if ((threadIdx.x % 32) == 0 && local_sum > 0.0f) {
		atomicAdd(out, local_sum);
	}
}

static float calc_l1_norm(const float* d_data, size_t n, cudaStream_t s) {
	if (!d_data || n == 0) return 0.0f;
	float* d_res = nullptr;
	if (cudaMalloc(&d_res, sizeof(float)) != cudaSuccess) return 0.0f;
	cudaMemsetAsync(d_res, 0, sizeof(float), s);
	probe_l1_kernel<<<64, 256, 0, s>>>(d_data, n, d_res);
	float h_res = 0.0f;
	cudaMemcpyAsync(&h_res, d_res, sizeof(float), cudaMemcpyDeviceToHost, s);
	cudaStreamSynchronize(s);
	cudaFree(d_res);
	return h_res;
}
#endif

extern "C" CUDA_API bool transformer_backward_block(
	const void* grad_output, void* grad_input, const void* hidden_states, GpuWeights* gpu_weights,
	const GpuActivations* gpu_activations, size_t sequence_length, size_t embedding_dim,
	size_t num_heads, size_t ffn_dim, float learning_rate, void* stream, bool advance_step,
	GpuActivations* scratch_owner) {
	(void)hidden_states;
	if (!grad_output || !gpu_weights || !gpu_activations || sequence_length == 0 ||
		embedding_dim == 0 || num_heads == 0 || ffn_dim == 0 ||
		(embedding_dim % num_heads) != 0) {
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;
	int S = static_cast<int>(sequence_length);
	int D = static_cast<int>(embedding_dim);
	int F = static_cast<int>(ffn_dim);
	size_t total_seq_dim = sequence_length * embedding_dim;
	size_t total_seq_ffn = sequence_length * ffn_dim;
	size_t max_temp_elems = (total_seq_ffn > total_seq_dim) ? total_seq_ffn : total_seq_dim;

	auto align_up_256 = [](size_t bytes) -> size_t {
		return (bytes + 255U) & ~static_cast<size_t>(255U);
	};
	size_t bytes_df = align_up_256(static_cast<size_t>(D) * F * sizeof(float));
	size_t bytes_dd = align_up_256(static_cast<size_t>(D) * D * sizeof(float));
	size_t bytes_weight = (bytes_df > bytes_dd) ? bytes_df : bytes_dd;
	size_t bytes_sf = align_up_256(total_seq_ffn * sizeof(float));
	size_t bytes_sd = align_up_256(total_seq_dim * sizeof(float));
	size_t bytes_bf16 = align_up_256(max_temp_elems * sizeof(__nv_bfloat16));
	size_t total_scratch_bytes = bytes_weight + 2U * bytes_sf + 6U * bytes_sd + bytes_bf16;

	GpuActivations* scratch_act =
		scratch_owner ? scratch_owner : const_cast<GpuActivations*>(gpu_activations);
	if (!ensure_device_buffer(&scratch_act->d_bwd_scratch, &scratch_act->bwd_scratch_bytes,
							  total_scratch_bytes, 1U)) {
		return false;
	}

	uint8_t* cursor = static_cast<uint8_t*>(scratch_act->d_bwd_scratch);
	auto take_float = [&](size_t aligned_bytes) -> float* {
		float* ptr = reinterpret_cast<float*>(cursor);
		cursor += aligned_bytes;
		return ptr;
	};

	// Reused single weight-gradient slot + non-overlapping activation gradient slots (156 MiB vs 372 MiB)
	float* d_grad_weight = take_float(bytes_weight);
	float* d_grad_gate_float = take_float(bytes_sf); // aliases d_grad_swiglu_float before swiglu_backward
	float* d_grad_up_float = take_float(bytes_sf);
	float* d_grad_mid_float = take_float(bytes_sd);
	float* d_grad_temp_sd = take_float(bytes_sd);
	float* d_grad_q_float = take_float(bytes_sd);
	float* d_grad_k_float = take_float(bytes_sd);
	float* d_grad_v_float = take_float(bytes_sd);
	float* d_grad_attn_accum = take_float(bytes_sd);
	__nv_bfloat16* d_grad_bf16_temp = reinterpret_cast<__nv_bfloat16*>(cursor);

	if (advance_step) {
		gpu_weights->step_count += 1;
	}
	const uint64_t step = gpu_weights->step_count > 0 ? gpu_weights->step_count : 1;
	constexpr float beta1 = 0.9f;
	constexpr float beta2 = 0.999f;
	constexpr float eps = 1e-8f;
	constexpr float weight_decay = 0.01f;
	float inverse_bias_one = 1.0f;
	float inverse_bias_two = 1.0f;
	compute_bias_scales(step, beta1, beta2, inverse_bias_one, inverse_bias_two);

	float* telemetry_base =
		gpu_activations->d_loss
			? static_cast<float*>(gpu_activations->d_loss)
			: (scratch_act->d_loss ? static_cast<float*>(scratch_act->d_loss) : nullptr);
	float* grad_sq_slot = telemetry_base ? (telemetry_base + telemetry_gradient_square) : nullptr;

	auto apply_adamw = [&](void* master, void* bf16_w, void* m, void* v, size_t in_dim,
						   size_t out_dim) {
		size_t elements = in_dim * out_dim;
		constexpr int threads = 256;
		int blocks =
			static_cast<int>(std::min<size_t>((elements + threads - 1) / threads, 2048U));
		fused_matrix_adamw_kernel<<<blocks, threads, 0, s>>>(
			static_cast<float*>(master),
			static_cast<__nv_bfloat16*>(bf16_w),
			static_cast<float*>(m),
			static_cast<float*>(v),
			d_grad_weight,
			elements,
			learning_rate,
			inverse_bias_one,
			inverse_bias_two,
			beta1,
			beta2,
			eps,
			weight_decay,
			0,
			grad_sq_slot);
	};

	constexpr int conv_threads = 256;
	const int conv_sd_blocks = static_cast<int>((total_seq_dim + conv_threads - 1) / conv_threads);
	const int conv_sf_blocks = static_cast<int>((total_seq_ffn + conv_threads - 1) / conv_threads);
	const int norm_threads =
		static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, embedding_dim)));

	// 1. W_down gradient & input gradient into SwiGLU via CUTLASS Tensor Cores
	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		static_cast<const float*>(grad_output), d_grad_bf16_temp, total_seq_dim, false);
	if (!multiply_transpose_left(gpu_activations->d_intermediate_swiglu, d_grad_bf16_temp,
								 d_grad_weight, F, D, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_down_weights,
								  d_grad_gate_float /* d_grad_swiglu_float */, S, F, D, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_down_master, gpu_weights->d_down_weights,
				gpu_weights->d_down_m, gpu_weights->d_down_v, F, D);

	// 2. SwiGLU backward -> d_grad_gate_float and d_grad_up_float
	float_to_bf16_grad_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		d_grad_gate_float, d_grad_bf16_temp, total_seq_ffn, true);
	if (!swiglu_backward(d_grad_bf16_temp, gpu_activations->d_intermediate_gate,
						 gpu_activations->d_intermediate_up, d_grad_gate_float, d_grad_up_float,
						 total_seq_ffn, s)) {
		return false;
	}

	// 3. W_gate gradient & input gradient -> d_grad_mid_float
	float_to_bf16_grad_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		d_grad_gate_float, d_grad_bf16_temp, total_seq_ffn, false);
	if (!multiply_transpose_left(gpu_activations->d_normalized_feedforward, d_grad_bf16_temp,
								 d_grad_weight, D, F, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_gate_weights,
								  d_grad_mid_float, S, D, F, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_gate_master, gpu_weights->d_gate_weights,
				gpu_weights->d_gate_m, gpu_weights->d_gate_v, D, F);

	// 4. W_up gradient & input gradient -> d_grad_temp_sd
	float_to_bf16_grad_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		d_grad_up_float, d_grad_bf16_temp, total_seq_ffn, false);
	if (!multiply_transpose_left(gpu_activations->d_normalized_feedforward, d_grad_bf16_temp,
								 d_grad_weight, D, F, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_up_weights,
								  d_grad_temp_sd, S, D, F, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_up_master, gpu_weights->d_up_weights,
				gpu_weights->d_up_m, gpu_weights->d_up_v, D, F);

	// 5. FFN Pre-Norm + Residual Highway
	add_residual_gradient<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_mid_float, d_grad_temp_sd, total_seq_dim);
	backward_rms_norm<<<S, norm_threads, 0, s>>>(
		static_cast<const __nv_bfloat16*>(gpu_activations->d_normalized_feedforward),
		static_cast<const float*>(gpu_activations->d_feedforward_scale),
		d_grad_mid_float, S, D);
	add_residual_gradient<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_mid_float, static_cast<const float*>(grad_output), total_seq_dim);

	// 6. W_output gradient & input gradient into attention output
	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_mid_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!multiply_transpose_left(gpu_activations->d_attention_output, d_grad_bf16_temp,
								 d_grad_weight, D, D, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_output_weights,
								  d_grad_temp_sd, S, D, D, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_output_master, gpu_weights->d_output_weights,
				gpu_weights->d_output_m, gpu_weights->d_output_v, D, D);

	// 7. FlashAttention Causal Backward -> d_grad_q_float, d_grad_k_float, d_grad_v_float
	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_temp_sd, d_grad_bf16_temp, total_seq_dim, true);
	if (!fused_causal_backward(d_grad_bf16_temp, gpu_activations->d_query, gpu_activations->d_key,
							  gpu_activations->d_value, d_grad_q_float, d_grad_k_float,
							  d_grad_v_float, sequence_length, embedding_dim, num_heads, s)) {
		return false;
	}

	size_t head_dim = embedding_dim / num_heads;
	if (head_dim >= 2 && (head_dim & 1U) == 0) {
		launch_rope_backward(d_grad_q_float, d_grad_k_float, S, static_cast<int>(num_heads),
							 static_cast<int>(head_dim), AXIOM_ROPE_THETA, s);
		if (!CUDA_CHECK(cudaGetLastError())) {
			return false;
		}
	}

	// 8. W_Q, W_K, W_V gradients & input projections via CUTLASS Tensor Cores
	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_q_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!multiply_transpose_left(gpu_activations->d_normalized_attention, d_grad_bf16_temp,
								 d_grad_weight, D, D, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_query_weights,
								  d_grad_attn_accum, S, D, D, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_query_master, gpu_weights->d_query_weights,
				gpu_weights->d_query_m, gpu_weights->d_query_v, D, D);

	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_k_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!multiply_transpose_left(gpu_activations->d_normalized_attention, d_grad_bf16_temp,
								 d_grad_weight, D, D, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_key_weights,
								  d_grad_temp_sd, S, D, D, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_key_master, gpu_weights->d_key_weights,
				gpu_weights->d_key_m, gpu_weights->d_key_v, D, D);

	float_to_bf16_grad_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_v_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!multiply_transpose_left(gpu_activations->d_normalized_attention, d_grad_bf16_temp,
								 d_grad_weight, D, D, S, s) ||
		!multiply_transpose_right(d_grad_bf16_temp, gpu_weights->d_value_weights,
								  d_grad_q_float /* reused for proj_v */, S, D, D, s)) {
		return false;
	}
	apply_adamw(gpu_weights->d_value_master, gpu_weights->d_value_weights,
				gpu_weights->d_value_m, gpu_weights->d_value_v, D, D);

	// 9. Attention Pre-Norm + Residual Highway
	sum_three_gradients<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_attn_accum, d_grad_temp_sd, d_grad_q_float, total_seq_dim);
	backward_rms_norm<<<S, norm_threads, 0, s>>>(
		static_cast<const __nv_bfloat16*>(gpu_activations->d_normalized_attention),
		static_cast<const float*>(gpu_activations->d_attention_scale),
		d_grad_attn_accum, S, D);
	add_residual_gradient<<<conv_sd_blocks, conv_threads, 0, s>>>(
		d_grad_mid_float, d_grad_attn_accum, total_seq_dim);

	// 10. Copy input gradient into grad_input if requested
	if (grad_input) {
		if (!CUDA_CHECK(cudaMemcpyAsync(grad_input, d_grad_mid_float,
										total_seq_dim * sizeof(float),
										cudaMemcpyDeviceToDevice, s))) {
			return false;
		}
	}

	if (!CUDA_CHECK(cudaGetLastError())) {
		return false;
	}
	if (gpu_activations->d_loss) {
		return record_loss_event(const_cast<GpuActivations*>(gpu_activations), s);
	}
	return true;
}
