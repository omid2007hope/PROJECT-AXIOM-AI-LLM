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
#include <queue>
#include <sstream>
#include <system_error>
#include <unicode/normalizer2.h>
#include <unicode/uchar.h>
#include <unicode/unistr.h>
#include <unicode/utf8.h>
#include <unordered_set>
#include <utility>

#include "../include/estimator.hpp"
#include "../include/parser.hpp"

namespace
{

// Returns true if c is an ASCII letter (A-Z or a-z).
bool is_ascii_letter(unsigned char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Returns true if c is an ASCII digit (0-9).
bool is_ascii_digit(unsigned char c)
{
	return c >= '0' && c <= '9';
}

// Returns true if c is a horizontal space or tab.
bool is_ascii_space_or_tab(unsigned char c)
{
	return c == ' ' || c == '\t';
}

// Returns true if c is LF (\n) or CR (\r).
bool is_ascii_newline(unsigned char c)
{
	return c == '\n' || c == '\r';
}

// Returns true if c is an ASCII letter or UTF-8 non-ASCII byte.
bool is_word_byte(unsigned char c)
{
	return is_ascii_letter(c) || c >= 0x80U;
}

// Returns true if c is printable ASCII punctuation (non-alphanumeric, non-space).
bool is_punctuation_byte(unsigned char c)
{
	return c > 0x20U && c < 0x7FU && !is_ascii_letter(c) && !is_ascii_digit(c);
}

// Returns true if (a, b) forms a recognized 2-character C/C++ operator.
bool is_operator_pair(char a, char b)
{
	return (a == '+' && b == '+') || (a == '-' && b == '-') || (a == '-' && b == '>') ||
	       (a == ':' && b == ':') || (a == '<' && b == '<') || (a == '>' && b == '>') ||
	       (a == '=' && b == '=') || (a == '!' && b == '=') || (a == '<' && b == '=') ||
	       (a == '>' && b == '=') || (a == '&' && b == '&') || (a == '|' && b == '|') ||
	       (a == '/' && b == '/') || (a == '/' && b == '*') || (a == '*' && b == '/') ||
	       (a == '+' && b == '=') || (a == '-' && b == '=') || (a == '*' && b == '=') ||
	       (a == '/' && b == '=') || (a == '%' && b == '=') || (a == '&' && b == '=') ||
	       (a == '|' && b == '=') || (a == '^' && b == '=');
}

// Matches a chat control marker at text[index]; returns marker length (0 if none) and its token ID.
size_t match_chat_control(std::string_view text, size_t index, uint32_t& out_token_id)
{
	if (index + 10 > text.size() || text[index] != '<' || text[index + 1] != '|')
	{
		return 0;
	}
	const std::string_view tail = text.substr(index);
	if (tail.starts_with("<|im_start|>"))
	{
		out_token_id = vocab::IM_START;
		return 12;
	}
	if (tail.starts_with("<|im_end|>"))
	{
		out_token_id = vocab::IM_END;
		return 10;
	}
	if (tail.starts_with("<|assistance|>"))
	{
		out_token_id = vocab::ASSISTANCE;
		return 14;
	}
	if (tail.starts_with("<|end_of_turn|>"))
	{
		out_token_id = vocab::END_OF_TURN;
		return 15;
	}
	return 0;
}

// Rejects 3+ identical consecutive ASCII letters (e.g., "aaa", "lll") while allowing indentation/markdown/operators.
bool has_triple_ascii_letter(std::string_view text)
{
	if (text.size() < 3)
	{
		return false;
	}
	for (size_t i = 2; i < text.size(); ++i)
	{
		const unsigned char c = static_cast<unsigned char>(text[i]);
		if (is_ascii_letter(c) && text[i] == text[i - 1] && text[i] == text[i - 2])
		{
			return true;
		}
	}
	return false;
}

// Case-preserving, leading-space-folding, code-aware GPT-style byte piece scanner (100% lossless).
// Calls on_control(token_id) for [4..7] chat markers and on_piece(std::string_view) for byte pieces.
template <typename OnControl, typename OnPiece>
void scan_bpe_pieces(std::string_view text, OnControl&& on_control, OnPiece&& on_piece)
{
	const size_t text_total_size = text.size();
	size_t index = 0;

	while (index < text_total_size)
	{
		uint32_t control_id = 0;
		const size_t control_len = match_chat_control(text, index, control_id);
		if (control_len > 0)
		{
			on_control(control_id);
			index += control_len;
			continue;
		}

		const size_t piece_start = index;
		unsigned char current = static_cast<unsigned char>(text[index]);

		// 1. Newline runs (\r\n or \n, up to 4 bytes)
		if (is_ascii_newline(current))
		{
			size_t end = index + 1;
			while (end < text_total_size &&
			       is_ascii_newline(static_cast<unsigned char>(text[end])) &&
			       (end - piece_start) < 4U)
			{
				++end;
			}
			on_piece(text.substr(piece_start, end - piece_start));
			index = end;
			continue;
		}

		// 2. Fold a single leading ' ' onto the following non-whitespace token (GPT-style space folding)
		bool has_leading_space = false;
		if (current == ' ' && index + 1 < text_total_size)
		{
			const unsigned char next = static_cast<unsigned char>(text[index + 1]);
			uint32_t next_ctrl = 0;
			if (!is_ascii_space_or_tab(next) && !is_ascii_newline(next) &&
			    match_chat_control(text, index + 1, next_ctrl) == 0)
			{
				has_leading_space = true;
				++index;
				current = next;
			}
		}

		// 3. Multi-space / tab indentation runs (e.g. 4-space code indent)
		if (!has_leading_space && is_ascii_space_or_tab(current))
		{
			size_t end = index + 1;
			while (end < text_total_size &&
			       is_ascii_space_or_tab(static_cast<unsigned char>(text[end])) &&
			       (end - piece_start) < 8U)
			{
				// Keep the final space before a non-whitespace token available to fold onto that token
				if (text[end] == ' ' && end + 1 < text_total_size)
				{
					const unsigned char after = static_cast<unsigned char>(text[end + 1]);
					if (!is_ascii_space_or_tab(after) && !is_ascii_newline(after))
					{
						break;
					}
				}
				++end;
			}
			on_piece(text.substr(piece_start, end - piece_start));
			index = end;
			continue;
		}

		// 4. Case-preserving word run (ASCII letters / UTF-8 non-ASCII + English contractions)
		if (is_word_byte(current))
		{
			size_t end = index + 1;
			while (end < text_total_size && (end - piece_start) < AxiomTokenizer::max_word_bytes)
			{
				const unsigned char c = static_cast<unsigned char>(text[end]);
				if (is_word_byte(c))
				{
					++end;
					continue;
				}
				// Keep contractions attached (e.g. doesn't, can't, it's, we're) so stems like "doesn" don't fragment
				if (c == '\'' && end + 1 < text_total_size &&
				    is_ascii_letter(static_cast<unsigned char>(text[end + 1])))
				{
					size_t suffix_end = end + 1;
					while (suffix_end < text_total_size && (suffix_end - end) <= 3U &&
					       is_ascii_letter(static_cast<unsigned char>(text[suffix_end])))
					{
						++suffix_end;
					}
					if ((suffix_end - piece_start) <= AxiomTokenizer::max_word_bytes)
					{
						end = suffix_end;
					}
				}
				break;
			}
			on_piece(text.substr(piece_start, end - piece_start));
			index = end;
			continue;
		}

		// 5. Short digit runs (1..3 digits, GPT-4/Llama-3 numeric chunking)
		if (is_ascii_digit(current))
		{
			size_t end = index + 1;
			while (end < text_total_size && is_ascii_digit(static_cast<unsigned char>(text[end])) &&
			       (end - index) < 3U)
			{
				++end;
			}
			on_piece(text.substr(piece_start, end - piece_start));
			index = end;
			continue;
		}

		// 6. C++ operators & repeated punctuation delimiters (::, ->, ++, <<, ==, ###, ```, ---)
		if (is_punctuation_byte(current))
		{
			size_t end = index + 1;
			if (end < text_total_size && text[end] == static_cast<char>(current))
			{
				while (end < text_total_size && text[end] == static_cast<char>(current) &&
				       (end - index) < 4U)
				{
					++end;
				}
			}
			else if (end < text_total_size &&
			         is_operator_pair(static_cast<char>(current), text[end]))
			{
				++end;
			}
			on_piece(text.substr(piece_start, end - piece_start));
			index = end;
			continue;
		}

		// 7. Any remaining control byte
		on_piece(text.substr(piece_start, (index - piece_start) + 1U));
		++index;
	}
}

// Iteratively merges lowest-rank BPE symbol pairs in-place (deferring leading-space merge until final step).
void apply_bpe_merges_to_symbols(const std::unordered_map<uint64_t, uint32_t>& merge_rank_table,
                                 const std::vector<BytePairMerge>& merges,
                                 uint32_t space_token_id,
                                 std::vector<uint32_t>& symbols)
{
	if (symbols.size() < 2 || merge_rank_table.empty())
	{
		return;
	}

	while (symbols.size() >= 2)
	{
		const bool protect_leading_space = (symbols[0] == space_token_id && symbols.size() > 2U);
		uint32_t best_rank = std::numeric_limits<uint32_t>::max();
		uint64_t best_pair = 0;

		for (size_t i = protect_leading_space ? 1U : 0U; i + 1 < symbols.size(); ++i)
		{
			const uint64_t pair_key = pack_token_pair(symbols[i], symbols[i + 1]);
			auto it = merge_rank_table.find(pair_key);
			if (it != merge_rank_table.end() && it->second < best_rank)
			{
				best_rank = it->second;
				best_pair = pair_key;
			}
		}

		if (best_rank == std::numeric_limits<uint32_t>::max() || best_rank >= merges.size())
		{
			break;
		}

		const uint32_t merged_id = merges[best_rank].merged_token;
		size_t write_idx = 0;
		for (size_t read_idx = 0; read_idx < symbols.size();)
		{
			if (read_idx + 1 < symbols.size() && !(protect_leading_space && read_idx == 0) &&
			    pack_token_pair(symbols[read_idx], symbols[read_idx + 1]) == best_pair)
			{
				symbols[write_idx++] = merged_id;
				read_idx += 2;
			}
			else
			{
				symbols[write_idx++] = symbols[read_idx++];
			}
		}
		symbols.resize(write_idx);
	}
}

} // namespace

// Applies ICU NFKC Unicode normalization in 32 MB UTF-8-safe chunks.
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

// Registers all 256 base single-byte tokens (printable ASCII first, then raw bytes) and enables BPE.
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

// Populates the 256-entry byte-to-token-ID lookup table from the active text dictionary.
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

// NFKC-normalizes text, scans BPE pieces, and accumulates piece frequencies for vocabulary training.
void AxiomTokenizer::count_corpus_words(std::string_view text,
                                        std::unordered_map<std::string, uint64_t>& word_counts)
{
	std::string normalized_text;
	if (!normalize_text_nfkc(text, normalized_text) || normalized_text.empty())
	{
		return;
	}

	scan_bpe_pieces(
	    normalized_text,
	    [](uint32_t) {},
	    [&](std::string_view piece)
	    {
		    if (piece.size() >= 2 && piece.size() <= max_word_bytes)
		    {
			    auto it = word_counts.find(std::string(piece));
			    if (it != word_counts.end())
			    {
				    ++it->second;
			    }
			    else
			    {
				    word_counts.emplace(std::string(piece), 1ULL);
			    }
		    }
	    });
}

// Trains byte-level BPE merge rules from piece counts up to max_vocabulary and updates dictionaries.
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

