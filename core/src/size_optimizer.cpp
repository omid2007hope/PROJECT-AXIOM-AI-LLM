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

uint64_t SizeOptimizer::optimize_size_regargaring_hardware(LanguageModelSize& lms,
                                                           const CurrentHardwareSpec& spec,
                                                           ModelClassification model_classification)
{
	// Full FP32 AdamW training footprint: ~18 bytes/param (FP32 master + BF16 copy + m + v + grad)
	constexpr uint64_t training_bytes_per_parameter = 18ULL;

	// Use 75% of available VRAM (25% reserved for activations, scratch & OS headroom); CPU RAM fallback
	const uint64_t vram_budget_bytes =
	    (spec.vram_free_bytes > 0ULL) ? spec.vram_free_bytes : spec.vram_total_bytes;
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

	// Return the hardware-optimized parameter ceiling for the live ModelClassification
	switch (model_classification)
	{
		case ModelClassification::USLM:
			return lms.optimized_USLM;
		case ModelClassification::SLM:
			return lms.optimized_SLM;
		case ModelClassification::MLM:
			return lms.optimized_MLM;
		case ModelClassification::LLM:
		case ModelClassification::ULLM:
			return lms.optimized_LLM;
	}

	return lms.optimized_USLM;
}
