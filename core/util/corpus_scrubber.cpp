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

#include "../include/corpus_scrubber.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

#include "../include/config.hpp"

namespace
{

std::string trim_copy(std::string_view sv)
{
	size_t start = 0;
	while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start])) != 0)
	{
		++start;
	}
	size_t end = sv.size();
	while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1])) != 0)
	{
		--end;
	}
	return std::string(sv.substr(start, end - start));
}

std::string normalize_heading_title(std::string_view raw_title)
{
	std::string out;
	out.reserve(raw_title.size());
	bool prev_space = true;
	for (unsigned char c : raw_title)
	{
		if (std::isalnum(c) != 0)
		{
			out.push_back(static_cast<char>(std::tolower(c)));
			prev_space = false;
		}
		else if (std::isspace(c) != 0 || c == '-' || c == '_')
		{
			if (!prev_space)
			{
				out.push_back(' ');
				prev_space = true;
			}
		}
	}
	while (!out.empty() && out.back() == ' ')
	{
		out.pop_back();
	}
	return out;
}

// Returns heading level (1..6) if line is an ATX Markdown heading, else 0.
int parse_heading_level(std::string_view trimmed_line, std::string& out_title)
{
	size_t hashes = 0;
	while (hashes < trimmed_line.size() && hashes < 6 && trimmed_line[hashes] == '#')
	{
		++hashes;
	}
	if (hashes == 0 || hashes >= trimmed_line.size() || trimmed_line[hashes] != ' ')
	{
		return 0;
	}
	out_title = trim_copy(trimmed_line.substr(hashes + 1));
	return static_cast<int>(hashes);
}

// Exact standalone non-content section titles (never matches "References and Borrowing" or "Index checks")
bool is_non_content_section(std::string_view normalized_title)
{
	return normalized_title == "table of contents" || normalized_title == "contents" ||
	       normalized_title == "brief contents" || normalized_title == "index" ||
	       normalized_title == "subject index" || normalized_title == "author index" ||
	       normalized_title == "bibliography" || normalized_title == "references" ||
	       normalized_title == "works cited" || normalized_title == "acknowledgments" ||
	       normalized_title == "acknowledgements" || normalized_title == "colophon" ||
	       normalized_title == "about the author" || normalized_title == "about the authors" ||
	       normalized_title == "copyright" || normalized_title == "legal notice";
}

bool is_toc_or_boilerplate_line(std::string_view trimmed)
{
	if (trimmed.empty())
	{
		return false;
	}

	// Dotted TOC leaders: "Chapter 1 ........ 15" or ". . . . 42"
	if (trimmed.find(".....") != std::string_view::npos ||
	    trimmed.find(". . . .") != std::string_view::npos)
	{
		return true;
	}

	// Standalone page number line (1..4 digits only)
	if (trimmed.size() <= 4)
	{
		bool all_digits = true;
		for (unsigned char c : trimmed)
		{
			if (!std::isdigit(c))
			{
				all_digits = false;
				break;
			}
		}
		if (all_digits)
		{
			return true;
		}
	}

	// Publisher / copyright boilerplate
	std::string lower;
	lower.reserve(trimmed.size());
	for (unsigned char c : trimmed)
	{
		lower.push_back(static_cast<char>(std::tolower(c)));
	}
	if (lower.find("all rights reserved") != std::string::npos ||
	    lower.find("library of congress cataloging") != std::string::npos ||
	    lower.find("printed in the united states") != std::string::npos ||
	    lower.starts_with("isbn ") || lower.starts_with("isbn-10") ||
	    lower.starts_with("isbn-13") || lower.starts_with("isbn:"))
	{
		return true;
	}

	// OCR symbol gibberish outside code fences (long line with <35% alphanumeric)
	if (trimmed.size() >= 20)
	{
		size_t alnum = 0;
		size_t non_space = 0;
		for (unsigned char c : trimmed)
		{
			if (std::isspace(c) == 0)
			{
				++non_space;
				if (std::isalnum(c) != 0 || c >= 0x80U)
				{
					++alnum;
				}
			}
		}
		// Keep Markdown tables (| ... |) and horizontal rules (---)
		const bool is_md_table = (trimmed.front() == '|' && trimmed.back() == '|');
		const bool is_hr = (trimmed.find_first_not_of("-_*=") == std::string_view::npos);
		if (!is_md_table && !is_hr && non_space >= 16 && (alnum * 100 < non_space * 35))
		{
			return true;
		}
	}

	return false;
}

