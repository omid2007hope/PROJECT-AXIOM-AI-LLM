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

#include "../include/estimator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../include/config.hpp"

uint64_t Modeling::estimate_size(const std::unordered_map<std::string, uint32_t>& main_dictionary)
{
	// Matches AXVK serialization layout: 4-byte magic + uint64_t count + per-entry (len + bytes + id)
	uint64_t total_bytes = 4ULL + sizeof(uint64_t);

	for (const auto& [word, token_id] : main_dictionary)
	{
		total_bytes += sizeof(uint32_t) + word.size() + sizeof(token_id);
	}

	return total_bytes;
}

uint64_t Modeling::estimate_parameter(uint64_t vocabulary_size)
{
	constexpr uint64_t embedding_dimension = config::token_dim;

	// Match AI::resize_vocabulary GPU embedding table allocation (8-aligned, [default_vocabulary_size, VOCAB_SIZE])
	const uint64_t aligned_vocabulary = ((vocabulary_size + 7ULL) / 8ULL) * 8ULL;
	const uint64_t allocated_vocabulary = std::min<uint64_t>(
	    axiom::VOCAB_SIZE,
	    std::max<uint64_t>(config::default_vocabulary_size, aligned_vocabulary));

	// Tied embeddings (d_table) + final RMSNorm (final_scale)
	const uint64_t embedding_parameters =
	    allocated_vocabulary * embedding_dimension + embedding_dimension;

	// Match allocate_transformer_weights: full MHA Q/K/V/O (4 * D * D, no biases), SwiGLU (3 * D * FFN), 2x RMSNorm
	constexpr uint64_t attention_parameters = 4ULL * embedding_dimension * embedding_dimension;
	constexpr uint64_t feedforward_parameters = 3ULL * embedding_dimension * axiom::FFN_DIM;
	constexpr uint64_t norm_parameters = 2ULL * embedding_dimension;

	return embedding_parameters +
	       config::training_layer_count *
	           (attention_parameters + feedforward_parameters + norm_parameters);
}

float Modeling::estimate_time(uint64_t parameter_count,
                              uint64_t size_bytes,
                              const CurrentHardwareSpec& hardware_spec)
{
	if (parameter_count == 0ULL)
	{
		return 0.0f;
	}

	// Baseline token budget per pass: at least one full gradient-accumulated step
	constexpr uint64_t tokens_per_step =
	    static_cast<uint64_t>(config::context_window_size) * config::gradient_accumulation_default;
	const uint64_t estimated_tokens = std::max<uint64_t>(tokens_per_step, size_bytes);

	// Transformer training FLOPs ~= 6 * N * D (forward 2N + backward 4N)
	const double total_flops =
	    6.0 * static_cast<double>(parameter_count) * static_cast<double>(estimated_tokens);

	// Effective compute throughput (35% MFU on GPU, or ~32 GFLOP/s per CPU thread fallback)
	double effective_flops_per_second = 0.0;
	if (hardware_spec.peak_dense_tflops > 0.0)
	{
		constexpr double assumed_mfu = 0.35;
		effective_flops_per_second = hardware_spec.peak_dense_tflops * 1e12 * assumed_mfu;
	}
	else if (hardware_spec.cpu_thread_count > 0U)
	{
		constexpr double cpu_flops_per_thread = 32e9;
		effective_flops_per_second =
		    static_cast<double>(hardware_spec.cpu_thread_count) * cpu_flops_per_thread;
	}
	else
	{
		return 0.0f;
	}

	double estimated_seconds = total_flops / effective_flops_per_second;

	// Memory-bandwidth Roofline floor (FP32 AdamW state ~16 bytes/param per optimizer step)
	if (hardware_spec.peak_bandwidth_gbps > 0.0)
	{
		constexpr double assumed_bandwidth_efficiency = 0.60;
		constexpr double bytes_per_parameter = 16.0;
		const double optimizer_steps =
		    std::max(1.0,
		             static_cast<double>(estimated_tokens) / static_cast<double>(tokens_per_step));
		const double total_memory_bytes =
		    optimizer_steps * static_cast<double>(parameter_count) * bytes_per_parameter;
		const double memory_seconds =
		    total_memory_bytes /
		    (hardware_spec.peak_bandwidth_gbps * 1e9 * assumed_bandwidth_efficiency);
		estimated_seconds = std::max(estimated_seconds, memory_seconds);
	}

	return (std::isfinite(estimated_seconds) && estimated_seconds > 0.0)
	           ? static_cast<float>(estimated_seconds)
	           : 0.0f;
}

// Populates telemetry (e_vocab_size, e_parameter, e_time) from the active vocabulary
bool Modeling::live_telemetry_estimator(
    const std::unordered_map<std::string, uint32_t>& main_dictionary,
    EstimatedModelTelemetry& telemetry,
    const CurrentHardwareSpec& hardware_spec)
{
	telemetry = {};
	if (main_dictionary.empty())
	{
		return false;
	}

	telemetry.e_vocab_size = estimate_size(main_dictionary);
	telemetry.e_parameter = estimate_parameter(static_cast<uint64_t>(main_dictionary.size()));
	telemetry.e_time = estimate_time(telemetry.e_parameter, telemetry.e_vocab_size, hardware_spec);

	return true;
}
