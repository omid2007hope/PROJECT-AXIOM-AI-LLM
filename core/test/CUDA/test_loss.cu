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

// test loss for anomaly at kernel level

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#include <iostream>
#include <vector>

#include "../../include/shared_params.h"
#include "../../src/CUDA/gpu/download.cuh"
#include "../../src/CUDA/gpu/upload.cuh"
#include "../../src/CUDA/kernel/backward_pass.cuh"
#include "../../src/CUDA/kernel/forward_pass.cuh"
#include "../../src/CUDA/util/caching_allocator.cuh"
#include "../../src/CUDA/util/gpu_types.cuh"
#include "../../src/CUDA/util/memory_allocation.cuh"

// ─── ANSI Terminal Color Formatting ──────────────────────────────────────────
#define COLOR_RED "\033[31m"
#define COLOR_GREEN "\033[32m"
#define COLOR_RESET "\033[0m"

// ─── Range & Finite Assertion Helpers ────────────────────────────────────────
static bool check_scalar_bounds(float actual_value,
                                float minimum_bound,
                                float maximum_bound,
                                const char* check_label)
{
	if (!std::isfinite(actual_value) || actual_value < minimum_bound ||
	    actual_value > maximum_bound)
	{
		std::cerr << COLOR_RED << "  [FAIL] " << check_label << ": " << actual_value << " outside ["
		          << minimum_bound << ", " << maximum_bound << "]" << COLOR_RESET << "\n";
		return false;
	}
	std::cout << COLOR_GREEN << "  [PASS] " << check_label << ": " << actual_value
	          << " is within bounds" << COLOR_RESET << "\n";
	return true;
}

static bool check_tensor_bounds(const std::vector<float>& tensor,
                                float minimum_bound,
                                float maximum_bound,
                                const char* check_label)
{
	float observed_min = 1e30f;
	float observed_max = -1e30f;
	bool elements_valid = true;

	for (float value : tensor)
	{
		if (!std::isfinite(value) || value < minimum_bound || value > maximum_bound)
		{
			elements_valid = false;
			observed_min = value;
			observed_max = value;
			break;
		}
		observed_min = std::min(observed_min, value);
		observed_max = std::max(observed_max, value);
	}

	if (!elements_valid)
	{
		std::cerr << COLOR_RED << "  [FAIL] " << check_label
		          << " contains invalid or out-of-bounds value. Sample: " << observed_min
		          << " outside [" << minimum_bound << ", " << maximum_bound << "]" << COLOR_RESET
		          << "\n";
		return false;
	}

	std::cout << COLOR_GREEN << "  [PASS] " << check_label << " (all " << tensor.size()
	          << " elements in range [" << observed_min << ", " << observed_max << "])"
	          << COLOR_RESET << "\n";
	return true;
}

// ─── Kernel Simulator for Domain A ───────────────────────────────────────────
__global__ static void simulate_step_loss_kernel(float* loss_buffer, float step_loss)
{
	if (threadIdx.x == 0 && blockIdx.x == 0)
	{
		atomicAdd(&loss_buffer[telemetry_loss], step_loss);
	}
}

