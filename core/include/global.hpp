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

#ifndef CORE_INCLUDE_GLOBAL_HPP
#define CORE_INCLUDE_GLOBAL_HPP

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <ostream>
#include <string>

#include "shared_params.h"

class FormatGuard
{
public:
	explicit FormatGuard(std::ostream& stream)
	    : stream_(stream), flags_(stream.flags()), precision_(stream.precision())
	{
	}
	~FormatGuard()
	{
		stream_.flags(flags_);
		stream_.precision(precision_);
	}
	FormatGuard(const FormatGuard&) = delete;
	FormatGuard& operator=(const FormatGuard&) = delete;

private:
	std::ostream& stream_;
	std::ios_base::fmtflags flags_;
	std::streamsize precision_;
};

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

struct LanguageModelSize
{
	static constexpr uint64_t USLM = 4'470'000ULL;
	static constexpr uint64_t SLM = 50'000'000ULL;
	static constexpr uint64_t MLM = 100'000'000ULL;
	static constexpr uint64_t LLM = 1'000'000'000ULL;
};

struct EstimatedModelTelemetry
{
	uint64_t estimated_parameters = 0;
	uint64_t estimated_size_bytes = 0;
	float estimated_time_seconds = 0.0f;
};

struct Elements
{
	size_t weight_elements = 0;
	size_t bias_elements = 0;
};

// What one AI::train() call did
enum class TrainStatus
{
	Trained, // one full forward + backward step ran
	NoData,  // the RAM buffer is exhausted: the caller must refill it
	Failed   // a CUDA step failed (already reported on stderr)
};

struct TrainingTelemetry
{
	double mean_loss = 0.0;
	double gradient_norm = 0.0;
	double activation_magnitude = 0.0;
	double dead_fraction = 0.0;
	size_t nonfinite_count = 0;
	size_t steps = 0;
};

namespace config
{

// Core path resolution
inline std::string find_core_path(
    std::filesystem::path start_path = std::filesystem::current_path())
{
	std::filesystem::path current = std::filesystem::weakly_canonical(start_path);

	while (!current.empty() && current != current.root_path())
	{
		if (current.filename() == "core")
		{
			return current.string();
		}
		current = current.parent_path();
	}

	return {};
}

// Workspace folder layout & canonical filenames
inline const std::string core_path = find_core_path();

constexpr const char* database_folder = "database";
constexpr const char* models_folder = "models";
constexpr const char* training_folder = "training";
constexpr const char* json_folder = "JSON";
constexpr const char* archive_folder = "archive";
constexpr const char* embedded_file = "embedded_data.bin";
constexpr const char* asset_folder = "asset_sample";
constexpr const char* weights_file = "weights.axiom";
constexpr const char* vocab_file = "vocab.axiom";
constexpr const char* json_vocabulary_file = "vocab.json";
constexpr const char* llm_weights_file = "axiom.axiom";
constexpr const char* llm_weights_3b_file = "axiom3b.axiom";
constexpr const char* llm_vocab_file = "axiom_vocab.axiom";

} // namespace config

#endif // CORE_INCLUDE_GLOBAL_HPP
