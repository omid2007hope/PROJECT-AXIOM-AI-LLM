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

#include "../include/tokenizer.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <system_error>
#include <unicode/normalizer2.h>
#include <unicode/uchar.h>
#include <unicode/unistr.h>
#include <unicode/utf8.h>
#include <utility>

#include "../include/parser.hpp"

bool AxiomTokenizer::normalize_text_nfkc(std::string_view text, std::string& normalized_text)
{
	normalized_text.clear();
	if (text.empty())
	{
		return true;
	}

	UErrorCode status = U_ZERO_ERROR;
	const icu::Normalizer2* normalizer = icu::Normalizer2::getNFKCInstance(status);
	if (U_FAILURE(status) || normalizer == nullptr)
	{
		std::cerr << "[!] Failed to initialize ICU NFKC normalizer: " << u_errorName(status)
		          << "\n";
		return false;
	}

	normalized_text.reserve(text.size());
	constexpr size_t max_chunk_bytes = 32ULL * 1024ULL * 1024ULL;
	size_t offset = 0;

	while (offset < text.size())
	{
		size_t chunk_end = std::min(text.size(), offset + max_chunk_bytes);
		if (chunk_end < text.size())
		{
			// Split on a newline or UTF-8 codepoint lead boundary so chunks stay valid UTF-8
			const size_t newline_pos = text.rfind('\n', chunk_end);
			if (newline_pos != std::string_view::npos && newline_pos > offset)
			{
				chunk_end = newline_pos + 1;
			}
			else
			{
				while (chunk_end > offset &&
				       (static_cast<unsigned char>(text[chunk_end]) & 0xC0U) == 0x80U)
				{
					--chunk_end;
				}
				if (chunk_end == offset)
				{
					chunk_end = std::min(text.size(), offset + max_chunk_bytes);
				}
			}
		}

		const icu::StringPiece chunk_piece(text.data() + offset,
		                                   static_cast<int32_t>(chunk_end - offset));
		icu::UnicodeString unicode_chunk = icu::UnicodeString::fromUTF8(chunk_piece);
		status = U_ZERO_ERROR;
		unicode_chunk = normalizer->normalize(unicode_chunk, status);
		if (U_FAILURE(status))
		{
			std::cerr << "[!] Failed during ICU NFKC normalization: " << u_errorName(status)
			          << "\n";
			normalized_text.clear();
			return false;
		}
		unicode_chunk.toUTF8String(normalized_text);
		offset = chunk_end;
	}

	return true;
}

bool AxiomTokenizer::register_base_tokens(Input& input,
                                          bool preserve_vocabulary,
                                          std::array<uint32_t, 256>& byte_tokens)
{
	if (!preserve_vocabulary)
	{
		input.main_dictionary.clear();
		input.reverse_main_dictionary.clear();
		input.embedding_table.clear();
		input.decode_ids.clear();
		input.decode_vectors.clear();
		input.byte_pair_merges.clear();
		input.merge_rank_table.clear();
		input.last_token = std::numeric_limits<uint32_t>::max();
		input.next_text_id = vocab::TEXT_START_ID;
	}
	else if (input.next_text_id < vocab::TEXT_START_ID)
	{
		input.next_text_id = vocab::TEXT_START_ID;
	}

	// Build canonical 256-byte registration order: 97 printable ASCII [776..872] then 159 raw bytes [873..1031]
	std::array<uint8_t, 256> ordered_bytes {};
	std::array<bool, 256> seen_byte {};
	size_t ordered_count = 0;

	for (char ascii_char : base_ascii_characters)
	{
		const uint8_t byte_value = static_cast<uint8_t>(ascii_char);
		if (!seen_byte[byte_value])
		{
			seen_byte[byte_value] = true;
			ordered_bytes[ordered_count++] = byte_value;
		}
	}
	for (uint32_t raw_byte = 0; raw_byte < 256U; ++raw_byte)
	{
		if (!seen_byte[raw_byte])
		{
			seen_byte[raw_byte] = true;
			ordered_bytes[ordered_count++] = static_cast<uint8_t>(raw_byte);
		}
	}

	if (input.main_dictionary.empty())
	{
		input.main_dictionary.reserve(256);
		input.reverse_main_dictionary.reserve(256);
	}

	bool all_registered = true;
	for (size_t i = 0; i < ordered_count; ++i)
	{
		const uint8_t byte_value = ordered_bytes[i];
		std::string single_byte(1, static_cast<char>(byte_value));
		auto existing = input.main_dictionary.find(single_byte);
		if (existing != input.main_dictionary.end() && existing->second >= vocab::TEXT_START_ID &&
		    existing->second <= vocab::TEXT_MAX_ID)
		{
			byte_tokens[byte_value] = existing->second;
			continue;
		}
		if (input.next_text_id <= vocab::TEXT_MAX_ID)
		{
			const uint32_t token_id = input.next_text_id++;
			input.main_dictionary[single_byte] = token_id;
			input.reverse_main_dictionary[token_id] = std::move(single_byte);
			byte_tokens[byte_value] = token_id;
		}
		else
		{
			byte_tokens[byte_value] = vocab::UNK;
			all_registered = false;
		}
	}

	if (all_registered)
	{
		input.byte_pair_enabled = true;
	}
	return all_registered;
}

