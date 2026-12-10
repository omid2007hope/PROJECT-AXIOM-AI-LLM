// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90c UrhG.
 */

#ifndef include_parser
#define include_parser

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdfloat>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "config.hpp"

struct Test
{
	std::vector<std::string> test_input {};

	std::vector<std::string> data_image = {};
	std::vector<std::string> data_video = {};
	std::vector<std::string> data_voice = {};
};

struct BytePairMerge
{
	uint32_t left_token = 0;
	uint32_t right_token = 0;
	uint32_t merged_token = 0;
};

struct Input
{
	std::vector<uint32_t> tokenized_data = {};
	std::vector<std::bfloat16_t> embedded_data = {};

	mutable std::vector<uint32_t> decode_ids = {};
	mutable std::vector<float> decode_vectors = {};

	std::unordered_map<uint32_t, std::vector<std::bfloat16_t>> embedding_table = {};

	// IDs
	uint32_t last_token = std::numeric_limits<uint32_t>::max();

	// Global Vocabulary Dictionaries (The Discrete VQ-VAEs)
	// text, number, symbols
	std::unordered_map<std::string, uint32_t> main_dictionary = {};
	std::unordered_map<uint32_t, std::string> reverse_main_dictionary = {};

	// Native byte-level BPE merge rules (ordered by merge rank)
	bool byte_pair_enabled = false;
	std::vector<BytePairMerge> byte_pair_merges = {};
	std::unordered_map<uint64_t, uint32_t> merge_rank_table = {};

	std::unordered_map<uint8_t, uint32_t> image_dictionary = {};
	std::unordered_map<uint8_t, uint32_t> video_dictionary = {};
	std::unordered_map<uint8_t, uint32_t> voice_dictionary = {};

	// Production Mode User Inputs (When developer_mode = false)
	std::vector<std::string> user_input = {};

	std::vector<std::string> user_image_paths = {};
	std::vector<std::string> user_video_paths = {};
	std::vector<std::string> user_voice_paths = {};

	// Global ID Counters (Dense contiguous modality blocks within [0, 151935])
	uint32_t next_text_id = vocab::TEXT_START_ID;
	uint32_t next_image_id = vocab::VISUAL_START_ID;
	uint32_t next_video_id = vocab::VIDEO_START_ID;
	uint32_t next_voice_id = vocab::ACOUSTIC_START_ID;
};

inline uint64_t pack_token_pair(uint32_t left_token, uint32_t right_token)
{
	return (static_cast<uint64_t>(left_token) << 32) | static_cast<uint64_t>(right_token);
}

inline void rebuild_merge_ranks(Input& input)
{
	input.merge_rank_table.clear();
	input.merge_rank_table.reserve(input.byte_pair_merges.size());
	for (size_t rank = 0; rank < input.byte_pair_merges.size(); ++rank)
	{
		const BytePairMerge& merge = input.byte_pair_merges[rank];
		input.merge_rank_table[pack_token_pair(merge.left_token, merge.right_token)] =
		    static_cast<uint32_t>(rank);
	}
}

