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
#include <mma.h>

#include "../../../include/shared_params.h"
#include "../util/caching_allocator.cuh"
#include "../util/cuda_utils.cuh"
#include "backward_pass.cuh"
#include "forward_pass.cuh"
#include "moe_router.cuh"
#include "rope.cuh"
#include "swiglu.cuh"

// Return true if stream is currently capturing a CUDA graph (returns false on null/error).
//   stream -> CUDA stream to query (nullable)
static bool is_stream_capturing(cudaStream_t stream)
{
	if (!stream)
		return false;
	cudaStreamCaptureStatus capture_status = cudaStreamCaptureStatusNone;
	cudaError_t err = cudaStreamIsCapturing(stream, &capture_status);
	if (err != cudaSuccess)
	{
		cudaGetLastError();
		return false;
	}
	return capture_status != cudaStreamCaptureStatusNone;
}

// Lazily create and record act->loss_event on stream (no-op during graph capture).
//   act    -> GpuActivations owning loss_event
//   stream -> compute stream to record on
static bool record_loss_event(GpuActivations* act, cudaStream_t stream)
{
	if (!act || is_stream_capturing(stream))
		return true;
	if (!act->loss_event)
	{
		if (!CUDA_CHECK(cudaEventCreateWithFlags(reinterpret_cast<cudaEvent_t*>(&act->loss_event),
		                                         cudaEventDisableTiming)))
		{
			return false;
		}
	}
	if (act->loss_event)
	{
		return CUDA_CHECK(cudaEventRecord(reinterpret_cast<cudaEvent_t>(act->loss_event), stream));
	}
	return true;
}

// Grow persistent device buffer *ptr via cudaFree/cudaMalloc if capacity < required_items.
//   ptr            -> persistent device pointer slot (in/out)
//   capacity       -> current allocated item count (in/out)
//   required_items -> minimum item count needed
//   item_bytes     -> byte size per item
static bool ensure_device_buffer(void** ptr,
                                 size_t* capacity,
                                 size_t required_items,
                                 size_t item_bytes,
                                 cudaStream_t stream)
{
	if (!ptr || !capacity || required_items == 0 || item_bytes == 0)
		return false;
	if (required_items > (SIZE_MAX / item_bytes))
		return false;
	if (*ptr != nullptr && *capacity >= required_items)
		return true;
	if (*ptr != nullptr)
	{
		if (stream != nullptr)
		{
			if (!CUDA_CHECK(cudaStreamSynchronize(stream)))
				return false;
		}
		else
		{
			if (!CUDA_CHECK(cudaDeviceSynchronize()))
				return false;
		}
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

// True for PAD (0), BOS (1 when vocab_size > 2), or out-of-range token IDs.
//   tok_id     -> candidate target token ID
//   vocab_size -> active vocabulary size
__device__ __forceinline__ bool is_ignored_target(uint32_t tok_id, size_t vocab_size)
{
	return (tok_id == 0U || (vocab_size > 2U && tok_id == 1U) || tok_id >= vocab_size);
}

// Compute single-step CE (token) or clamped MSE (regression) loss, dz, and output telemetry.
//   probs             -> d_probs softmax output (nullable for regression)
//   y                 -> d_output BF16 model output (length out_dim)
//   target            -> uint32_t token ID when is_token_training, else BF16 vector
//   emb_table         -> d_table tied embedding table (nullable)
//   dz                -> non_const_act->d_dz output gradient (length out_dim)
//   loss              -> telemetry block (TelemetrySlot offsets)
//   out_dim           -> output vector width
//   vocab_size        -> active vocabulary size
//   emb_dim           -> embedding vector width
//   is_token_training -> true for CE token loss, false for MSE
//   inv_temp          -> 1 / temperature scale (default 1.0f)
__global__ static void compute_loss_and_dz_kernel(
    const float* __restrict__ probs,
    const __nv_bfloat16* __restrict__ y,
    const __nv_bfloat16* __restrict__ target,
    const __nv_bfloat16* __restrict__ emb_table,
    float* __restrict__ dz,
    float* __restrict__ loss, // telemetry block, see TelemetrySlot
    size_t out_dim,
    size_t vocab_size,
    size_t emb_dim,
    bool is_token_training,
    float inv_temp = 1.0f)
{
	size_t row = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	// Output activation health: necrosis (|y| ~ 0), saturation (y^2) and NaN/Inf
	if (row < out_dim)
	{
		float activation = __bfloat162float(y[row]);
		if (!isfinite(activation))
		{
			atomicAdd(&loss[telemetry_nonfinite], 1.0f);
		}
		else
		{
			if (fabsf(activation) < 1e-6f)
			{
				atomicAdd(&loss[telemetry_dead_output], 1.0f);
			}
			atomicAdd(&loss[telemetry_activation_square], activation * activation);
		}
	}

	if (is_token_training && probs != nullptr)
	{
		uint32_t target_tok_id = *reinterpret_cast<const uint32_t*>(target);
		if (is_ignored_target(target_tok_id, vocab_size))
		{
			if (target_tok_id >= vocab_size && row == 0)
			{
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
			if (row < out_dim)
			{
				dz[row] = 0.0f;
			}
			return;
		}

		if (row == 0)
		{
			float p_target = probs[target_tok_id];
			float ce_loss = -logf(fmaxf(p_target, 1e-35f));
			if (isfinite(ce_loss))
			{
				atomicAdd(&loss[telemetry_loss], ce_loss);
			}
			else
			{
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
			}
		}

		if (row < out_dim)
		{
			float dz_val = 0.0f;
			if (emb_table != nullptr && emb_dim == out_dim)
			{
				float expected_embedding = 0.0f;
				size_t start_v = (vocab_size > 1U) ? 1U : 0U;
				for (size_t v = start_v; v < vocab_size; ++v)
				{
					float prob_v = probs[v];
					expected_embedding += prob_v * __bfloat162float(emb_table[v * emb_dim + row]);
				}
				float target_embedding = __bfloat162float(emb_table[target_tok_id * emb_dim + row]);
				dz_val = inv_temp * (expected_embedding - target_embedding);
			}
			else
			{
				if (row < vocab_size)
				{
					dz_val = probs[row] - (row == target_tok_id ? 1.0f : 0.0f);
				}
			}

			if (isfinite(dz_val))
			{
				atomicAdd(&loss[telemetry_gradient_square], dz_val * dz_val);
			}
			else
			{
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
				dz_val = 0.0f;
			}
			dz[row] = dz_val;
		}
	}
	else
	{
		if (row < out_dim)
		{
			float y_val = __bfloat162float(y[row]);
			float t_val = __bfloat162float(target[row]);
			float dy = y_val - t_val;
			if (isfinite(dy))
			{
				atomicAdd(&loss[telemetry_gradient_square], dy * dy);
			}
			else
			{
				atomicAdd(&loss[telemetry_nonfinite], 1.0f);
				dy = 0.0f;
			}
			float dz_val = fmaxf(-1.0f, fminf(1.0f, dy));
			dz[row] = dz_val;

			if (row == 0)
			{
				float mse_loss = 0.0f;
				for (size_t r = 0; r < out_dim; ++r)
				{
					float y_r = __bfloat162float(y[r]);
					float t_r = __bfloat162float(target[r]);
					float d = y_r - t_r;
					if (isfinite(d))
					{
						mse_loss += 0.5f * d * d;
					}
				}
				atomicAdd(&loss[telemetry_loss], mse_loss);
			}
		}
	}
}

// Next-token target for position s: token_ids[s+1] when s+1 < S, else *(uint32_t*)target.
//   s         -> sequence row index
//   S         -> total sequence length
//   token_ids -> d_token_ids[buf] (nullable)
//   target    -> fallback uint32_t target token pointer (nullable)
__device__ __forceinline__ uint32_t resolve_target_token(size_t s,
                                                         size_t S,
                                                         const uint32_t* token_ids,
                                                         const __nv_bfloat16* target)
{
	return (s + 1 < S && token_ids != nullptr)
	           ? token_ids[s + 1]
	           : (target ? *reinterpret_cast<const uint32_t*>(target) : 0U);
}

// Block-wide online softmax reduction over row[start_v..vocab_size); returns scaled max.
//   row         -> FP32 logits row (length vocab_size)
//   vocab_size  -> row length (skips PAD index 0 when > 1)
//   inv_temp    -> 1 / temperature logit scale
//   out_inv_sum -> 1 / sum(exp((x - max) * inv_temp))
//   out_argmax  -> optional argmax vocab index output (nullable)
__device__ static float compute_softmax_stats(const float* row,
                                              size_t vocab_size,
                                              float inv_temp,
                                              float* out_inv_sum,
                                              uint32_t* out_argmax = nullptr)
{
	__shared__ float s_max[32];
	__shared__ float s_sum[32];
	__shared__ uint32_t s_arg[32];

	const size_t start_v = (vocab_size > 1U) ? 1U : 0U;
	float local_max = -1e30f;
	float local_sum = 0.0f;
	uint32_t local_arg = static_cast<uint32_t>(start_v);

	for (size_t v = start_v + threadIdx.x; v < vocab_size; v += blockDim.x)
	{
		float raw_val = row[v];
		float scaled = raw_val * inv_temp;
		if (!isfinite(scaled))
		{
			continue;
		}
		if (scaled > local_max)
		{
			if (local_sum > 0.0f)
			{
				local_sum = local_sum * expf(fmaxf(-80.0f, local_max - scaled)) + 1.0f;
			}
			else
			{
				local_sum = 1.0f;
			}
			local_max = scaled;
			local_arg = static_cast<uint32_t>(v);
		}
		else
		{
			local_sum += expf(fmaxf(-80.0f, scaled - local_max));
		}
	}

	for (int offset = 16; offset > 0; offset >>= 1)
	{
		float other_max = __shfl_down_sync(0xffffffff, local_max, offset);
		float other_sum = __shfl_down_sync(0xffffffff, local_sum, offset);
		uint32_t other_arg = __shfl_down_sync(0xffffffff, local_arg, offset);
		if (other_sum > 0.0f)
		{
			if (other_max > local_max)
			{
				local_arg = other_arg;
			}
			float merged_max = fmaxf(local_max, other_max);
			float left_term = (local_sum > 0.0f)
			                      ? (local_sum * expf(fmaxf(-80.0f, local_max - merged_max)))
			                      : 0.0f;
			float right_term = other_sum * expf(fmaxf(-80.0f, other_max - merged_max));
			local_max = merged_max;
			local_sum = left_term + right_term;
		}
	}

	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0)
	{
		s_max[wid] = local_max;
		s_sum[wid] = local_sum;
		s_arg[wid] = local_arg;
	}
	__syncthreads();

	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_max = (lane < num_warps) ? s_max[lane] : -1e30f;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		uint32_t warp_arg = (lane < num_warps) ? s_arg[lane] : static_cast<uint32_t>(start_v);
		for (int offset = 16; offset > 0; offset >>= 1)
		{
			float other_max = __shfl_down_sync(0xffffffff, warp_max, offset);
			float other_sum = __shfl_down_sync(0xffffffff, warp_sum, offset);
			uint32_t other_arg = __shfl_down_sync(0xffffffff, warp_arg, offset);
			if (other_sum > 0.0f)
			{
				if (other_max > warp_max)
				{
					warp_arg = other_arg;
				}
				float merged_max = fmaxf(warp_max, other_max);
				float left_term = (warp_sum > 0.0f)
				                      ? (warp_sum * expf(fmaxf(-80.0f, warp_max - merged_max)))
				                      : 0.0f;
				float right_term = other_sum * expf(fmaxf(-80.0f, other_max - merged_max));
				warp_max = merged_max;
				warp_sum = left_term + right_term;
			}
		}
		if (lane == 0)
		{
			s_max[0] = warp_max;
			s_sum[0] = (warp_sum > 1e-12f && isfinite(warp_sum)) ? warp_sum : 1.0f;
			s_arg[0] = warp_arg;
		}
	}
	__syncthreads();

	*out_inv_sum = 1.0f / s_sum[0];
	if (out_argmax)
	{
		*out_argmax = s_arg[0];
	}
	return s_max[0];
}

// Block-wide count of non-ignored target tokens across sequence positions 0..S-1.
//   S          -> total sequence length
//   vocab_size -> active vocabulary size
//   token_ids  -> d_token_ids[buf] (nullable)
//   target     -> fallback uint32_t target token pointer (nullable)
__device__ static size_t count_valid_targets(size_t S,
                                             size_t vocab_size,
                                             const uint32_t* token_ids,
                                             const __nv_bfloat16* target)
{
	__shared__ uint32_t s_valid[32];
	uint32_t local_valid = 0;
	for (size_t k = threadIdx.x; k < S; k += blockDim.x)
	{
		uint32_t tok = resolve_target_token(k, S, token_ids, target);
		if (!is_ignored_target(tok, vocab_size))
		{
			++local_valid;
		}
	}
	for (int offset = 16; offset > 0; offset >>= 1)
	{
		local_valid += __shfl_down_sync(0xffffffff, local_valid, offset);
	}
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0)
	{
		s_valid[wid] = local_valid;
	}
	__syncthreads();
	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		uint32_t warp_valid = (lane < num_warps) ? s_valid[lane] : 0U;
		for (int offset = 16; offset > 0; offset >>= 1)
		{
			warp_valid += __shfl_down_sync(0xffffffff, warp_valid, offset);
		}
		if (lane == 0)
		{
			s_valid[0] = warp_valid;
		}
	}
	__syncthreads();
	return static_cast<size_t>(s_valid[0]);
}

// Tiled sequence CE loss + scaled BF16 logit grads (1 block/row); writes last-row argmax to pred_id_out.
//   tile_logits           -> FP32 logits tile [chunk_rows, vocab_size]
//   tile_dz_bf16          -> output BF16 grads scaled by seq_scale * inv_temp * loss_scale
//   token_ids             -> d_token_ids[buf] (nullable)
//   target                -> fallback uint32_t target token pointer
//   loss                  -> telemetry block (telemetry_loss, telemetry_nonfinite)
//   pred_id_out           -> d_pred_id last-row argmax output (nullable)
//   tile_start            -> starting global sequence index for this tile
//   chunk_rows            -> rows in this tile
//   total_sequence_length -> full sequence length S
//   vocab_size            -> active vocabulary size
//   inv_temp              -> 1 / temperature scale
//   loss_scale            -> BF16 grad scaling factor (unscaled by caller)
__global__ static void compute_ce_tile_kernel(const float* __restrict__ tile_logits,
                                              __nv_bfloat16* __restrict__ tile_dz_bf16,
                                              const uint32_t* __restrict__ token_ids,
                                              const __nv_bfloat16* __restrict__ target,
                                              float* __restrict__ loss,
                                              uint32_t* __restrict__ pred_id_out,
                                              size_t tile_start,
                                              size_t chunk_rows,
                                              size_t total_sequence_length,
                                              size_t vocab_size,
                                              float inv_temp,
                                              float loss_scale)
{
	size_t local_s = blockIdx.x;
	if (local_s >= chunk_rows)
		return;

	const size_t global_s = tile_start + local_s;
	const float* row_logits = tile_logits + local_s * vocab_size;
	__nv_bfloat16* row_dz = tile_dz_bf16 + local_s * vocab_size;

	float inv_sum = 1.0f;
	uint32_t argmax_id = (vocab_size > 1U) ? 1U : 0U;
	float scaled_max =
	    compute_softmax_stats(row_logits, vocab_size, inv_temp, &inv_sum, &argmax_id);

	if (global_s + 1U == total_sequence_length && pred_id_out != nullptr && threadIdx.x == 0)
	{
		*pred_id_out = argmax_id;
	}

	uint32_t target_tok_id =
	    resolve_target_token(global_s, total_sequence_length, token_ids, target);
	if (is_ignored_target(target_tok_id, vocab_size))
	{
		for (size_t v = threadIdx.x; v < vocab_size; v += blockDim.x)
		{
			row_dz[v] = __float2bfloat16(0.0f);
		}
		return;
	}

	size_t valid_count = count_valid_targets(total_sequence_length, vocab_size, token_ids, target);
	float seq_scale = 1.0f / static_cast<float>(valid_count > 0 ? valid_count : 1U);
	const size_t start_v = (vocab_size > 1U) ? 1U : 0U;

	if (start_v > 0 && threadIdx.x == 0)
	{
		row_dz[0] = __float2bfloat16(0.0f);
	}

	float local_nonfinite = 0.0f;
	for (size_t v = start_v + threadIdx.x; v < vocab_size; v += blockDim.x)
	{
		float val = row_logits[v];
		float scaled = val * inv_temp;
		bool finite_logit = isfinite(scaled);
		float exp_val = 0.0f;
		if (finite_logit)
		{
			float diff = scaled - scaled_max;
			if (isfinite(diff))
			{
				exp_val = expf(fmaxf(-80.0f, fminf(80.0f, diff)));
			}
			else
			{
				finite_logit = false;
			}
		}
		if (!finite_logit)
		{
			local_nonfinite += 1.0f;
		}
		float prob = exp_val * inv_sum;

		if (v == target_tok_id && loss)
		{
			float ce_loss = -logf(fmaxf(prob, 1e-35f));
			if (isfinite(ce_loss))
			{
				atomicAdd(&loss[telemetry_loss], ce_loss * seq_scale);
			}
			else
			{
				local_nonfinite += 1.0f;
			}
		}

		float target_indicator = (v == target_tok_id) ? 1.0f : 0.0f;
		float dz =
		    finite_logit ? (seq_scale * inv_temp * (prob - target_indicator) * loss_scale) : 0.0f;
		if (!isfinite(dz))
		{
			local_nonfinite += 1.0f;
			dz = 0.0f;
		}
		row_dz[v] = __float2bfloat16(dz);
	}
	if (local_nonfinite > 0.0f && loss)
	{
		atomicAdd(&loss[telemetry_nonfinite], local_nonfinite);
	}
}

// Tiled sequence CE loss evaluation (no grads); atomically accumulates [loss_sum, valid_count].
//   tile_logits           -> FP32 logits tile [chunk_rows, vocab_size]
//   token_ids             -> d_token_ids[buf] (nullable)
//   target                -> fallback uint32_t target token pointer
//   out_sum_and_count     -> 2-float device accumulator (evaluate_sequence_loss)
//   tile_start            -> starting global sequence index for this tile
//   chunk_rows            -> rows in this tile
//   total_sequence_length -> full sequence length S
//   vocab_size            -> active vocabulary size
//   inv_temp              -> 1 / temperature scale
__global__ static void evaluate_ce_tile_kernel(const float* __restrict__ tile_logits,
                                               const uint32_t* __restrict__ token_ids,
                                               const __nv_bfloat16* __restrict__ target,
                                               float* __restrict__ out_sum_and_count,
                                               size_t tile_start,
                                               size_t chunk_rows,
                                               size_t total_sequence_length,
                                               size_t vocab_size,
                                               float inv_temp)
{
	size_t local_s = blockIdx.x;
	if (local_s >= chunk_rows)
		return;

	const size_t global_s = tile_start + local_s;
	uint32_t target_tok_id =
	    resolve_target_token(global_s, total_sequence_length, token_ids, target);
	if (is_ignored_target(target_tok_id, vocab_size))
		return;

	const float* row = tile_logits + local_s * vocab_size;
	float inv_sum = 1.0f;
	float scaled_max = compute_softmax_stats(row, vocab_size, inv_temp, &inv_sum);

	if (threadIdx.x == 0)
	{
		float val = row[target_tok_id];
		float scaled = val * inv_temp;
		float exp_val = 0.0f;
		if (isfinite(scaled))
		{
			float diff = scaled - scaled_max;
			if (isfinite(diff))
			{
				exp_val = expf(fmaxf(-80.0f, fminf(80.0f, diff)));
			}
		}
		float prob = exp_val * inv_sum;
		float ce_loss = -logf(fmaxf(prob, 1e-35f));
		if (isfinite(ce_loss))
		{
			atomicAdd(&out_sum_and_count[0], ce_loss);
			atomicAdd(&out_sum_and_count[1], 1.0f);
		}
	}
}