bool AxiomTokenizer::resolve_byte_tokens(const Input& input, std::array<uint32_t, 256>& byte_tokens)
{
	std::string single_byte(1, '\0');
	for (uint32_t byte_value = 0; byte_value < 256U; ++byte_value)
	{
		single_byte[0] = static_cast<char>(byte_value);
		auto it = input.main_dictionary.find(single_byte);
		if (it == input.main_dictionary.end() || it->second < vocab::TEXT_START_ID ||
		    it->second > vocab::TEXT_MAX_ID)
		{
			return false;
		}
		byte_tokens[byte_value] = it->second;
	}
	return true;
}

void AxiomTokenizer::count_corpus_words(std::string_view text,
                                        std::unordered_map<std::string, uint64_t>& word_counts)
{
	std::string normalized_text;
	if (!normalize_text_nfkc(text, normalized_text) || normalized_text.empty())
	{
		return;
	}

	enum class CharacterRole
	{
		Keep,
		Split,
		Reject
	};

	constexpr std::string_view two_letter_words =
	    "am an as at be by do go he hi id if in is it me my no of on or ox "
	    "pi so to up us we";

	std::string clean_word;
	clean_word.reserve(64);

	size_t cursor = 0;
	const size_t total_size = normalized_text.size();

	while (cursor < total_size)
	{
		while (cursor < total_size &&
		       std::isspace(static_cast<unsigned char>(normalized_text[cursor])) != 0)
		{
			++cursor;
		}
		if (cursor >= total_size)
		{
			break;
		}
		const size_t word_start = cursor;
		while (cursor < total_size &&
		       std::isspace(static_cast<unsigned char>(normalized_text[cursor])) == 0)
		{
			++cursor;
		}

		const auto* bytes = reinterpret_cast<const uint8_t*>(normalized_text.data() + word_start);
		const int32_t length = static_cast<int32_t>(cursor - word_start);

		clean_word.clear();
		bool first_is_upper = false;
		bool last_is_lower = false;
		bool segment_rejected = false;
		bool has_vowel = false;
		size_t lower_count = 0;
		size_t upper_count = 0;
		char previous_letter = '\0';
		size_t repeat_count = 0;

		for (int32_t index = 0; index <= length;)
		{
			CharacterRole role = CharacterRole::Split;
			UChar32 codepoint = 0;

			if (index < length)
			{
				U8_NEXT(bytes, index, length, codepoint);
				if (codepoint < 0)
				{
					role = CharacterRole::Reject;
				}
				else if ((codepoint >= 'a' && codepoint <= 'z') ||
				         (codepoint >= 'A' && codepoint <= 'Z'))
				{
					role = CharacterRole::Keep;
				}
				else if (codepoint >= '0' && codepoint <= '9')
				{
					role = CharacterRole::Reject;
				}
				else if (codepoint >= ' ' && codepoint <= '~')
				{
					role = CharacterRole::Split;
				}
				else if (u_hasBinaryProperty(codepoint, UCHAR_EMOJI) ||
				         u_hasBinaryProperty(codepoint, UCHAR_EMOJI_PRESENTATION) ||
				         u_hasBinaryProperty(codepoint, UCHAR_EMOJI_MODIFIER) ||
				         u_hasBinaryProperty(codepoint, UCHAR_EMOJI_COMPONENT) ||
				         u_hasBinaryProperty(codepoint, UCHAR_EXTENDED_PICTOGRAPHIC) ||
				         u_hasBinaryProperty(codepoint, UCHAR_VARIATION_SELECTOR))
				{
					role = CharacterRole::Split;
				}
				else
				{
					switch (u_charType(codepoint))
					{
						case U_DASH_PUNCTUATION:
						case U_START_PUNCTUATION:
						case U_END_PUNCTUATION:
						case U_CONNECTOR_PUNCTUATION:
						case U_OTHER_PUNCTUATION:
						case U_INITIAL_PUNCTUATION:
						case U_FINAL_PUNCTUATION:
						case U_MATH_SYMBOL:
						case U_CURRENCY_SYMBOL:
						case U_MODIFIER_SYMBOL:
						case U_OTHER_SYMBOL:
						case U_CONTROL_CHAR:
						case U_FORMAT_CHAR:
						case U_SPACE_SEPARATOR:
						case U_LINE_SEPARATOR:
						case U_PARAGRAPH_SEPARATOR:
							role = CharacterRole::Split;
							break;
						default:
							role = CharacterRole::Reject;
							break;
					}
				}
			}
			else
			{
				++index;
			}

			if (role == CharacterRole::Keep)
			{
				char letter = static_cast<char>(codepoint);
				if (letter >= 'A' && letter <= 'Z')
				{
					if (clean_word.empty())
					{
						first_is_upper = true;
					}
					++upper_count;
					last_is_lower = false;
					letter = static_cast<char>(letter + 32);
				}
				else
				{
					++lower_count;
					last_is_lower = true;
				}
				if (letter == 'a' || letter == 'e' || letter == 'i' || letter == 'o' ||
				    letter == 'u' || letter == 'y')
				{
					has_vowel = true;
				}
				if (letter == previous_letter)
				{
					++repeat_count;
					if (repeat_count >= 3)
					{
						segment_rejected = true;
					}
				}
				else
				{
					previous_letter = letter;
					repeat_count = 1;
				}
				clean_word.push_back(letter);
			}
			else if (role == CharacterRole::Reject)
			{
				segment_rejected = true;
			}
			else
			{
				const bool is_contraction_stem =
				    (codepoint == '\'') && (index < length) &&
				    (bytes[index] == 't' || bytes[index] == 'T') &&
				    (index + 1 == length ||
				     !((bytes[index + 1] >= 'a' && bytes[index + 1] <= 'z') ||
				       (bytes[index + 1] >= 'A' && bytes[index + 1] <= 'Z')));
				const bool valid_casing = (upper_count == 0) ||
				                          (first_is_upper && upper_count == 1) ||
				                          (lower_count == 0) ||
				                          (lower_count == 1 && last_is_lower && upper_count >= 2 &&
				                           clean_word.back() == 's');
				const bool valid_vowels = (clean_word.size() < 4) || has_vowel;
				const bool valid_word =
				    (clean_word.size() > 2) ||
				    (clean_word.size() == 2 &&
				     two_letter_words.find(clean_word) != std::string_view::npos);

				if (!segment_rejected && !is_contraction_stem && valid_casing && valid_vowels &&
				    valid_word && clean_word.size() <= max_word_bytes)
				{
					++word_counts[clean_word];
				}

				clean_word.clear();
				segment_rejected = false;
				upper_count = 0;
				lower_count = 0;
				first_is_upper = false;
				last_is_lower = false;
				has_vowel = false;
				previous_letter = '\0';
				repeat_count = 0;
			}
		}
	}
}