// Deterministic 64-bit FNV-1a checksum over token IDs, bytes, and merge rules
inline uint64_t compute_vocabulary_checksum(const Input& input)
{
	if (input.main_dictionary.empty())
	{
		return 0ULL;
	}
	uint64_t hash_state = 14695981039346656037ULL;
	constexpr uint64_t hash_prime = 1099511628211ULL;
	auto mix_bytes = [&](const void* data, size_t count)
	{
		const uint8_t* bytes = static_cast<const uint8_t*>(data);
		for (size_t i = 0; i < count; ++i)
		{
			hash_state ^= static_cast<uint64_t>(bytes[i]);
			hash_state *= hash_prime;
		}
	};
	auto mix_value = [&](auto value) { mix_bytes(&value, sizeof(value)); };

	const char version_tag[8] = {'A', 'X', 'V', 'O', 'C', 'A', 'B', '2'};
	mix_bytes(version_tag, sizeof(version_tag));
	mix_value(static_cast<uint8_t>(input.byte_pair_enabled ? 1U : 0U));

	std::vector<std::pair<uint32_t, const std::string*>> sorted_entries;
	sorted_entries.reserve(input.main_dictionary.size());
	for (const auto& entry : input.main_dictionary)
	{
		sorted_entries.emplace_back(entry.second, &entry.first);
	}
	std::sort(sorted_entries.begin(),
	          sorted_entries.end(),
	          [](const auto& left, const auto& right)
	          {
		          if (left.first != right.first)
		          {
			          return left.first < right.first;
		          }
		          return *left.second < *right.second;
	          });

	mix_value(static_cast<uint64_t>(sorted_entries.size()));
	for (const auto& entry : sorted_entries)
	{
		mix_value(entry.first);
		mix_value(static_cast<uint64_t>(entry.second->size()));
		if (!entry.second->empty())
		{
			mix_bytes(entry.second->data(), entry.second->size());
		}
	}

	mix_value(static_cast<uint64_t>(input.byte_pair_merges.size()));
	for (const BytePairMerge& merge : input.byte_pair_merges)
	{
		mix_value(merge.left_token);
		mix_value(merge.right_token);
		mix_value(merge.merged_token);
	}

	return (hash_state == 0ULL) ? 1ULL : hash_state;
}

// Computes Tensor Core 8-aligned active vocabulary upper bound across all loaded modalities
inline size_t compute_active_vocabulary(const Input& input, size_t max_vocabulary)
{
	size_t highest_token = 0;
	if (input.next_text_id > vocab::TEXT_START_ID)
	{
		highest_token = static_cast<size_t>(input.next_text_id);
	}
	for (const auto& entry : input.main_dictionary)
	{
		const size_t candidate = static_cast<size_t>(entry.second) + 1ULL;
		if (candidate > highest_token)
		{
			highest_token = candidate;
		}
	}
	if (!input.image_dictionary.empty())
	{
		const size_t visual_bound = static_cast<size_t>(vocab::VISUAL_END_ID) + 1ULL;
		if (visual_bound > highest_token)
		{
			highest_token = visual_bound;
		}
	}
	if (!input.video_dictionary.empty())
	{
		const size_t video_bound = static_cast<size_t>(vocab::VIDEO_END_ID) + 1ULL;
		if (video_bound > highest_token)
		{
			highest_token = video_bound;
		}
	}
	if (!input.voice_dictionary.empty())
	{
		const size_t acoustic_bound = static_cast<size_t>(vocab::ACOUSTIC_END_ID) + 1ULL;
		if (acoustic_bound > highest_token)
		{
			highest_token = acoustic_bound;
		}
	}
	if (highest_token == 0)
	{
		return 0;
	}
	const size_t aligned_vocabulary = (highest_token + 7ULL) & ~7ULL;
	return (max_vocabulary > 0 && aligned_vocabulary > max_vocabulary) ? max_vocabulary
	                                                                   : aligned_vocabulary;
}

// ***********
// File size formatter
// ***********
inline std::string format_file_size(uintmax_t bytes)
{
	std::ostringstream oss;

	if (bytes < 1024)
	{
		oss << bytes << " B";
	}
	else if (bytes < 1024 * 1024)
	{
		oss << std::fixed << std::setprecision(1) << (bytes / 1024.0) << " KB";
	}
	else if (bytes < 1024ULL * 1024ULL * 1024ULL)
	{
		oss << std::fixed << std::setprecision(1) << (bytes / (1024.0 * 1024.0)) << " MB";
	}
	else
	{
		oss << std::fixed << std::setprecision(2) << (bytes / (1024.0 * 1024.0 * 1024.0)) << " GB";
	}

	return oss.str();
}

class Parser
{
private:
	// Binary file written by embedding(); decided by the caller.
	std::filesystem::path embedded_path;

	// Folders searched for relative media file names; decided by the caller.
	std::vector<std::filesystem::path> asset_dirs;

	// Files processed in the last bulk tokenization
	std::vector<std::filesystem::path> last_bulk_files = {};

	// Streaming token-sink state for out-of-core ingestion (bounded <= 1 MiB RAM)
	std::ofstream active_ocean_stream_;
	std::vector<uint32_t> active_ocean_buffer_ = {};
	size_t active_ocean_count_ = 0;
	bool streaming_to_disk_ = false;
	bool stream_write_failed_ = false;