// ─── Test 1: Two-Domain Differential Loss Verification ───────────────────────
static bool test_differential_loss_domains()
{
	std::cout << "[Test] Two-Domain Differential Loss Verification\n";

	const size_t slot_bytes = telemetry_slot_count * sizeof(float);
	const float expected_step_loss = 2.302585f; // Analytical -log(0.1)

	GpuActivations activations = {};
	activations.d_loss = allocate_vram(slot_bytes, nullptr);
	cudaMemset(activations.d_loss, 0, slot_bytes);

	// ── 1. Failure Domain A: Kernel & Math Execution ──
	simulate_step_loss_kernel<<<1, 1>>>(static_cast<float*>(activations.d_loss),
	                                    expected_step_loss);
	cudaDeviceSynchronize();

	// Direct raw device inspection (isolates math from host pipeline)
	float raw_device_loss = 0.0f;
	cudaMemcpy(&raw_device_loss, activations.d_loss, sizeof(float), cudaMemcpyDeviceToHost);

	bool domain_a_valid = std::isfinite(raw_device_loss) && raw_device_loss >= 0.0f;
	if (!domain_a_valid)
	{
		std::cerr
		    << COLOR_RED
		    << "  [FAIL] Domain A (Compute Kernel): Math produced NaN, Inf, or negative value: "
		    << raw_device_loss << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN << "  [PASS] Domain A (Compute Kernel): Raw loss valid ("
	          << raw_device_loss << ")" << COLOR_RESET << "\n";

	// ── 2. Failure Domain B: State Plumbing & Routing ──
	float host_slots[telemetry_slot_count] = {};
	bool download_success = download_telemetry(&activations, host_slots);

	if (!download_success)
	{
		std::cerr << COLOR_RED << "  [FAIL] Domain B (Pipeline Plumbing): download_telemetry failed"
		          << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}

	float current_loss = host_slots[telemetry_loss];
	bool domain_b_valid = std::isfinite(current_loss) && current_loss >= 0.0f;
	if (!domain_b_valid)
	{
		std::cerr
		    << COLOR_RED
		    << "  [FAIL] Domain B (Pipeline Plumbing): Memory corruption or invalid slot value: "
		    << current_loss << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN
	          << "  [PASS] Domain B (Pipeline Plumbing): Slot propagated successfully ("
	          << current_loss << ")" << COLOR_RESET << "\n";

	// ── 3. Differential Identity Check: Domain A vs Domain B ──
	constexpr float float_epsilon = 1e-6f;
	float absolute_difference = std::abs(current_loss - raw_device_loss);
	bool identity_valid = absolute_difference < float_epsilon;

	if (!identity_valid)
	{
		std::cerr << COLOR_RED
		          << "  [FAIL] Routing Logic: current_loss diverged from raw_loss (diff = "
		          << absolute_difference << ")" << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN
	          << "  [PASS] Differential Check: Identity holds (|loss[0] - current_loss| < 1e-6)"
	          << COLOR_RESET << "\n";

	// ── 4. Pipeline Invariant Check: d_loss reset in VRAM ──
	float reset_check_value = -1.0f;
	cudaMemcpy(&reset_check_value, activations.d_loss, sizeof(float), cudaMemcpyDeviceToHost);
	bool reset_valid = (reset_check_value == 0.0f);

	if (!reset_valid)
	{
		std::cerr << COLOR_RED
		          << "  [FAIL] Pipeline Invariant: d_loss was not reset to 0 in VRAM after download"
		          << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN
	          << "  [PASS] Pipeline Invariant: d_loss successfully reset to 0 in VRAM"
	          << COLOR_RESET << "\n";

	free_gpu_activations(&activations);
	return domain_a_valid && domain_b_valid && identity_valid && reset_valid;
}

// ─── Test 2: SwiGLU Backward Exact Analytical Parity ─────────────────────────
static bool test_swiglu_gradient_bounds()
{
	std::cout << "[Test] SwiGLU Backward Analytical Gradient Parity\n";

	const size_t total_elements = 256;
	const size_t byte_count_bf16 = total_elements * sizeof(__nv_bfloat16);
	const size_t byte_count_float = total_elements * sizeof(float);

	// 1. Varied positive and negative host inputs spanning non-linear regimes
	std::vector<__nv_bfloat16> host_grad(total_elements);
	std::vector<__nv_bfloat16> host_gate(total_elements);
	std::vector<__nv_bfloat16> host_up(total_elements);
	for (size_t i = 0; i < total_elements; ++i)
	{
		float idx = static_cast<float>(static_cast<int>(i) - 128) / 32.0f;
		host_grad[i] = __float2bfloat16(((i % 2 == 0) ? 0.75f : -0.5f) * (1.0f + 0.1f * (i % 5)));
		host_gate[i] = __float2bfloat16(idx);
		host_up[i] = __float2bfloat16(0.5f * std::cos(idx));
	}

	// 2. Device Memory Allocation
	void* device_grad = nullptr;
	void* device_gate = nullptr;
	void* device_up = nullptr;
	void* device_grad_gate = nullptr;
	void* device_grad_up = nullptr;

	cudaMalloc(&device_grad, byte_count_bf16);
	cudaMalloc(&device_gate, byte_count_bf16);
	cudaMalloc(&device_up, byte_count_bf16);
	cudaMalloc(&device_grad_gate, byte_count_float);
	cudaMalloc(&device_grad_up, byte_count_float);

	// 3. Upload Host Data to Device
	cudaMemcpy(device_grad, host_grad.data(), byte_count_bf16, cudaMemcpyHostToDevice);
	cudaMemcpy(device_gate, host_gate.data(), byte_count_bf16, cudaMemcpyHostToDevice);
	cudaMemcpy(device_up, host_up.data(), byte_count_bf16, cudaMemcpyHostToDevice);

	// 4. Execute CUDA Kernel / Function
	bool execution_success = swiglu_backward(device_grad,
	                                         device_gate,
	                                         device_up,
	                                         device_grad_gate,
	                                         device_grad_up,
	                                         total_elements,
	                                         nullptr);

	cudaDeviceSynchronize();

	// 5. Download Device Results to Host
	std::vector<float> host_result_gate(total_elements, 0.0f);
	std::vector<float> host_result_up(total_elements, 0.0f);
	cudaMemcpy(host_result_gate.data(), device_grad_gate, byte_count_float, cudaMemcpyDeviceToHost);
	cudaMemcpy(host_result_up.data(), device_grad_up, byte_count_float, cudaMemcpyDeviceToHost);

	// 6. Deterministic Cleanup of Device VRAM
	cudaFree(device_grad);
	cudaFree(device_gate);
	cudaFree(device_up);
	cudaFree(device_grad_gate);
	cudaFree(device_grad_up);

	if (!execution_success)
	{
		std::cerr << COLOR_RED << "  [FAIL] swiglu_backward returned false" << COLOR_RESET << "\n";
		return false;
	}

	// 7. Verify element-by-element parity against analytical FP64 derivatives
	float max_gate_err = 0.0f;
	float max_up_err = 0.0f;
	for (size_t i = 0; i < total_elements; ++i)
	{
		double dy = static_cast<double>(__bfloat162float(host_grad[i]));
		double g = static_cast<double>(__bfloat162float(host_gate[i]));
		double u = static_cast<double>(__bfloat162float(host_up[i]));
		double sig = 1.0 / (1.0 + std::exp(-g));
		double silu = g * sig;
		double expected_du = dy * silu;
		double expected_dg = dy * u * (sig * (1.0 + g * (1.0 - sig)));
		max_gate_err =
		    std::max(max_gate_err, static_cast<float>(std::abs(host_result_gate[i] - expected_dg)));
		max_up_err =
		    std::max(max_up_err, static_cast<float>(std::abs(host_result_up[i] - expected_du)));
	}

	bool gate_valid =
	    check_tensor_bounds(host_result_gate, -10.0f, 10.0f, "Gate Gradient Tensor") &&
	    check_scalar_bounds(max_gate_err, 0.0f, 1e-3f, "Gate Analytical Max Error");
	bool up_valid = check_tensor_bounds(host_result_up, -10.0f, 10.0f, "Up Gradient Tensor") &&
	                check_scalar_bounds(max_up_err, 0.0f, 1e-3f, "Up Analytical Max Error");

	return gate_valid && up_valid;
}

// ─── Test 4: Real Cross-Entropy Forward & Backward CPU Reference Parity ──────
static bool test_cross_entropy_forward_backward()
{
	std::cout << "[Test] Cross-Entropy Forward/Backward Parity + <PAD>/<UNK> Masking\n";

	const size_t vocab_size = 64;
	const size_t hidden_dim = 16;
	const size_t seq_len = 8;
	const size_t input_dim = seq_len * hidden_dim;

	GpuPortion portion {};
	GpuEmbeddings embeddings {};
	GpuWeights weights {};
	GpuActivations activations {};

	if (!allocate_gpu_embeddings(&embeddings, vocab_size, hidden_dim) ||
	    !allocate_transformer_weights(&weights, hidden_dim, hidden_dim * 2, 1, 42))
	{
		std::cerr << COLOR_RED << "  [FAIL] GPU allocation failed" << COLOR_RESET << "\n";
		free_gpu_weights(&weights);
		free_gpu_embeddings(&embeddings);
		return false;
	}

	// Sequence includes <PAD>(0) and <UNK>(1) as targets at t=1 and t=2 (must be masked!)
	const uint32_t token_ids[seq_len] = {2, 3, 0, 1, 4, 5, 6, 7};
	const uint32_t final_target = 8;
	std::vector<__nv_bfloat16> target_buf(hidden_dim, __float2bfloat16(0.0f));
	std::memcpy(target_buf.data(), &final_target, sizeof(uint32_t));

	bool ok = upload_tokens_to_gpu(token_ids, seq_len, target_buf.data(), hidden_dim, &portion, 0);
	ok = ok &&
	     forward_pass_with_embeddings(
	         &portion, &embeddings, &weights, &activations, input_dim, hidden_dim, 0, true, false);
	cudaDeviceSynchronize();

	if (!ok)
	{
		std::cerr << COLOR_RED << "  [FAIL] forward_pass_with_embeddings setup failed"
		          << COLOR_RESET << "\n";
		free_gpu(&portion);
		free_gpu_weights(&weights);
		free_gpu_activations(&activations);
		free_gpu_embeddings(&embeddings);
		return false;
	}

	// Download exact BF16 gathered hidden states and BF16 embedding table for FP64 reference
	std::vector<__nv_bfloat16> h_hidden(seq_len * hidden_dim);
	std::vector<__nv_bfloat16> h_table(vocab_size * hidden_dim);
	cudaMemcpy(h_hidden.data(),
	           portion.d_context_window[0],
	           h_hidden.size() * sizeof(__nv_bfloat16),
	           cudaMemcpyDeviceToHost);
	cudaMemcpy(h_table.data(),
	           embeddings.d_table,
	           h_table.size() * sizeof(__nv_bfloat16),
	           cudaMemcpyDeviceToHost);

	double ref_loss_sum = 0.0;
	size_t valid_targets = 0;
	for (size_t t = 0; t < seq_len; ++t)
	{
		uint32_t tgt = (t + 1 < seq_len) ? token_ids[t + 1] : final_target;
		if (tgt == 0u || tgt == 1u || tgt >= vocab_size)
		{
			continue; // Both <PAD> (0) and <UNK> (1) must be excluded from loss
		}
		double sum_sq = 0.0;
		for (size_t d = 0; d < hidden_dim; ++d)
		{
			double v = static_cast<double>(__bfloat162float(h_hidden[t * hidden_dim + d]));
			sum_sq += v * v;
		}
		double inv_rms = 1.0 / std::sqrt(sum_sq / static_cast<double>(hidden_dim) +
		                                 static_cast<double>(axiom::NORM_EPSILON));
		std::vector<double> normed(hidden_dim);
		for (size_t d = 0; d < hidden_dim; ++d)
		{
			double v = static_cast<double>(__bfloat162float(h_hidden[t * hidden_dim + d]));
			normed[d] = static_cast<double>(
			    __bfloat162float(__float2bfloat16(static_cast<float>(v * inv_rms))));
		}

		// Compute logits for v in [1..V-1] (excluding <PAD>=0 from softmax!)
		double max_logit = -1e30;
		std::vector<double> logits(vocab_size, -1e30);
		for (size_t v = 1; v < vocab_size; ++v)
		{
			double dot = 0.0;
			for (size_t d = 0; d < hidden_dim; ++d)
			{
				dot +=
				    normed[d] * static_cast<double>(__bfloat162float(h_table[v * hidden_dim + d]));
			}
			logits[v] = dot;
			max_logit = std::max(max_logit, dot);
		}
		double sum_exp = 0.0;
		for (size_t v = 1; v < vocab_size; ++v)
		{
			sum_exp += std::exp(logits[v] - max_logit);
		}
		double nll = -(logits[tgt] - max_logit - std::log(sum_exp));
		ref_loss_sum += nll;
		++valid_targets;
	}
	const double cpu_ref_loss =
	    (valid_targets > 0) ? (ref_loss_sum / static_cast<double>(valid_targets)) : 0.0;

	double eval_loss = -1.0;
	bool eval_ok = evaluate_sequence_loss(
	    &portion, &embeddings, &activations, seq_len, hidden_dim, 0, &eval_loss);

	bool bwd_ok = backward_pass_with_embeddings(&portion,
	                                            &embeddings,
	                                            &weights,
	                                            &activations,
	                                            input_dim,
	                                            hidden_dim,
	                                            0.001f,
	                                            0,
	                                            true,
	                                            true,
	                                            false);
	float telemetry[telemetry_slot_count] = {};
	bool tel_ok = bwd_ok && download_telemetry(&activations, telemetry);
	uint32_t pred_id = 0;
	if (activations.d_pred_id)
	{
		cudaMemcpy(&pred_id, activations.d_pred_id, sizeof(uint32_t), cudaMemcpyDeviceToHost);
	}

	free_gpu(&portion);
	free_gpu_weights(&weights);
	free_gpu_activations(&activations);
	free_gpu_embeddings(&embeddings);

	const float eval_diff = static_cast<float>(std::abs(eval_loss - cpu_ref_loss));
	const float bwd_diff =
	    static_cast<float>(std::abs(static_cast<double>(telemetry[telemetry_loss]) - cpu_ref_loss));
	bool passed =
	    eval_ok && tel_ok &&
	    check_scalar_bounds(eval_diff, 0.0f, 0.02f, "evaluate_sequence_loss vs FP64 CPU CE") &&
	    check_scalar_bounds(
	        bwd_diff, 0.0f, 0.02f, "backward_pass_with_embeddings loss vs FP64 CPU CE") &&
	    check_scalar_bounds(
	        telemetry[telemetry_gradient_square], 1e-8f, 1e6f, "CE Backward Gradient L2^2") &&
	    check_scalar_bounds(
	        telemetry[telemetry_nonfinite], 0.0f, 0.0f, "CE Backward Non-Finite Count");
	if (pred_id < 1u || pred_id >= vocab_size)
	{
		std::cerr << COLOR_RED << "  [FAIL] Live d_pred_id out of [1, V-1]: " << pred_id
		          << COLOR_RESET << "\n";
		passed = false;
	}
	else
	{
		std::cout << COLOR_GREEN << "  [PASS] Live d_pred_id valid and non-PAD: " << pred_id
		          << COLOR_RESET << "\n";
	}
	return passed;
}

// ─── Test 3: Multi-Step Telemetry Accumulation & Reduction ───────────────────
static bool test_telemetry_loss_bounds()
{
	std::cout << "[Test] Multi-Step Telemetry Accumulation & Reduction\n";

	const size_t slot_bytes = telemetry_slot_count * sizeof(float);
	const size_t step_count = 4;
	const float per_step_loss = 2.302585f;
	const float expected_accumulated_sum = per_step_loss * static_cast<float>(step_count);

	GpuActivations activations = {};
	activations.d_loss = allocate_vram(slot_bytes, nullptr);
	cudaMemset(activations.d_loss, 0, slot_bytes);

	// Simulate step_count training iterations accumulating into slot 0
	for (size_t step = 0; step < step_count; ++step)
	{
		simulate_step_loss_kernel<<<1, 1>>>(static_cast<float*>(activations.d_loss), per_step_loss);
	}
	cudaDeviceSynchronize();

	// Download accumulated telemetry through the official pipeline
	float host_telemetry[telemetry_slot_count] = {};
	bool download_success = download_telemetry(&activations, host_telemetry);

	if (!download_success)
	{
		std::cerr << COLOR_RED << "  [FAIL] download_telemetry returned false" << COLOR_RESET
		          << "\n";
		free_gpu_activations(&activations);
		return false;
	}

	// 1. Verify Accumulated Sum Ingestion
	float downloaded_sum = host_telemetry[telemetry_loss];
	constexpr float epsilon = 1e-5f;
	bool sum_matches = std::abs(downloaded_sum - expected_accumulated_sum) < epsilon;

	if (!sum_matches)
	{
		std::cerr << COLOR_RED << "  [FAIL] Accumulator mismatch: got " << downloaded_sum
		          << ", expected " << expected_accumulated_sum << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN << "  [PASS] Accumulated Loss Sum (" << step_count
	          << " steps): " << downloaded_sum << COLOR_RESET << "\n";

	// 2. Verify Host-Side Mean Loss Reduction (Exact same calculation as training.cpp:318)
	float reduced_mean_loss = downloaded_sum / static_cast<float>(step_count);
	bool mean_matches = std::abs(reduced_mean_loss - per_step_loss) < epsilon;

	if (!mean_matches)
	{
		std::cerr << COLOR_RED << "  [FAIL] Mean loss reduction mismatch: got " << reduced_mean_loss
		          << ", expected " << per_step_loss << COLOR_RESET << "\n";
		free_gpu_activations(&activations);
		return false;
	}
	std::cout << COLOR_GREEN << "  [PASS] Mean Loss Reduction: " << reduced_mean_loss
	          << " matches per-step target (" << per_step_loss << ")" << COLOR_RESET << "\n";

	// 3. Verify Health Invariants (No NaNs/Infs)
	bool anomaly_free =
	    check_scalar_bounds(host_telemetry[telemetry_nonfinite], 0.0f, 0.0f, "Non-finite Count");

	free_gpu_activations(&activations);
	return sum_matches && mean_matches && anomaly_free;
}

int main()
{
	std::cout << "========================================\n";
	std::cout << "Running CUDA Kernel Loss & Gradient Tests\n";
	std::cout << "========================================\n";

	int passed_tests = 0;
	int failed_tests = 0;

	if (test_differential_loss_domains())
	{
		++passed_tests;
	}
	else
	{
		++failed_tests;
	}

	if (test_swiglu_gradient_bounds())
	{
		++passed_tests;
	}
	else
	{
		++failed_tests;
	}

	if (test_telemetry_loss_bounds())
	{
		++passed_tests;
	}
	else
	{
		++failed_tests;
	}

	if (test_cross_entropy_forward_backward())
	{
		++passed_tests;
	}
	else
	{
		++failed_tests;
	}

	std::cout << "----------------------------------------\n";
	std::cout << "Summary: " << COLOR_GREEN << passed_tests << " Passed" << COLOR_RESET << ", "
	          << (failed_tests > 0 ? COLOR_RED : COLOR_GREEN) << failed_tests << " Failed"
	          << COLOR_RESET << "\n";

	return (failed_tests == 0) ? 0 : 1;
}