size_t AxiomTokenizer::build_vocabulary(
    Input& input,
    const std::unordered_map<std::string, uint64_t>& word_counts,
    uint32_t min_frequency,
    size_t max_vocabulary,
    bool preserve_vocabulary)
{
	std::array<uint32_t, 256> byte_tokens {};
	if (!register_base_tokens(input, preserve_vocabulary, byte_tokens))
	{
		rebuild_merge_ranks(input);
		return 0;
	}
	rebuild_merge_ranks(input);

	const size_t partition_capacity =
	    static_cast<size_t>(vocab::TEXT_MAX_ID - vocab::TEXT_START_ID) + 1ULL;
	const size_t effective_budget =
	    std::min<size_t>(std::max<size_t>(max_vocabulary, size_t {256}), partition_capacity);
	const uint32_t max_allowed_id =
	    vocab::TEXT_START_ID + static_cast<uint32_t>(effective_budget - 1ULL);

	if (word_counts.empty() || input.next_text_id > max_allowed_id)
	{
		return 0;
	}

	const uint64_t frequency_floor = std::max<uint64_t>(1ULL, min_frequency);
	std::vector<std::pair<uint64_t, const std::string*>> candidates;
	candidates.reserve(word_counts.size());

	for (const auto& [word, count] : word_counts)
	{
		if (count < frequency_floor || word.size() < 2 || word.size() > max_word_bytes)
		{
			continue;
		}
		if (input.main_dictionary.contains(word))
		{
			continue;
		}
		candidates.emplace_back(count, &word);
	}

	// Deterministic ordering: highest corpus frequency first, lexicographical tie-break
	std::sort(candidates.begin(),
	          candidates.end(),
	          [](const auto& left, const auto& right)
	          {
		          if (left.first != right.first)
		          {
			          return left.first > right.first;
		          }
		          return *left.second < *right.second;
	          });

	size_t words_added = 0;
	for (const auto& [count, word_ptr] : candidates)
	{
		(void)count;
		if (input.next_text_id > max_allowed_id)
		{
			break;
		}
		while (input.next_text_id <= max_allowed_id &&
		       input.reverse_main_dictionary.contains(input.next_text_id))
		{
			++input.next_text_id;
		}
		if (input.next_text_id > max_allowed_id)
		{
			break;
		}
		const uint32_t assigned_id = input.next_text_id++;
		input.main_dictionary[*word_ptr] = assigned_id;
		input.reverse_main_dictionary[assigned_id] = *word_ptr;
		++words_added;
	}

	return words_added;
}