	void emit_token(Input& input, uint32_t token_id)
	{
		if (streaming_to_disk_)
		{
			active_ocean_buffer_.push_back(token_id);
			++active_ocean_count_;
			if (active_ocean_buffer_.size() >= (config::chunk_tokens * 4))
			{
				flush_ocean_buffer();
			}
			return;
		}
		input.tokenized_data.push_back(token_id);
	}

	void flush_ocean_buffer()
	{
		if (!streaming_to_disk_ || active_ocean_buffer_.empty() || stream_write_failed_)
		{
			return;
		}
		active_ocean_stream_.write(
		    reinterpret_cast<const char*>(active_ocean_buffer_.data()),
		    static_cast<std::streamsize>(active_ocean_buffer_.size() * sizeof(uint32_t)));
		if (!active_ocean_stream_)
		{
			stream_write_failed_ = true;
		}
		active_ocean_buffer_.clear();
	}

	size_t active_token_count(const Input& input) const
	{
		return streaming_to_disk_ ? active_ocean_count_ : input.tokenized_data.size();
	}

	// ********************
	// add to dictionaries
	// ********************
	template <typename T>
	void add_assign_increase(const T& data,
	                         std::unordered_map<T, uint32_t>& dictionary,
	                         uint32_t& next_id,
	                         Input& input)
	{
		auto existing = dictionary.find(data);
		if (existing == dictionary.end())
		{
			if constexpr (std::is_same_v<T, std::string>)
			{
				if (next_id > vocab::TEXT_MAX_ID)
				{
					emit_token(input, vocab::UNK);
					return;
				}
				dictionary[data] = next_id;
				input.reverse_main_dictionary[next_id] = data;
				emit_token(input, next_id);
				next_id += 1;
				return;
			}
			else if constexpr (std::is_same_v<T, uint8_t>)
			{
				uint32_t byte_id = 0;
				if (next_id >= vocab::ACOUSTIC_START_ID)
				{
					byte_id = vocab::ACOUSTIC_START_ID + static_cast<uint32_t>(data);
				}
				else if (next_id >= vocab::VIDEO_START_ID)
				{
					byte_id = vocab::VIDEO_START_ID + static_cast<uint32_t>(data);
				}
				else
				{
					byte_id = vocab::VISUAL_START_ID + static_cast<uint32_t>(data);
				}
				dictionary[data] = byte_id;
				emit_token(input, byte_id);
				return;
			}
			else
			{
				if (next_id < vocab::VOCAB_SIZE)
				{
					uint32_t id = next_id++;
					dictionary[data] = id;
					emit_token(input, id);
				}
				else
				{
					emit_token(input, vocab::UNK);
				}
				return;
			}
		}
		emit_token(input, existing->second);
	}

	// ********************
	// Generic data saver for any vector type (floats, ints, etc.)
	// ********************
	template <typename T>
	void save_data(const std::vector<T>& data, const std::filesystem::path& full_path)
	{
		// Create the output folder (and any subfolders) if they don't exist
		if (!full_path.parent_path().empty())
		{
			std::error_code ec;
			std::filesystem::create_directories(full_path.parent_path(), ec);
		}

		// Use full_path for the file stream
		std::ofstream out_file(full_path, std::ios::binary | std::ios::trunc);

		if (!out_file)
		{
			std::cerr << "Warning: Failed to open " << full_path << " for writing.\n";
			return;
		}
		// Write the entire vector to disk in one lightning-fast operation
		out_file.write(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(T));
		out_file.close();
		std::cout << "Saved " << data.size() << " items to " << full_path << "\n" << std::flush;
	}