// Strips U+FFFD replacement sequences and raw control bytes (keeps \t, \n)
std::string sanitize_line_utf8(std::string_view line)
{
	std::string clean;
	clean.reserve(line.size());
	for (size_t i = 0; i < line.size();)
	{
		const unsigned char c = static_cast<unsigned char>(line[i]);
		if (c == 0xEFU && i + 2 < line.size() &&
		    static_cast<unsigned char>(line[i + 1]) == 0xBFU &&
		    static_cast<unsigned char>(line[i + 2]) == 0xBDU)
		{
			i += 3;
			continue;
		}
		if (c == '\r')
		{
			++i;
			continue;
		}
		if (c < 0x20U && c != '\t')
		{
			++i;
			continue;
		}
		clean.push_back(static_cast<char>(c));
		++i;
	}
	return clean;
}

uint64_t hash_normalized_paragraph(std::string_view paragraph)
{
	uint64_t h = 14695981039346656037ULL;
	bool prev_space = true;
	for (unsigned char c : paragraph)
	{
		if (std::isspace(c) != 0)
		{
			if (!prev_space)
			{
				h ^= static_cast<uint64_t>(' ');
				h *= 1099511628211ULL;
				prev_space = true;
			}
		}
		else
		{
			h ^= static_cast<uint64_t>(std::tolower(c));
			h *= 1099511628211ULL;
			prev_space = false;
		}
	}
	return h;
}

bool is_scrubbable_extension(const std::filesystem::path& file_path)
{
	std::string ext = file_path.extension().string();
	for (char& c : ext)
	{
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return ext == ".md" || ext == ".markdown" || ext == ".txt" || ext == ".text";
}

} // namespace