void AxiomTokenizer::encode_text_stream(const Input& input,
                                        const std::array<uint32_t, 256>& byte_tokens,
                                        std::string_view text,
                                        std::vector<uint32_t>& output_tokens)
{
	output_tokens.clear();
	if (text.empty())
	{
		return;
	}
	output_tokens.reserve(text.size() / 2 + 16);

	std::string candidate;
	candidate.reserve(max_word_bytes);

	size_t index = 0;
	const size_t total_size = text.size();

	while (index < total_size)
	{
		const unsigned char current = static_cast<unsigned char>(text[index]);

		// Recognize explicit chat control wire markers [4..7]
		if (current == '<' && index + 10 <= total_size && text[index + 1] == '|')
		{
			const std::string_view tail = text.substr(index);
			if (tail.starts_with("<|im_start|>"))
			{
				output_tokens.push_back(vocab::IM_START);
				index += 12;
				continue;
			}
			if (tail.starts_with("<|im_end|>"))
			{
				output_tokens.push_back(vocab::IM_END);
				index += 10;
				continue;
			}
			if (tail.starts_with("<|assistance|>"))
			{
				output_tokens.push_back(vocab::ASSISTANCE);
				index += 14;
				continue;
			}
			if (tail.starts_with("<|end_of_turn|>"))
			{
				output_tokens.push_back(vocab::END_OF_TURN);
				index += 15;
				continue;
			}
		}

		// Match exact lowercase whole words on clean ASCII boundaries; fallback to exact bytes
		if (current >= 'a' && current <= 'z')
		{
			size_t run_end = index + 1;
			while (run_end < total_size && text[run_end] >= 'a' && text[run_end] <= 'z')
			{
				++run_end;
			}
			const size_t run_length = run_end - index;
			const bool clean_left =
			    (index == 0) || (static_cast<unsigned char>(text[index - 1]) < 0x80U &&
			                     !((text[index - 1] >= 'a' && text[index - 1] <= 'z') ||
			                       (text[index - 1] >= 'A' && text[index - 1] <= 'Z')));
			const bool clean_right =
			    (run_end == total_size) || (static_cast<unsigned char>(text[run_end]) < 0x80U);

			if (clean_left && clean_right && run_length >= 2 && run_length <= max_word_bytes)
			{
				candidate.assign(text.data() + index, run_length);
				auto found = input.main_dictionary.find(candidate);
				if (found != input.main_dictionary.end() && found->second >= vocab::TEXT_START_ID &&
				    found->second <= vocab::TEXT_MAX_ID)
				{
					output_tokens.push_back(found->second);
					index = run_end;
					continue;
				}
			}

			for (size_t k = index; k < run_end; ++k)
			{
				output_tokens.push_back(byte_tokens[static_cast<unsigned char>(text[k])]);
			}
			index = run_end;
			continue;
		}

		output_tokens.push_back(byte_tokens[current]);
		++index;
	}
}

std::vector<uint32_t> AxiomTokenizer::encode_text(const Input& input, std::string_view text)
{
	std::vector<uint32_t> result;
	if (text.empty())
	{
		return result;
	}
	std::array<uint32_t, 256> byte_tokens {};
	if (!resolve_byte_tokens(input, byte_tokens))
	{
		return result;
	}
	encode_text_stream(input, byte_tokens, text, result);
	return result;
}

std::string AxiomTokenizer::decode_tokens(const Input& input, const std::vector<uint32_t>& tokens)
{
	std::string decoded;
	decoded.reserve(tokens.size() * 2);

	for (uint32_t token_id : tokens)
	{
		if (token_id <= vocab::END_OF_TURN)
		{
			continue;
		}
		auto it = input.reverse_main_dictionary.find(token_id);
		if (it != input.reverse_main_dictionary.end())
		{
			decoded += it->second;
		}
	}

	return decoded;
}

std::string AxiomTokenizer::token_to_string(const Input& input, uint32_t token_id)
{
	switch (token_id)
	{
		case vocab::PAD:
			return "<PAD>";
		case vocab::UNK:
			return "<UNK>";
		case vocab::BOS:
			return "<BOS>";
		case vocab::EOS:
			return "<EOS>";
		case vocab::IM_START:
			return "<|im_start|>";
		case vocab::IM_END:
			return "<|im_end|>";
		case vocab::ASSISTANCE:
			return "<|assistance|>";
		case vocab::END_OF_TURN:
			return "<|end_of_turn|>";
		default:
			break;
	}

	auto reverse_it = input.reverse_main_dictionary.find(token_id);
	if (reverse_it != input.reverse_main_dictionary.end())
	{
		return reverse_it->second;
	}

	if (token_id >= vocab::VISUAL_START_ID && token_id <= vocab::VISUAL_END_ID)
	{
		const uint8_t byte_value = static_cast<uint8_t>(token_id - vocab::VISUAL_START_ID);
		return "[Image byte: " + std::to_string(static_cast<int>(byte_value)) + "]";
	}
	if (token_id >= vocab::VIDEO_START_ID && token_id <= vocab::VIDEO_END_ID)
	{
		const uint8_t byte_value = static_cast<uint8_t>(token_id - vocab::VIDEO_START_ID);
		return "[Video byte: " + std::to_string(static_cast<int>(byte_value)) + "]";
	}
	if (token_id >= vocab::ACOUSTIC_START_ID && token_id <= vocab::ACOUSTIC_END_ID)
	{
		const uint8_t byte_value = static_cast<uint8_t>(token_id - vocab::ACOUSTIC_START_ID);
		return "[Voice byte: " + std::to_string(static_cast<int>(byte_value)) + "]";
	}
	if (token_id >= vocab::TEXT_START_ID && token_id <= vocab::TEXT_MAX_ID)
	{
		return "[Token #" + std::to_string(token_id) + "]";
	}
	if (token_id >= vocab::EXPANSION_START_ID && token_id <= vocab::EXPANSION_MAX_ID)
	{
		return "[Expansion #" + std::to_string(token_id) + "]";
	}
	if (token_id < vocab::VOCAB_SIZE)
	{
		return "[Token #" + std::to_string(token_id) + "]";
	}
	return "[Unknown #" + std::to_string(token_id) + "]";
}

