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

#include "../include/size_optimizer.hpp"

#include <algorithm>

#include "../include/config.hpp"

uint64_t SizeOptimizer::optimize_size_regargaring_hardware(LanguageModelSize& lms,
                                                           const CurrentHardwareSpec& spec,
                                                           ModelClassification model_classification,
                                                           OptimizedTrainingConfig* out_config)
{
	// Full FP32 AdamW training footprint: ~18 bytes/param (FP32 master + BF16 copy + m + v + grad)
	constexpr uint64_t training_bytes_per_parameter = 18ULL;
	constexpr uint64_t gib = 1024ULL * 1024ULL * 1024ULL;
	constexpr uint64_t mib = 1024ULL * 1024ULL;

	// Use 75% of available VRAM (25% reserved for activations, scratch & OS headroom); CPU RAM fallback
	const uint64_t vram_budget_bytes =
	    (spec.vram_free_bytes > 0ULL) ? spec.vram_free_bytes : spec.vram_total_bytes;
	const uint64_t ram_budget_bytes =
	    (spec.ram_total_bytes > 0ULL) ? spec.ram_total_bytes : spec.ram_free_bytes;

	uint64_t usable_memory_bytes = 0ULL;
	if (vram_budget_bytes > 0ULL)
	{
		usable_memory_bytes = (vram_budget_bytes * 3ULL) / 4ULL;
	}
	else if (spec.ram_free_bytes > 0ULL)
	{
		usable_memory_bytes = spec.ram_free_bytes / 2ULL;
	}

	const uint64_t hardware_max_parameters = usable_memory_bytes / training_bytes_per_parameter;

	// Populate hardware-optimized tier ceilings bounded by standard 2027 tiers
	lms.optimized_LLM =
	    std::min(Standard_LanguageModelSize::Standard_LLM, hardware_max_parameters);
	lms.optimized_MLM =
	    std::min(Standard_LanguageModelSize::Standard_MLM, (hardware_max_parameters * 3ULL) / 4ULL);
	lms.optimized_SLM =
	    std::min(Standard_LanguageModelSize::Standard_SLM, hardware_max_parameters / 2ULL);
	lms.optimized_USLM =
	    std::min(Standard_LanguageModelSize::Standard_USLM, hardware_max_parameters / 4ULL);

	uint64_t selected_budget = lms.optimized_USLM;
	switch (model_classification)
	{
		case ModelClassification::USLM:
			selected_budget = lms.optimized_USLM;
			break;
		case ModelClassification::SLM:
			selected_budget = lms.optimized_SLM;
			break;
		case ModelClassification::MLM:
			selected_budget = lms.optimized_MLM;
			break;
		case ModelClassification::LLM:
		case ModelClassification::ULLM:
			selected_budget = lms.optimized_LLM;
			break;
	}

	if (out_config == nullptr)
	{
		return selected_budget;
	}

	// Build a runtime-optimal, Tensor-Core-aligned configuration for the detected hardware
	OptimizedTrainingConfig optimal {};
	optimal.head_dimension = static_cast<uint32_t>(axiom::HEAD_DIM); // 64 (<= MAX_HEAD_DIM)

	// 1. Select Tensor-Core-aligned embedding, FFN, and head geometry from parameter budget & VRAM
	if (selected_budget < 80'000'000ULL || (vram_budget_bytes > 0ULL && vram_budget_bytes < 6ULL * gib))
	{
		optimal.embedding_dimension = 512U;
		optimal.attention_head_count = 8U;
		optimal.kv_head_count = 2U;
		optimal.feedforward_dimension = 1536U; // 3 * D, 256-aligned
		optimal.vocabulary_size = 16384U;      // 128-aligned
	}
	else if (selected_budget < 200'000'000ULL ||
	         (vram_budget_bytes > 0ULL && vram_budget_bytes < 10ULL * gib))
	{
		optimal.embedding_dimension = 1024U;
		optimal.attention_head_count = 16U;
		optimal.kv_head_count = 4U;
		optimal.feedforward_dimension = 3072U; // 3 * D, 256-aligned
		optimal.vocabulary_size = 32768U;      // 128-aligned
	}
	else if (selected_budget < 1'200'000'000ULL ||
	         (vram_budget_bytes > 0ULL && vram_budget_bytes < 32ULL * gib))
	{
		optimal.embedding_dimension = 2048U;
		optimal.attention_head_count = 32U;
		optimal.kv_head_count = 8U;
		optimal.feedforward_dimension = 6144U; // 3 * D, 256-aligned
		optimal.vocabulary_size = 32768U;      // 128-aligned
	}
	else if (selected_budget < 4'000'000'000ULL)
	{
		optimal.embedding_dimension = 3072U;
		optimal.attention_head_count = 48U;
		optimal.kv_head_count = 8U;
		optimal.feedforward_dimension = 9216U; // 3 * D, 256-aligned
		optimal.vocabulary_size = 65536U;      // 128-aligned
	}
	else
	{
		optimal.embedding_dimension = 4096U;
		optimal.attention_head_count = 64U;
		optimal.kv_head_count = 8U;
		optimal.feedforward_dimension = 12288U; // 3 * D, 256-aligned
		optimal.vocabulary_size = axiom::VOCAB_SIZE;
	}

	// 2. Solve layer count (L) to fit the exact GPU training footprint (4*D*D MHA + 3*D*FFN + 2*D)
	const uint64_t dim = optimal.embedding_dimension;
	const uint64_t embedding_parameters =
	    static_cast<uint64_t>(optimal.vocabulary_size) * dim + dim;
	const uint64_t per_layer_parameters =
	    4ULL * dim * dim + 3ULL * dim * optimal.feedforward_dimension + 2ULL * dim;

	uint32_t optimal_layers = 2U;
	if (selected_budget > embedding_parameters && per_layer_parameters > 0ULL)
	{
		const uint64_t fitted_layers =
		    (selected_budget - embedding_parameters) / per_layer_parameters;
		optimal_layers = static_cast<uint32_t>(std::clamp<uint64_t>(fitted_layers, 2ULL, 32ULL));
	}
	optimal.transformer_layer_count = optimal_layers;
	optimal.target_parameters =
	    embedding_parameters + static_cast<uint64_t>(optimal_layers) * per_layer_parameters;
	optimal.estimated_vram_bytes = optimal.target_parameters * training_bytes_per_parameter;

	// 3. Scale context window & gradient accumulation to keep effective batch ~16K-32K tokens
	if (vram_budget_bytes >= 40ULL * gib)
	{
		optimal.context_window_tokens = 4096U;
		optimal.paged_cache_blocks = 8192U;
	}
	else if (vram_budget_bytes >= 20ULL * gib)
	{
		optimal.context_window_tokens = 2048U;
		optimal.paged_cache_blocks = 4096U;
	}
	else if (vram_budget_bytes >= 8ULL * gib)
	{
		optimal.context_window_tokens = 1024U;
		optimal.paged_cache_blocks = 2048U;
	}
	else
	{
		optimal.context_window_tokens = 512U;
		optimal.paged_cache_blocks = 512U;
	}
	optimal.cache_block_tokens = static_cast<uint32_t>(axiom::PAGED_BLOCK_SIZE);
	optimal.max_sequence_tokens = optimal.paged_cache_blocks * optimal.cache_block_tokens;
	optimal.gradient_accumulation_steps =
	    std::clamp<size_t>(16384U / optimal.context_window_tokens, 4U, 32U);

	// 4. Scaling-law peak learning rate by model parameter scale
	if (optimal.target_parameters < 150'000'000ULL)
	{
		optimal.learning_rate = 0.0006f;
	}
	else if (optimal.target_parameters < 1'000'000'000ULL)
	{
		optimal.learning_rate = 0.0003f;
	}
	else if (optimal.target_parameters < 7'000'000'000ULL)
	{
		optimal.learning_rate = 0.00015f;
	}
	else
	{
		optimal.learning_rate = 0.0001f;
	}
	optimal.max_gradient_norm = config::max_gradient_norm;
	optimal.adamw_beta2 = config::adamw_beta2;

	// 5. Scale host RAM streaming buffers & CPU worker threads (ram_buffer_tokens % context == 0)
	if (ram_budget_bytes >= 32ULL * gib)
	{
		optimal.ram_buffer_tokens = 8388608U; // 8M tokens (~32 MB)
		optimal.mmap_chunk_bytes = 256ULL * mib;
	}
	else if (ram_budget_bytes >= 12ULL * gib)
	{
		optimal.ram_buffer_tokens = 4194304U; // 4M tokens (~16 MB)
		optimal.mmap_chunk_bytes = 128ULL * mib;
	}
	else
	{
		optimal.ram_buffer_tokens = 2097152U; // 2M tokens (~8 MB)
		optimal.mmap_chunk_bytes = 64ULL * mib;
	}
	optimal.ram_buffer_tokens -= (optimal.ram_buffer_tokens % optimal.context_window_tokens);

	optimal.worker_thread_count =
	    (spec.cpu_thread_count > 2U) ? (spec.cpu_thread_count - 2U) : std::max(1U, spec.cpu_thread_count);

	*out_config = optimal;
	return selected_budget;
}