	struct BpeWord
	{
		std::vector<uint32_t> symbols;
		uint64_t frequency = 0;
	};

	// Deterministic piece order so BPE training is 100% reproducible across hash-map layouts
	std::vector<std::pair<const std::string*, uint64_t>> sorted_pieces;
	sorted_pieces.reserve(word_counts.size());
	for (const auto& [piece, freq] : word_counts)
	{
		if (piece.size() >= 2 && piece.size() <= max_word_bytes && freq > 0)
		{
			sorted_pieces.emplace_back(&piece, freq);
		}
	}
	std::sort(sorted_pieces.begin(),
	          sorted_pieces.end(),
	          [](const auto& a, const auto& b) { return *a.first < *b.first; });

	std::vector<BpeWord> bpe_words;
	bpe_words.reserve(sorted_pieces.size());
	for (const auto& [piece_ptr, freq] : sorted_pieces)
	{
		BpeWord word;
		word.frequency = freq;
		word.symbols.reserve(piece_ptr->size());
		for (unsigned char byte_value : *piece_ptr)
		{
			word.symbols.push_back(byte_tokens[byte_value]);
		}
		if (!input.merge_rank_table.empty())
		{
			apply_bpe_merges_to_symbols(input.merge_rank_table,
			                            input.byte_pair_merges,
			                            byte_tokens[static_cast<unsigned char>(' ')],
			                            word.symbols);
		}
		if (word.symbols.size() >= 2)
		{
			bpe_words.push_back(std::move(word));
		}
	}