std::string AxiomTokenizer::normalize_legacy_word(std::string_view raw_word)
{
	if (raw_word.empty())
	{
		return "";
	}
	if (raw_word.size() >= 3 && raw_word.front() == '<' && raw_word.back() == '>')
	{
		return std::string(raw_word);
	}

	std::string normalized;
	if (!normalize_text_nfkc(raw_word, normalized))
	{
		normalized.assign(raw_word);
	}

	size_t start = 0;
	while (start < normalized.size() &&
	       std::ispunct(static_cast<unsigned char>(normalized[start])) != 0)
	{
		++start;
	}
	size_t end = normalized.size();
	while (end > start && std::ispunct(static_cast<unsigned char>(normalized[end - 1])) != 0)
	{
		--end;
	}
	if (start >= end)
	{
		return "";
	}

	std::string clean = normalized.substr(start, end - start);
	for (char& ch : clean)
	{
		if (ch >= 'A' && ch <= 'Z')
		{
			ch = static_cast<char>(ch + 32);
		}
	}
	return clean;
}

std::vector<uint32_t> AxiomTokenizer::tokenize_legacy_words(Input& input,
                                                            std::string_view prompt,
                                                            bool read_only)
{
	std::vector<uint32_t> tokens;
	std::istringstream word_stream {std::string(prompt)};
	std::string word;
	while (word_stream >> word)
	{
		const std::string clean = normalize_legacy_word(word);
		if (clean.empty())
		{
			continue;
		}
		auto it = input.main_dictionary.find(clean);
		if (it == input.main_dictionary.end())
		{
			it = input.main_dictionary.find(word);
		}
		if (it != input.main_dictionary.end())
		{
			tokens.push_back(it->second);
		}
		else if (!read_only && input.next_text_id <= vocab::TEXT_MAX_ID)
		{
			const uint32_t new_id = input.next_text_id++;
			input.main_dictionary[clean] = new_id;
			input.reverse_main_dictionary[new_id] = clean;
			tokens.push_back(new_id);
		}
		else
		{
			tokens.push_back(vocab::UNK);
		}
	}
	return tokens;
}

