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

#include <filesystem>

#include "../include/config.hpp"
#include "test_header.hpp"

bool test_path()
{
	std::cout << "\n=== Path Resolution Test Suite ===\n";
	int s_pass = 0, s_fail = 0;

	std::filesystem::path core_dir = test_core_dir();
	test_check(std::filesystem::exists(core_dir), "Core directory exists", s_pass, s_fail);
	test_check(std::filesystem::is_directory(core_dir), "Core is valid directory", s_pass, s_fail);

	std::filesystem::path asset_dir = core_dir / config::asset_folder;
	test_check(std::filesystem::exists(asset_dir) && std::filesystem::is_directory(asset_dir),
	           (std::string(config::asset_folder) + " folder exists").c_str(),
	           s_pass,
	           s_fail);

	std::filesystem::path models_dir = core_dir / config::models_folder;
	test_check(std::filesystem::exists(models_dir) && std::filesystem::is_directory(models_dir),
	           (std::string(config::models_folder) + " folder exists").c_str(),
	           s_pass,
	           s_fail);

	std::filesystem::path training_dir = core_dir / config::training_folder;
	test_check(std::filesystem::exists(training_dir) && std::filesystem::is_directory(training_dir),
	           (std::string(config::training_folder) + " folder exists").c_str(),
	           s_pass,
	           s_fail);

	std::cout << "=== Path Resolution Test Suite: " << s_pass << " passed, " << s_fail
	          << " failed ===\n";
	return s_fail == 0;
}