	// ********************
	// Read from disk
	// ********************
	void tokenize_from_disk(const std::string& fileName,
	                        std::unordered_map<uint8_t, uint32_t>& dictionary,
	                        uint32_t& next_id,
	                        Input& input)
	{
		std::string cleaned_name = fileName;
		if (cleaned_name.size() >= 2 && cleaned_name.front() == '"' && cleaned_name.back() == '"')
		{
			cleaned_name = cleaned_name.substr(1, cleaned_name.size() - 2);
		}

		std::filesystem::path c_standard_fileName(cleaned_name);

		if (!c_standard_fileName.is_absolute())
		{
			for (const auto& dir : asset_dirs)
			{
				const std::filesystem::path each_path = dir / cleaned_name;
				if (std::filesystem::exists(each_path))
				{
					c_standard_fileName = each_path;
					break;
				}
			}
		}

		auto tokenize_single_file = [&](const std::filesystem::path& path)
		{
			std::error_code ec;
			uintmax_t fsize = std::filesystem::file_size(path, ec);
			if (ec)
				fsize = 0;
			std::ifstream parsed_data(path, std::ios::binary);
			if (!parsed_data)
			{
				std::cerr << "Failed to open " << path << "\n";
				return false;
			}
			char buf[config::io_buffer_bytes];
			uintmax_t bytes_read = 0;
			uintmax_t last_progress_bytes = 0;
			const bool show_progress = (fsize >= config::progress_min_file_bytes);
			const size_t initial_tokens = active_token_count(input);

			while (parsed_data.read(buf, sizeof(buf)) || parsed_data.gcount() > 0)
			{
				std::streamsize n = parsed_data.gcount();
				for (std::streamsize i = 0; i < n; ++i)
				{
					add_assign_increase(static_cast<uint8_t>(buf[i]), dictionary, next_id, input);
				}
				bytes_read += static_cast<uintmax_t>(n);
				if (show_progress &&
				    (bytes_read - last_progress_bytes >= config::progress_step_bytes ||
				     bytes_read >= fsize))
				{
					last_progress_bytes = bytes_read;
					const double pct =
					    (fsize > 0)
					        ? (static_cast<double>(bytes_read) / static_cast<double>(fsize)) * 100.0
					        : 100.0;
					constexpr int bar_w = config::progress_bar_width;
					const int filled = static_cast<int>((pct / 100.0) * bar_w);
					std::string bar = "[";
					for (int b = 0; b < bar_w; ++b)
					{
						if (b < filled)
						{
							bar += '=';
						}
						else if (b == filled && filled < bar_w)
						{
							bar += '>';
						}
						else
						{
							bar += ' ';
						}
					}
					bar += "]";
					{
						FormatGuard fmt(std::cout);
						std::cout << "\r  [..] Ingesting " << path.filename().string() << " " << bar
						          << " " << std::fixed << std::setprecision(1) << pct << "%"
						          << std::flush;
					}
				}
			}
			const size_t added = active_token_count(input) - initial_tokens;
			if (show_progress)
			{
				std::cout
				    << "\r                                                                                \r";
			}
			std::cout << "  [OK] Ingested " << path.filename().string() << " ("
			          << format_file_size(fsize) << ") -> " << added << " tokens mapped\n"
			          << std::flush;
			return true;
		};

		std::error_code ec;
		if (std::filesystem::is_directory(c_standard_fileName, ec))
		{
			bool found_any = false;
			for (const auto& entry : std::filesystem::directory_iterator(c_standard_fileName, ec))
			{
				if (entry.is_regular_file(ec))
				{
					if (tokenize_single_file(entry.path()))
					{
						found_any = true;
					}
				}
			}
			if (!found_any)
			{
				std::cerr << "Failed to open or find files in " << c_standard_fileName << "\n";
			}
			return;
		}

		if (!std::filesystem::exists(c_standard_fileName, ec))
		{
			std::cerr << "Failed to open " << c_standard_fileName << "\n";
			return;
		}

		tokenize_single_file(c_standard_fileName);
	}

public:
	// Mode (true: tokenize the Test samples, false: tokenize the user's Input)
	bool developer_mode;

	// Every setting is handed in by the caller; the parser decides nothing.
	Parser(bool developer_mode,
	       std::filesystem::path embedded_path,
	       std::vector<std::filesystem::path> asset_dirs)
	    : embedded_path(std::move(embedded_path)),
	      asset_dirs(std::move(asset_dirs)),
	      developer_mode(developer_mode)
	{
	}

	// Standalone parser, isolated from AI!
	std::vector<uint32_t> tokenization(Input& input, Test& test);