bool AxiomTokenizer::save_vocabulary(const std::filesystem::path& filepath, const Input& input)
{
	if (input.main_dictionary.empty())
	{
		if (std::filesystem::exists(filepath))
		{
			std::cout << "[i] Preserving existing vocabulary at " << filepath.filename().string()
			          << " (no text tokens in current dataset).\n";
			return true;
		}
		std::cout << "[i] Skipping vocabulary serialization: text dictionary is empty.\n";
		return true;
	}

	// Stage sorted active vocabulary entries so vocab.axiom is deterministic across runs
	std::vector<std::pair<uint32_t, const std::string*>> sorted_entries;
	sorted_entries.reserve(input.main_dictionary.size());
	for (const auto& [word, token_id] : input.main_dictionary)
	{
		sorted_entries.emplace_back(token_id, &word);
	}
	std::sort(sorted_entries.begin(),
	          sorted_entries.end(),
	          [](const auto& left, const auto& right) { return left.first < right.first; });

	const std::filesystem::path temp_filepath = filepath.string() + ".tmp";
	if (!temp_filepath.parent_path().empty())
	{
		std::error_code dir_error;
		std::filesystem::create_directories(temp_filepath.parent_path(), dir_error);
	}

	std::ofstream out_axiom(temp_filepath, std::ios::binary | std::ios::trunc);
	if (!out_axiom)
	{
		std::cerr << "[!] Failed to open temporary vocabulary file for writing: "
		          << temp_filepath.string() << "\n";
		return false;
	}

	constexpr char axiom_magic[4] = {'A', 'X', 'V', 'K'};
	out_axiom.write(axiom_magic, sizeof(axiom_magic));

	const uint64_t dictionary_size = static_cast<uint64_t>(sorted_entries.size());
	out_axiom.write(reinterpret_cast<const char*>(&dictionary_size), sizeof(uint64_t));

	for (const auto& [token_id, word_ptr] : sorted_entries)
	{
		const uint32_t word_length = static_cast<uint32_t>(word_ptr->size());
		out_axiom.write(reinterpret_cast<const char*>(&word_length), sizeof(uint32_t));
		out_axiom.write(word_ptr->data(), static_cast<std::streamsize>(word_length));
		out_axiom.write(reinterpret_cast<const char*>(&token_id), sizeof(uint32_t));
	}

	if (input.byte_pair_enabled)
	{
		constexpr char section_magic[4] = {'B', 'P', 'E', '1'};
		out_axiom.write(section_magic, sizeof(section_magic));

		const uint64_t merge_count = static_cast<uint64_t>(input.byte_pair_merges.size());
		out_axiom.write(reinterpret_cast<const char*>(&merge_count), sizeof(uint64_t));
		for (const BytePairMerge& merge : input.byte_pair_merges)
		{
			out_axiom.write(reinterpret_cast<const char*>(&merge.left_token), sizeof(uint32_t));
			out_axiom.write(reinterpret_cast<const char*>(&merge.right_token), sizeof(uint32_t));
			out_axiom.write(reinterpret_cast<const char*>(&merge.merged_token), sizeof(uint32_t));
		}
	}

	out_axiom.close();
	if (!out_axiom)
	{
		std::cerr << "[!] Write failure during vocabulary serialization: " << temp_filepath.string()
		          << "\n";
		std::error_code remove_error;
		std::filesystem::remove(temp_filepath, remove_error);
		return false;
	}

	std::error_code file_error;
	std::filesystem::rename(temp_filepath, filepath, file_error);
	if (file_error)
	{
		file_error.clear();
		std::filesystem::copy_file(
		    temp_filepath, filepath, std::filesystem::copy_options::overwrite_existing, file_error);
		if (!file_error)
		{
			std::error_code remove_error;
			std::filesystem::remove(temp_filepath, remove_error);
		}
	}
	if (file_error)
	{
		std::cerr << "[!] Failed to finalize vocabulary file " << filepath.string() << ": "
		          << file_error.message() << "\n";
		return false;
	}

	std::cout << "[OK] Serialized " << dictionary_size << " text tokens to "
	          << filepath.filename().string() << "\n"
	          << std::flush;
	return true;
}