// Single-block reduction counting dead outputs (|y|<1e-6), y^2 sum, and non-finite entries in y.
//   y       -> d_output BF16 output vector
//   loss    -> telemetry block (dead_output, activation_square, nonfinite)
//   out_dim -> length of y
__global__ static void measure_output_telemetry_kernel(const __nv_bfloat16* __restrict__ y,
                                                       float* __restrict__ loss,
                                                       size_t out_dim)
{
	if (!y || !loss || out_dim == 0)
		return;

	float local_dead = 0.0f;
	float local_act_sq = 0.0f;
	float local_nf = 0.0f;

	for (size_t i = threadIdx.x; i < out_dim; i += blockDim.x)
	{
		float activation = __bfloat162float(y[i]);
		if (!isfinite(activation))
		{
			local_nf += 1.0f;
		}
		else
		{
			if (fabsf(activation) < 1e-6f)
			{
				local_dead += 1.0f;
			}
			local_act_sq += activation * activation;
		}
	}

	for (int offset = 16; offset > 0; offset /= 2)
	{
		local_dead += __shfl_down_sync(0xffffffff, local_dead, offset);
		local_act_sq += __shfl_down_sync(0xffffffff, local_act_sq, offset);
		local_nf += __shfl_down_sync(0xffffffff, local_nf, offset);
	}

	__shared__ float s_dead[8];
	__shared__ float s_act[8];
	__shared__ float s_nf[8];
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0 && wid < 8)
	{
		s_dead[wid] = local_dead;
		s_act[wid] = local_act_sq;
		s_nf[wid] = local_nf;
	}
	__syncthreads();

	if (threadIdx.x == 0)
	{
		float d_sum = 0.0f, a_sum = 0.0f, nf_sum = 0.0f;
		int warps = (blockDim.x + 31) / 32;
		for (int w = 0; w < warps && w < 8; ++w)
		{
			d_sum += s_dead[w];
			a_sum += s_act[w];
			nf_sum += s_nf[w];
		}
		if (d_sum > 0.0f)
			atomicAdd(&loss[telemetry_dead_output], d_sum);
		if (a_sum > 0.0f)
			atomicAdd(&loss[telemetry_activation_square], a_sum);
		if (nf_sum > 0.0f)
			atomicAdd(&loss[telemetry_nonfinite], nf_sum);
	}
}

// Convert BF16 dh to FP32 dx with scale; non-finite results clamped to 0.
//   dh             -> d_dh_bf16 source buffer
//   dx             -> d_dx destination FP32 buffer
//   total_elements -> element count to convert
//   scale          -> multiplicative unscale factor (default 1.0f)
__global__ static void scale_dh_to_dx_kernel(const __nv_bfloat16* __restrict__ dh,
                                             float* __restrict__ dx,
                                             size_t total_elements,
                                             float scale = 1.0f)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < total_elements)
	{
		float val = __bfloat162float(dh[i]) * scale;
		dx[i] = isfinite(val) ? val : 0.0f;
	}
}

// SGD update for FP32 master + BF16 mirror of linear W and b, clamped to [-10, 10].
//   W_master, W   -> FP32 master weights & BF16 mirror [out_dim, in_dim]
//   b_master, b   -> FP32 master bias & BF16 mirror [out_dim]
//   x             -> d_context_window BF16 input [in_dim]
//   dz_vector     -> d_dz FP32 output gradient [out_dim]
//   in_dim        -> input width
//   out_dim       -> output width
//   learning_rate -> SGD step size
__global__ static void backward_pass_kernel(float* __restrict__ W_master,
                                            __nv_bfloat16* __restrict__ W,
                                            float* __restrict__ b_master,
                                            __nv_bfloat16* __restrict__ b,
                                            const __nv_bfloat16* __restrict__ x,
                                            const float* __restrict__ dz_vector,
                                            size_t in_dim,
                                            size_t out_dim,
                                            float learning_rate)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (i < out_dim * in_dim)
	{
		size_t row = i / in_dim;
		size_t col = i % in_dim;

		float dz = dz_vector[row];

		float x_val = __bfloat162float(x[col]);
		if (isnan(x_val) || isinf(x_val))
		{
			x_val = 0.0f;
		}

		float weight_lr = learning_rate;

		float w_val = W_master[i] - weight_lr * dz * x_val;
		if (isfinite(w_val))
		{
			w_val = fmaxf(-10.0f, fminf(10.0f, w_val));
			W_master[i] = w_val;
			W[i] = __float2bfloat16(w_val);
		}

		if (col == 0)
		{
			float b_val = b_master[row] - learning_rate * dz;
			if (isfinite(b_val))
			{
				b_val = fmaxf(-10.0f, fminf(10.0f, b_val));
				b_master[row] = b_val;
				b[row] = __float2bfloat16(b_val);
			}
		}
	}
}

// Fused AdamW (or weight-decay SGD if W_m/W_v null) update for linear W and b (master + BF16).
//   W_master, W      -> FP32 master weights & BF16 mirror [out_dim, in_dim]
//   W_m, W_v         -> weight first/second moments (nullable -> SGD)
//   b_master, b      -> FP32 master bias & BF16 mirror [out_dim]
//   b_m, b_v         -> bias first/second moments
//   x                -> d_context_window BF16 input [in_dim]
//   dz_vector        -> d_dz FP32 output gradient [out_dim]
//   in_dim, out_dim  -> layer input & output widths
//   learning_rate    -> host fallback LR
//   inverse_bias_one -> host 1 / (1 - beta1^t)
//   inverse_bias_two -> host 1 / (1 - beta2^t)
//   beta1, beta2     -> AdamW decay rates
//   eps              -> AdamW stability epsilon
//   weight_decay     -> decoupled weight decay factor
//   device_step      -> optional GPU step override for CUDA graph replay
//   device_rate      -> optional GPU LR override for CUDA graph replay
__global__ static void backward_pass_adamw_kernel(
    float* __restrict__ W_master,
    __nv_bfloat16* __restrict__ W,
    float* __restrict__ W_m,
    float* __restrict__ W_v,
    float* __restrict__ b_master,
    __nv_bfloat16* __restrict__ b,
    float* __restrict__ b_m,
    float* __restrict__ b_v,
    const __nv_bfloat16* __restrict__ x,
    const float* __restrict__ dz_vector,
    size_t in_dim,
    size_t out_dim,
    float learning_rate,
    float inverse_bias_one,
    float inverse_bias_two,
    float beta1,
    float beta2,
    float eps,
    float weight_decay,
    const uint64_t* __restrict__ device_step = nullptr,
    const float* __restrict__ device_rate = nullptr)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (i < out_dim * in_dim)
	{
		float active_lr =
		    (device_rate != nullptr && isfinite(*device_rate)) ? *device_rate : learning_rate;
		float inv_b1 = inverse_bias_one;
		float inv_b2 = inverse_bias_two;
		if (device_step != nullptr)
		{
			uint64_t dev_step = *device_step;
			float step_f = static_cast<float>(dev_step > 0ULL ? dev_step : 1ULL);
			float c1 = 1.0f - powf(beta1, step_f);
			float c2 = 1.0f - powf(beta2, step_f);
			inv_b1 = (c1 > 1e-7f) ? (1.0f / c1) : 1.0f;
			inv_b2 = (c2 > 1e-7f) ? (1.0f / c2) : 1.0f;
		}

		size_t row = i / in_dim;
		size_t col = i % in_dim;

		float dz = dz_vector[row];

		float x_val = __bfloat162float(x[col]);
		if (isnan(x_val) || isinf(x_val))
		{
			x_val = 0.0f;
		}

		float in_dim_f = static_cast<float>(in_dim > 0 ? in_dim : 1);
		float weight_lr = active_lr / sqrtf(in_dim_f);
		float current_weight = W_master[i];

		if (W_m != nullptr && W_v != nullptr)
		{
			float weight_grad = dz * x_val;
			if (!isfinite(weight_grad))
				weight_grad = 0.0f;

			float mom = beta1 * W_m[i] + (1.0f - beta1) * weight_grad;
			float var = beta2 * W_v[i] + (1.0f - beta2) * weight_grad * weight_grad;
			W_m[i] = mom;
			W_v[i] = var;

			float mom_hat = mom * inv_b1;
			float var_hat = var * inv_b2;

			float update = mom_hat / (sqrtf(var_hat) + eps) + weight_decay * current_weight;
			float w_val = current_weight - weight_lr * update;

			if (isfinite(w_val))
			{
				W_master[i] = w_val;
				W[i] = __float2bfloat16(w_val);
			}
		}
		else
		{
			float update = dz * x_val + weight_decay * current_weight;
			float w_val = current_weight - weight_lr * update;

			if (isfinite(w_val))
			{
				W_master[i] = w_val;
				W[i] = __float2bfloat16(w_val);
			}
		}

		if (col == 0)
		{
			float out_dim_f = static_cast<float>(out_dim > 0 ? out_dim : 1);
			float rms_floor = 1.0f / sqrtf(out_dim_f);
			float bg = dz;
			float bm = beta1 * b_m[row] + (1.0f - beta1) * bg;
			float bv = beta2 * b_v[row] + (1.0f - beta2) * bg * bg;
			b_m[row] = bm;
			b_v[row] = bv;

			float bm_hat = bm * inv_b1;
			float bv_hat = bv * inv_b2;
			float current_bias = b_master[row];
			float b_update =
			    bm_hat / (sqrtf(bv_hat) + rms_floor + eps) + weight_decay * current_bias;
			float b_val = current_bias - active_lr * b_update;

			if (isfinite(b_val))
			{
				b_master[row] = b_val;
				b[row] = __float2bfloat16(b_val);
			}
		}
	}
}

// Compute dx[j] = sum_row dz[row] * W_master[row, j] for non-transformer linear path.
//   W_master        -> FP32 master weights [out_dim, in_dim]
//   dz_vector       -> d_dz FP32 output gradient [out_dim]
//   dx_out          -> d_dx FP32 input gradient output [in_dim]
//   in_dim, out_dim -> layer input & output widths
__global__ static void compute_input_kernel(const float* __restrict__ W_master,
                                              const float* __restrict__ dz_vector,
                                              float* __restrict__ dx_out,
                                              size_t in_dim,
                                              size_t out_dim)
{
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (j < in_dim)
	{
		float grad_j = 0.0f;
		for (size_t row = 0; row < out_dim; ++row)
		{
			grad_j += dz_vector[row] * W_master[row * in_dim + j];
		}
		dx_out[j] = isfinite(grad_j) ? grad_j : 0.0f;
	}
}

// In-place RMSNorm backward over S rows of width D; optionally accumulates gamma grad into scale_grad_accum.
//   normalized_output -> forward RMSNorm output y [S, D]
//   inv_rms_ptr       -> forward saved inv_rms per row (d_inv_rms / d_{attention,feedforward}_scale)
//   dx_inout          -> incoming dy / outgoing dx buffer [S, D] (in-place)
//   S, D              -> sequence length & hidden width
//   scale_weights     -> optional gamma (final_scale / {attention,feedforward}_scale)
//   scale_grad_accum  -> optional FP32 gamma gradient accumulator [D]
//   scale_grad_factor -> scale applied to accumulated gamma grads (default 1.0f)
__global__ static void rms_backward_kernel(const __nv_bfloat16* __restrict__ normalized_output,
                                         const float* __restrict__ inv_rms_ptr,
                                         float* __restrict__ dx_inout,
                                         size_t S,
                                         size_t D,
                                         const __nv_bfloat16* __restrict__ scale_weights = nullptr,
                                         float* __restrict__ scale_grad_accum = nullptr,
                                         float scale_grad_factor = 1.0f)
{
	size_t s = blockIdx.x;
	if (s >= S)
		return;

	size_t offset = s * D;
	__shared__ float s_sum[32];
	float dot_sum = 0.0f;

	for (size_t k = threadIdx.x; k < D; k += blockDim.x)
	{
		float g_k = dx_inout[offset + k];
		float y_k = __bfloat162float(normalized_output[offset + k]);
		if (isfinite(g_k) && isfinite(y_k))
		{
			// Identity: (g_k * gamma_k) * x_hat_k == g_k * y_k
			dot_sum += g_k * y_k;
		}
	}

	for (int shift = 16; shift > 0; shift /= 2)
	{
		dot_sum += __shfl_down_sync(0xffffffff, dot_sum, shift);
	}

	int lane = threadIdx.x % 32;
	int wid = threadIdx.x / 32;
	if (lane == 0)
	{
		s_sum[wid] = dot_sum;
	}
	__syncthreads();

	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		for (int shift = 16; shift > 0; shift /= 2)
		{
			warp_sum += __shfl_down_sync(0xffffffff, warp_sum, shift);
		}
		if (lane == 0)
		{
			s_sum[0] = warp_sum / static_cast<float>(D > 0 ? D : 1);
		}
	}
	__syncthreads();

	float mean_dot = s_sum[0];
	float inv_rms = (inv_rms_ptr && isfinite(inv_rms_ptr[s])) ? inv_rms_ptr[s] : 1.0f;

	for (size_t j = threadIdx.x; j < D; j += blockDim.x)
	{
		float g_j = dx_inout[offset + j];
		float y_j = __bfloat162float(normalized_output[offset + j]);
		float gamma_j = scale_weights ? __bfloat162float(scale_weights[j]) : 1.0f;
		float x_hat_j = (fabsf(gamma_j) > 1e-6f) ? (y_j / gamma_j) : 0.0f;
		if (scale_grad_accum != nullptr && isfinite(g_j) && isfinite(x_hat_j))
		{
			float d_gamma = g_j * x_hat_j * scale_grad_factor;
			if (isfinite(d_gamma))
			{
				atomicAdd(&scale_grad_accum[j], d_gamma);
			}
		}
		float dx_j = inv_rms * (g_j * gamma_j - x_hat_j * mean_dot);
		dx_inout[offset + j] = isfinite(dx_j) ? dx_j : 0.0f;
	}
}

// Direct SGD+WD update of tied output-head embedding rows (1 block/vocab token, skips PAD 0).
//   probs               -> d_probs softmax probabilities [vocab_size]
//   y                   -> d_output BF16 hidden vector [emb_dim]
//   target              -> uint32_t target token pointer
//   table_master, table -> FP32 master embeddings & BF16 mirror [vocab_size, emb_dim]
//   vocab_size          -> active vocabulary size
//   emb_dim             -> embedding width
//   learning_rate       -> base LR (scaled by 1 / sqrt(emb_dim))
//   seq_scale           -> logit grad multiplier (default 1.0f)
__global__ static void update_head_kernel(const float* __restrict__ probs,
                                          const __nv_bfloat16* __restrict__ y,
                                          const __nv_bfloat16* __restrict__ target,
                                          float* __restrict__ table_master,
                                          __nv_bfloat16* __restrict__ table,
                                          size_t vocab_size,
                                          size_t emb_dim,
                                          float learning_rate,
                                          float seq_scale = 1.0f)
{
	size_t v = blockIdx.x;
	if (v == 0 || v >= vocab_size)
	{
		return;
	}

	uint32_t target_tok_id = *reinterpret_cast<const uint32_t*>(target);
	if (is_ignored_target(target_tok_id, vocab_size))
	{
		return;
	}

	float p = probs[v];
	if (p <= 1e-35f && v != target_tok_id)
	{
		return;
	}

	float grad_logit = (p - (v == target_tok_id ? 1.0f : 0.0f)) * seq_scale;
	float emb_dim_f = static_cast<float>(emb_dim > 0 ? emb_dim : 1);
	float head_lr = learning_rate / sqrtf(emb_dim_f);
	size_t row_offset = v * emb_dim;

	__shared__ float s_y_sq[32];
	float local_y_sq = 0.0f;
	for (size_t d = threadIdx.x; d < emb_dim; d += blockDim.x)
	{
		float y_val = __bfloat162float(y[d]);
		if (isfinite(y_val))
		{
			local_y_sq += y_val * y_val;
		}
	}
	for (int offset = 16; offset > 0; offset /= 2)
	{
		local_y_sq += __shfl_down_sync(0xffffffff, local_y_sq, offset);
	}
	int lane = threadIdx.x % 32;
	int wid = threadIdx.x / 32;
	if (lane == 0)
	{
		s_y_sq[wid] = local_y_sq;
	}
	__syncthreads();
	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sq = (lane < num_warps) ? s_y_sq[lane] : 0.0f;
		for (int offset = 16; offset > 0; offset /= 2)
		{
			warp_sq += __shfl_down_sync(0xffffffff, warp_sq, offset);
		}
		if (lane == 0)
		{
			float mean_y_sq = warp_sq / emb_dim_f;
			s_y_sq[0] = fmaxf(1.0f, sqrtf(mean_y_sq));
		}
	}
	__syncthreads();
	float rms_y = s_y_sq[0];

	constexpr float token_weight_decay = 0.01f;

	for (size_t d = threadIdx.x; d < emb_dim; d += blockDim.x)
	{
		float y_val = __bfloat162float(y[d]);
		if (isfinite(y_val))
		{
			float norm_y = y_val / rms_y;
			float grad_e = grad_logit * norm_y;
			size_t table_idx = row_offset + d;
			float cur_val = table_master[table_idx];
			float new_val = cur_val - head_lr * (grad_e + token_weight_decay * cur_val);
			if (isfinite(new_val))
			{
				table_master[table_idx] = new_val;
				table[table_idx] = __float2bfloat16(new_val);
			}
		}
	}
}

// Atomic recency-weighted (1/lag^1.5) scatter-subtract of dx_in into FP32 table_master (skips PAD 0).
//   token_ids     -> d_token_ids[buf] [num_tokens]
//   table_master  -> FP32 master embeddings [vocab_size, embedding_dim]
//   dx_in         -> d_dx FP32 embedding input grads [num_tokens, embedding_dim]
//   num_tokens    -> sequence token count
//   embedding_dim -> embedding width
//   vocab_size    -> vocabulary bounds check
//   learning_rate -> base LR (scaled by rsqrt(embedding_dim))
//   update_table  -> guard flag enabling table writes
__global__ static void backward_scatter_embeddings_kernel(const uint32_t* __restrict__ token_ids,
                                                          float* __restrict__ table_master,
                                                          const float* __restrict__ dx_in,
                                                          size_t num_tokens,
                                                          size_t embedding_dim,
                                                          size_t vocab_size,
                                                          float learning_rate,
                                                          bool update_table)
{
	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (j < in_dim && update_table)
	{
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];

		// PAD (ID 0) is a fixed zero vector and never learns
		if (tok_id != 0 && tok_id < vocab_size)
		{
			size_t table_idx = tok_id * embedding_dim + dim_idx;
			float eff_lr =
			    learning_rate * rsqrtf(static_cast<float>(embedding_dim > 0 ? embedding_dim : 1));
			float lag = static_cast<float>(num_tokens - token_idx);
			float recency_weight = rsqrtf(lag * sqrtf(lag));
			float delta = -eff_lr * dx_in[j] * recency_weight;
			if (isfinite(delta))
			{
				atomicAdd(&table_master[table_idx], delta);
			}
		}
	}
}

// Mirror touched non-PAD rows from FP32 table_master to BF16 table (clamps non-finite to 0).
//   token_ids           -> d_token_ids[buf] [num_tokens]
//   table_master, table -> FP32 master embeddings & BF16 mirror [vocab_size, embedding_dim]
//   num_tokens          -> sequence token count
//   embedding_dim       -> embedding width
//   vocab_size          -> vocabulary bounds check
__global__ static void sync_embeddings_kernel(const uint32_t* __restrict__ token_ids,
                                                 float* __restrict__ table_master,
                                                 __nv_bfloat16* __restrict__ table,
                                                 size_t num_tokens,
                                                 size_t embedding_dim,
                                                 size_t vocab_size)
{
	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;

	if (j < in_dim)
	{
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];

		if (tok_id != 0 && tok_id < vocab_size)
		{
			size_t table_idx = tok_id * embedding_dim + dim_idx;
			float val = table_master[table_idx];
			if (!isfinite(val))
			{
				val = 0.0f;
				table_master[table_idx] = val;
			}
			table[table_idx] = __float2bfloat16(val);
		}
	}
}

