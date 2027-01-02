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

#ifndef CORE_INCLUDE_ESTIMATOR_HPP
#define CORE_INCLUDE_ESTIMATOR_HPP

#include <cstdint>
#include <string>
#include <unordered_map>

#include "global.hpp"
#include "hardware.hpp"

class Modeling
{
private:
	static uint64_t estimate_size(const std::unordered_map<std::string, uint32_t>& main_dictionary);
	static uint64_t estimate_parameter(uint64_t vocabulary_size);
	static float estimate_time(uint64_t parameter_count,
	                           uint64_t size_bytes,
	                           const CurrentHardwareSpec& hardware_spec);

public:
	// Populates telemetry (e_vocab_size, e_parameter, e_time) from the active vocabulary
	static bool live_telemetry_estimator(
	    const std::unordered_map<std::string, uint32_t>& main_dictionary,
	    EstimatedModelTelemetry& telemetry,
	    const CurrentHardwareSpec& hardware_spec);
};

#endif // CORE_INCLUDE_ESTIMATOR_HPP
