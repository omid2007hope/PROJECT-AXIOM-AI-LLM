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

#ifndef CORE_INCLUDE_MODELING_HPP
#define CORE_INCLUDE_MODELING_HPP

#include <cstdint>
#include <string_view>

class Modeling
{
public:
	// Computes total transformer parameter count for the active training profile
	static uint64_t estimate(std::string_view ingested_text);
};

#endif // CORE_INCLUDE_MODELING_HPP