// Atomic scatter-add of dx_in * gradient_scale into FP32 grad_table (skips PAD 0).
//   token_ids      -> d_token_ids[buf] [num_tokens]
//   grad_table     -> d_grad_table FP32 accumulator [vocab_size, embedding_dim]
//   dx_in          -> d_dx FP32 embedding input grads [num_tokens, embedding_dim]
//   num_tokens     -> sequence token count
//   embedding_dim  -> embedding width
//   vocab_size     -> vocabulary bounds check
//   gradient_scale -> gradient accumulation multiplier (default 1.0f)
__global__ static void scatter_gradient_kernel(const uint32_t* __restrict__ token_ids,
                                                      float* __restrict__ grad_table,
                                                      const float* __restrict__ dx_in,
                                                      size_t num_tokens,
                                                      size_t embedding_dim,
                                                      size_t vocab_size,
                                                      float gradient_scale = 1.0f)
{
	size_t in_dim = num_tokens * embedding_dim;
	size_t j = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (j < in_dim)
	{
		size_t token_idx = j / embedding_dim;
		size_t dim_idx = j % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];
		if (tok_id != 0 && tok_id < vocab_size)
		{
			float g = dx_in[j] * gradient_scale;
			if (isfinite(g))
			{
				atomicAdd(&grad_table[tok_id * embedding_dim + dim_idx], g);
			}
		}
	}
}

// Block-reduce g_sq (up to 8 warps) and atomicAdd total into telemetry_grad_sq if finite and > 0.
//   g_sq              -> per-thread squared gradient partial sum
//   telemetry_grad_sq -> destination FP32 accumulator (nullable)
__device__ static void sum_gradient_squares(float g_sq, float* __restrict__ telemetry_grad_sq)
{
	if (!telemetry_grad_sq)
		return;
	for (int offset = 16; offset > 0; offset /= 2)
	{
		g_sq += __shfl_down_sync(0xffffffff, g_sq, offset);
	}
	__shared__ float s_sq[8];
	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0 && wid < 8)
	{
		s_sq[wid] = g_sq;
	}
	__syncthreads();
	if (threadIdx.x == 0)
	{
		float block_sq = 0.0f;
		int warps = (blockDim.x + 31) / 32;
		for (int w = 0; w < warps && w < 8; ++w)
		{
			block_sq += s_sq[w];
		}
		if (block_sq > 0.0f && isfinite(block_sq))
		{
			atomicAdd(telemetry_grad_sq, block_sq);
		}
	}
}

// Grid-stride sum of squared finite gradients from start_element..total_elements into norm_squared_out.
//   grad_data        -> FP32 gradient tensor
//   start_element    -> first element index (skips PAD row when > 0)
//   total_elements   -> exclusive upper element bound
//   norm_squared_out -> FP32 device accumulator for ||g||^2
__global__ static void norm_square_kernel(const float* __restrict__ grad_data,
                                               size_t start_element,
                                               size_t total_elements,
                                               float* __restrict__ norm_squared_out)
{
	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	float g_sq = 0.0f;
	for (size_t idx = start_element + static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	     idx < total_elements;
	     idx += stride)
	{
		float g = grad_data[idx];
		if (isfinite(g))
		{
			g_sq += g * g;
		}
	}
	sum_gradient_squares(g_sq, norm_squared_out);
}

// Single-thread atomicAdd of finite positive *src into *dst.
//   dst -> target FP32 accumulator (nullable)
//   src -> source FP32 scalar (nullable)
__global__ static void add_scalar_kernel(float* __restrict__ dst, const float* __restrict__ src)
{
	if (threadIdx.x == 0 && blockIdx.x == 0 && dst != nullptr && src != nullptr)
	{
		float v = *src;
		if (isfinite(v) && v > 0.0f)
		{
			atomicAdd(dst, v);
		}
	}
}

// Compute AdamW bias-correction reciprocals 1/(1 - beta^step), clamped to 1.0 when denom <= 1e-7.
//   step             -> optimizer step count (clamped to >= 1)
//   beta_one         -> AdamW first-moment decay
//   beta_two         -> AdamW second-moment decay
//   inverse_bias_one -> output 1 / (1 - beta_one^step)
//   inverse_bias_two -> output 1 / (1 - beta_two^step)
static void compute_bias_scales(
    uint64_t step, float beta_one, float beta_two, float& inverse_bias_one, float& inverse_bias_two)
{
	const double step_value = static_cast<double>(step > 0 ? step : 1);
	const float correction_one =
	    static_cast<float>(1.0 - std::pow(static_cast<double>(beta_one), step_value));
	const float correction_two =
	    static_cast<float>(1.0 - std::pow(static_cast<double>(beta_two), step_value));
	inverse_bias_one = (correction_one > 1e-7f) ? (1.0f / correction_one) : 1.0f;
	inverse_bias_two = (correction_two > 1e-7f) ? (1.0f / correction_two) : 1.0f;
}

// Grid-stride fused AdamW update for FP32 master + BF16 mirror with optional global norm clipping.
//   W_master, W         -> FP32 master weights & BF16 mirror
//   W_m, W_v            -> first/second moment buffers
//   grad_W              -> FP32 gradient tensor
//   total_elements      -> exclusive upper element bound
//   learning_rate       -> host fallback LR
//   inverse_bias_one    -> host 1 / (1 - beta1^t)
//   inverse_bias_two    -> host 1 / (1 - beta2^t)
//   beta1, beta2        -> AdamW decay rates
//   eps                 -> AdamW stability epsilon
//   weight_decay        -> decoupled weight decay factor
//   start_element       -> first element index (default 0; emb_dim skips PAD row 0)
//   telemetry_grad_sq   -> optional FP32 ||g||^2 telemetry slot
//   device_step         -> optional GPU step override for CUDA graph replay
//   device_rate         -> optional GPU LR override for CUDA graph replay
//   device_grad_norm_sq -> optional global ||g||^2 used when max_grad_norm > 0
//   max_grad_norm       -> clip threshold (disabled when <= 0)
__global__ static void fused_matrix_adamw_kernel(
    float* __restrict__ W_master,
    __nv_bfloat16* __restrict__ W,
    float* __restrict__ W_m,
    float* __restrict__ W_v,
    const float* __restrict__ grad_W,
    size_t total_elements,
    float learning_rate,
    float inverse_bias_one,
    float inverse_bias_two,
    float beta1,
    float beta2,
    float eps,
    float weight_decay,
    size_t start_element = 0,
    float* __restrict__ telemetry_grad_sq = nullptr,
    const uint64_t* __restrict__ device_step = nullptr,
    const float* __restrict__ device_rate = nullptr,
    const float* __restrict__ device_grad_norm_sq = nullptr,
    float max_grad_norm = 0.0f)
{
	float active_lr =
	    (device_rate != nullptr && isfinite(*device_rate)) ? *device_rate : learning_rate;
	float inv_b1 = inverse_bias_one;
	float inv_b2 = inverse_bias_two;
	if (device_step != nullptr)
	{
		uint64_t dev_step = *device_step;
		float step_f = static_cast<float>(dev_step > 0ULL ? dev_step : 1ULL);
		float c1 = 1.0f - powf(beta1, step_f);
		float c2 = 1.0f - powf(beta2, step_f);
		inv_b1 = (c1 > 1e-7f) ? (1.0f / c1) : 1.0f;
		inv_b2 = (c2 > 1e-7f) ? (1.0f / c2) : 1.0f;
	}
	float clip_scale = 1.0f;
	if (device_grad_norm_sq != nullptr && max_grad_norm > 0.0f)
	{
		float g_norm = sqrtf(fmaxf(0.0f, *device_grad_norm_sq));
		if (isfinite(g_norm) && g_norm > max_grad_norm)
		{
			clip_scale = max_grad_norm / (g_norm + 1e-6f);
		}
	}

	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	const float one_minus_b1 = 1.0f - beta1;
	const float one_minus_b2 = 1.0f - beta2;
	float g_sq = 0.0f;

	for (size_t idx = start_element + blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
	     idx < total_elements;
	     idx += stride)
	{
		float g = grad_W[idx];
		if (!isfinite(g))
			g = 0.0f;
		g_sq += g * g;
		g *= clip_scale;

		float m = beta1 * W_m[idx] + one_minus_b1 * g;
		float v = beta2 * W_v[idx] + one_minus_b2 * g * g;
		W_m[idx] = m;
		W_v[idx] = v;

		float m_hat = m * inv_b1;
		float v_hat = v * inv_b2;

		float current_w = W_master[idx];
		float update = m_hat / (sqrtf(v_hat) + eps);
		float w_val = current_w - active_lr * (update + weight_decay * current_w);

		if (isfinite(w_val))
		{
			W_master[idx] = w_val;
			W[idx] = __float2bfloat16(w_val);
		}
	}
	sum_gradient_squares(g_sq, telemetry_grad_sq);
}

// Grid-stride weight-decay SGD (lr / sqrt(in_dim)) for FP32 master + BF16 mirror with optional norm clip.
//   W_master, W         -> FP32 master weights & BF16 mirror
//   grad_W              -> FP32 gradient tensor
//   total_elements      -> exclusive upper element bound
//   in_dim              -> fan-in width for rsqrt(in_dim) LR scaling
//   learning_rate       -> host fallback LR
//   weight_decay        -> weight decay factor
//   start_element       -> first element index (default 0; emb_dim skips PAD row 0)
//   telemetry_grad_sq   -> optional FP32 ||g||^2 telemetry slot
//   device_rate         -> optional GPU LR override for CUDA graph replay
//   device_grad_norm_sq -> optional global ||g||^2 used when max_grad_norm > 0
//   max_grad_norm       -> clip threshold (disabled when <= 0)
__global__ static void fused_matrix_sgd_kernel(
    float* __restrict__ W_master,
    __nv_bfloat16* __restrict__ W,
    const float* __restrict__ grad_W,
    size_t total_elements,
    size_t in_dim,
    float learning_rate,
    float weight_decay,
    size_t start_element = 0,
    float* __restrict__ telemetry_grad_sq = nullptr,
    const float* __restrict__ device_rate = nullptr,
    const float* __restrict__ device_grad_norm_sq = nullptr,
    float max_grad_norm = 0.0f)
{
	float active_lr =
	    (device_rate != nullptr && isfinite(*device_rate)) ? *device_rate : learning_rate;
	float clip_scale = 1.0f;
	if (device_grad_norm_sq != nullptr && max_grad_norm > 0.0f)
	{
		float g_norm = sqrtf(fmaxf(0.0f, *device_grad_norm_sq));
		if (isfinite(g_norm) && g_norm > max_grad_norm)
		{
			clip_scale = max_grad_norm / (g_norm + 1e-6f);
		}
	}

	const size_t stride = static_cast<size_t>(gridDim.x) * blockDim.x;
	const float eff_lr = active_lr * rsqrtf(static_cast<float>(in_dim > 0 ? in_dim : 1));
	float g_sq = 0.0f;

	for (size_t idx = start_element + blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
	     idx < total_elements;
	     idx += stride)
	{
		float g = grad_W[idx];
		if (!isfinite(g))
			g = 0.0f;
		g_sq += g * g;
		g *= clip_scale;

		float current_w = W_master[idx];
		float w_val = current_w - eff_lr * (g + weight_decay * current_w);
		if (isfinite(w_val))
		{
			W_master[idx] = w_val;
			W[idx] = __float2bfloat16(w_val);
		}
	}
	sum_gradient_squares(g_sq, telemetry_grad_sq);
}

// Launch fused_matrix_adamw_kernel or fused_matrix_sgd_kernel on embeddings (skips PAD row 0).
//   gpu_embeddings      -> table master/BF16 & AdamW state owner
//   d_grad_E            -> FP32 embedding gradient buffer [vocabulary_size, emb_dim]
//   vocabulary_size, emb_dim   -> active vocabulary & embedding dims
//   learning_rate       -> host fallback LR
//   step_count          -> optimizer step for bias correction
//   use_adamw           -> true for AdamW (if d_m/d_v exist), false for SGD
//   telemetry_grad_sq   -> optional FP32 ||g||^2 telemetry slot
//   stream              -> CUDA launch stream
//   device_step         -> optional GPU step override
//   device_rate         -> optional GPU LR override
//   device_grad_norm_sq -> optional global ||g||^2 for clipping
//   max_grad_norm       -> clip threshold (default 0.0f)
static bool apply_embedding_optimizer(GpuEmbeddings* gpu_embeddings,
                                      const float* d_grad_E,
                                      size_t vocabulary_size,
                                      size_t emb_dim,
                                      float learning_rate,
                                      uint64_t step_count,
                                      bool use_adamw,
                                      float* telemetry_grad_sq,
                                      cudaStream_t stream,
                                      const uint64_t* device_step = nullptr,
                                      const float* device_rate = nullptr,
                                      const float* device_grad_norm_sq = nullptr,
                                      float max_grad_norm = 0.0f)
{
	if (!gpu_embeddings || !d_grad_E || vocabulary_size <= 1 || emb_dim == 0)
		return true;

	size_t grad_e_elements = vocabulary_size * emb_dim;
	size_t active_elements = grad_e_elements - emb_dim;
	constexpr int e_threads = 256;
	int e_blocks =
	    static_cast<int>(std::min<size_t>((active_elements + e_threads - 1) / e_threads, 2048U));
	constexpr float e_beta1 = 0.9f;
	constexpr float e_beta2 = 0.95f;
	constexpr float e_eps = 1e-8f;
	constexpr float e_weight_decay = 0.01f;

	if (use_adamw && gpu_embeddings->d_m && gpu_embeddings->d_v)
	{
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
		    telemetry_grad_sq,
		    device_step,
		    device_rate,
		    device_grad_norm_sq,
		    max_grad_norm);
	}
	else
	{
		fused_matrix_sgd_kernel<<<e_blocks, e_threads, 0, stream>>>(
		    static_cast<float*>(gpu_embeddings->d_table_master),
		    static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
		    d_grad_E,
		    grad_e_elements,
		    emb_dim,
		    learning_rate,
		    e_weight_decay,
		    emb_dim /* skip PAD row 0 */,
		    telemetry_grad_sq,
		    device_rate,
		    device_grad_norm_sq,
		    max_grad_norm);
	}
	return CUDA_CHECK(cudaGetLastError());
}

