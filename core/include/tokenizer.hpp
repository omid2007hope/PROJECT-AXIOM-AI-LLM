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

#ifndef INCLUDE_TOKENIZER_HPP
#define INCLUDE_TOKENIZER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "config.hpp"

struct Input;

class AxiomTokenizer
{
public:
	// Slots [776 .. 872]: 97 canonical printable ASCII characters (matching my_tokenizer.cpp)
	static constexpr std::string_view base_ascii_characters =
	    "0123456789"
	    " \t\n!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"
	    "abcdefghijklmnopqrstuvwxyz"
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

	static constexpr size_t max_word_bytes = 21;
	static constexpr uint32_t base_byte_count = 256U;

	// ICU4C NFKC normalization (decomposes ligatures & compatibility forms safely in chunks)
	static bool normalize_text_nfkc(std::string_view text, std::string& normalized_text);

	// Registers 97 printable ASCII [776..872] + 159 remaining raw bytes [873..1031]
	static bool register_base_tokens(Input& input,
	                                 bool preserve_vocabulary,
	                                 std::array<uint32_t, 256>& byte_tokens);

	// Resolves all 256 raw byte token IDs from input.main_dictionary within [TEXT_START_ID, TEXT_MAX_ID]
	static bool resolve_byte_tokens(const Input& input, std::array<uint32_t, 256>& byte_tokens);

	// Counts ICU-filtered canonical English corpus words (NFKC, casing, vowel, 2-letter, no 3x repeat, no 't stem)
	static void count_corpus_words(std::string_view text,
	                               std::unordered_map<std::string, uint64_t>& word_counts);

	// Populates base bytes [776..1031] + qualifying corpus words [1032..<=TEXT_MAX_ID] honoring frequency & budget
	static size_t build_vocabulary(Input& input,
	                               const std::unordered_map<std::string, uint64_t>& word_counts,
	                               uint32_t min_frequency,
	                               size_t max_vocabulary,
	                               bool preserve_vocabulary);

	// Lossless zero-<UNK> UTF-8 encoder: chat control markers + exact lowercase whole words + byte fallback
	static std::vector<uint32_t> encode_text(const Input& input, std::string_view text);
	static void encode_text_stream(const Input& input,
	                               const std::array<uint32_t, 256>& byte_tokens,
	                               std::string_view text,
	                               std::vector<uint32_t>& output_tokens);

	// Lossless decoder: skips control tokens [0..7] and concatenates exact token bytes
	static std::string decode_tokens(const Input& input, const std::vector<uint32_t>& tokens);

	// Formats any discrete token ID [0..VOCAB_SIZE) into its human-readable representation
	static std::string token_to_string(const Input& input, uint32_t token_id);

	// ICU-backed word-level helper for non-byte-initialized legacy inputs (e.g., synthetic tests)
	static std::vector<uint32_t> tokenize_legacy_words(Input& input,
	                                                   std::string_view prompt,
	                                                   bool read_only);
	static std::string normalize_legacy_word(std::string_view raw_word);

	// Sorted AXVK binary serialization, full [0..151555] JSON export, and staged atomic load
	static bool save_vocabulary(const std::filesystem::path& filepath, const Input& input);
	static bool save_vocabulary_json(const std::filesystem::path& filepath,
	                                 const std::filesystem::path& dir,
	                                 const Input& input);
	static bool load_vocabulary(const std::filesystem::path& filepath, Input& input);
};

#endif // INCLUDE_TOKENIZER_HPP
