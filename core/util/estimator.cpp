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
	constexpr uint64_t kv_dimension = axiom::NUM_KV_HEADS * axiom::HEAD_DIM;

	// Tied embeddings + final RMSNorm
	const uint64_t embedding_parameters =
	    vocabulary_size * embedding_dimension + embedding_dimension;

	// Per-layer: Q/K/V/O weights + Q/K/V biases, SwiGLU (gate/up/down), 2x RMSNorm
	constexpr uint64_t attention_parameters =
	    2 * embedding_dimension * (embedding_dimension + kv_dimension) +
	    (embedding_dimension + 2 * kv_dimension);
	constexpr uint64_t feedforward_parameters = 3 * embedding_dimension * axiom::FFN_DIM;
	constexpr uint64_t norm_parameters = 2 * embedding_dimension;

	return embedding_parameters +
	       config::training_layer_count *
	           (attention_parameters + feedforward_parameters + norm_parameters);
}

float Modeling::estimate_time(uint64_t parameter_count, uint64_t size_bytes)
{
	(void)parameter_count;
	(void)size_bytes;

	return 0.0f;
}

// Populates telemetry (e_vocab_size, e_parameter, e_time) from the active vocabulary
bool Modeling::live_telemetry_estimator(
    const std::unordered_map<std::string, uint32_t>& main_dictionary,
    EstimatedModelTelemetry& telemetry,
    CurrentHardwareSpec& spec)
{
	const uint64_t estimated_vocab_size_byte = estimate_size(main_dictionary);

	telemetry.e_vocab_size = estimated_vocab_size_byte;
	telemetry.e_parameter = estimate_parameter(estimated_vocab_size_byte);
	telemetry.e_time = estimate_time(telemetry.e_parameter, telemetry.e_vocab_size);

	return true;
}