// Scatter d_dx into embedding grads (AdamW/accum path) or directly into table_master+BF16 mirror.
// Callers: training.cpp, cuda_graph_capture.cu, test_forward_backward.cu.
//   gpu_portion     -> owns d_token_ids[buf], stream[buf], compute_done[buf]
//   gpu_embeddings  -> embedding table master/BF16 & final_scale owner
//   d_dx            -> FP32 input grads [num_tokens, embedding_dim]
//   num_tokens      -> sequence token count
//   embedding_dim   -> embedding width
//   learning_rate   -> optimizer LR
//   buffer_index    -> double-buffer slot (0 or 1)
//   stream          -> optional CUDA stream override (defaults to portion stream)
//   gpu_activations -> owns d_grad_table, d_loss, graph overrides, loss_event
//   gpu_weights     -> needed for step_count when applying immediate AdamW
//   apply_adamw     -> use AdamW update when !accumulate_only
//   accumulate_only -> defer optimizer update to apply_global_adamw
//   gradient_scale  -> scatter-add grad multiplier
extern "C" CUDA_API bool backward_scatter_embeddings(const GpuPortion* gpu_portion,
                                                     GpuEmbeddings* gpu_embeddings,
                                                     const void* d_dx,
                                                     size_t num_tokens,
                                                     size_t embedding_dim,
                                                     float learning_rate,
                                                     int buffer_index,
                                                     void* stream,
                                                     GpuActivations* gpu_activations,
                                                     const GpuWeights* gpu_weights,
                                                     bool apply_adamw,
                                                     bool accumulate_only,
                                                     float gradient_scale)
{
	if (!gpu_portion || !gpu_embeddings || !gpu_embeddings->d_table ||
	    !gpu_embeddings->d_table_master || !d_dx || buffer_index < 0 || buffer_index >= 2 ||
	    !gpu_portion->d_token_ids[buffer_index] || num_tokens == 0 || embedding_dim == 0)
	{
		return false;
	}

	cudaStream_t s = stream ? static_cast<cudaStream_t>(stream)
	                        : static_cast<cudaStream_t>(gpu_portion->stream[buffer_index]);
	size_t input_dim = num_tokens * embedding_dim;
	int threads = 256;
	int blocks = static_cast<int>((input_dim + threads - 1) / threads);

	if ((apply_adamw || accumulate_only) && gpu_activations && gpu_activations->d_grad_table)
	{
		size_t vocabulary_size = (gpu_embeddings->active_vocab_size > 0)
		                      ? gpu_embeddings->active_vocab_size
		                      : gpu_embeddings->vocab_size;
		size_t needed_elems = vocabulary_size * embedding_dim;
		if (gpu_activations->grad_table_capacity >= needed_elems)
		{
			scatter_gradient_kernel<<<blocks, threads, 0, s>>>(
			    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			    static_cast<float*>(gpu_activations->d_grad_table),
			    static_cast<const float*>(d_dx),
			    num_tokens,
			    embedding_dim,
			    vocabulary_size,
			    gradient_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
				return false;

			if (!accumulate_only && apply_adamw && gpu_weights)
			{
				float* grad_sq_slot =
				    gpu_activations->d_loss
				        ? (static_cast<float*>(gpu_activations->d_loss) + telemetry_gradient_square)
				        : nullptr;
				const uint64_t* dev_step =
				    static_cast<const uint64_t*>(gpu_activations->active_step_counter);
				const float* dev_rate =
				    static_cast<const float*>(gpu_activations->active_learning_rate);
				if (!apply_embedding_optimizer(
				        gpu_embeddings,
				        static_cast<const float*>(gpu_activations->d_grad_table),
				        vocabulary_size,
				        embedding_dim,
				        learning_rate,
				        gpu_weights->step_count,
				        true,
				        grad_sq_slot,
				        s,
				        dev_step,
				        dev_rate))
				{
					return false;
				}
				if (gpu_embeddings->final_scale && gpu_embeddings->final_scale_master &&
				    gpu_embeddings->final_moment_first && gpu_embeddings->final_moment_second &&
				    gpu_embeddings->final_scale_gradient)
				{
					float inv_b1 = 1.0f;
					float inv_b2 = 1.0f;
					compute_bias_scales(gpu_weights->step_count, 0.9f, 0.95f, inv_b1, inv_b2);
					int scale_blocks = static_cast<int>((embedding_dim + 255U) / 256U);
					fused_matrix_adamw_kernel<<<scale_blocks, 256, 0, s>>>(
					    static_cast<float*>(gpu_embeddings->final_scale_master),
					    static_cast<__nv_bfloat16*>(gpu_embeddings->final_scale),
					    static_cast<float*>(gpu_embeddings->final_moment_first),
					    static_cast<float*>(gpu_embeddings->final_moment_second),
					    static_cast<const float*>(gpu_embeddings->final_scale_gradient),
					    embedding_dim,
					    learning_rate,
					    inv_b1,
					    inv_b2,
					    0.9f,
					    0.95f,
					    1e-8f,
					    0.0f /* zero weight decay on RMSNorm scale */,
					    0,
					    grad_sq_slot,
					    dev_step,
					    dev_rate);
					if (!CUDA_CHECK(cudaGetLastError()))
					{
						return false;
					}
				}
			}
			if (!record_loss_event(gpu_activations, s))
			{
				return false;
			}
			if (!is_stream_capturing(s) && gpu_portion->compute_done[buffer_index])
			{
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
	    static_cast<float*>(gpu_embeddings->d_table_master),
	    static_cast<const float*>(d_dx),
	    num_tokens,
	    embedding_dim,
	    gpu_embeddings->vocab_size,
	    learning_rate,
	    update_table);

	sync_embeddings_kernel<<<blocks, threads, 0, s>>>(
	    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
	    static_cast<float*>(gpu_embeddings->d_table_master),
	    static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
	    num_tokens,
	    embedding_dim,
	    gpu_embeddings->vocab_size);

	if (!CUDA_CHECK(cudaGetLastError()))
	{
		return false;
	}
	if (!record_loss_event(gpu_activations, s))
	{
		return false;
	}
	if (!is_stream_capturing(s) && gpu_portion->compute_done[buffer_index])
	{
		const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
		return CUDA_CHECK(
		    cudaEventRecord(static_cast<cudaEvent_t>(gpu_portion->compute_done[buffer_index]), s));
	}
	return true;
}

// Allocate/grow zero-initialized FP32 gradient buffer if capacity < elements.
//   slot     -> device buffer pointer slot (in/out)
//   capacity -> current element capacity (in/out)
//   elements -> required FP32 element count
//   stream   -> CUDA stream for async memset
static bool ensure_gradient_slot(void** slot,
                                 size_t* capacity,
                                 size_t elements,
                                 cudaStream_t stream)
{
	if (!slot || !capacity || elements == 0 || elements > (SIZE_MAX / sizeof(float)))
	{
		return false;
	}
	if (*slot != nullptr && *capacity >= elements)
	{
		return true;
	}
	if (*slot != nullptr)
	{
		cudaFree(*slot);
		*slot = nullptr;
		*capacity = 0;
	}
	if (!CUDA_CHECK(cudaMalloc(slot, elements * sizeof(float))))
	{
		return false;
	}
	if (!CUDA_CHECK(cudaMemsetAsync(*slot, 0, elements * sizeof(float), stream)))
	{
		cudaFree(*slot);
		*slot = nullptr;
		return false;
	}
	*capacity = elements;
	return true;
}

// Backward pass for tied transformer readout (tiled FP32 CE + RMSNorm) or linear layer (CE/MSE + W/b update).
// Callers: training.cpp, cuda_graph_capture.cu, test_forward_backward.cu, test_loss.cu, test_cuda_transfer.cpp.
//   gpu_portion            -> owns context, target, token_ids, d_dx, stream, compute_done
//   gpu_embeddings         -> tied embedding table & final_scale owner (nullable for linear)
//   gpu_weights            -> readout mode when d_query_weights != null && input_dim > output_dim
//   gpu_activations        -> owns d_output, d_probs, d_dz, d_loss, d_inv_rms, tile scratch
//   input_dim, output_dim  -> flattened input & output dims
//   learning_rate          -> optimizer LR
//   buffer_index           -> double-buffer slot (0 or 1)
//   use_adamw              -> true for AdamW, false for SGD
//   scatter_embeddings     -> scatter d_dx into embeddings in non-transformer mode
//   defer_embedding_update -> skip embedding optimizer & compute_done (caller finishes after layers)
//   accumulate_existing    -> add into d_grad_table/final_scale_gradient instead of overwriting
//   gradient_scale         -> grad accumulation multiplier
extern "C" CUDA_API bool backward_pass_with_embeddings(const GpuPortion* gpu_portion,
                                                       GpuEmbeddings* gpu_embeddings,
                                                       GpuWeights* gpu_weights,
                                                       const GpuActivations* gpu_activations,
                                                       size_t input_dim,
                                                       size_t output_dim,
                                                       float learning_rate,
                                                       int buffer_index,
                                                       bool use_adamw,
                                                       bool scatter_embeddings,
                                                       bool defer_embedding_update,
                                                       bool accumulate_existing,
                                                       float gradient_scale)
{
	// Safe Guard
	if (!gpu_portion || !gpu_weights || !gpu_activations || buffer_index < 0 || buffer_index >= 2 ||
	    !gpu_portion->d_context_window[buffer_index] || !gpu_portion->d_target[buffer_index] ||
	    !gpu_activations->d_output || !gpu_activations->d_loss || input_dim == 0 || output_dim == 0)
	{
		return false;
	}

	bool is_transformer_readout =
	    (gpu_weights->d_query_weights != nullptr && input_dim > output_dim);
	if (!is_transformer_readout && (!gpu_weights->d_weights || !gpu_weights->d_bias ||
	                                !gpu_weights->d_weights_master || !gpu_weights->d_bias_master))
	{
		return false;
	}

	cudaStream_t stream = (cudaStream_t)gpu_portion->stream[buffer_index];
	if (!accumulate_existing && !defer_embedding_update)
	{
		gpu_weights->step_count += 1;
	}

	// Lazy allocation of AdamW weight & bias momentum & variance buffers if requested
	if (!is_transformer_readout && use_adamw &&
	    (!gpu_weights->d_bias_m || !gpu_weights->d_bias_v || !gpu_weights->d_weights_m ||
	     !gpu_weights->d_weights_v))
	{
		size_t b_elems = output_dim;
		if (!gpu_weights->d_bias_m)
			gpu_weights->d_bias_m = allocate_vram(b_elems * sizeof(float), stream);
		if (!gpu_weights->d_bias_v)
			gpu_weights->d_bias_v = allocate_vram(b_elems * sizeof(float), stream);
		if (gpu_weights->d_bias_m && gpu_weights->d_bias_v)
		{
			cudaMemsetAsync(gpu_weights->d_bias_m, 0, b_elems * sizeof(float), stream);
			cudaMemsetAsync(gpu_weights->d_bias_v, 0, b_elems * sizeof(float), stream);
			gpu_weights->bias_elements = b_elems;
		}

		size_t w_elems = input_dim * output_dim;
		if (!gpu_weights->d_weights_m)
			gpu_weights->d_weights_m = allocate_vram(w_elems * sizeof(float), stream);
		if (!gpu_weights->d_weights_v)
			gpu_weights->d_weights_v = allocate_vram(w_elems * sizeof(float), stream);
		if (gpu_weights->d_weights_m && gpu_weights->d_weights_v)
		{
			cudaMemsetAsync(gpu_weights->d_weights_m, 0, w_elems * sizeof(float), stream);
			cudaMemsetAsync(gpu_weights->d_weights_v, 0, w_elems * sizeof(float), stream);
			gpu_weights->weight_elements = w_elems;
		}
	}

	// Milestone 3: Lazy allocation of dz gradient buffer
	GpuActivations* non_const_act = const_cast<GpuActivations*>(gpu_activations);
	if (!non_const_act->d_dz)
	{
		non_const_act->d_dz = allocate_vram(output_dim * sizeof(float), stream);
		if (!non_const_act->d_dz)
			return false;
	}

	bool is_token_training = gpu_portion->token_ids_active[buffer_index];
	size_t vocabulary_size =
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

	if (is_transformer_readout && is_token_training && emb_tbl != nullptr)
	{
		measure_output_telemetry_kernel<<<1, 256, 0, stream>>>(
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
		    static_cast<float*>(non_const_act->d_loss),
		    output_dim);
		if (!CUDA_CHECK(cudaGetLastError()))
			return false;

		size_t sequence_length =
		    gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);

		if (!non_const_gpu->d_dx[buffer_index])
		{
			non_const_gpu->d_dx[buffer_index] = allocate_vram(input_dim * sizeof(float), stream);
			if (!non_const_gpu->d_dx[buffer_index])
				return false;
		}
		if (!non_const_act->d_pred_id)
		{
			non_const_act->d_pred_id = allocate_vram(sizeof(uint32_t), stream);
			if (!non_const_act->d_pred_id)
				return false;
		}

		// Tiled FP32 logits + BF16 dz workspace: avoids 311+ MB full [S x V] allocation & BF16 softmax drift
		constexpr size_t logit_tile_rows = 128U;
		constexpr float ce_loss_scale = 1024.0f;
		const size_t tile_rows = std::min(sequence_length, logit_tile_rows);
		const size_t float_tile_bytes =
		    ((tile_rows * vocabulary_size * sizeof(float)) + 255U) & ~static_cast<size_t>(255U);
		const size_t bf16_tile_bytes =
		    ((tile_rows * vocabulary_size * sizeof(__nv_bfloat16)) + 255U) & ~static_cast<size_t>(255U);
		const size_t tile_total_bytes = float_tile_bytes + bf16_tile_bytes;

		if (!ensure_device_buffer(&non_const_act->d_seq_logits,
		                          &non_const_act->logits_capacity,
		                          tile_total_bytes,
		                          1U,
		                          stream))
		{
			return false;
		}
		float* d_tile_logits_f32 = static_cast<float*>(non_const_act->d_seq_logits);
		__nv_bfloat16* d_tile_dz_bf16 = reinterpret_cast<__nv_bfloat16*>(
		    static_cast<uint8_t*>(non_const_act->d_seq_logits) + float_tile_bytes);

		const size_t dh_tile_elements = tile_rows * emb_dim;
		if (!ensure_device_buffer(&non_const_act->d_dh_bf16,
		                          &non_const_act->dh_capacity,
		                          dh_tile_elements,
		                          sizeof(__nv_bfloat16),
		                          stream))
		{
			return false;
		}

		if (has_embeddings && vocabulary_size > 1)
		{
			size_t grad_e_elements = vocabulary_size * emb_dim;
			if (!ensure_device_buffer(&non_const_act->d_grad_table,
			                          &non_const_act->grad_table_capacity,
			                          grad_e_elements,
			                          sizeof(float),
			                          stream))
			{
				return false;
			}
		}

		const __nv_bfloat16* ctx_base =
		    static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]);
		float* dx_base = static_cast<float*>(non_const_gpu->d_dx[buffer_index]);

		for (size_t s0 = 0; s0 < sequence_length; s0 += logit_tile_rows)
		{
			const size_t chunk_s = std::min(logit_tile_rows, sequence_length - s0);
			const __nv_bfloat16* x_tile = ctx_base + s0 * emb_dim;

			if (!multiply_transpose_right(x_tile,
			                              emb_tbl,
			                              d_tile_logits_f32,
			                              static_cast<int>(chunk_s),
			                              static_cast<int>(vocabulary_size),
			                              static_cast<int>(emb_dim),
			                              stream))
			{
				return false;
			}

			compute_ce_tile_kernel<<<static_cast<int>(chunk_s), 1024, 0, stream>>>(
			    d_tile_logits_f32,
			    d_tile_dz_bf16,
			    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			    static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
			    static_cast<float*>(non_const_act->d_loss),
			    static_cast<uint32_t*>(non_const_act->d_pred_id),
			    s0,
			    chunk_s,
			    sequence_length,
			    vocabulary_size,
			    inv_temp,
			    ce_loss_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}

			if (!batched_gemm_multiply(d_tile_dz_bf16,
			                           emb_tbl,
			                           non_const_act->d_dh_bf16,
			                           static_cast<int>(chunk_s),
			                           static_cast<int>(emb_dim),
			                           static_cast<int>(vocabulary_size),
			                           false,
			                           false,
			                           stream))
			{
				return false;
			}

			const size_t chunk_elems = chunk_s * emb_dim;
			const int dx_threads = 256;
			const int dx_blocks = static_cast<int>((chunk_elems + dx_threads - 1) / dx_threads);
			scale_dh_to_dx_kernel<<<dx_blocks, dx_threads, 0, stream>>>(
			    static_cast<const __nv_bfloat16*>(non_const_act->d_dh_bf16),
			    dx_base + s0 * emb_dim,
			    chunk_elems,
			    1.0f / ce_loss_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}

			if (has_embeddings && vocabulary_size > 1)
			{
				const float tile_beta = (s0 == 0 && !accumulate_existing) ? 0.0f : 1.0f;
				const float tile_alpha = gradient_scale / ce_loss_scale;
				if (!accumulate_transpose_left(d_tile_dz_bf16,
				                               x_tile,
				                               static_cast<float*>(non_const_act->d_grad_table),
				                               static_cast<int>(vocabulary_size),
				                               static_cast<int>(emb_dim),
				                               static_cast<int>(chunk_s),
				                               tile_alpha,
				                               tile_beta,
				                               stream))
				{
					return false;
				}
			}
		}

		// Backpropagate through readout RMSNorm (and learnable final_scale gamma)
		if (gpu_activations->d_inv_rms)
		{
			float* final_scale_grad = nullptr;
			if (gpu_embeddings && gpu_embeddings->final_scale)
			{
				if (!ensure_gradient_slot(&gpu_embeddings->final_scale_gradient,
				                          &gpu_embeddings->final_scale_gradient_capacity,
				                          emb_dim,
				                          stream))
				{
					return false;
				}
				final_scale_grad = static_cast<float*>(gpu_embeddings->final_scale_gradient);
				if (!accumulate_existing)
				{
					if (!CUDA_CHECK(
					        cudaMemsetAsync(final_scale_grad, 0, emb_dim * sizeof(float), stream)))
					{
						return false;
					}
				}
			}

			int norm_threads =
			    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, emb_dim)));
			rms_backward_kernel<<<static_cast<int>(sequence_length), norm_threads, 0, stream>>>(
			    ctx_base,
			    static_cast<const float*>(gpu_activations->d_inv_rms),
			    dx_base,
			    sequence_length,
			    emb_dim,
			    gpu_embeddings ? static_cast<const __nv_bfloat16*>(gpu_embeddings->final_scale)
			                   : nullptr,
			    final_scale_grad,
			    gradient_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}
		}

		if (has_embeddings && vocabulary_size > 1 && !defer_embedding_update)
		{
			float* grad_sq_slot =
			    non_const_act->d_loss
			        ? (static_cast<float*>(non_const_act->d_loss) + telemetry_gradient_square)
			        : nullptr;
			const uint64_t* dev_step =
			    static_cast<const uint64_t*>(non_const_act->active_step_counter);
			const float* dev_rate = static_cast<const float*>(non_const_act->active_learning_rate);
			if (!apply_embedding_optimizer(gpu_embeddings,
			                               static_cast<const float*>(non_const_act->d_grad_table),
			                               vocabulary_size,
			                               emb_dim,
			                               learning_rate,
			                               gpu_weights->step_count,
			                               use_adamw,
			                               grad_sq_slot,
			                               stream,
			                               dev_step,
			                               dev_rate))
			{
				return false;
			}
			if (gpu_embeddings->final_scale && gpu_embeddings->final_scale_master &&
			    gpu_embeddings->final_moment_first && gpu_embeddings->final_moment_second &&
			    gpu_embeddings->final_scale_gradient)
			{
				float inv_b1 = 1.0f;
				float inv_b2 = 1.0f;
				compute_bias_scales(gpu_weights->step_count, 0.9f, 0.95f, inv_b1, inv_b2);
				int scale_blocks = static_cast<int>((emb_dim + 255U) / 256U);
				fused_matrix_adamw_kernel<<<scale_blocks, 256, 0, stream>>>(
				    static_cast<float*>(gpu_embeddings->final_scale_master),
				    static_cast<__nv_bfloat16*>(gpu_embeddings->final_scale),
				    static_cast<float*>(gpu_embeddings->final_moment_first),
				    static_cast<float*>(gpu_embeddings->final_moment_second),
				    static_cast<const float*>(gpu_embeddings->final_scale_gradient),
				    emb_dim,
				    learning_rate,
				    inv_b1,
				    inv_b2,
				    0.9f,
				    0.95f,
				    1e-8f,
				    0.0f,
				    0,
				    grad_sq_slot,
				    dev_step,
				    dev_rate);
				if (!CUDA_CHECK(cudaGetLastError()))
				{
					return false;
				}
			}
		}

		size_t final_token_offset = (sequence_length > 0 ? sequence_length - 1 : 0) * emb_dim;
		if (!CUDA_CHECK(cudaMemcpyAsync(non_const_act->d_dz,
		                                dx_base + final_token_offset,
		                                output_dim * sizeof(float),
		                                cudaMemcpyDeviceToDevice,
		                                stream)))
		{
			return false;
		}
	}
	else
	{
		int dz_threads = 256;
		int dz_blocks = static_cast<int>((output_dim + dz_threads - 1) / dz_threads);
		compute_loss_and_dz_kernel<<<dz_blocks, dz_threads, 0, stream>>>(
		    static_cast<const float*>(gpu_activations->d_probs),
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
		    static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
		    emb_tbl,
		    static_cast<float*>(non_const_act->d_dz),
		    static_cast<float*>(non_const_act->d_loss),
		    output_dim,
		    vocabulary_size,
		    emb_dim,
		    is_token_training,
		    inv_temp);

		if (!CUDA_CHECK(cudaGetLastError()))
			return false;

		if (is_transformer_readout)
		{
			if (!non_const_gpu->d_dx[buffer_index])
			{
				non_const_gpu->d_dx[buffer_index] =
				    allocate_vram(input_dim * sizeof(float), stream);
				if (!non_const_gpu->d_dx[buffer_index])
					return false;
			}
			size_t final_token_offset = input_dim - output_dim;
			cudaMemsetAsync(
			    non_const_gpu->d_dx[buffer_index], 0, input_dim * sizeof(float), stream);
			cudaMemcpyAsync(
			    static_cast<float*>(non_const_gpu->d_dx[buffer_index]) + final_token_offset,
			    non_const_act->d_dz,
			    output_dim * sizeof(float),
			    cudaMemcpyDeviceToDevice,
			    stream);
		}
		else if (has_embeddings || non_const_gpu->d_dx[buffer_index])
		{
			if (!non_const_gpu->d_dx[buffer_index])
			{
				non_const_gpu->d_dx[buffer_index] =
				    allocate_vram(input_dim * sizeof(float), stream);
				if (!non_const_gpu->d_dx[buffer_index])
					return false;
			}
			int dx_threads = 256;
			int dx_blocks = static_cast<int>((input_dim + dx_threads - 1) / dx_threads);
			compute_input_kernel<<<dx_blocks, dx_threads, 0, stream>>>(
			    static_cast<const float*>(gpu_weights->d_weights_master),
			    static_cast<const float*>(non_const_act->d_dz),
			    static_cast<float*>(non_const_gpu->d_dx[buffer_index]),
			    input_dim,
			    output_dim);

			if (gpu_embeddings && gpu_embeddings->d_table)
			{
				size_t emb_dim_sz = gpu_embeddings->embedding_dim > 0
				                        ? gpu_embeddings->embedding_dim
				                        : AXIOM_TOKEN_DIM;
				size_t num_tok = gpu_portion->token_count > 0 ? gpu_portion->token_count
				                                              : (input_dim / emb_dim_sz);
				int norm_threads =
				    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, emb_dim_sz)));
				rms_backward_kernel<<<static_cast<int>(num_tok), norm_threads, 0, stream>>>(
				    static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
				    static_cast<const float*>(gpu_activations->d_inv_rms),
				    static_cast<float*>(non_const_gpu->d_dx[buffer_index]),
				    num_tok,
				    emb_dim_sz,
				    static_cast<const __nv_bfloat16*>(gpu_embeddings->final_scale));
			}
			if (!CUDA_CHECK(cudaGetLastError()))
				return false;
		}
	}

	// Phase 4: Fused AdamW weight and bias update
	if (!is_transformer_readout && output_dim > 0 && input_dim > 0)
	{
		Grid grid(input_dim * output_dim);

		if (use_adamw && gpu_weights->d_bias_m && gpu_weights->d_bias_v)
		{
			constexpr float beta1 = 0.9f;
			constexpr float beta2 = 0.95f;
			constexpr float eps = 1e-8f;
			constexpr float weight_decay = 1e-5f;
			float inverse_bias_one = 1.0f;
			float inverse_bias_two = 1.0f;
			compute_bias_scales(
			    gpu_weights->step_count, beta1, beta2, inverse_bias_one, inverse_bias_two);

			backward_pass_adamw_kernel<<<grid.block, grid.thread, grid.index, stream>>>(
			    static_cast<float*>(gpu_weights->d_weights_master),
			    static_cast<__nv_bfloat16*>(gpu_weights->d_weights),
			    static_cast<float*>(gpu_weights->d_weights_m),
			    static_cast<float*>(gpu_weights->d_weights_v),
			    static_cast<float*>(gpu_weights->d_bias_master),
			    static_cast<__nv_bfloat16*>(gpu_weights->d_bias),
			    static_cast<float*>(gpu_weights->d_bias_m),
			    static_cast<float*>(gpu_weights->d_bias_v),
			    static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
			    static_cast<const float*>(non_const_act->d_dz),
			    input_dim,
			    output_dim,
			    learning_rate,
			    inverse_bias_one,
			    inverse_bias_two,
			    beta1,
			    beta2,
			    eps,
			    weight_decay,
			    static_cast<const uint64_t*>(non_const_act->active_step_counter),
			    static_cast<const float*>(non_const_act->active_learning_rate));
		}
		else
		{
			backward_pass_kernel<<<grid.block, grid.thread, grid.index, stream>>>(
			    static_cast<float*>(gpu_weights->d_weights_master),
			    static_cast<__nv_bfloat16*>(gpu_weights->d_weights),
			    static_cast<float*>(gpu_weights->d_bias_master),
			    static_cast<__nv_bfloat16*>(gpu_weights->d_bias),
			    static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
			    static_cast<const float*>(non_const_act->d_dz),
			    input_dim,
			    output_dim,
			    learning_rate);
		}

		if (!CUDA_CHECK(cudaGetLastError()))
			return false;
	}

	// Phase 5: Output Head & Backward Scatter Kernel for learnable embedding matrix
	if (has_embeddings)
	{
		if (!is_transformer_readout && is_token_training && gpu_activations->d_probs &&
		    emb_dim == output_dim && vocabulary_size > 0)
		{
			int head_threads = 256;
			int head_blocks = static_cast<int>(vocabulary_size);
			update_head_kernel<<<head_blocks, head_threads, 0, stream>>>(
			    static_cast<const float*>(gpu_activations->d_probs),
			    static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
			    static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
			    static_cast<float*>(gpu_embeddings->d_table_master),
			    static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
			    vocabulary_size,
			    emb_dim,
			    learning_rate,
			    1.0f);
		}

		if (scatter_embeddings && !is_transformer_readout)
		{
			size_t num_tok =
			    gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);
			int threads = 256;
			int blocks = static_cast<int>((input_dim + threads - 1) / threads);
			bool update_table = true;

			backward_scatter_embeddings_kernel<<<blocks, threads, 0, stream>>>(
			    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			    static_cast<float*>(gpu_embeddings->d_table_master),
			    static_cast<const float*>(non_const_gpu->d_dx[buffer_index]),
			    num_tok,
			    emb_dim,
			    gpu_embeddings->vocab_size,
			    learning_rate,
			    update_table);

			sync_embeddings_kernel<<<blocks, threads, 0, stream>>>(
			    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
			    static_cast<float*>(gpu_embeddings->d_table_master),
			    static_cast<__nv_bfloat16*>(gpu_embeddings->d_table),
			    num_tok,
			    emb_dim,
			    gpu_embeddings->vocab_size);

			if (!CUDA_CHECK(cudaGetLastError()))
				return false;
		}
	}

	if (!record_loss_event(non_const_act, stream))
	{
		return false;
	}

	// Releases the next step's forward pass (deferred to backward_scatter_embeddings in transformer mode)
	if (!defer_embedding_update && !is_stream_capturing(stream) &&
	    gpu_portion->compute_done[buffer_index])
	{
		const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
		return CUDA_CHECK(
		    cudaEventRecord((cudaEvent_t)gpu_portion->compute_done[buffer_index], stream));
	}
	return true;
}