std::string CorpusScrubber::scrub_document(std::string_view raw_text,
                                           std::unordered_set<uint64_t>& seen_paragraph_hashes,
                                           ScrubStats& stats)
{
	stats.bytes_before += static_cast<uint64_t>(raw_text.size());

	std::vector<std::string> kept_lines;
	kept_lines.reserve(raw_text.size() / 48U + 16U);

	bool in_code_fence = false;
	int skip_until_level = 0;

	size_t line_start = 0;
	while (line_start <= raw_text.size())
	{
		size_t line_end = raw_text.find('\n', line_start);
		const bool at_eof = (line_end == std::string_view::npos);
		if (at_eof)
		{
			line_end = raw_text.size();
		}
		std::string line = sanitize_line_utf8(raw_text.substr(line_start, line_end - line_start));
		if (!at_eof || !line.empty())
		{
			++stats.lines_before;
		}

		const std::string trimmed = trim_copy(line);

		// Toggle fenced code block state (never strip inside code fences)
		if (trimmed.starts_with("```") || trimmed.starts_with("~~~"))
		{
			in_code_fence = !in_code_fence;
			if (skip_until_level == 0)
			{
				kept_lines.push_back(std::move(line));
			}
			else
			{
				++stats.noise_lines_dropped;
			}
		}
		else if (in_code_fence)
		{
			if (skip_until_level == 0)
			{
				kept_lines.push_back(std::move(line));
			}
			else
			{
				++stats.noise_lines_dropped;
			}
		}
		else
		{
			std::string heading_title;
			const int heading_level = parse_heading_level(trimmed, heading_title);
			if (heading_level > 0)
			{
				if (skip_until_level > 0 && heading_level <= skip_until_level)
				{
					skip_until_level = 0;
				}
				const std::string norm_title = normalize_heading_title(heading_title);
				if (skip_until_level == 0 && is_non_content_section(norm_title))
				{
					skip_until_level = heading_level;
					++stats.sections_stripped;
					++stats.noise_lines_dropped;
				}
				else if (skip_until_level > 0)
				{
					++stats.noise_lines_dropped;
				}
				else
				{
					if (heading_level <= 2)
					{
						++stats.section_boundaries_marked;
					}
					kept_lines.push_back(std::move(line));
				}
			}
			else if (skip_until_level > 0)
			{
				++stats.noise_lines_dropped;
			}
			else if (is_toc_or_boilerplate_line(trimmed))
			{
				++stats.noise_lines_dropped;
			}
			else
			{
				kept_lines.push_back(std::move(line));
			}
		}

		if (at_eof)
		{
			break;
		}
		line_start = line_end + 1;
	}

	// Pass 2: Paragraph-level exact deduplication (outside code fences) + collapse blank runs
	std::string output;
	output.reserve(raw_text.size());
	std::vector<std::string> current_para;
	bool para_has_code = false;
	bool fence_pass2 = false;
	size_t consecutive_blanks = 0;

	auto flush_paragraph = [&]()
	{
		if (current_para.empty())
		{
			return;
		}
		std::string joined;
		for (size_t i = 0; i < current_para.size(); ++i)
		{
			if (i > 0)
			{
				joined.push_back('\n');
			}
			joined += current_para[i];
		}

		bool drop_dup = false;
		if (!para_has_code && joined.size() >= 80U)
		{
			const uint64_t para_hash = hash_normalized_paragraph(joined);
			if (seen_paragraph_hashes.contains(para_hash))
			{
				drop_dup = true;
				++stats.duplicate_paragraphs_dropped;
			}
			else
			{
				seen_paragraph_hashes.insert(para_hash);
			}
		}

		if (!drop_dup)
		{
			if (!output.empty())
			{
				output += "\n\n";
			}
			output += joined;
			stats.lines_after += current_para.size();
		}
		current_para.clear();
		para_has_code = false;
	};

	for (const std::string& line : kept_lines)
	{
		const std::string trimmed = trim_copy(line);
		if (trimmed.starts_with("```") || trimmed.starts_with("~~~"))
		{
			fence_pass2 = !fence_pass2;
			para_has_code = true;
			current_para.push_back(line);
			consecutive_blanks = 0;
			continue;
		}
		if (fence_pass2)
		{
			para_has_code = true;
			current_para.push_back(line);
			continue;
		}
		if (trimmed.empty())
		{
			flush_paragraph();
			++consecutive_blanks;
			continue;
		}
		std::string heading_title;
		if (parse_heading_level(trimmed, heading_title) > 0)
		{
			flush_paragraph();
			current_para.push_back(line);
			flush_paragraph();
			consecutive_blanks = 0;
			continue;
		}
		consecutive_blanks = 0;
		current_para.push_back(line);
	}
	(void)consecutive_blanks;
	flush_paragraph();

	if (!output.empty() && output.back() != '\n')
	{
		output.push_back('\n');
	}

	stats.bytes_after += static_cast<uint64_t>(output.size());
	return output;
}

