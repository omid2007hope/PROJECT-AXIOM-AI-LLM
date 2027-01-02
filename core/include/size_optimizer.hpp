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

#ifndef SIZE_OPTIMIZER
#define SIZE_OPTIMIZER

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

class SizeOptimizer
{
public:
	static uint64_t optimize_size_regargaring_hardware(LanguageModelSize& lms,
	                                                   const CurrentHardwareSpec& spec,
	                                                   ModelClassification model_classification);
};

#endif