// Backward pass wrapper for non-embedding linear layer (calls backward_pass_with_embeddings with SGD).
// Callers: training.cpp, test_forward_backward.cu, test_cuda_transfer.cpp.
//   gpu_portion           -> owns context, target, stream, compute_done
//   gpu_weights           -> linear master/BF16 weights & bias
//   gpu_activations       -> owns d_output, d_loss, d_dz
//   input_dim, output_dim -> layer input & output widths
//   learning_rate         -> SGD step size
//   buffer_index          -> double-buffer slot (0 or 1)
extern "C" CUDA_API bool backward_pass(const GpuPortion* gpu_portion,
                                       GpuWeights* gpu_weights,
                                       const GpuActivations* gpu_activations,
                                       size_t input_dim,
                                       size_t output_dim,
                                       float learning_rate,
                                       int buffer_index)
{
	return backward_pass_with_embeddings(gpu_portion,
	                                     nullptr,
	                                     gpu_weights,
	                                     gpu_activations,
	                                     input_dim,
	                                     output_dim,
	                                     learning_rate,
	                                     buffer_index,
	                                     false,
	                                     true,
	                                     false,
	                                     false,
	                                     1.0f);
}

// Compute mean sequence CE loss via tiled FP32 logits (no backward update); writes *out_loss on host.
// Callers: training.cpp, test_forward_backward.cu, test_loss.cu.
//   gpu_portion     -> owns context, token_ids, target, stream
//   gpu_embeddings  -> tied embedding table & temperature
//   gpu_activations -> owns reusable d_seq_logits tile buffer
//   sequence_length -> sequence rows S
//   embedding_dim   -> embedding width D
//   buffer_index    -> double-buffer slot (0 or 1)
//   out_loss        -> host output mean CE loss
extern "C" CUDA_API bool evaluate_sequence_loss(const GpuPortion* gpu_portion,
                                                const GpuEmbeddings* gpu_embeddings,
                                                GpuActivations* gpu_activations,
                                                size_t sequence_length,
                                                size_t embedding_dim,
                                                int buffer_index,
                                                double* out_loss)
{
	if (!gpu_portion || !gpu_embeddings || !gpu_activations || !out_loss || buffer_index < 0 ||
	    buffer_index >= 2 || sequence_length == 0 || embedding_dim == 0 ||
	    !gpu_portion->d_context_window[buffer_index] || !gpu_embeddings->d_table)
	{
		return false;
	}

	*out_loss = 0.0;
	cudaStream_t stream = static_cast<cudaStream_t>(gpu_portion->stream[buffer_index]);
	size_t vocabulary_size = (gpu_embeddings->active_vocab_size > 0) ? gpu_embeddings->active_vocab_size
	                                                          : gpu_embeddings->vocab_size;
	if (vocabulary_size == 0)
	{
		return false;
	}

	constexpr size_t logit_tile_rows = 128U;
	const size_t tile_rows = std::min(sequence_length, logit_tile_rows);
	const size_t tile_bytes = tile_rows * vocabulary_size * sizeof(float);
	if (!ensure_device_buffer(&gpu_activations->d_seq_logits,
	                          &gpu_activations->logits_capacity,
	                          tile_bytes,
	                          1U,
	                          stream))
	{
		return false;
	}

	float inv_temp =
	    (gpu_embeddings->temperature > 1e-4f) ? (1.0f / gpu_embeddings->temperature) : 1.0f;

	float* d_accum = static_cast<float*>(allocate_vram(2U * sizeof(float), stream));
	if (!d_accum)
	{
		return false;
	}
	if (!CUDA_CHECK(cudaMemsetAsync(d_accum, 0, 2U * sizeof(float), stream)))
	{
		free_vram(d_accum, stream);
		return false;
	}

	const __nv_bfloat16* ctx_base =
	    static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]);
	float* d_tile_logits_f32 = static_cast<float*>(gpu_activations->d_seq_logits);

	for (size_t s0 = 0; s0 < sequence_length; s0 += logit_tile_rows)
	{
		const size_t chunk_s = std::min(logit_tile_rows, sequence_length - s0);
		if (!multiply_transpose_right(ctx_base + s0 * embedding_dim,
		                              gpu_embeddings->d_table,
		                              d_tile_logits_f32,
		                              static_cast<int>(chunk_s),
		                              static_cast<int>(vocabulary_size),
		                              static_cast<int>(embedding_dim),
		                              stream))
		{
			free_vram(d_accum, stream);
			return false;
		}
		evaluate_ce_tile_kernel<<<static_cast<int>(chunk_s), 1024, 0, stream>>>(
		    d_tile_logits_f32,
		    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		    static_cast<const __nv_bfloat16*>(gpu_portion->d_target[buffer_index]),
		    d_accum,
		    s0,
		    chunk_s,
		    sequence_length,
		    vocabulary_size,
		    inv_temp);
		if (!CUDA_CHECK(cudaGetLastError()))
		{
			free_vram(d_accum, stream);
			return false;
		}
	}

	float h_accum[2] = {0.0f, 0.0f};
	if (!CUDA_CHECK(cudaMemcpyAsync(
	        h_accum, d_accum, 2U * sizeof(float), cudaMemcpyDeviceToHost, stream)) ||
	    !CUDA_CHECK(cudaStreamSynchronize(stream)))
	{
		free_vram(d_accum, stream);
		return false;
	}

	free_vram(d_accum, stream);
	if (h_accum[1] > 0.0f && isfinite(h_accum[0]))
	{
		*out_loss = static_cast<double>(h_accum[0]) / static_cast<double>(h_accum[1]);
	}
	return true;
}

// =============================================================================
// Phase 3: Multi-Head Attention, SwiGLU & Transformer Backward Block
// =============================================================================

// Causal flash-attention backward for dQ (scalar fallback, head_dim <= 64); stores lse and delta per head/row.
//   grad_output     -> BF16 dO [S, D]
//   query, key      -> BF16 Q, K [S, D]
//   value           -> BF16 V [S, D]
//   grad_query      -> FP32 dQ output [S, D]
//   log_sum_exp     -> FP32 lse output [num_heads, S]
//   delta_buffer    -> FP32 softmax delta output [num_heads, S]
//   sequence_length -> sequence rows S
//   embedding_dim   -> model width D
//   head_dim        -> per-head dim (<= 64)
//   scale           -> 1 / sqrt(head_dim)
__global__ static void query_backward_kernel(const __nv_bfloat16* __restrict__ grad_output,
                                                const __nv_bfloat16* __restrict__ query,
                                                const __nv_bfloat16* __restrict__ key,
                                                const __nv_bfloat16* __restrict__ value,
                                                float* __restrict__ grad_query,
                                                float* __restrict__ log_sum_exp,
                                                float* __restrict__ delta_buffer,
                                                size_t sequence_length,
                                                size_t embedding_dim,
                                                size_t head_dim,
                                                float scale)
{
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
	if (q_row < sequence_length)
	{
		const size_t row_base = q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			q0 = __bfloat162float(query[row_base + lane]);
			do0 = __bfloat162float(grad_output[row_base + lane]);
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			q1 = __bfloat162float(query[row_base + lane + 32]);
			do1 = __bfloat162float(grad_output[row_base + lane + 32]);
		}
	}

	const size_t max_q_in_block = (block_q_start + query_tile - 1 < sequence_length)
	                                  ? (block_q_start + query_tile - 1)
	                                  : (sequence_length - 1);

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	float weighted_dp = 0.0f;

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		const size_t tile_len =
		    (kv_start + key_tile <= sequence_length) ? key_tile : (sequence_length - kv_start);