	if (bpe_words.empty())
	{
		return 0;
	}

	const uint32_t space_token_id = byte_tokens[static_cast<unsigned char>(' ')];
	auto pair_is_eligible = [&](const std::vector<uint32_t>& syms, size_t idx) -> bool
	{
		// Defer folding a leading ' ' until the rest of the piece is a single complete token;
		// prevents duplicate space-prefixed partial trees (" F", " Fi", " co") and ensures
		// start-of-line ("File") and mid-sentence (" File") share the exact same base token.
		return !(idx == 0 && syms[0] == space_token_id && syms.size() > 2U);
	};

	std::unordered_map<uint64_t, uint64_t> pair_counts;
	std::unordered_map<uint64_t, std::vector<uint32_t>> pair_to_words;
	pair_counts.reserve(bpe_words.size() * 4);
	pair_to_words.reserve(bpe_words.size() * 4);

	for (uint32_t word_idx = 0; word_idx < static_cast<uint32_t>(bpe_words.size()); ++word_idx)
	{
		const auto& syms = bpe_words[word_idx].symbols;
		const uint64_t freq = bpe_words[word_idx].frequency;
		for (size_t i = 0; i + 1 < syms.size(); ++i)
		{
			if (!pair_is_eligible(syms, i))
			{
				continue;
			}
			const uint64_t pair_key = pack_token_pair(syms[i], syms[i + 1]);
			pair_counts[pair_key] += freq;
			auto& posting = pair_to_words[pair_key];
			if (posting.empty() || posting.back() != word_idx)
			{
				posting.push_back(word_idx);
			}
		}
	}

