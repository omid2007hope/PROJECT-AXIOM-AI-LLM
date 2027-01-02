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

#ifndef CORE_INCLUDE_SIZE_OPTIMIZER_HPP
#define CORE_INCLUDE_SIZE_OPTIMIZER_HPP

#include <cstddef>
#include <cstdint>

#include "hardware.hpp"
#include "main.hpp"

struct LanguageModelSize
{
	uint64_t optimized_USLM = 0;
	uint64_t optimized_SLM = 0;
	uint64_t optimized_MLM = 0;
	uint64_t optimized_LLM = 0;
};

struct OptimizedTrainingConfig
{
	// Transformer architecture geometry (Tensor Core & GQA/MHA alignment guaranteed)
	uint32_t transformer_layer_count = 4;
	uint32_t embedding_dimension = 2048;
	uint32_t attention_head_count = 32;
	uint32_t kv_head_count = 8;
	uint32_t head_dimension = 64;
	uint32_t feedforward_dimension = 6144;
	uint32_t vocabulary_size = 32768;

	// Sequence, batching & optimizer hyperparameters
	size_t context_window_tokens = 1024;
	size_t gradient_accumulation_steps = 16;
	float learning_rate = 0.0003f;
	float max_gradient_norm = 1.0f;
	float adamw_beta2 = 0.95f;

	// Host RAM, streaming & KV-cache budgets
	size_t ram_buffer_tokens = 4194304;
	size_t mmap_chunk_bytes = 128ULL * 1024ULL * 1024ULL;
	uint32_t paged_cache_blocks = 2048;
	uint32_t cache_block_tokens = 16;
	uint32_t max_sequence_tokens = 32768;
	uint32_t worker_thread_count = 1;

	// Resulting exact parameter count and estimated training VRAM footprint
	uint64_t target_parameters = 0;
	uint64_t estimated_vram_bytes = 0;
};

class SizeOptimizer
{
public:
	static uint64_t optimize_size_regargaring_hardware(
	    LanguageModelSize& lms,
	    const CurrentHardwareSpec& spec,
	    ModelClassification model_classification,
	    OptimizedTrainingConfig* out_config = nullptr);
};

#endif // CORE_INCLUDE_SIZE_OPTIMIZER_HPP
