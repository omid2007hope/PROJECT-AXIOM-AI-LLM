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

#include "../include/modeling.hpp"

#include <iostream>

#include "../include/config.hpp"

// Computes total transformer parameter count for the active training profile
uint64_t Modeling::estimate(std::string_view ingested_text)
{
	if (ingested_text.empty())
	{
		std::cerr << "[!] Cannot estimate parameters: ingested text buffer is empty.\n";
		return 0ULL;
	}

	constexpr uint64_t embedding_dimension = config::token_dim;
	constexpr uint64_t kv_dimension = axiom::NUM_KV_HEADS * axiom::HEAD_DIM;

	// Tied embeddings + final RMSNorm
	constexpr uint64_t embedding_parameters =
	    config::default_vocabulary_size * embedding_dimension + embedding_dimension;

	// Per-layer: Q/K/V/O weights + Q/K/V biases, SwiGLU (gate/up/down), 2x RMSNorm
	constexpr uint64_t attention_parameters =
	    2 * embedding_dimension * (embedding_dimension + kv_dimension) +
	    (embedding_dimension + 2 * kv_dimension);
	constexpr uint64_t feedforward_parameters = 3 * embedding_dimension * axiom::FFN_DIM;
	constexpr uint64_t norm_parameters = 2 * embedding_dimension;

	constexpr uint64_t total_parameters =
	    embedding_parameters +
	    config::training_layer_count *
	        (attention_parameters + feedforward_parameters + norm_parameters);

	EstimatedModelTelemetry EMT {};
	EMT.e_parameter = total_parameters;

	return EMT.e_parameter;
}