#pragma unroll
		for (size_t step = 0; step < key_tile; step += 4)
		{
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len)
			{
				const size_t base_idx = (kv_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim)
				{
					shared_key[local_row][lane] = key[base_idx + lane];
					shared_value[local_row][lane] = value[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					shared_key[local_row][lane + 32] = key[base_idx + lane + 32];
					shared_value[local_row][lane + 32] = value[base_idx + lane + 32];
				}
			}
		}
		__syncthreads();

		if (q_row < sequence_length)
		{
			const size_t causal_end =
			    (q_row >= kv_start)
			        ? ((q_row - kv_start + 1 < tile_len) ? (q_row - kv_start + 1) : tile_len)
			        : 0;
			for (size_t k_idx = 0; k_idx < causal_end; ++k_idx)
			{
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim)
				{
					dot += q0 * __bfloat162float(shared_key[k_idx][lane]);
					dp += do0 * __bfloat162float(shared_value[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					dot += q1 * __bfloat162float(shared_key[k_idx][lane + 32]);
					dp += do1 * __bfloat162float(shared_value[k_idx][lane + 32]);
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1)
				{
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

	if (q_row < sequence_length && lane == 0)
	{
		log_sum_exp[head_index * sequence_length + q_row] = lse_val;
		delta_buffer[head_index * sequence_length + q_row] = delta_val;
	}

	float dq0 = 0.0f;
	float dq1 = 0.0f;

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		const size_t tile_len =
		    (kv_start + key_tile <= sequence_length) ? key_tile : (sequence_length - kv_start);
#pragma unroll
		for (size_t step = 0; step < key_tile; step += 4)
		{
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len)
			{
				const size_t base_idx = (kv_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim)
				{
					shared_key[local_row][lane] = key[base_idx + lane];
					shared_value[local_row][lane] = value[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					shared_key[local_row][lane + 32] = key[base_idx + lane + 32];
					shared_value[local_row][lane + 32] = value[base_idx + lane + 32];
				}
			}
		}
		__syncthreads();

		if (q_row < sequence_length)
		{
			const size_t causal_end =
			    (q_row >= kv_start)
			        ? ((q_row - kv_start + 1 < tile_len) ? (q_row - kv_start + 1) : tile_len)
			        : 0;
			for (size_t k_idx = 0; k_idx < causal_end; ++k_idx)
			{
				float k0_val = 0.0f;
				float k1_val = 0.0f;
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim)
				{
					k0_val = __bfloat162float(shared_key[k_idx][lane]);
					dot += q0 * k0_val;
					dp += do0 * __bfloat162float(shared_value[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					k1_val = __bfloat162float(shared_key[k_idx][lane + 32]);
					dot += q1 * k1_val;
					dp += do1 * __bfloat162float(shared_value[k_idx][lane + 32]);
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1)
				{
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

	if (q_row < sequence_length)
	{
		float* dq_vec = grad_query + q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			dq_vec[lane] = dq0;
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			dq_vec[lane + 32] = dq1;
		}
	}
}

// Causal flash-attention backward for dK and dV (scalar fallback, head_dim <= 64) using saved lse/delta.
//   grad_output          -> BF16 dO [S, D]
//   query, key           -> BF16 Q, K [S, D]
//   value                -> BF16 V [S, D]
//   log_sum_exp          -> saved FP32 lse [num_heads, S]
//   delta_buffer         -> saved FP32 delta [num_heads, S]
//   grad_key, grad_value -> FP32 dK, dV outputs [S, D]
//   sequence_length      -> sequence rows S
//   embedding_dim        -> model width D
//   head_dim             -> per-head dim (<= 64)
//   scale                -> 1 / sqrt(head_dim)
__global__ static void key_backward_kernel(const __nv_bfloat16* __restrict__ grad_output,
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
                                               float scale)
{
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
	if (kv_row < sequence_length)
	{
		const size_t row_base = kv_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			k0 = __bfloat162float(key[row_base + lane]);
			v0 = __bfloat162float(value[row_base + lane]);
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			k1 = __bfloat162float(key[row_base + lane + 32]);
			v1 = __bfloat162float(value[row_base + lane + 32]);
		}
	}

	float dk0 = 0.0f, dk1 = 0.0f;
	float dv0 = 0.0f, dv1 = 0.0f;

	for (size_t q_start = block_kv_start; q_start < sequence_length; q_start += query_tile)
	{
		const size_t tile_len =
		    (q_start + query_tile <= sequence_length) ? query_tile : (sequence_length - q_start);
#pragma unroll
		for (size_t step = 0; step < query_tile; step += 4)
		{
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len)
			{
				const size_t base_idx = (q_start + local_row) * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim)
				{
					shared_query[local_row][lane] = query[base_idx + lane];
					shared_grad_out[local_row][lane] = grad_output[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					shared_query[local_row][lane + 32] = query[base_idx + lane + 32];
					shared_grad_out[local_row][lane + 32] = grad_output[base_idx + lane + 32];
				}
			}
		}
		if (static_cast<size_t>(threadIdx.x) < tile_len)
		{
			const size_t stat_idx = head_index * sequence_length + q_start + threadIdx.x;
			shared_lse[threadIdx.x] = log_sum_exp[stat_idx];
			shared_delta[threadIdx.x] = delta_buffer[stat_idx];
		}
		__syncthreads();

		if (kv_row < sequence_length)
		{
			const size_t q_begin = (kv_row > q_start) ? (kv_row - q_start) : 0;
			for (size_t q_idx = q_begin; q_idx < tile_len; ++q_idx)
			{
				float q0_val = 0.0f, q1_val = 0.0f;
				float do0_val = 0.0f, do1_val = 0.0f;
				float dot = 0.0f;
				float dp = 0.0f;
				if (static_cast<size_t>(lane) < head_dim)
				{
					q0_val = __bfloat162float(shared_query[q_idx][lane]);
					do0_val = __bfloat162float(shared_grad_out[q_idx][lane]);
					dot += q0_val * k0;
					dp += do0_val * v0;
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					q1_val = __bfloat162float(shared_query[q_idx][lane + 32]);
					do1_val = __bfloat162float(shared_grad_out[q_idx][lane + 32]);
					dot += q1_val * k1;
					dp += do1_val * v1;
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1)
				{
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

	if (kv_row < sequence_length)
	{
		const size_t out_base = kv_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			grad_key[out_base + lane] = dk0;
			grad_value[out_base + lane] = dv0;
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			grad_key[out_base + lane + 32] = dk1;
			grad_value[out_base + lane + 32] = dv1;
		}
	}
}

// Vectorized uint4 copy of a head_dim=64 tile into padded [row_count][72] shared memory (zero-pads OOB rows).
//   source          -> global BF16 Q/K/V/dO tensor [S, D]
//   destination     -> shared tile [row_count][72]
//   row_start       -> starting global sequence row
//   row_count       -> tile row count to load
//   sequence_length -> full sequence length S
//   embedding_dim   -> global row stride D
//   head_offset     -> head column offset (head_index * 64)
__device__ __forceinline__ void load_head_tile(const __nv_bfloat16* __restrict__ source,
                                               __nv_bfloat16 destination[][72],
                                               size_t row_start,
                                               size_t row_count,
                                               size_t sequence_length,
                                               size_t embedding_dim,
                                               size_t head_offset)
{
	const size_t total_chunks = row_count * 8U;
	for (size_t chunk = threadIdx.x; chunk < total_chunks; chunk += blockDim.x)
	{
		const size_t local_row = chunk >> 3;
		const size_t col = (chunk & 7U) << 3;
		const size_t global_row = row_start + local_row;
		uint4 value = make_uint4(0U, 0U, 0U, 0U);
		if (global_row < sequence_length)
		{
			value = *reinterpret_cast<const uint4*>(source + global_row * embedding_dim +
			                                        head_offset + col);
		}
		*reinterpret_cast<uint4*>(&destination[local_row][col]) = value;
	}
}

// WMMA BF16 causal attention backward for dQ (SM80+, head_dim == 64); stores lse and delta per head/row.
//   grad_output     -> BF16 dO [S, D]
//   query, key      -> BF16 Q, K [S, D]
//   value           -> BF16 V [S, D]
//   grad_query      -> FP32 dQ output [S, D]
//   log_sum_exp     -> FP32 lse output [num_heads, S]
//   delta_buffer    -> FP32 softmax delta output [num_heads, S]
//   sequence_length -> sequence rows S
//   embedding_dim   -> model width D
//   scale           -> 1 / sqrt(64)
__global__ static void tensor_query_kernel(const __nv_bfloat16* __restrict__ grad_output,
                                             const __nv_bfloat16* __restrict__ query,
                                             const __nv_bfloat16* __restrict__ key,
                                             const __nv_bfloat16* __restrict__ value,
                                             float* __restrict__ grad_query,
                                             float* __restrict__ log_sum_exp,
                                             float* __restrict__ delta_buffer,
                                             size_t sequence_length,
                                             size_t embedding_dim,
                                             float scale)
{
#if defined(__CUDA_ARCH__) && __CUDA_ARCH__ >= 800
	using namespace nvcuda::wmma;
	constexpr size_t query_tile = 64;
	constexpr size_t key_tile = 32;

	__shared__ __nv_bfloat16 shared_k[key_tile][72];
	__shared__ __nv_bfloat16 shared_v[key_tile][72];
	union WarpScratch
	{
		float scores[16][36];
		__nv_bfloat16 ds[16][40];
	};
	__shared__ union
	{
		__nv_bfloat16 q_init[query_tile][72];
		WarpScratch warps[4];
	} shared_a;
	__shared__ union
	{
		__nv_bfloat16 do_init[query_tile][72];
		float dp[4][16][36];
	} shared_b;

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t warp_row = static_cast<size_t>(warp_id) * 16U;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * 64U;
	const size_t block_q_start = static_cast<size_t>(blockIdx.x) * query_tile;

	load_head_tile(query,
	               shared_a.q_init,
	               block_q_start,
	               query_tile,
	               sequence_length,
	               embedding_dim,
	               head_offset);
	load_head_tile(grad_output,
	               shared_b.do_init,
	               block_q_start,
	               query_tile,
	               sequence_length,
	               embedding_dim,
	               head_offset);
	__syncthreads();

	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> q_frag[4];
	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> do_frag[4];
#pragma unroll
	for (int k_sub = 0; k_sub < 4; ++k_sub)
	{
		load_matrix_sync(q_frag[k_sub], &shared_a.q_init[warp_row][k_sub * 16], 72);
		load_matrix_sync(do_frag[k_sub], &shared_b.do_init[warp_row][k_sub * 16], 72);
	}
	__syncthreads();

	float max_score[16];
	float sum_exp[16];
	float weighted_dp[16];
#pragma unroll
	for (int r = 0; r < 16; ++r)
	{
		max_score[r] = -1e30f;
		sum_exp[r] = 0.0f;
		weighted_dp[r] = 0.0f;
	}

	const size_t max_q_in_block = (block_q_start + query_tile - 1 < sequence_length)
	                                  ? (block_q_start + query_tile - 1)
	                                  : (sequence_length - 1);

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		load_head_tile(
		    key, shared_k, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		load_head_tile(
		    value, shared_v, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub)
		{
			fragment<accumulator, 16, 16, 16, float> s_acc;
			fragment<accumulator, 16, 16, 16, float> dp_acc;
			fill_fragment(s_acc, 0.0f);
			fill_fragment(dp_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub)
			{
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> k_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> v_frag;
				load_matrix_sync(k_frag, &shared_k[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(v_frag, &shared_v[n_sub * 16][k_sub * 16], 72);
				mma_sync(s_acc, q_frag[k_sub], k_frag, s_acc);
				mma_sync(dp_acc, do_frag[k_sub], v_frag, dp_acc);
			}
			store_matrix_sync(
			    &shared_a.warps[warp_id].scores[0][n_sub * 16], s_acc, 36, mem_row_major);
			store_matrix_sync(&shared_b.dp[warp_id][0][n_sub * 16], dp_acc, 36, mem_row_major);
		}
		__syncwarp();

		const size_t kv_col = kv_start + static_cast<size_t>(lane);
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
			if (q_row >= sequence_length || q_row < kv_start)
			{
				continue;
			}
			const bool valid = (kv_col <= q_row);
			const float val = valid ? (shared_a.warps[warp_id].scores[r][lane] * scale) : -1e30f;
			const float dp_val = valid ? shared_b.dp[warp_id][r][lane] : 0.0f;
			float tile_max = val;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1)
			{
				tile_max = fmaxf(tile_max, __shfl_xor_sync(0xffffffff, tile_max, offset));
			}
			const float new_max = fmaxf(max_score[r], tile_max);
			const float exp_prev = (sum_exp[r] > 0.0f) ? __expf(max_score[r] - new_max) : 0.0f;
			const float prob = valid ? __expf(val - new_max) : 0.0f;
			float tile_sum = prob;
			float tile_wdp = prob * dp_val;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1)
			{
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
	for (int r = 0; r < 16; ++r)
	{
		const float safe_sum = (sum_exp[r] > 1e-12f) ? sum_exp[r] : 1.0f;
		lse[r] = max_score[r] + logf(safe_sum);
		delta[r] = weighted_dp[r] / safe_sum;
		const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
		if (lane == 0 && q_row < sequence_length)
		{
			log_sum_exp[head_index * sequence_length + q_row] = lse[r];
			delta_buffer[head_index * sequence_length + q_row] = delta[r];
		}
	}

	fragment<accumulator, 16, 16, 16, float> dq_acc[4];
#pragma unroll
	for (int d_sub = 0; d_sub < 4; ++d_sub)
	{
		fill_fragment(dq_acc[d_sub], 0.0f);
	}

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		load_head_tile(
		    key, shared_k, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		load_head_tile(
		    value, shared_v, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub)
		{
			fragment<accumulator, 16, 16, 16, float> s_acc;
			fragment<accumulator, 16, 16, 16, float> dp_acc;
			fill_fragment(s_acc, 0.0f);
			fill_fragment(dp_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub)
			{
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> k_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> v_frag;
				load_matrix_sync(k_frag, &shared_k[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(v_frag, &shared_v[n_sub * 16][k_sub * 16], 72);
				mma_sync(s_acc, q_frag[k_sub], k_frag, s_acc);
				mma_sync(dp_acc, do_frag[k_sub], v_frag, dp_acc);
			}
			store_matrix_sync(
			    &shared_a.warps[warp_id].scores[0][n_sub * 16], s_acc, 36, mem_row_major);
			store_matrix_sync(&shared_b.dp[warp_id][0][n_sub * 16], dp_acc, 36, mem_row_major);
		}
		__syncwarp();

		float ds_reg[16];
		const size_t kv_col = kv_start + static_cast<size_t>(lane);
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
			if (q_row < sequence_length && kv_col <= q_row)
			{
				const float prob = __expf(shared_a.warps[warp_id].scores[r][lane] * scale - lse[r]);
				ds_reg[r] = prob * (shared_b.dp[warp_id][r][lane] - delta[r]) * scale;
			}
			else
			{
				ds_reg[r] = 0.0f;
			}
		}
		__syncwarp();

#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			shared_a.warps[warp_id].ds[r][lane] = __float2bfloat16(ds_reg[r]);
		}
		__syncwarp();

		fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> ds_frag[2];
		load_matrix_sync(ds_frag[0], &shared_a.warps[warp_id].ds[0][0], 40);
		load_matrix_sync(ds_frag[1], &shared_a.warps[warp_id].ds[0][16], 40);

#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub)
		{
			fragment<matrix_b, 16, 16, 16, __nv_bfloat16, row_major> k_row_frag;
			load_matrix_sync(k_row_frag, &shared_k[0][d_sub * 16], 72);
			mma_sync(dq_acc[d_sub], ds_frag[0], k_row_frag, dq_acc[d_sub]);
			load_matrix_sync(k_row_frag, &shared_k[16][d_sub * 16], 72);
			mma_sync(dq_acc[d_sub], ds_frag[1], k_row_frag, dq_acc[d_sub]);
		}
		__syncthreads();
	}

	const size_t warp_q_start = block_q_start + warp_row;
	if (warp_q_start + 16U <= sequence_length)
	{
		float* dq_base = grad_query + warp_q_start * embedding_dim + head_offset;
#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub)
		{
			store_matrix_sync(dq_base + d_sub * 16,
			                  dq_acc[d_sub],
			                  static_cast<unsigned int>(embedding_dim),
			                  mem_row_major);
		}
	}
	else if (warp_q_start < sequence_length)
	{
		store_matrix_sync(&shared_a.warps[warp_id].scores[0][0], dq_acc[0], 36, mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].scores[0][16], dq_acc[1], 36, mem_row_major);
		store_matrix_sync(&shared_b.dp[warp_id][0][0], dq_acc[2], 36, mem_row_major);
		store_matrix_sync(&shared_b.dp[warp_id][0][16], dq_acc[3], 36, mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t q_row = warp_q_start + static_cast<size_t>(r);
			if (q_row < sequence_length)
			{
				float* dq_vec = grad_query + q_row * embedding_dim + head_offset;
				dq_vec[lane] = shared_a.warps[warp_id].scores[r][lane];
				dq_vec[lane + 32] = shared_b.dp[warp_id][r][lane];
			}
		}
	}
#else
	(void)grad_output;
	(void)query;
	(void)key;
	(void)value;
	(void)grad_query;
	(void)log_sum_exp;
	(void)delta_buffer;
	(void)sequence_length;
	(void)embedding_dim;
	(void)scale;
	__trap();
#endif
}

// WMMA BF16 causal attention backward for dK and dV (SM80+, head_dim == 64) using saved lse/delta.
//   grad_output          -> BF16 dO [S, D]
//   query, key           -> BF16 Q, K [S, D]
//   value                -> BF16 V [S, D]
//   log_sum_exp          -> saved FP32 lse [num_heads, S]
//   delta_buffer         -> saved FP32 delta [num_heads, S]
//   grad_key, grad_value -> FP32 dK, dV outputs [S, D]
//   sequence_length      -> sequence rows S
//   embedding_dim        -> model width D
//   scale                -> 1 / sqrt(64)
__global__ static void tensor_key_kernel(const __nv_bfloat16* __restrict__ grad_output,
                                            const __nv_bfloat16* __restrict__ query,
                                            const __nv_bfloat16* __restrict__ key,
                                            const __nv_bfloat16* __restrict__ value,
                                            const float* __restrict__ log_sum_exp,
                                            const float* __restrict__ delta_buffer,
                                            float* __restrict__ grad_key,
                                            float* __restrict__ grad_value,
                                            size_t sequence_length,
                                            size_t embedding_dim,
                                            float scale)
{
#if defined(__CUDA_ARCH__) && __CUDA_ARCH__ >= 800
	using namespace nvcuda::wmma;
	constexpr size_t key_tile = 64;
	constexpr size_t query_tile = 32;

	__shared__ __nv_bfloat16 shared_q[query_tile][72];
	__shared__ __nv_bfloat16 shared_do[query_tile][72];
	__shared__ float shared_lse[query_tile];
	__shared__ float shared_delta[query_tile];
	union WarpKeyScratch
	{
		float vals[16][36];
		__nv_bfloat16 bf16[16][40];
	};
	__shared__ union
	{
		__nv_bfloat16 k_init[key_tile][72];
		WarpKeyScratch warps[4];
	} shared_a;
	__shared__ union
	{
		__nv_bfloat16 v_init[key_tile][72];
		WarpKeyScratch warps[4];
	} shared_b;

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t warp_row = static_cast<size_t>(warp_id) * 16U;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * 64U;
	const size_t block_kv_start = static_cast<size_t>(blockIdx.x) * key_tile;

	load_head_tile(key,
	               shared_a.k_init,
	               block_kv_start,
	               key_tile,
	               sequence_length,
	               embedding_dim,
	               head_offset);
	load_head_tile(value,
	               shared_b.v_init,
	               block_kv_start,
	               key_tile,
	               sequence_length,
	               embedding_dim,
	               head_offset);
	__syncthreads();

	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> k_frag[4];
	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> v_frag[4];
#pragma unroll
	for (int k_sub = 0; k_sub < 4; ++k_sub)
	{
		load_matrix_sync(k_frag[k_sub], &shared_a.k_init[warp_row][k_sub * 16], 72);
		load_matrix_sync(v_frag[k_sub], &shared_b.v_init[warp_row][k_sub * 16], 72);
	}
	__syncthreads();

	fragment<accumulator, 16, 16, 16, float> dk_acc[4];
	fragment<accumulator, 16, 16, 16, float> dv_acc[4];
#pragma unroll
	for (int d_sub = 0; d_sub < 4; ++d_sub)
	{
		fill_fragment(dk_acc[d_sub], 0.0f);
		fill_fragment(dv_acc[d_sub], 0.0f);
	}

	for (size_t q_start = block_kv_start; q_start < sequence_length; q_start += query_tile)
	{
		load_head_tile(
		    query, shared_q, q_start, query_tile, sequence_length, embedding_dim, head_offset);
		load_head_tile(grad_output,
		               shared_do,
		               q_start,
		               query_tile,
		               sequence_length,
		               embedding_dim,
		               head_offset);
		if (threadIdx.x < static_cast<int>(query_tile))
		{
			const size_t q_idx = q_start + static_cast<size_t>(threadIdx.x);
			if (q_idx < sequence_length)
			{
				const size_t stat_idx = head_index * sequence_length + q_idx;
				shared_lse[threadIdx.x] = log_sum_exp[stat_idx];
				shared_delta[threadIdx.x] = delta_buffer[stat_idx];
			}
			else
			{
				shared_lse[threadIdx.x] = 0.0f;
				shared_delta[threadIdx.x] = 0.0f;
			}
		}
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub)
		{
			fragment<accumulator, 16, 16, 16, float> st_acc;
			fragment<accumulator, 16, 16, 16, float> dpt_acc;
			fill_fragment(st_acc, 0.0f);
			fill_fragment(dpt_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub)
			{
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> q_col_frag;
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> do_col_frag;
				load_matrix_sync(q_col_frag, &shared_q[n_sub * 16][k_sub * 16], 72);
				load_matrix_sync(do_col_frag, &shared_do[n_sub * 16][k_sub * 16], 72);
				mma_sync(st_acc, k_frag[k_sub], q_col_frag, st_acc);
				mma_sync(dpt_acc, v_frag[k_sub], do_col_frag, dpt_acc);
			}
			store_matrix_sync(
			    &shared_a.warps[warp_id].vals[0][n_sub * 16], st_acc, 36, mem_row_major);
			store_matrix_sync(
			    &shared_b.warps[warp_id].vals[0][n_sub * 16], dpt_acc, 36, mem_row_major);
		}
		__syncwarp();

		float p_reg[16];
		float ds_reg[16];
		const size_t q_pos = q_start + static_cast<size_t>(lane);
		const float lse_val = shared_lse[lane];
		const float delta_val = shared_delta[lane];
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t kv_row = block_kv_start + warp_row + static_cast<size_t>(r);
			if (kv_row < sequence_length && q_pos < sequence_length && kv_row <= q_pos)
			{
				const float prob = __expf(shared_a.warps[warp_id].vals[r][lane] * scale - lse_val);
				p_reg[r] = prob;
				ds_reg[r] = prob * (shared_b.warps[warp_id].vals[r][lane] - delta_val) * scale;
			}
			else
			{
				p_reg[r] = 0.0f;
				ds_reg[r] = 0.0f;
			}
		}
		__syncwarp();

#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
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
		for (int d_sub = 0; d_sub < 4; ++d_sub)
		{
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
	if (warp_kv_start + 16U <= sequence_length)
	{
		float* dk_base = grad_key + warp_kv_start * embedding_dim + head_offset;
		float* dv_base = grad_value + warp_kv_start * embedding_dim + head_offset;
#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub)
		{
			store_matrix_sync(dk_base + d_sub * 16,
			                  dk_acc[d_sub],
			                  static_cast<unsigned int>(embedding_dim),
			                  mem_row_major);
			store_matrix_sync(dv_base + d_sub * 16,
			                  dv_acc[d_sub],
			                  static_cast<unsigned int>(embedding_dim),
			                  mem_row_major);
		}
	}
	else if (warp_kv_start < sequence_length)
	{
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][0], dk_acc[0], 36, mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][16], dk_acc[1], 36, mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][0], dk_acc[2], 36, mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][16], dk_acc[3], 36, mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t kv_row = warp_kv_start + static_cast<size_t>(r);
			if (kv_row < sequence_length)
			{
				float* dk_vec = grad_key + kv_row * embedding_dim + head_offset;
				dk_vec[lane] = shared_a.warps[warp_id].vals[r][lane];
				dk_vec[lane + 32] = shared_b.warps[warp_id].vals[r][lane];
			}
		}
		__syncwarp();
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][0], dv_acc[0], 36, mem_row_major);
		store_matrix_sync(&shared_a.warps[warp_id].vals[0][16], dv_acc[1], 36, mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][0], dv_acc[2], 36, mem_row_major);
		store_matrix_sync(&shared_b.warps[warp_id].vals[0][16], dv_acc[3], 36, mem_row_major);
		__syncwarp();
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t kv_row = warp_kv_start + static_cast<size_t>(r);
			if (kv_row < sequence_length)
			{
				float* dv_vec = grad_value + kv_row * embedding_dim + head_offset;
				dv_vec[lane] = shared_a.warps[warp_id].vals[r][lane];
				dv_vec[lane + 32] = shared_b.warps[warp_id].vals[r][lane];
			}
		}
	}
#else
	(void)grad_output;
	(void)query;
	(void)key;
	(void)value;
	(void)log_sum_exp;
	(void)delta_buffer;
	(void)grad_key;
	(void)grad_value;
	(void)sequence_length;
	(void)embedding_dim;
	(void)scale;
	__trap();
#endif
}

// Cache and return whether active CUDA device compute capability >= 8.0 (Ampere+ WMMA BF16).
static bool supports_tensor_backward()
{
	static int cached_major = -1;
	if (cached_major < 0)
	{
		int device_id = 0;
		int major = 0;
		if (cudaGetDevice(&device_id) == cudaSuccess &&
		    cudaDeviceGetAttribute(&major, cudaDevAttrComputeCapabilityMajor, device_id) ==
		        cudaSuccess)
		{
			cached_major = major;
		}
		else
		{
			cudaGetLastError();
			cached_major = 0;
		}
	}
	return cached_major >= 8;
}

// Launch causal flash-attention backward (WMMA path for head_dim==64/16B-aligned/SM80+, else scalar).
// Callers: transformer_backward_block, test_forward_backward.cu.
//   grad_output          -> BF16 dO [S, D]
//   query, key, value    -> BF16 Q, K, V [S, D]
//   grad_query           -> FP32 dQ output [S, D]
//   grad_key, grad_value -> FP32 dK, dV outputs [S, D]
//   sequence_length      -> sequence rows S
//   embedding_dim        -> model width D
//   num_heads            -> attention head count
//   stream               -> CUDA launch stream
extern "C" CUDA_API bool fused_causal_backward(const void* grad_output,
                                               const void* query,
                                               const void* key,
                                               const void* value,
                                               void* grad_query,
                                               void* grad_key,
                                               void* grad_value,
                                               size_t sequence_length,
                                               size_t embedding_dim,
                                               size_t num_heads,
                                               void* stream)
{
	if (!grad_output || !query || !key || !value || !grad_query || !grad_key || !grad_value ||
	    sequence_length == 0 || embedding_dim == 0 || num_heads == 0 ||
	    (embedding_dim % num_heads) != 0)
	{
		return false;
	}

	size_t head_dim = embedding_dim / num_heads;
	if (head_dim == 0 || head_dim > 64)
	{
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;
	const size_t stats_elements = sequence_length * num_heads;
	float* d_stats = static_cast<float*>(allocate_vram(2U * stats_elements * sizeof(float), s));
	if (!d_stats)
	{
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

	if (head_dim == 64 && aligned_16 && supports_tensor_backward())
	{
		dim3 grid(static_cast<unsigned int>((sequence_length + 63U) / 64U),
		          static_cast<unsigned int>(num_heads));
		dim3 block(128);

		tensor_query_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(grad_output),
		                                             static_cast<const __nv_bfloat16*>(query),
		                                             static_cast<const __nv_bfloat16*>(key),
		                                             static_cast<const __nv_bfloat16*>(value),
		                                             static_cast<float*>(grad_query),
		                                             d_lse,
		                                             d_delta,
		                                             sequence_length,
		                                             embedding_dim,
		                                             scale);

		tensor_key_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(grad_output),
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

	query_backward_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(grad_output),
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

	key_backward_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(grad_output),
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

// Return value if finite, else 0.0f.
//   value -> input FP32 gradient scalar
__device__ __forceinline__ float clamp_finite_grad(float value)
{
	return isfinite(value) ? value : 0.0f;
}

// In-place d_target += d_source with non-finite entries clamped to 0.
//   d_target       -> FP32 accumulator buffer (in/out)
//   d_source       -> FP32 addend buffer
//   total_elements -> element count
__global__ static void add_residual_kernel(float* __restrict__ d_target,
                                             const float* __restrict__ d_source,
                                             size_t total_elements)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float sum = clamp_finite_grad(d_target[idx]) + clamp_finite_grad(d_source[idx]);
		d_target[idx] = clamp_finite_grad(sum);
	}
}

// In-place target_and_first += second_source + third_source with non-finite entries clamped to 0.
//   target_and_first -> FP32 accumulator/first term (in/out)
//   second_source    -> FP32 second term
//   third_source     -> FP32 third term
//   total_elements   -> element count
__global__ static void sum_gradients_kernel(float* __restrict__ target_and_first,
                                           const float* __restrict__ second_source,
                                           const float* __restrict__ third_source,
                                           size_t total_elements)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float sum = clamp_finite_grad(target_and_first[idx]) +
		            clamp_finite_grad(second_source[idx]) + clamp_finite_grad(third_source[idx]);
		target_and_first[idx] = clamp_finite_grad(sum);
	}
}