	auto starts_with_space = [&](uint32_t token_id) -> bool
	{
		if (token_id == space_token_id)
		{
			return true;
		}
		auto it = input.reverse_main_dictionary.find(token_id);
		return it != input.reverse_main_dictionary.end() && !it->second.empty() &&
		       it->second[0] == ' ';
	};

	struct HeapEntry
	{
		uint64_t count = 0;
		bool leading_space = false;
		uint64_t pair = 0;
		bool operator<(const HeapEntry& other) const
		{
			if (count != other.count)
			{
				return count < other.count;
			}
			// Prefer completing non-space word pieces before attaching a leading space on tie
			if (leading_space != other.leading_space)
			{
				return leading_space && !other.leading_space;
			}
			return pair > other.pair;
		}
	};

	std::priority_queue<HeapEntry> pair_heap;
	for (const auto& [pair_key, count] : pair_counts)
	{
		if (count >= frequency_floor)
		{
			const uint32_t left_id = static_cast<uint32_t>(pair_key >> 32);
			pair_heap.push(HeapEntry {count, starts_with_space(left_id), pair_key});
		}
	}

	std::vector<uint32_t> touched_stamp(bpe_words.size(), 0U);
	uint32_t current_stamp = 0U;
	size_t merges_added = 0;

	while (!pair_heap.empty() && input.next_text_id <= max_allowed_id)
	{
		const HeapEntry top = pair_heap.top();
		pair_heap.pop();

		auto count_it = pair_counts.find(top.pair);
		if (count_it == pair_counts.end() || count_it->second != top.count ||
		    top.count < frequency_floor)
		{
			continue;
		}

		const uint32_t left_id = static_cast<uint32_t>(top.pair >> 32);
		const uint32_t right_id = static_cast<uint32_t>(top.pair & 0xFFFFFFFFULL);

		auto left_it = input.reverse_main_dictionary.find(left_id);
		auto right_it = input.reverse_main_dictionary.find(right_id);
		if (left_it == input.reverse_main_dictionary.end() ||
		    right_it == input.reverse_main_dictionary.end())
		{
			count_it->second = 0;
			continue;
		}

		std::string merged_text = left_it->second + right_it->second;
		if (merged_text.size() > max_word_bytes || has_triple_ascii_letter(merged_text))
		{
			count_it->second = 0;
			continue;
		}

		uint32_t merged_id = 0;
		auto existing_merged = input.main_dictionary.find(merged_text);
		if (existing_merged != input.main_dictionary.end() &&
		    existing_merged->second >= vocab::TEXT_START_ID &&
		    existing_merged->second <= vocab::TEXT_MAX_ID)
		{
			merged_id = existing_merged->second;
			if (input.merge_rank_table.contains(top.pair))
			{
				count_it->second = 0;
				continue;
			}
		}
		else
		{
			while (input.next_text_id <= max_allowed_id &&
			       input.reverse_main_dictionary.contains(input.next_text_id))
			{
				++input.next_text_id;
			}

			if (input.next_text_id > max_allowed_id)
			{
				std::cerr << "[!] Vocabulary limit reached (max ID: " << max_allowed_id
				          << "); stopping BPE merges.\n";
				break;
			}

			merged_id = input.next_text_id++;
			input.main_dictionary[merged_text] = merged_id;
			input.reverse_main_dictionary[merged_id] = std::move(merged_text);
		}

		const uint32_t new_rank = static_cast<uint32_t>(input.byte_pair_merges.size());
		input.byte_pair_merges.push_back(BytePairMerge {left_id, right_id, merged_id});
		input.merge_rank_table[top.pair] = new_rank;
		++merges_added;

		// Update only words containing top.pair
		auto posting_it = pair_to_words.find(top.pair);
		if (posting_it == pair_to_words.end())
		{
			count_it->second = 0;
			continue;
		}
		std::vector<uint32_t> affected_words = std::move(posting_it->second);
		pair_to_words.erase(posting_it);

		if (++current_stamp == 0U)
		{
			std::fill(touched_stamp.begin(), touched_stamp.end(), 0U);
			current_stamp = 1U;
		}

		std::vector<uint64_t> dirty_pairs;
		for (uint32_t word_idx : affected_words)
		{
			if (touched_stamp[word_idx] == current_stamp)
			{
				continue;
			}
			touched_stamp[word_idx] = current_stamp;

			BpeWord& word = bpe_words[word_idx];
			auto& syms = word.symbols;
			if (syms.size() < 2)
			{
				continue;
			}

			bool matched = false;
			for (size_t i = 0; i + 1 < syms.size(); ++i)
			{
				if (pair_is_eligible(syms, i) && syms[i] == left_id && syms[i + 1] == right_id)
				{
					matched = true;
					break;
				}
			}
			if (!matched)
			{
				continue;
			}

			// Decrement old eligible adjacent pair counts for this word
			for (size_t i = 0; i + 1 < syms.size(); ++i)
			{
				if (!pair_is_eligible(syms, i))
				{
					continue;
				}
				const uint64_t old_pair = pack_token_pair(syms[i], syms[i + 1]);
				auto pc_it = pair_counts.find(old_pair);
				if (pc_it != pair_counts.end())
				{
					pc_it->second =
					    (pc_it->second > word.frequency) ? (pc_it->second - word.frequency) : 0ULL;
					if (old_pair != top.pair && pc_it->second >= frequency_floor)
					{
						dirty_pairs.push_back(old_pair);
					}
				}
			}

			// Merge eligible adjacent (left_id, right_id) -> merged_id in-place
			const bool protect_leading_space = (syms[0] == space_token_id && syms.size() > 2U);
			size_t write_idx = 0;
			for (size_t read_idx = 0; read_idx < syms.size();)
			{
				if (read_idx + 1 < syms.size() && !(protect_leading_space && read_idx == 0) &&
				    syms[read_idx] == left_id && syms[read_idx + 1] == right_id)
				{
					syms[write_idx++] = merged_id;
					read_idx += 2;
				}
				else
				{
					syms[write_idx++] = syms[read_idx++];
				}
			}
			syms.resize(write_idx);

			// Increment new eligible adjacent pair counts & register inverted index
			for (size_t i = 0; i + 1 < syms.size(); ++i)
			{
				if (!pair_is_eligible(syms, i))
				{
					continue;
				}
				const uint64_t new_pair = pack_token_pair(syms[i], syms[i + 1]);
				uint64_t& new_count = pair_counts[new_pair];
				new_count += word.frequency;
				auto& post = pair_to_words[new_pair];
				if (post.empty() || post.back() != word_idx)
				{
					post.push_back(word_idx);
				}
				if (new_count >= frequency_floor)
				{
					dirty_pairs.push_back(new_pair);
				}
			}
		}

		// Push updated counts onto heap (stale entries lazily skipped on pop)
		std::sort(dirty_pairs.begin(), dirty_pairs.end());
		dirty_pairs.erase(std::unique(dirty_pairs.begin(), dirty_pairs.end()), dirty_pairs.end());
		for (uint64_t dp : dirty_pairs)
		{
			const uint64_t updated_count = pair_counts[dp];
			if (updated_count >= frequency_floor)
			{
				const uint32_t dp_left = static_cast<uint32_t>(dp >> 32);
				pair_heap.push(HeapEntry {updated_count, starts_with_space(dp_left), dp});
			}
		}
		pair_counts[top.pair] = 0;
	}