	// Bulk directory parser: scans and tokenizes all files in a folder (Text, PDF, Images, Video, Audio, 3D Models).
	// When ocean_path is non-empty, token IDs stream directly to disk in bounded 1 MiB chunks.
	size_t bulk_tokenize_directory(const std::filesystem::path& dir_path,
	                               Input& input,
	                               size_t max_files = 0,
	                               uint32_t min_frequency = 1,
	                               const std::filesystem::path& ocean_path = {},
	                               bool shuffle_files = false,
	                               uint32_t shuffle_seed = config::random_seed,
	                               size_t* total_tokens = nullptr,
	                               bool preserve_vocabulary = false);

	// Splits a streamed staging file into bounded validation tokens + globally block-shuffled Train Ocean
	bool prepare_training_ocean(const std::filesystem::path& staging_path,
	                            const std::filesystem::path& ocean_path,
	                            size_t context_window,
	                            size_t pool_capacity,
	                            uint32_t shuffle_seed,
	                            std::vector<uint32_t>& validation_tokens,
	                            size_t& train_tokens_out) const;

	// Writes flat uint32_t token IDs to disk in bounded chunks (the persistent Token Ocean)
	bool save_token_ocean(const std::filesystem::path& target_path,
	                      const std::vector<uint32_t>& token_stream) const;

	// Returns the list of files processed in the most recent bulk tokenization run
	const std::vector<std::filesystem::path>& get_last_bulk_files() const
	{
		return last_bulk_files;
	}

	// Standalone parser, isolated from AI!
	std::vector<std::bfloat16_t> embedding(Input& input, Test& test);

	// Decoder: finds the nearest token ID in the embedding space for a continuous prediction vector
	uint32_t decode_token(const Input& input, const std::vector<float>& embedding_vector);

	// Formats a discrete token ID back into its human-readable representation
	std::string token_to_string(const Input& input, uint32_t token_id);

	// Decodes continuous embedding prediction directly to human-readable string
	std::string decode_prediction(const Input& input, const std::vector<float>& embedding_vector);

	// Ensures the embedding lookup table is populated for all known tokens
	void build_embedding_table(Input& input);

	// Tokenizes a text prompt string into discrete token IDs, registering any unseen words
	std::vector<uint32_t> tokenize_prompt(Input& input, const std::string& prompt);

	// Read-only variant for inference: byte-level BPE uses zero <UNK>; legacy word mode maps unseen words to <UNK>
	std::vector<uint32_t> tokenize_for_inference(const Input& input, const std::string& prompt);

	// Native byte-level BPE training, encoding, and lossless byte decoding
	void train_byte_tokenizer(Input& input,
	                          const std::vector<std::string>& corpus_texts,
	                          uint32_t min_frequency = 2,
	                          size_t max_vocabulary = config::default_token_budget,
	                          bool preserve_vocabulary = false);
	std::vector<uint32_t> encode_byte_tokens(const Input& input, const std::string& text) const;
	std::string decode_byte_tokens(const Input& input, const std::vector<uint32_t>& tokens) const;

	// Pre-seeds x86_64 primitives and control tokens into vocabulary
	void init_reserved_vocabulary(Input& input);

	// Exact case-preserving longest-match tokenizer for native Axiom BPE vocabulary
	std::vector<uint32_t> tokenize_exact_code(const Input& input,
	                                          const std::string& raw_prompt) const;
	static std::vector<uint32_t> tokenize_exact_code(
	    const std::string& raw_prompt, const std::unordered_map<std::string, uint32_t>& vocab);

	// Right-aligned window of token IDs: newest token in the last slot, leading slots are PAD (0)
	std::vector<uint32_t> build_context_ids(const std::vector<uint32_t>& tokens,
	                                        size_t context_tokens);

	// Converts a sequence of token IDs into a context window vector (size = context_tokens * token_dim)
	std::vector<std::bfloat16_t> build_context_window(
	    const Input& input,
	    const std::vector<uint32_t>& tokens,
	    size_t context_tokens = config::context_window_size);

	// Vocabulary serialization & persistence (Flat binary AXVK format)
	bool save_vocabulary(const std::filesystem::path& filepath, const Input& input);
	bool load_vocabulary(const std::filesystem::path& filepath, Input& input);
};

#endif
