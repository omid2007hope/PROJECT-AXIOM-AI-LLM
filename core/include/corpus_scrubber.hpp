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

#ifndef INCLUDE_CORPUS_SCRUBBER_HPP
#define INCLUDE_CORPUS_SCRUBBER_HPP

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>

struct ScrubStats
{
	size_t files_processed = 0;
	size_t files_skipped = 0;
	uint64_t bytes_before = 0;
	uint64_t bytes_after = 0;
	size_t lines_before = 0;
	size_t lines_after = 0;
	size_t sections_stripped = 0;
	size_t noise_lines_dropped = 0;
	size_t duplicate_paragraphs_dropped = 0;
	size_t section_boundaries_marked = 0;
};

class CorpusScrubber
{
public:
	// Scrubs a single text/markdown document without mutating code blocks.
	// Shares seen_paragraph_hashes across a corpus for cross-file exact dedup.
	static std::string scrub_document(std::string_view raw_text,
	                                  std::unordered_set<uint64_t>& seen_paragraph_hashes,
	                                  ScrubStats& stats);

	// Non-destructively scrubs all text/markdown files in input_dir into output_dir.
	// Refuses to overwrite input_dir in-place (output_dir must differ from input_dir).
	static bool scrub_directory(const std::filesystem::path& input_dir,
	                            const std::filesystem::path& output_dir,
	                            ScrubStats& stats);
};

#endif // INCLUDE_CORPUS_SCRUBBER_HPP