// Cast FP32 src to BF16 dst, replacing non-finite values with 0 (clamp_range unused).
//   src            -> FP32 input buffer
//   dst            -> BF16 output buffer
//   total_elements -> element count
//   clamp_range    -> unused flag
__global__ static void cast_gradient_kernel(const float* __restrict__ src,
                                                 __nv_bfloat16* __restrict__ dst,
                                                 size_t total_elements,
                                                 bool clamp_range)
{
	(void)clamp_range;
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float val = src[idx];
		if (!isfinite(val))
		{
			val = 0.0f;
		}
		dst[idx] = __float2bfloat16(val);
	}
}

#ifdef AXIOM_DEBUG_PROBES
// Debug-only L1 norm reduction kernel (atomicAdd of finite |data[i]| into *out).
//   data -> FP32 input array
//   n    -> element count
//   out  -> FP32 scalar L1 accumulator
__global__ static void probe_l1_kernel(const float* __restrict__ data,
                                       size_t n,
                                       float* __restrict__ out)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	float local_sum = 0.0f;
	for (size_t i = idx; i < n; i += (size_t)gridDim.x * blockDim.x)
	{
		float val = data[i];
		if (isfinite(val))
			local_sum += fabsf(val);
	}
	for (int offset = 16; offset > 0; offset /= 2)
	{
		local_sum += __shfl_down_sync(0xffffffff, local_sum, offset);
	}
	if ((threadIdx.x % 32) == 0 && local_sum > 0.0f)
	{
		atomicAdd(out, local_sum);
	}
}

// Debug-only host helper: launch probe_l1_kernel, sync stream, and return FP32 L1 norm.
//   d_data -> device FP32 input array
//   n      -> element count
//   s      -> CUDA stream to run and sync on
static float calc_l1_norm(const float* d_data, size_t n, cudaStream_t s)
{
	if (!d_data || n == 0)
		return 0.0f;
	float* d_res = nullptr;
	if (cudaMalloc(&d_res, sizeof(float)) != cudaSuccess)
		return 0.0f;
	cudaMemsetAsync(d_res, 0, sizeof(float), s);
	probe_l1_kernel<<<64, 256, 0, s>>>(d_data, n, d_res);
	float h_res = 0.0f;
	cudaMemcpyAsync(&h_res, d_res, sizeof(float), cudaMemcpyDeviceToHost, s);
	cudaStreamSynchronize(s);
	cudaFree(d_res);
	return h_res;
}
#endif

// Full transformer layer backward: FFN/MoE -> Pre-Norm -> W_O -> causal attn -> RoPE -> W_QKV -> Pre-Norm.
// Callers: training.cpp, cuda_graph_capture.cu, ai.cpp, test_forward_backward.cu.
//   grad_output          -> incoming FP32 dY [S, D]
//   grad_input           -> optional outgoing FP32 dX [S, D] (nullable)
//   hidden_states        -> unused (retained for ABI signature)
//   gpu_weights          -> layer weights, AdamW moments, norm scales & *_gradient slots
//   gpu_activations      -> saved forward activations, d_loss, graph overrides
//   sequence_length      -> sequence rows S
//   embedding_dim        -> model width D
//   num_heads            -> attention head count
//   feedforward_dimension -> SwiGLU / expert intermediate width F
//   learning_rate        -> optimizer LR for immediate mode
//   stream               -> CUDA launch stream
//   advance_step         -> increment step_count when !accumulate_gradients
//   scratch_owner        -> GpuActivations owning reusable d_bwd_scratch (defaults to gpu_activations)
//   accumulate_gradients -> write into layer *_gradient slots instead of immediate AdamW update
//   reset_accumulators   -> overwrite (beta=0) instead of add (beta=1) when accumulating
//   gradient_scale       -> grad accumulation multiplier
extern "C" CUDA_API bool transformer_backward_block(const void* grad_output,
                                                    void* grad_input,
                                                    const void* hidden_states,
                                                    GpuWeights* gpu_weights,
                                                    const GpuActivations* gpu_activations,
                                                    size_t sequence_length,
                                                    size_t embedding_dim,
                                                    size_t num_heads,
                                                    size_t feedforward_dimension,
                                                    float learning_rate,
                                                    void* stream,
                                                    bool advance_step,
                                                    GpuActivations* scratch_owner,
                                                    bool accumulate_gradients,
                                                    bool reset_accumulators,
                                                    float gradient_scale)
{
	(void)hidden_states;
	if (!grad_output || !gpu_weights || !gpu_activations || sequence_length == 0 ||
	    embedding_dim == 0 || num_heads == 0 || feedforward_dimension == 0 ||
	    (embedding_dim % num_heads) != 0)
	{
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;
	int S = static_cast<int>(sequence_length);
	int D = static_cast<int>(embedding_dim);
	int F = static_cast<int>(feedforward_dimension);
	size_t total_seq_dim = sequence_length * embedding_dim;
	size_t total_seq_ffn = sequence_length * feedforward_dimension;
	size_t max_temp_elems = (total_seq_ffn > total_seq_dim) ? total_seq_ffn : total_seq_dim;

	auto align_up_256 = [](size_t bytes) -> size_t
	{ return (bytes + 255U) & ~static_cast<size_t>(255U); };
	size_t bytes_df = align_up_256(static_cast<size_t>(D) * F * sizeof(float));
	size_t bytes_dd = align_up_256(static_cast<size_t>(D) * D * sizeof(float));
	size_t bytes_weight = (bytes_df > bytes_dd) ? bytes_df : bytes_dd;
	size_t bytes_sf = align_up_256(total_seq_ffn * sizeof(float));
	size_t bytes_sd = align_up_256(total_seq_dim * sizeof(float));
	size_t bytes_bf16 = align_up_256(max_temp_elems * sizeof(__nv_bfloat16));
	size_t total_scratch_bytes = bytes_weight + 2U * bytes_sf + 6U * bytes_sd + bytes_bf16;

	GpuActivations* scratch_act =
	    scratch_owner ? scratch_owner : const_cast<GpuActivations*>(gpu_activations);
	if (!ensure_device_buffer(&scratch_act->d_bwd_scratch,
	                          &scratch_act->bwd_scratch_bytes,
	                          total_scratch_bytes,
	                          1U,
	                          s))
	{
		return false;
	}

	uint8_t* cursor = static_cast<uint8_t*>(scratch_act->d_bwd_scratch);
	auto take_float = [&](size_t aligned_bytes) -> float*
	{
		float* ptr = reinterpret_cast<float*>(cursor);
		cursor += aligned_bytes;
		return ptr;
	};

	float* d_grad_weight = take_float(bytes_weight);
	float* d_grad_gate_float =
	    take_float(bytes_sf); // aliases d_grad_swiglu_float before swiglu_backward
	float* d_grad_up_float = take_float(bytes_sf);
	float* d_grad_mid_float = take_float(bytes_sd);
	float* d_grad_temp_sd = take_float(bytes_sd);
	float* d_grad_q_float = take_float(bytes_sd);
	float* d_grad_k_float = take_float(bytes_sd);
	float* d_grad_v_float = take_float(bytes_sd);
	float* d_grad_attn_accum = take_float(bytes_sd);
	__nv_bfloat16* d_grad_bf16_temp = reinterpret_cast<__nv_bfloat16*>(cursor);

	const bool use_moe = (gpu_weights->enable_moe && gpu_weights->d_router_weights != nullptr);
	const size_t dd_elems = static_cast<size_t>(D) * D;
	const size_t df_elems = static_cast<size_t>(D) * F;

	if (accumulate_gradients)
	{
		bool slots_ok =
		    ensure_gradient_slot(
		        &gpu_weights->query_gradient, &gpu_weights->query_gradient_capacity, dd_elems, s) &&
		    ensure_gradient_slot(
		        &gpu_weights->key_gradient, &gpu_weights->key_gradient_capacity, dd_elems, s) &&
		    ensure_gradient_slot(
		        &gpu_weights->value_gradient, &gpu_weights->value_gradient_capacity, dd_elems, s) &&
		    ensure_gradient_slot(
		        &gpu_weights->output_gradient, &gpu_weights->output_gradient_capacity, dd_elems, s);
		if (!use_moe)
		{
			slots_ok =
			    slots_ok &&
			    ensure_gradient_slot(&gpu_weights->gate_gradient,
			                         &gpu_weights->gate_gradient_capacity,
			                         df_elems,
			                         s) &&
			    ensure_gradient_slot(
			        &gpu_weights->up_gradient, &gpu_weights->up_gradient_capacity, df_elems, s) &&
			    ensure_gradient_slot(
			        &gpu_weights->down_gradient, &gpu_weights->down_gradient_capacity, df_elems, s);
		}
		if (!slots_ok)
		{
			return false;
		}
	}

	if (gpu_weights->attention_scale &&
	    !ensure_gradient_slot(&gpu_weights->attention_scale_gradient,
	                          &gpu_weights->attention_scale_gradient_capacity,
	                          embedding_dim,
	                          s))
	{
		return false;
	}
	if (gpu_weights->feedforward_scale &&
	    !ensure_gradient_slot(&gpu_weights->feedforward_scale_gradient,
	                          &gpu_weights->feedforward_scale_gradient_capacity,
	                          embedding_dim,
	                          s))
	{
		return false;
	}
	if (!accumulate_gradients || reset_accumulators)
	{
		if (gpu_weights->attention_scale_gradient &&
		    !CUDA_CHECK(cudaMemsetAsync(
		        gpu_weights->attention_scale_gradient, 0, embedding_dim * sizeof(float), s)))
		{
			return false;
		}
		if (gpu_weights->feedforward_scale_gradient &&
		    !CUDA_CHECK(cudaMemsetAsync(
		        gpu_weights->feedforward_scale_gradient, 0, embedding_dim * sizeof(float), s)))
		{
			return false;
		}
	}

	if (advance_step && !accumulate_gradients)
	{
		gpu_weights->step_count += 1;
	}
	const uint64_t step = gpu_weights->step_count > 0 ? gpu_weights->step_count : 1;
	constexpr float beta1 = 0.9f;
	constexpr float beta2 = 0.95f;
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
	const uint64_t* dev_step =
	    gpu_activations->active_step_counter
	        ? static_cast<const uint64_t*>(gpu_activations->active_step_counter)
	        : static_cast<const uint64_t*>(scratch_act->active_step_counter);
	const float* dev_rate = gpu_activations->active_learning_rate
	                            ? static_cast<const float*>(gpu_activations->active_learning_rate)
	                            : static_cast<const float*>(scratch_act->active_learning_rate);

	const float accum_beta = (accumulate_gradients && !reset_accumulators) ? 1.0f : 0.0f;

	auto apply_immediate_adamw = [&](void* master,
	                                 void* bf16_w,
	                                 void* m,
	                                 void* v,
	                                 const float* grad_ptr,
	                                 size_t elements,
	                                 float decay)
	{
		if (!master || !bf16_w || !m || !v || !grad_ptr || elements == 0)
		{
			return;
		}
		constexpr int threads = 256;
		int blocks = static_cast<int>(std::min<size_t>((elements + threads - 1) / threads, 2048U));
		fused_matrix_adamw_kernel<<<blocks, threads, 0, s>>>(static_cast<float*>(master),
		                                                     static_cast<__nv_bfloat16*>(bf16_w),
		                                                     static_cast<float*>(m),
		                                                     static_cast<float*>(v),
		                                                     grad_ptr,
		                                                     elements,
		                                                     learning_rate,
		                                                     inverse_bias_one,
		                                                     inverse_bias_two,
		                                                     beta1,
		                                                     beta2,
		                                                     eps,
		                                                     decay,
		                                                     0,
		                                                     grad_sq_slot,
		                                                     dev_step,
		                                                     dev_rate);
	};

	constexpr int conv_threads = 256;
	const int conv_sd_blocks = static_cast<int>((total_seq_dim + conv_threads - 1) / conv_threads);
	const int conv_sf_blocks = static_cast<int>((total_seq_ffn + conv_threads - 1) / conv_threads);
	const int norm_threads =
	    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, embedding_dim)));

	if (use_moe)
	{
		const size_t router_elems = embedding_dim * gpu_weights->expert_count;
		const size_t expert_elems = gpu_weights->expert_count * embedding_dim * feedforward_dimension;
		if (!ensure_gradient_slot(&gpu_weights->router_gradient,
		                          &gpu_weights->router_gradient_capacity,
		                          router_elems,
		                          s) ||
		    !ensure_gradient_slot(&gpu_weights->expert_gate_gradient,
		                          &gpu_weights->expert_gate_gradient_capacity,
		                          expert_elems,
		                          s) ||
		    !ensure_gradient_slot(&gpu_weights->expert_up_gradient,
		                          &gpu_weights->expert_up_gradient_capacity,
		                          expert_elems,
		                          s) ||
		    !ensure_gradient_slot(&gpu_weights->expert_down_gradient,
		                          &gpu_weights->expert_down_gradient_capacity,
		                          expert_elems,
		                          s))
		{
			return false;
		}
		if (!accumulate_gradients || reset_accumulators)
		{
			if (!CUDA_CHECK(cudaMemsetAsync(
			        gpu_weights->router_gradient, 0, router_elems * sizeof(float), s)) ||
			    !CUDA_CHECK(cudaMemsetAsync(
			        gpu_weights->expert_gate_gradient, 0, expert_elems * sizeof(float), s)) ||
			    !CUDA_CHECK(cudaMemsetAsync(
			        gpu_weights->expert_up_gradient, 0, expert_elems * sizeof(float), s)) ||
			    !CUDA_CHECK(cudaMemsetAsync(
			        gpu_weights->expert_down_gradient, 0, expert_elems * sizeof(float), s)))
			{
				return false;
			}
		}

		if (!backward_mixture_experts(grad_output,
		                              d_grad_mid_float,
		                              gpu_activations->d_normalized_feedforward,
		                              gpu_weights,
		                              gpu_activations,
		                              sequence_length,
		                              embedding_dim,
		                              feedforward_dimension,
		                              gradient_scale,
		                              s))
		{
			return false;
		}

		if (!accumulate_gradients)
		{
			apply_immediate_adamw(gpu_weights->d_router_master,
			                      gpu_weights->d_router_weights,
			                      gpu_weights->d_router_m,
			                      gpu_weights->d_router_v,
			                      static_cast<const float*>(gpu_weights->router_gradient),
			                      router_elems,
			                      weight_decay);
			apply_immediate_adamw(gpu_weights->d_expert_gate_master,
			                      gpu_weights->d_expert_gate,
			                      gpu_weights->d_expert_gate_m,
			                      gpu_weights->d_expert_gate_v,
			                      static_cast<const float*>(gpu_weights->expert_gate_gradient),
			                      expert_elems,
			                      weight_decay);
			apply_immediate_adamw(gpu_weights->d_expert_up_master,
			                      gpu_weights->d_expert_up,
			                      gpu_weights->d_expert_up_m,
			                      gpu_weights->d_expert_up_v,
			                      static_cast<const float*>(gpu_weights->expert_up_gradient),
			                      expert_elems,
			                      weight_decay);
			apply_immediate_adamw(gpu_weights->d_expert_down_master,
			                      gpu_weights->d_expert_down,
			                      gpu_weights->d_expert_down_m,
			                      gpu_weights->d_expert_down_v,
			                      static_cast<const float*>(gpu_weights->expert_down_gradient),
			                      expert_elems,
			                      weight_decay);
		}
	}
	else
	{
		// 1. W_down gradient & input gradient into SwiGLU via CUTLASS Tensor Cores
		float* down_target =
		    accumulate_gradients ? static_cast<float*>(gpu_weights->down_gradient) : d_grad_weight;
		cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		    static_cast<const float*>(grad_output), d_grad_bf16_temp, total_seq_dim, false);
		if (!accumulate_transpose_left(gpu_activations->d_intermediate_swiglu,
		                               d_grad_bf16_temp,
		                               down_target,
		                               F,
		                               D,
		                               S,
		                               gradient_scale,
		                               accum_beta,
		                               s) ||
		    !multiply_transpose_right(d_grad_bf16_temp,
		                              gpu_weights->d_down_weights,
		                              d_grad_gate_float /* d_grad_swiglu_float */,
		                              S,
		                              F,
		                              D,
		                              s))
		{
			return false;
		}
		if (!accumulate_gradients)
		{
			apply_immediate_adamw(gpu_weights->d_down_master,
			                      gpu_weights->d_down_weights,
			                      gpu_weights->d_down_m,
			                      gpu_weights->d_down_v,
			                      down_target,
			                      df_elems,
			                      weight_decay);
		}

		// 2. SwiGLU backward -> d_grad_gate_float and d_grad_up_float
		cast_gradient_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		    d_grad_gate_float, d_grad_bf16_temp, total_seq_ffn, false);
		if (!swiglu_backward(d_grad_bf16_temp,
		                     gpu_activations->d_intermediate_gate,
		                     gpu_activations->d_intermediate_up,
		                     d_grad_gate_float,
		                     d_grad_up_float,
		                     total_seq_ffn,
		                     s))
		{
			return false;
		}

		// 3. W_gate gradient & input gradient -> d_grad_mid_float
		float* gate_target =
		    accumulate_gradients ? static_cast<float*>(gpu_weights->gate_gradient) : d_grad_weight;
		cast_gradient_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		    d_grad_gate_float, d_grad_bf16_temp, total_seq_ffn, false);
		if (!accumulate_transpose_left(gpu_activations->d_normalized_feedforward,
		                               d_grad_bf16_temp,
		                               gate_target,
		                               D,
		                               F,
		                               S,
		                               gradient_scale,
		                               accum_beta,
		                               s) ||
		    !multiply_transpose_right(
		        d_grad_bf16_temp, gpu_weights->d_gate_weights, d_grad_mid_float, S, D, F, s))
		{
			return false;
		}
		if (!accumulate_gradients)
		{
			apply_immediate_adamw(gpu_weights->d_gate_master,
			                      gpu_weights->d_gate_weights,
			                      gpu_weights->d_gate_m,
			                      gpu_weights->d_gate_v,
			                      gate_target,
			                      df_elems,
			                      weight_decay);
		}

		// 4. W_up gradient & input gradient -> d_grad_temp_sd
		float* up_target =
		    accumulate_gradients ? static_cast<float*>(gpu_weights->up_gradient) : d_grad_weight;
		cast_gradient_kernel<<<conv_sf_blocks, conv_threads, 0, s>>>(
		    d_grad_up_float, d_grad_bf16_temp, total_seq_ffn, false);
		if (!accumulate_transpose_left(gpu_activations->d_normalized_feedforward,
		                               d_grad_bf16_temp,
		                               up_target,
		                               D,
		                               F,
		                               S,
		                               gradient_scale,
		                               accum_beta,
		                               s) ||
		    !multiply_transpose_right(
		        d_grad_bf16_temp, gpu_weights->d_up_weights, d_grad_temp_sd, S, D, F, s))
		{
			return false;
		}
		if (!accumulate_gradients)
		{
			apply_immediate_adamw(gpu_weights->d_up_master,
			                      gpu_weights->d_up_weights,
			                      gpu_weights->d_up_m,
			                      gpu_weights->d_up_v,
			                      up_target,
			                      df_elems,
			                      weight_decay);
		}

		add_residual_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
		    d_grad_mid_float, d_grad_temp_sd, total_seq_dim);
	}

	// 5. FFN Pre-Norm + Residual Highway (including learnable feedforward_scale gamma)
	rms_backward_kernel<<<S, norm_threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(gpu_activations->d_normalized_feedforward),
	    static_cast<const float*>(gpu_activations->d_feedforward_scale),
	    d_grad_mid_float,
	    S,
	    D,
	    static_cast<const __nv_bfloat16*>(gpu_weights->feedforward_scale),
	    static_cast<float*>(gpu_weights->feedforward_scale_gradient),
	    gradient_scale);
	if (!accumulate_gradients && gpu_weights->feedforward_scale_gradient)
	{
		apply_immediate_adamw(gpu_weights->feedforward_scale_master,
		                      gpu_weights->feedforward_scale,
		                      gpu_weights->feedforward_moment_first,
		                      gpu_weights->feedforward_moment_second,
		                      static_cast<const float*>(gpu_weights->feedforward_scale_gradient),
		                      embedding_dim,
		                      0.0f);
	}
	add_residual_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_mid_float, static_cast<const float*>(grad_output), total_seq_dim);

	// 6. W_output gradient & input gradient into attention output
	float* output_target =
	    accumulate_gradients ? static_cast<float*>(gpu_weights->output_gradient) : d_grad_weight;
	cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_mid_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!accumulate_transpose_left(gpu_activations->d_attention_output,
	                               d_grad_bf16_temp,
	                               output_target,
	                               D,
	                               D,
	                               S,
	                               gradient_scale,
	                               accum_beta,
	                               s) ||
	    !multiply_transpose_right(
	        d_grad_bf16_temp, gpu_weights->d_output_weights, d_grad_temp_sd, S, D, D, s))
	{
		return false;
	}
	if (!accumulate_gradients)
	{
		apply_immediate_adamw(gpu_weights->d_output_master,
		                      gpu_weights->d_output_weights,
		                      gpu_weights->d_output_m,
		                      gpu_weights->d_output_v,
		                      output_target,
		                      dd_elems,
		                      weight_decay);
	}

	// 7. FlashAttention Causal Backward -> d_grad_q_float, d_grad_k_float, d_grad_v_float
	cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_temp_sd, d_grad_bf16_temp, total_seq_dim, false);
	if (!fused_causal_backward(d_grad_bf16_temp,
	                           gpu_activations->d_query,
	                           gpu_activations->d_key,
	                           gpu_activations->d_value,
	                           d_grad_q_float,
	                           d_grad_k_float,
	                           d_grad_v_float,
	                           sequence_length,
	                           embedding_dim,
	                           num_heads,
	                           s))
	{
		return false;
	}

	size_t head_dim = embedding_dim / num_heads;
	if (head_dim >= 2 && (head_dim & 1U) == 0)
	{
		launch_rope_backward(d_grad_q_float,
		                     d_grad_k_float,
		                     S,
		                     static_cast<int>(num_heads),
		                     static_cast<int>(head_dim),
		                     AXIOM_ROPE_THETA,
		                     s);
		if (!CUDA_CHECK(cudaGetLastError()))
		{
			return false;
		}
	}

	// 8. W_Q, W_K, W_V gradients & input projections via CUTLASS Tensor Cores
	float* query_target =
	    accumulate_gradients ? static_cast<float*>(gpu_weights->query_gradient) : d_grad_weight;
	cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_q_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!accumulate_transpose_left(gpu_activations->d_normalized_attention,
	                               d_grad_bf16_temp,
	                               query_target,
	                               D,
	                               D,
	                               S,
	                               gradient_scale,
	                               accum_beta,
	                               s) ||
	    !multiply_transpose_right(
	        d_grad_bf16_temp, gpu_weights->d_query_weights, d_grad_attn_accum, S, D, D, s))
	{
		return false;
	}
	if (!accumulate_gradients)
	{
		apply_immediate_adamw(gpu_weights->d_query_master,
		                      gpu_weights->d_query_weights,
		                      gpu_weights->d_query_m,
		                      gpu_weights->d_query_v,
		                      query_target,
		                      dd_elems,
		                      weight_decay);
	}

	float* key_target =
	    accumulate_gradients ? static_cast<float*>(gpu_weights->key_gradient) : d_grad_weight;
	cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_k_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!accumulate_transpose_left(gpu_activations->d_normalized_attention,
	                               d_grad_bf16_temp,
	                               key_target,
	                               D,
	                               D,
	                               S,
	                               gradient_scale,
	                               accum_beta,
	                               s) ||
	    !multiply_transpose_right(
	        d_grad_bf16_temp, gpu_weights->d_key_weights, d_grad_temp_sd, S, D, D, s))
	{
		return false;
	}
	if (!accumulate_gradients)
	{
		apply_immediate_adamw(gpu_weights->d_key_master,
		                      gpu_weights->d_key_weights,
		                      gpu_weights->d_key_m,
		                      gpu_weights->d_key_v,
		                      key_target,
		                      dd_elems,
		                      weight_decay);
	}

	float* value_target =
	    accumulate_gradients ? static_cast<float*>(gpu_weights->value_gradient) : d_grad_weight;
	cast_gradient_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_v_float, d_grad_bf16_temp, total_seq_dim, false);
	if (!accumulate_transpose_left(gpu_activations->d_normalized_attention,
	                               d_grad_bf16_temp,
	                               value_target,
	                               D,
	                               D,
	                               S,
	                               gradient_scale,
	                               accum_beta,
	                               s) ||
	    !multiply_transpose_right(d_grad_bf16_temp,
	                              gpu_weights->d_value_weights,
	                              d_grad_q_float /* reused for proj_v */,
	                              S,
	                              D,
	                              D,
	                              s))
	{
		return false;
	}
	if (!accumulate_gradients)
	{
		apply_immediate_adamw(gpu_weights->d_value_master,
		                      gpu_weights->d_value_weights,
		                      gpu_weights->d_value_m,
		                      gpu_weights->d_value_v,
		                      value_target,
		                      dd_elems,
		                      weight_decay);
	}

	// 9. Attention Pre-Norm + Residual Highway (including learnable attention_scale gamma)
	sum_gradients_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_attn_accum, d_grad_temp_sd, d_grad_q_float, total_seq_dim);
	rms_backward_kernel<<<S, norm_threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(gpu_activations->d_normalized_attention),
	    static_cast<const float*>(gpu_activations->d_attention_scale),
	    d_grad_attn_accum,
	    S,
	    D,
	    static_cast<const __nv_bfloat16*>(gpu_weights->attention_scale),
	    static_cast<float*>(gpu_weights->attention_scale_gradient),
	    gradient_scale);
	if (!accumulate_gradients && gpu_weights->attention_scale_gradient)
	{
		apply_immediate_adamw(gpu_weights->attention_scale_master,
		                      gpu_weights->attention_scale,
		                      gpu_weights->attention_moment_first,
		                      gpu_weights->attention_moment_second,
		                      static_cast<const float*>(gpu_weights->attention_scale_gradient),
		                      embedding_dim,
		                      0.0f);
	}
	add_residual_kernel<<<conv_sd_blocks, conv_threads, 0, s>>>(
	    d_grad_mid_float, d_grad_attn_accum, total_seq_dim);

	// 10. Copy input gradient into grad_input if requested
	if (grad_input)
	{
		if (!CUDA_CHECK(cudaMemcpyAsync(grad_input,
		                                d_grad_mid_float,
		                                total_seq_dim * sizeof(float),
		                                cudaMemcpyDeviceToDevice,
		                                s)))
		{
			return false;
		}
	}

	if (!CUDA_CHECK(cudaGetLastError()))
	{
		return false;
	}
	if (gpu_activations->d_loss)
	{
		return record_loss_event(const_cast<GpuActivations*>(gpu_activations), s);
	}
	return true;
}