bool AxiomTokenizer::save_vocabulary_json(const std::filesystem::path& filepath,
                                          const std::filesystem::path& dir,
                                          const Input& input)
{
	if (filepath.empty() || dir.empty())
	{
		return false;
	}

	const std::filesystem::path target_dir = std::filesystem::path(config::core_path) / dir;
	std::error_code dir_error;
	if (!std::filesystem::exists(target_dir, dir_error))
	{
		if (!std::filesystem::create_directories(target_dir, dir_error))
		{
			std::cerr << "[!] Failed to create JSON folder at: " << target_dir.string() << "\n";
			return false;
		}
	}

	const std::filesystem::path full_path = target_dir / filepath;
	const std::filesystem::path temp_path = full_path.string() + ".tmp";

	std::ofstream out_json(temp_path, std::ios::binary | std::ios::trunc);
	if (!out_json)
	{
		std::cerr << "[!] Failed to create temporary vocabulary JSON: " << temp_path.string()
		          << "\n";
		return false;
	}

	constexpr char hex_digits[] = "0123456789ABCDEF";
	bool is_first = true;
	out_json << "{\n";

	auto write_json_entry = [&](std::string_view raw_key, uint32_t token_id)
	{
		if (!is_first)
		{
			out_json << ",\n";
		}
		is_first = false;
		out_json << "  \"";

		const auto* bytes = reinterpret_cast<const uint8_t*>(raw_key.data());
		const int32_t length = static_cast<int32_t>(raw_key.size());
		for (int32_t idx = 0; idx < length;)
		{
			const uint8_t byte_value = bytes[idx];
			if (byte_value < 0x80U)
			{
				switch (byte_value)
				{
					case '"':
						out_json << "\\\"";
						break;
					case '\\':
						out_json << "\\\\";
						break;
					case '\b':
						out_json << "\\b";
						break;
					case '\f':
						out_json << "\\f";
						break;
					case '\n':
						out_json << "\\n";
						break;
					case '\r':
						out_json << "\\r";
						break;
					case '\t':
						out_json << "\\t";
						break;
					default:
						if (byte_value < 0x20U || byte_value == 0x7FU)
						{
							out_json << "\\u00" << hex_digits[(byte_value >> 4) & 0xF]
							         << hex_digits[byte_value & 0xF];
						}
						else
						{
							out_json.put(static_cast<char>(byte_value));
						}
						break;
				}
				++idx;
				continue;
			}

			const int32_t seq_start = idx;
			UChar32 codepoint = 0;
			U8_NEXT(bytes, idx, length, codepoint);
			if (codepoint >= 0)
			{
				out_json.write(raw_key.data() + seq_start,
				               static_cast<std::streamsize>(idx - seq_start));
			}
			else
			{
				out_json << "<0x" << hex_digits[(byte_value >> 4) & 0xF]
				         << hex_digits[byte_value & 0xF] << '>';
				idx = seq_start + 1;
			}
		}

		out_json << "\": " << token_id;
	};

	// 1. Slots [0 .. 7]: Special & chat control tokens
	constexpr std::string_view special_tokens[] = {
	    "PAD", "UNK", "BOS", "EOS", "IM_START", "IM_END", "ASSISTANCE", "END_OF_TURN"};
	for (uint32_t special_id = 0; special_id <= vocab::END_OF_TURN; ++special_id)
	{
		write_json_entry(special_tokens[special_id], special_id);
	}

	// 2. Slots [8 .. 775]: Multimodal byte codebooks (VIS_00..FF, VID_00..FF, AUD_00..FF)
	struct ModalityRange
	{
		const char* prefix;
		uint32_t start_id;
		uint32_t end_id;
	};
	constexpr ModalityRange modality_ranges[] = {
	    {"VIS_", vocab::VISUAL_START_ID, vocab::VISUAL_END_ID},
	    {"VID_", vocab::VIDEO_START_ID, vocab::VIDEO_END_ID},
	    {"AUD_", vocab::ACOUSTIC_START_ID, vocab::ACOUSTIC_END_ID}};
	for (const ModalityRange& range : modality_ranges)
	{
		for (uint32_t id = range.start_id; id <= range.end_id; ++id)
		{
			const uint32_t byte_value = id - range.start_id;
			std::string token = range.prefix;
			token.push_back(hex_digits[(byte_value >> 4) & 0xF]);
			token.push_back(hex_digits[byte_value & 0xF]);
			write_json_entry(token, id);
		}
	}

	// 3. Slots [776 .. 151,043]: Sorted active text tokens
	std::vector<std::pair<uint32_t, const std::string*>> sorted_text;
	sorted_text.reserve(input.main_dictionary.size());
	for (const auto& [word, token_id] : input.main_dictionary)
	{
		if (token_id >= vocab::TEXT_START_ID && token_id <= vocab::TEXT_MAX_ID)
		{
			sorted_text.emplace_back(token_id, &word);
		}
	}
	std::sort(sorted_text.begin(),
	          sorted_text.end(),
	          [](const auto& left, const auto& right) { return left.first < right.first; });
	for (const auto& [token_id, word_ptr] : sorted_text)
	{
		write_json_entry(*word_ptr, token_id);
	}

	// 4. Slots [151,044 .. 151,555]: Reserved expansion slots (EXP_000..EXP_1FF)
	for (uint32_t expansion_id = vocab::EXPANSION_START_ID; expansion_id <= vocab::EXPANSION_MAX_ID;
	     ++expansion_id)
	{
		const uint32_t slot_index = expansion_id - vocab::EXPANSION_START_ID;
		std::string token = "EXP_";
		token.push_back(hex_digits[(slot_index >> 8) & 0xF]);
		token.push_back(hex_digits[(slot_index >> 4) & 0xF]);
		token.push_back(hex_digits[slot_index & 0xF]);
		write_json_entry(token, expansion_id);
	}

	out_json << "\n}\n";
	out_json.close();
	if (!out_json)
	{
		std::cerr << "[!] Write failure while flushing vocabulary JSON: " << temp_path.string()
		          << "\n";
		std::error_code remove_error;
		std::filesystem::remove(temp_path, remove_error);
		return false;
	}

	std::error_code file_error;
	std::filesystem::rename(temp_path, full_path, file_error);
	if (file_error)
	{
		file_error.clear();
		std::filesystem::copy_file(
		    temp_path, full_path, std::filesystem::copy_options::overwrite_existing, file_error);
		if (!file_error)
		{
			std::error_code remove_error;
			std::filesystem::remove(temp_path, remove_error);
		}
	}
	if (file_error)
	{
		std::cerr << "[!] Failed to finalize vocabulary JSON file " << full_path.string() << ": "
		          << file_error.message() << "\n";
		return false;
	}

	return true;
}