	return merges_added;
}

// Encodes a text stream into token IDs using chat markers, direct dict hits, and cached BPE merges.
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
	output_tokens.reserve(text.size() / 3 + 16);

	const bool has_bpe_merges = !input.merge_rank_table.empty() && !input.byte_pair_merges.empty();

	// Bounded per-stream piece cache accelerates large-corpus encoding (~50x speedup on repeated words)
	constexpr size_t max_piece_cache_entries = 65536U;
	std::unordered_map<std::string, std::vector<uint32_t>> piece_cache;
	std::vector<uint32_t> scratch_symbols;
	std::string lookup_key;
	scratch_symbols.reserve(max_word_bytes);
	lookup_key.reserve(max_word_bytes);

	scan_bpe_pieces(
	    text,
	    [&](uint32_t control_id) { output_tokens.push_back(control_id); },
	    [&](std::string_view piece)
	    {
		    if (piece.empty())
		    {
			    return;
		    }
		    if (piece.size() == 1)
		    {
			    output_tokens.push_back(byte_tokens[static_cast<unsigned char>(piece[0])]);
			    return;
		    }

		    lookup_key.assign(piece.data(), piece.size());

		    // Fast path: direct vocabulary match for whole piece (works for both BPE and legacy AXVK dicts)
		    auto exact_it = input.main_dictionary.find(lookup_key);
		    if (exact_it != input.main_dictionary.end() &&
			    exact_it->second >= vocab::TEXT_START_ID && exact_it->second <= vocab::TEXT_MAX_ID)
		    {
			    output_tokens.push_back(exact_it->second);
			    return;
		    }

		    if (!has_bpe_merges)
		    {
			    // Legacy dictionary without BPE1 merge rules: preserve leading space + exact word lookup
			    if (piece[0] == ' ' && piece.size() >= 3)
			    {
				    output_tokens.push_back(byte_tokens[static_cast<unsigned char>(' ')]);
				    lookup_key.assign(piece.data() + 1, piece.size() - 1);
				    auto word_it = input.main_dictionary.find(lookup_key);
				    if (word_it != input.main_dictionary.end() &&
					    word_it->second >= vocab::TEXT_START_ID &&
					    word_it->second <= vocab::TEXT_MAX_ID)
				    {
					    output_tokens.push_back(word_it->second);
					    return;
				    }
				    for (size_t k = 1; k < piece.size(); ++k)
				    {
					    output_tokens.push_back(byte_tokens[static_cast<unsigned char>(piece[k])]);
				    }
				    return;
			    }
			    for (unsigned char byte_value : piece)
			    {
				    output_tokens.push_back(byte_tokens[byte_value]);
			    }
			    return;
		    }

		    auto cached_it = piece_cache.find(lookup_key);
		    if (cached_it != piece_cache.end())
		    {
			    output_tokens.insert(
			        output_tokens.end(), cached_it->second.begin(), cached_it->second.end());
			    return;
		    }

		    scratch_symbols.clear();
		    for (unsigned char byte_value : piece)
		    {
			    scratch_symbols.push_back(byte_tokens[byte_value]);
		    }
		    apply_bpe_merges_to_symbols(input.merge_rank_table,
			                            input.byte_pair_merges,
			                            byte_tokens[static_cast<unsigned char>(' ')],
			                            scratch_symbols);
		    output_tokens.insert(
		        output_tokens.end(), scratch_symbols.begin(), scratch_symbols.end());

		    if (piece_cache.size() < max_piece_cache_entries)
		    {
			    piece_cache.emplace(lookup_key, scratch_symbols);
		    }
	    });
}