// Two-pass global optimizer: reduce L2 grad norm across embeddings+layers, then apply clipped AdamW/SGD.
// Caller: training.cpp.
//   embeddings    -> optional tied embedding table & final_scale owner
//   layers                  -> transformer layer array [transformer_layer_count]
//   transformer_layer_count -> number of transformer layers
//   readout_act   -> owns d_grad_table, gradient_norm_squared, d_loss, graph overrides
//   learning_rate -> host fallback LR
//   max_grad_norm -> global L2 clip threshold (disabled when <= 0)
//   use_adamw     -> true for AdamW, false for SGD
//   stream        -> CUDA launch stream
//   gpu_portion   -> optional; records compute_done[buffer_index] when not capturing
//   buffer_index  -> double-buffer slot (0 or 1)
extern "C" CUDA_API bool apply_global_adamw(GpuEmbeddings* embeddings,
                                            GpuWeights* layers,
                                            size_t transformer_layer_count,
                                            GpuActivations* readout_act,
                                            float learning_rate,
                                            float max_grad_norm,
                                            bool use_adamw,
                                            void* stream,
                                            const GpuPortion* gpu_portion,
                                            int buffer_index)
{
	if (!readout_act || (!embeddings && (layers == nullptr || transformer_layer_count == 0)))
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	if (!readout_act->gradient_norm_squared)
	{
		if (!CUDA_CHECK(cudaMalloc(&readout_act->gradient_norm_squared, sizeof(float))))
		{
			return false;
		}
	}
	float* d_norm_sq = static_cast<float*>(readout_act->gradient_norm_squared);
	if (!CUDA_CHECK(cudaMemsetAsync(d_norm_sq, 0, sizeof(float), s)))
	{
		return false;
	}

	auto reduce_grad_norm = [&](const void* grad_ptr, size_t start_elem, size_t total_elems)
	{
		if (!grad_ptr || total_elems <= start_elem)
		{
			return;
		}
		const size_t active = total_elems - start_elem;
		constexpr int threads = 256;
		const int blocks =
		    static_cast<int>(std::min<size_t>((active + threads - 1U) / threads, 2048U));
		norm_square_kernel<<<blocks, threads, 0, s>>>(
		    static_cast<const float*>(grad_ptr), start_elem, total_elems, d_norm_sq);
	};

	const size_t emb_dim = (embeddings && embeddings->embedding_dim > 0)
	                           ? embeddings->embedding_dim
	                           : ((layers && transformer_layer_count > 0) ? layers[0].transformer_dim : 0);
	const size_t vocabulary_size = (embeddings && embeddings->d_table)
	                            ? (embeddings->active_vocab_size > 0 ? embeddings->active_vocab_size
	                                                                 : embeddings->vocab_size)
	                            : 0;

	// Pass 1: Global squared L2 norm across embeddings, readout norm, and all transformer layers
	if (embeddings && readout_act->d_grad_table && vocabulary_size > 1 && emb_dim > 0)
	{
		reduce_grad_norm(readout_act->d_grad_table, emb_dim, vocabulary_size * emb_dim);
	}
	if (embeddings && embeddings->final_scale_gradient && emb_dim > 0)
	{
		reduce_grad_norm(embeddings->final_scale_gradient, 0, emb_dim);
	}
	for (size_t l = 0; l < transformer_layer_count; ++l)
	{
		const size_t dim = layers[l].transformer_dim;
		const size_t ffn = layers[l].transformer_ffn;
		const size_t dd = dim * dim;
		const size_t df = dim * ffn;
		reduce_grad_norm(layers[l].query_gradient, 0, dd);
		reduce_grad_norm(layers[l].key_gradient, 0, dd);
		reduce_grad_norm(layers[l].value_gradient, 0, dd);
		reduce_grad_norm(layers[l].output_gradient, 0, dd);
		reduce_grad_norm(layers[l].attention_scale_gradient, 0, dim);
		reduce_grad_norm(layers[l].feedforward_scale_gradient, 0, dim);
		if (layers[l].enable_moe && layers[l].expert_count > 0)
		{
			reduce_grad_norm(layers[l].router_gradient, 0, dim * layers[l].expert_count);
			const size_t e_elems = layers[l].expert_count * df;
			reduce_grad_norm(layers[l].expert_gate_gradient, 0, e_elems);
			reduce_grad_norm(layers[l].expert_up_gradient, 0, e_elems);
			reduce_grad_norm(layers[l].expert_down_gradient, 0, e_elems);
		}
		else
		{
			reduce_grad_norm(layers[l].gate_gradient, 0, df);
			reduce_grad_norm(layers[l].up_gradient, 0, df);
			reduce_grad_norm(layers[l].down_gradient, 0, df);
		}
	}

	if (readout_act->d_loss)
	{
		float* telemetry_grad_sq =
		    static_cast<float*>(readout_act->d_loss) + telemetry_gradient_square;
		add_scalar_kernel<<<1, 1, 0, s>>>(telemetry_grad_sq, d_norm_sq);
	}

	uint64_t active_step = 1;
	if (layers && transformer_layer_count > 0)
	{
		active_step = layers[0].step_count + 1;
		for (size_t l = 0; l < transformer_layer_count; ++l)
		{
			layers[l].step_count = active_step;
		}
	}

	constexpr float beta1 = 0.9f;
	constexpr float beta2 = 0.95f;
	constexpr float eps = 1e-8f;
	constexpr float matrix_decay = 0.01f;
	float inv_b1 = 1.0f;
	float inv_b2 = 1.0f;
	compute_bias_scales(active_step, beta1, beta2, inv_b1, inv_b2);

	const uint64_t* dev_step = static_cast<const uint64_t*>(readout_act->active_step_counter);
	const float* dev_rate = static_cast<const float*>(readout_act->active_learning_rate);

	auto update_tensor = [&](void* master,
	                         void* bf16_w,
	                         void* m,
	                         void* v,
	                         const void* grad_ptr,
	                         size_t elements,
	                         size_t in_dim,
	                         float decay)
	{
		if (!master || !bf16_w || !grad_ptr || elements == 0)
		{
			return;
		}
		constexpr int threads = 256;
		const int blocks =
		    static_cast<int>(std::min<size_t>((elements + threads - 1U) / threads, 2048U));
		if (use_adamw && m && v)
		{
			fused_matrix_adamw_kernel<<<blocks, threads, 0, s>>>(
			    static_cast<float*>(master),
			    static_cast<__nv_bfloat16*>(bf16_w),
			    static_cast<float*>(m),
			    static_cast<float*>(v),
			    static_cast<const float*>(grad_ptr),
			    elements,
			    learning_rate,
			    inv_b1,
			    inv_b2,
			    beta1,
			    beta2,
			    eps,
			    decay,
			    0,
			    nullptr,
			    dev_step,
			    dev_rate,
			    d_norm_sq,
			    max_grad_norm);
		}
		else
		{
			fused_matrix_sgd_kernel<<<blocks, threads, 0, s>>>(static_cast<float*>(master),
			                                                   static_cast<__nv_bfloat16*>(bf16_w),
			                                                   static_cast<const float*>(grad_ptr),
			                                                   elements,
			                                                   in_dim,
			                                                   learning_rate,
			                                                   decay,
			                                                   0,
			                                                   nullptr,
			                                                   dev_rate,
			                                                   d_norm_sq,
			                                                   max_grad_norm);
		}
	};

	// Pass 2: Apply single uniformly clipped optimizer update to every parameter tensor
	if (embeddings && readout_act->d_grad_table && vocabulary_size > 1 && emb_dim > 0)
	{
		if (!apply_embedding_optimizer(embeddings,
		                               static_cast<const float*>(readout_act->d_grad_table),
		                               vocabulary_size,
		                               emb_dim,
		                               learning_rate,
		                               active_step,
		                               use_adamw,
		                               nullptr,
		                               s,
		                               dev_step,
		                               dev_rate,
		                               d_norm_sq,
		                               max_grad_norm))
		{
			return false;
		}
	}
	if (embeddings && embeddings->final_scale_gradient && emb_dim > 0)
	{
		update_tensor(embeddings->final_scale_master,
		              embeddings->final_scale,
		              embeddings->final_moment_first,
		              embeddings->final_moment_second,
		              embeddings->final_scale_gradient,
		              emb_dim,
		              emb_dim,
		              0.0f);
	}

	for (size_t l = 0; l < transformer_layer_count; ++l)
	{
		const size_t dim = layers[l].transformer_dim;
		const size_t ffn = layers[l].transformer_ffn;
		const size_t dd = dim * dim;
		const size_t df = dim * ffn;
		update_tensor(layers[l].d_query_master,
		              layers[l].d_query_weights,
		              layers[l].d_query_m,
		              layers[l].d_query_v,
		              layers[l].query_gradient,
		              dd,
		              dim,
		              matrix_decay);
		update_tensor(layers[l].d_key_master,
		              layers[l].d_key_weights,
		              layers[l].d_key_m,
		              layers[l].d_key_v,
		              layers[l].key_gradient,
		              dd,
		              dim,
		              matrix_decay);
		update_tensor(layers[l].d_value_master,
		              layers[l].d_value_weights,
		              layers[l].d_value_m,
		              layers[l].d_value_v,
		              layers[l].value_gradient,
		              dd,
		              dim,
		              matrix_decay);
		update_tensor(layers[l].d_output_master,
		              layers[l].d_output_weights,
		              layers[l].d_output_m,
		              layers[l].d_output_v,
		              layers[l].output_gradient,
		              dd,
		              dim,
		              matrix_decay);
		update_tensor(layers[l].attention_scale_master,
		              layers[l].attention_scale,
		              layers[l].attention_moment_first,
		              layers[l].attention_moment_second,
		              layers[l].attention_scale_gradient,
		              dim,
		              dim,
		              0.0f);
		update_tensor(layers[l].feedforward_scale_master,
		              layers[l].feedforward_scale,
		              layers[l].feedforward_moment_first,
		              layers[l].feedforward_moment_second,
		              layers[l].feedforward_scale_gradient,
		              dim,
		              dim,
		              0.0f);

		if (layers[l].enable_moe && layers[l].expert_count > 0)
		{
			const size_t router_elems = dim * layers[l].expert_count;
			const size_t expert_elems = layers[l].expert_count * df;
			update_tensor(layers[l].d_router_master,
			              layers[l].d_router_weights,
			              layers[l].d_router_m,
			              layers[l].d_router_v,
			              layers[l].router_gradient,
			              router_elems,
			              dim,
			              matrix_decay);
			update_tensor(layers[l].d_expert_gate_master,
			              layers[l].d_expert_gate,
			              layers[l].d_expert_gate_m,
			              layers[l].d_expert_gate_v,
			              layers[l].expert_gate_gradient,
			              expert_elems,
			              dim,
			              matrix_decay);
			update_tensor(layers[l].d_expert_up_master,
			              layers[l].d_expert_up,
			              layers[l].d_expert_up_m,
			              layers[l].d_expert_up_v,
			              layers[l].expert_up_gradient,
			              expert_elems,
			              dim,
			              matrix_decay);
			update_tensor(layers[l].d_expert_down_master,
			              layers[l].d_expert_down,
			              layers[l].d_expert_down_m,
			              layers[l].d_expert_down_v,
			              layers[l].expert_down_gradient,
			              expert_elems,
			              ffn,
			              matrix_decay);
		}
		else
		{
			update_tensor(layers[l].d_gate_master,
			              layers[l].d_gate_weights,
			              layers[l].d_gate_m,
			              layers[l].d_gate_v,
			              layers[l].gate_gradient,
			              df,
			              dim,
			              matrix_decay);
			update_tensor(layers[l].d_up_master,
			              layers[l].d_up_weights,
			              layers[l].d_up_m,
			              layers[l].d_up_v,
			              layers[l].up_gradient,
			              df,
			              dim,
			              matrix_decay);
			update_tensor(layers[l].d_down_master,
			              layers[l].d_down_weights,
			              layers[l].d_down_m,
			              layers[l].d_down_v,
			              layers[l].down_gradient,
			              df,
			              ffn,
			              matrix_decay);
		}
	}

	if (!CUDA_CHECK(cudaGetLastError()))
	{
		return false;
	}
	if (!record_loss_event(readout_act, s))
	{
		return false;
	}
	if (gpu_portion && buffer_index >= 0 && buffer_index < 2 && !is_stream_capturing(s) &&
	    gpu_portion->compute_done[buffer_index])
	{
		const_cast<GpuPortion*>(gpu_portion)->compute_done_recorded[buffer_index] = true;
		return CUDA_CHECK(
		    cudaEventRecord(static_cast<cudaEvent_t>(gpu_portion->compute_done[buffer_index]), s));
	}
	return true;
}