bool AxiomTokenizer::load_vocabulary(const std::filesystem::path& filepath, Input& input)
{
	std::ifstream in_axiom(filepath, std::ios::binary);
	if (!in_axiom)
	{
		std::cerr << "[!] Failed to open vocabulary file: " << filepath.string() << "\n";
		return false;
	}

	char magic[4] = {};
	in_axiom.read(magic, sizeof(magic));
	if (in_axiom.gcount() != 4 || std::memcmp(magic, "AXVK", 4) != 0)
	{
		std::cerr << "[!] Fatal: Invalid magic bytes in vocab file: "
		          << filepath.filename().string() << " (expected 'AXVK')\n";
		return false;
	}

	uint64_t vocab_size = 0;
	in_axiom.read(reinterpret_cast<char*>(&vocab_size), sizeof(uint64_t));
	if (!in_axiom || vocab_size > 2000000ULL)
	{
		std::cerr << "[!] Fatal: Corrupt vocabulary size header in " << filepath.filename().string()
		          << "\n";
		return false;
	}

	if (vocab_size == 0)
	{
		std::cout << "[i] Vocabulary file " << filepath.filename().string()
		          << " contains 0 text tokens; preserving initialized vocabulary.\n";
		in_axiom.close();
		return true;
	}

	std::unordered_map<std::string, uint32_t> loaded_main;
	std::unordered_map<uint32_t, std::string> loaded_reverse;
	loaded_main.reserve(static_cast<size_t>(vocab_size));
	loaded_reverse.reserve(static_cast<size_t>(vocab_size));
	uint32_t loaded_next_id = vocab::TEXT_START_ID;
	std::array<bool, 256> seen_single_bytes {};
	size_t unique_single_bytes = 0;

	for (uint64_t i = 0; i < vocab_size; ++i)
	{
		uint32_t word_length = 0;
		in_axiom.read(reinterpret_cast<char*>(&word_length), sizeof(uint32_t));
		if (!in_axiom || word_length > 10485760U)
		{
			std::cerr << "[!] Incomplete vocabulary entry length at index " << i << "\n";
			return false;
		}

		std::string word(word_length, '\0');
		in_axiom.read(word.data(), static_cast<std::streamsize>(word_length));
		if (!in_axiom)
		{
			std::cerr << "[!] Incomplete vocabulary word data at index " << i << "\n";
			return false;
		}

		uint32_t token_id = 0;
		in_axiom.read(reinterpret_cast<char*>(&token_id), sizeof(uint32_t));
		if (!in_axiom)
		{
			std::cerr << "[!] Incomplete vocabulary token ID at index " << i << "\n";
			return false;
		}

		// Filter reserved special/modality/expansion slots if loading a full-map AXVK file
		if (token_id < vocab::TEXT_START_ID || token_id > vocab::TEXT_MAX_ID)
		{
			continue;
		}

		if (word.size() == 1)
		{
			const uint8_t byte_value = static_cast<uint8_t>(word[0]);
			if (!seen_single_bytes[byte_value])
			{
				seen_single_bytes[byte_value] = true;
				++unique_single_bytes;
			}
		}

		loaded_main[word] = token_id;
		loaded_reverse[token_id] = std::move(word);
		if (token_id >= loaded_next_id)
		{
			loaded_next_id = token_id + 1;
		}
	}

	bool loaded_byte_pair = (unique_single_bytes == 256U);
	std::vector<BytePairMerge> loaded_merges;
	char trailer_magic[4] = {};
	in_axiom.read(trailer_magic, sizeof(trailer_magic));
	const std::streamsize trailer_bytes = in_axiom.gcount();
	if (trailer_bytes != 0)
	{
		if (trailer_bytes != 4 || std::memcmp(trailer_magic, "BPE1", 4) != 0)
		{
			std::cerr << "[!] Corrupt trailing BPE metadata in vocabulary file: "
			          << filepath.filename().string() << "\n";
			return false;
		}
		uint64_t merge_count = 0;
		in_axiom.read(reinterpret_cast<char*>(&merge_count), sizeof(uint64_t));
		if (!in_axiom || merge_count > 2000000ULL)
		{
			std::cerr << "[!] Invalid BPE merge count in vocabulary file: "
			          << filepath.filename().string() << "\n";
			return false;
		}
		loaded_merges.resize(static_cast<size_t>(merge_count));
		for (uint64_t m = 0; m < merge_count; ++m)
		{
			BytePairMerge& merge = loaded_merges[static_cast<size_t>(m)];
			in_axiom.read(reinterpret_cast<char*>(&merge.left_token), sizeof(uint32_t));
			in_axiom.read(reinterpret_cast<char*>(&merge.right_token), sizeof(uint32_t));
			in_axiom.read(reinterpret_cast<char*>(&merge.merged_token), sizeof(uint32_t));
			if (!in_axiom || loaded_reverse.find(merge.merged_token) == loaded_reverse.end())
			{
				std::cerr << "[!] Corrupt BPE merge entry at index " << m << " in "
				          << filepath.filename().string() << "\n";
				return false;
			}
		}
		if (in_axiom.peek() != std::char_traits<char>::eof())
		{
			std::cerr << "[!] Trailing unexpected bytes after BPE metadata in vocabulary file: "
			          << filepath.filename().string() << "\n";
			return false;
		}
		loaded_byte_pair = true;
	}

	in_axiom.close();
	input.main_dictionary = std::move(loaded_main);
	input.reverse_main_dictionary = std::move(loaded_reverse);
	input.embedding_table.clear();
	input.decode_ids.clear();
	input.decode_vectors.clear();
	input.last_token = std::numeric_limits<uint32_t>::max();
	input.next_text_id = loaded_next_id;
	input.byte_pair_enabled = loaded_byte_pair;
	input.byte_pair_merges = std::move(loaded_merges);
	rebuild_merge_ranks(input);
	std::cout << "[OK] Loaded " << input.main_dictionary.size() << " vocabulary tokens from "
	          << filepath.filename().string() << "\n"
	          << std::flush;
	return true;
}