// Convenience wrapper that resolves base byte tokens and encodes text into a new token ID vector.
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

// Decodes token IDs back into UTF-8 text via reverse_main_dictionary (skipping control IDs 0..7).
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

// Formats any token ID (special, chat, text, visual, video, acoustic, expansion) into a display string.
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

// Legacy word normalizer: preserves <tag> markers, applies NFKC, strips edge punctuation, and lowercases ASCII.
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

// Tokenizes whitespace-separated words in legacy mode, registering unseen words or mapping them to <UNK>.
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

// Atomically serializes the sorted text dictionary and optional BPE1 merge table to binary AXVK format.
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

	EstimatedModelTelemetry telemetry {};
	if (!Modeling::live_telemetry_estimator(input.main_dictionary, telemetry) ||
	    telemetry.e_parameter > LanguageModelSize::LLM)
	{
		std::cerr << "[!] Skipping vocabulary creation: estimated parameter count ("
		          << telemetry.e_parameter << ") exceeds limit (" << LanguageModelSize::LLM
		          << ").\n";
		return false;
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

// Atomically exports special, multimodal codebook, and active text tokens as a UTF-8 escaped JSON map.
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
	std::unordered_set<std::string> emitted_keys;
	std::unordered_set<uint32_t> emitted_ids;
	emitted_keys.reserve(input.main_dictionary.size() + 800U);
	emitted_ids.reserve(input.main_dictionary.size() + 800U);
	out_json << "{\n";

	auto write_json_entry = [&](std::string_view raw_key, uint32_t token_id)
	{
		if (emitted_ids.contains(token_id))
		{
			return;
		}

		std::string escaped_key;
		escaped_key.reserve(raw_key.size() + 8U);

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
						escaped_key += "\\\"";
						break;
					case '\\':
						escaped_key += "\\\\";
						break;
					case '\b':
						escaped_key += "\\b";
						break;
					case '\f':
						escaped_key += "\\f";
						break;
					case '\n':
						escaped_key += "\\n";
						break;
					case '\r':
						escaped_key += "\\r";
						break;
					case '\t':
						escaped_key += "\\t";
						break;
					default:
						if (byte_value < 0x20U || byte_value == 0x7FU)
						{
							escaped_key += "\\u00";
							escaped_key.push_back(hex_digits[(byte_value >> 4) & 0xF]);
							escaped_key.push_back(hex_digits[byte_value & 0xF]);
						}
						else
						{
							escaped_key.push_back(static_cast<char>(byte_value));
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
				escaped_key.append(raw_key.data() + seq_start,
				                   static_cast<size_t>(idx - seq_start));
			}
			else
			{
				escaped_key += "<0x";
				escaped_key.push_back(hex_digits[(byte_value >> 4) & 0xF]);
				escaped_key.push_back(hex_digits[byte_value & 0xF]);
				escaped_key.push_back('>');
				idx = seq_start + 1;
			}
		}

		if (emitted_keys.contains(escaped_key))
		{
			return;
		}
		emitted_keys.insert(escaped_key);
		emitted_ids.insert(token_id);

		if (!is_first)
		{
			out_json << ",\n";
		}
		is_first = false;
		out_json << "  \"" << escaped_key << "\": " << token_id;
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

	// Expansion slots [151,044 .. 151,555] are intentionally omitted from text vocab.json
	// so flat text lookup maps remain contiguous through [0 .. active_text_max].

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

// Loads a binary AXVK vocabulary (and optional BPE1 merge table) into Input and rebuilds merge ranks.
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