bool CorpusScrubber::scrub_directory(const std::filesystem::path& input_dir,
                                     const std::filesystem::path& output_dir,
                                     ScrubStats& stats)
{
	std::error_code ec;
	if (!std::filesystem::exists(input_dir, ec) || !std::filesystem::is_directory(input_dir, ec))
	{
		std::cerr << "[!] Invalid input directory for --scrub: " << input_dir.string() << "\n";
		return false;
	}

	const std::filesystem::path canon_in = std::filesystem::weakly_canonical(input_dir, ec);
	ec.clear();
	const std::filesystem::path canon_out = std::filesystem::weakly_canonical(output_dir, ec);
	ec.clear();
	if (canon_in == canon_out)
	{
		std::cerr << "[!] Refusing to overwrite input directory in-place: " << canon_in.string()
		          << "\n[i] Pass --out <separate_dir> to preserve originals.\n";
		return false;
	}

	std::filesystem::create_directories(output_dir, ec);
	if (ec)
	{
		std::cerr << "[!] Failed to create output directory " << output_dir.string() << ": "
		          << ec.message() << "\n";
		return false;
	}

	std::vector<std::filesystem::path> files;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(input_dir, ec))
	{
		if (!entry.is_regular_file(ec))
		{
			continue;
		}
		const std::filesystem::path rel = entry.path().lexically_relative(input_dir);
		bool in_archive = false;
		for (const auto& part : rel)
		{
			if (part == config::archive_folder)
			{
				in_archive = true;
				break;
			}
		}
		if (in_archive)
		{
			continue;
		}
		if (is_scrubbable_extension(entry.path()))
		{
			files.push_back(entry.path());
		}
		else
		{
			++stats.files_skipped;
		}
	}

	std::sort(files.begin(), files.end());
	std::unordered_set<uint64_t> seen_paragraph_hashes;
	seen_paragraph_hashes.reserve(65536U);

	for (const auto& src_path : files)
	{
		std::ifstream in(src_path, std::ios::binary);
		if (!in)
		{
			std::cerr << "[!] Failed to read: " << src_path.string() << "\n";
			++stats.files_skipped;
			continue;
		}
		std::ostringstream ss;
		ss << in.rdbuf();
		const std::string raw = ss.str();

		ScrubStats file_stats {};
		const std::string cleaned = scrub_document(raw, seen_paragraph_hashes, file_stats);

		stats.files_processed += 1;
		stats.bytes_before += file_stats.bytes_before;
		stats.bytes_after += file_stats.bytes_after;
		stats.lines_before += file_stats.lines_before;
		stats.lines_after += file_stats.lines_after;
		stats.sections_stripped += file_stats.sections_stripped;
		stats.noise_lines_dropped += file_stats.noise_lines_dropped;
		stats.duplicate_paragraphs_dropped += file_stats.duplicate_paragraphs_dropped;
		stats.section_boundaries_marked += file_stats.section_boundaries_marked;

		const std::filesystem::path rel = src_path.lexically_relative(input_dir);
		const std::filesystem::path dest_path = output_dir / rel;
		if (!dest_path.parent_path().empty())
		{
			std::filesystem::create_directories(dest_path.parent_path(), ec);
		}
		std::ofstream out(dest_path, std::ios::binary | std::ios::trunc);
		if (!out)
		{
			std::cerr << "[!] Failed to write: " << dest_path.string() << "\n";
			return false;
		}
		out.write(cleaned.data(), static_cast<std::streamsize>(cleaned.size()));
		out.close();
		if (!out)
		{
			std::cerr << "[!] Write error while saving: " << dest_path.string() << "\n";
			return false;
		}
	}

	const double byte_reduction_pct =
	    (stats.bytes_before > 0)
	        ? (100.0 * static_cast<double>(stats.bytes_before - stats.bytes_after) /
	           static_cast<double>(stats.bytes_before))
	        : 0.0;
	FormatGuard fmt(std::cout);
	std::cout << "[OK] Stage 0 Corpus Scrub Complete: " << stats.files_processed << " files ("
	          << stats.bytes_before << " -> " << stats.bytes_after << " bytes, -" << std::fixed
	          << std::setprecision(2) << byte_reduction_pct << "%)\n"
	          << "     Lines: " << stats.lines_before << " -> " << stats.lines_after
	          << " | Sections stripped: " << stats.sections_stripped
	          << " | Noise lines: " << stats.noise_lines_dropped
	          << " | Duplicate paragraphs: " << stats.duplicate_paragraphs_dropped
	          << " | Chapter headings kept: " << stats.section_boundaries_marked << "\n"
	          << "     Output: " << output_dir.string() << "\n"
	          << std::flush;
	return true;
}
