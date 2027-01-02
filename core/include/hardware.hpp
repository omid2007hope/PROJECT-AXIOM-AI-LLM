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

#ifndef CORE_INCLUDE_HARDWARE_HPP
#define CORE_INCLUDE_HARDWARE_HPP

#include <cstdint>
#include <string>

struct CurrentHardwareSpec
{
	std::string gpu_name;
	uint64_t vram_total_bytes = 0;
	uint64_t vram_free_bytes = 0;
	int compute_major = 0;
	int compute_minor = 0;
	double peak_bandwidth_gbps = 0.0;
	double peak_dense_tflops = 0.0;
	uint64_t ram_total_bytes = 0;
	uint64_t ram_free_bytes = 0;
	uint64_t disk_free_bytes = 0;
	uint32_t cpu_thread_count = 0;
};

class Hardware
{
private:
	static bool scan_gpu(CurrentHardwareSpec& hardware_spec);
	static bool scan_cpu(CurrentHardwareSpec& hardware_spec);
	static bool scan_ram(CurrentHardwareSpec& hardware_spec);

public:
	// Populates GPU, CPU, RAM, and disk specifications into hardware_spec
	static bool scan(CurrentHardwareSpec& hardware_spec);
};

#endif // CORE_INCLUDE_HARDWARE_HPP
