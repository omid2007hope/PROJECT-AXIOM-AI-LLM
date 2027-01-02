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

#include "../include/parser.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "../include/decompressor/decompress_audio.hpp"
#include "../include/decompressor/decompress_document.hpp"
#include "../include/decompressor/decompress_image.hpp"
#include "../include/decompressor/decompress_video.hpp"
#include "../include/global.hpp"
#include "../include/Identifier.hpp"
#include "../include/tokenizer.hpp"

// Data Streaming (or Batching).

/*
Turn raw data samples into the parsed input vector;
Now isolated from the neural network entirely.
*/

// *************
// Tokenization phase
// *************

// MOCK DISCRETE TOKENIZER (Gemini / Chameleon Early Fusion style)
std::vector<uint32_t> Parser::tokenization(Input& input, Test& test)
{
	if (developer_mode == true)
	{
		// 1. Text Tokenization
		for (const std::string& word : test.test_input)
		{
			std::string clean = AxiomTokenizer::normalize_legacy_word(word);
			if (!clean.empty())
			{
				add_assign_increase(clean, input.main_dictionary, input.next_text_id, input);
			}
		}

		// 3. Image Tokenization (IDs 20000 - 29999)
		for (const std::string& file : test.data_image)
		{
			tokenize_from_disk(file, input.image_dictionary, input.next_image_id, input);
		}

		// 4. Video Tokenization (IDs 30000 - 39999)
		for (const std::string& file : test.data_video)
		{
			tokenize_from_disk(file, input.video_dictionary, input.next_video_id, input);
		}

		// 5. Voice/Audio Tokenization (IDs 40000 - 49999)
		for (const std::string& file : test.data_voice)
		{
			tokenize_from_disk(file, input.voice_dictionary, input.next_voice_id, input);
		}
	}

	return input.tokenized_data;
}

// *************
// Embedding phase
// *************

// Deterministic hash embedding shared by embedding() and build_embedding_table()
static void fill_hash_embedding(uint32_t id, float bound, std::vector<std::bfloat16_t>& out)
{
	for (size_t d = 0; d < config::token_dim; ++d)
	{
		uint32_t h = id * 0x45d9f3b + static_cast<uint32_t>(d + 1) * 0x119de1f3;
		h = ((h >> 16) ^ h) * 0x45d9f3b;
		h = ((h >> 16) ^ h);
		const float norm = static_cast<float>(h) / static_cast<float>(0xFFFFFFFFU);
		out[d] = static_cast<std::bfloat16_t>(-bound + 2.0f * bound * norm);
	}
}

// EMBEDDINGS: Convert global token IDs to a flat dense vector
// Streams directly to disk in fixed-size chunks to eliminate RAM saturation
// and SSD page thrashing on massive datasets (hundreds of millions of tokens).
std::vector<std::bfloat16_t> Parser::embedding(Input& input, Test& test)
{
	size_t chunk_position = config::chunk_position;
	size_t tokens_written = config::tokens_written;
	size_t last_percentage = config::last_percentage;

	// 1. Build Embedding Table
	build_embedding_table(input);

	// 2. Open Output Stream
	if (!embedded_path_.parent_path().empty())
	{
		std::error_code ec;
		std::filesystem::create_directories(embedded_path_.parent_path(), ec);
	}

	std::ofstream out(embedded_path_, std::ios::binary | std::ios::trunc);

	if (!out)
	{
		std::cerr << "[!] Fatal: Failed to open " << embedded_path_ << " for writing embeddings.\n";

		return {};
	}

	// 3. Configure RAM & Chunk Buffers
	// Keep embeddings in RAM only when within both token and byte budgets
	const size_t total_embed_bytes =
	    input.tokenized_data.size() * config::token_dim * sizeof(std::bfloat16_t);
	const bool keep_in_ram = (input.tokenized_data.size() <= config::ram_buffer_size) &&
	                         (total_embed_bytes <= config::mmap_chunk_bytes);

	if (keep_in_ram == true)
	{
		input.embedded_data.resize(input.tokenized_data.size() * config::token_dim);
	}
	else
	{
		input.embedded_data.clear();
		input.embedded_data.shrink_to_fit();
	}

	std::vector<std::bfloat16_t> chunk(config::chunk_token_count * config::token_dim);
	std::vector<std::bfloat16_t> current_vec(config::token_dim);

	const float bound = 1.0f / std::sqrt(static_cast<float>(config::token_dim));
	const bool show_progress = (input.tokenized_data.size() >= config::minimum_limit);

	// 4. Synthesize & Stream Embeddings
	for (size_t i = 0; i < input.tokenized_data.size(); ++i)
	{
		// each single token
		const uint32_t id = input.tokenized_data[i];

		// Insure it creates a new unique ID each time
		if (id != input.last_token)
		{
			input.last_token = id;
			auto it = input.embedding_table.find(id);
			if (it != input.embedding_table.end())
			{
				current_vec = it->second;
			}
			else
			{
				fill_hash_embedding(id, bound, current_vec);
			}
		}

		if (keep_in_ram == true)
		{
			for (size_t d = 0; d < config::token_dim; ++d)
			{
				input.embedded_data[i * config::token_dim + d] = current_vec[d];
			}
		}

		for (size_t d = 0; d < config::token_dim; ++d)
		{
			chunk[chunk_position++] = current_vec[d];
		}

		if (chunk_position == chunk.size())
		{
			out.write(reinterpret_cast<const char*>(chunk.data()),
			          chunk.size() * sizeof(std::bfloat16_t));
			tokens_written += config::chunk_token_count;
			chunk_position = 0;

			if (show_progress)
			{
				const size_t pct = (tokens_written * 100) / input.tokenized_data.size();
				if (pct != last_percentage)
				{
					last_percentage = pct;
					constexpr int bar_w = config::progress_bar_width;
					const int filled = static_cast<int>((pct / 100.0) * bar_w);
					std::string bar = "[";
					for (int b = 0; b < bar_w; ++b)
					{
						if (b < filled)
							bar += '=';
						else if (b == filled)
							bar += '>';
						else
							bar += ' ';
					}
					bar += "]";
					std::cout << "\r\033[K  [..] Synthesizing continuous embeddings " << bar << " "
					          << pct << "% (" << tokens_written << "/"
					          << input.tokenized_data.size() << " tokens)" << std::flush;
				}
			}
		}
	}

	// 5. Flush Remainder & Report
	if (chunk_position > 0)
	{
		out.write(reinterpret_cast<const char*>(chunk.data()),
		          chunk_position * sizeof(std::bfloat16_t));
		tokens_written += (chunk_position / config::token_dim);
	}
	out.close();

	if (show_progress)
	{
		const uintmax_t bytes =
		    input.tokenized_data.size() * config::token_dim * sizeof(std::bfloat16_t);
		std::cout << "\r\033[K  [OK] Continuous embeddings synthesized: "
		          << input.tokenized_data.size() << " tokens (" << format_file_size(bytes)
		          << ") streamed to disk.\n"
		          << std::flush;
	}

	return input.embedded_data;
}

void Parser::build_embedding_table(Input& input)
{
	const size_t total_unique = input.main_dictionary.size() + input.image_dictionary.size() +
	                            input.video_dictionary.size() + input.voice_dictionary.size();
	if (total_unique > 0)
	{
		input.embedding_table.reserve(total_unique);
	}

	const float bound = 1.0f / std::sqrt(static_cast<float>(config::token_dim));
	auto ensure_embedding = [&](uint32_t id)
	{
		if (input.embedding_table.find(id) == input.embedding_table.end())
		{
			std::vector<std::bfloat16_t> vec(config::token_dim);
			fill_hash_embedding(id, bound, vec);
			input.embedding_table[id] = std::move(vec);
		}
	};

	for (const auto& [_, id] : input.main_dictionary)
		ensure_embedding(id);
	for (const auto& [_, id] : input.image_dictionary)
		ensure_embedding(id);
	for (const auto& [_, id] : input.video_dictionary)
		ensure_embedding(id);
	for (const auto& [_, id] : input.voice_dictionary)
		ensure_embedding(id);
}

uint32_t Parser::decode_token(const Input& input, const std::vector<float>& embedding_vector)
{
	if (input.embedding_table.empty())
	{
		return 0;
	}

	// Rebuild the contiguous mirror whenever the table has grown or shrunk
	if (input.decode_ids.size() != input.embedding_table.size())
	{
		input.decode_ids.clear();
		input.decode_vectors.clear();
		input.decode_ids.reserve(input.embedding_table.size());
		input.decode_vectors.reserve(input.embedding_table.size() * config::token_dim);

		for (const auto& [id, vec] : input.embedding_table)
		{
			input.decode_ids.push_back(id);
			for (size_t d = 0; d < config::token_dim; ++d)
			{
				input.decode_vectors.push_back(d < vec.size() ? static_cast<float>(vec[d]) : 0.0f);
			}
		}
	}

	const size_t compared_dims = std::min(config::token_dim, embedding_vector.size());

	for (size_t d = 0; d < compared_dims; ++d)
	{
		if (!std::isfinite(embedding_vector[d]))
		{
			return 0;
		}
	}

	float y_norm_sq = 0.0f;
	for (size_t d = 0; d < compared_dims; ++d)
	{
		y_norm_sq += embedding_vector[d] * embedding_vector[d];
	}
	float y_inv_norm = 1.0f / (std::sqrt(y_norm_sq) + 1e-8f);

	const float* row = input.decode_vectors.data();

	uint32_t best_id = 0;
	float best_sim = -1e30f;

	for (size_t i = 0; i < input.decode_ids.size(); ++i, row += config::token_dim)
	{
		uint32_t id = input.decode_ids[i];
		if (id == vocab::PAD)
		{
			continue;
		}

		float dot = 0.0f;
		float e_norm_sq = 0.0f;
		for (size_t d = 0; d < compared_dims; ++d)
		{
			dot += embedding_vector[d] * row[d];
			e_norm_sq += row[d] * row[d];
		}
		float cosine_sim = dot * y_inv_norm / (std::sqrt(e_norm_sq) + 1e-8f);
		if (cosine_sim > best_sim)
		{
			best_sim = cosine_sim;
			best_id = id;
		}
	}
	if (best_id == 0 && !input.decode_ids.empty())
	{
		best_id = input.decode_ids[0];
	}

	return best_id;
}

std::string Parser::token_to_string(const Input& input, uint32_t token_id)
{
	return AxiomTokenizer::token_to_string(input, token_id);
}

std::string Parser::decode_prediction(const Input& input,
                                      const std::vector<float>& embedding_vector)
{
	uint32_t token_id = decode_token(input, embedding_vector);
	if (token_id == 0)
		return "[Empty Vocabulary]";
	return token_to_string(input, token_id);
}

void Parser::train_byte_tokenizer(Input& input,
                                  const std::vector<std::string>& corpus_texts,
                                  uint32_t min_frequency,
                                  size_t max_vocabulary,
                                  bool preserve_vocabulary)
{
	std::unordered_map<std::string, uint64_t> word_counts;
	for (const std::string& text : corpus_texts)
	{
		AxiomTokenizer::count_corpus_words(text, word_counts);
	}
	AxiomTokenizer::build_vocabulary(
	    input, word_counts, min_frequency, max_vocabulary, preserve_vocabulary);
	build_embedding_table(input);
}

std::vector<uint32_t> Parser::encode_byte_tokens(const Input& input, const std::string& text) const
{
	return AxiomTokenizer::encode_text(input, text);
}

std::string Parser::decode_byte_tokens(const Input& input,
                                       const std::vector<uint32_t>& tokens) const
{
	return AxiomTokenizer::decode_tokens(input, tokens);
}

static std::string normalize_line_endings(const std::string& raw_text)
{
	std::string normalized;
	normalized.reserve(raw_text.size());
	for (size_t index = 0; index < raw_text.size(); ++index)
	{
		if (raw_text[index] == '\r')
		{
			if (index + 1 < raw_text.size() && raw_text[index + 1] == '\n')
			{
				++index;
			}
			normalized.push_back('\n');
		}
		else
		{
			normalized.push_back(raw_text[index]);
		}
	}
	return normalized;
}

std::vector<uint32_t> Parser::tokenize_prompt(Input& input, const std::string& prompt)
{
	if (input.byte_pair_enabled)
	{
		if (prompt.find('\r') != std::string::npos)
		{
			return encode_byte_tokens(input, normalize_line_endings(prompt));
		}
		return encode_byte_tokens(input, prompt);
	}
	std::vector<uint32_t> tokens = AxiomTokenizer::tokenize_legacy_words(input, prompt, false);
	build_embedding_table(input);
	return tokens;
}

std::vector<uint32_t> Parser::tokenize_for_inference(const Input& input, const std::string& prompt)
{
	if (input.byte_pair_enabled)
	{
		if (prompt.find('\r') != std::string::npos)
		{
			return encode_byte_tokens(input, normalize_line_endings(prompt));
		}
		return encode_byte_tokens(input, prompt);
	}
	std::vector<uint32_t> tokens;
	std::istringstream iss(prompt);
	std::string word;
	while (iss >> word)
	{
		const std::string clean = AxiomTokenizer::normalize_legacy_word(word);
		if (clean.empty())
		{
			continue;
		}
		auto it = input.main_dictionary.find(clean);
		if (it == input.main_dictionary.end())
		{
			it = input.main_dictionary.find(word);
		}
		tokens.push_back(it != input.main_dictionary.end() ? it->second : vocab::UNK);
	}
	return tokens;
}

std::vector<uint32_t> Parser::build_context_ids(const std::vector<uint32_t>& tokens,
                                                size_t context_tokens)
{
	std::vector<uint32_t> context_ids(context_tokens, vocab::PAD);
	const size_t copy_count = std::min(tokens.size(), context_tokens);
	std::copy(tokens.end() - copy_count, tokens.end(), context_ids.end() - copy_count);
	return context_ids;
}

std::vector<std::bfloat16_t> Parser::build_context_window(const Input& input,
                                                          const std::vector<uint32_t>& tokens,
                                                          size_t context_tokens)
{
	std::vector<std::bfloat16_t> window(context_tokens * config::token_dim,
	                                    static_cast<std::bfloat16_t>(0.0f));
	if (tokens.empty())
		return window;

	size_t count = std::min(tokens.size(), context_tokens);
	size_t start_token_idx = context_tokens - count;

	for (size_t i = 0; i < count; ++i)
	{
		uint32_t token_id = tokens[tokens.size() - count + i];
		auto it = input.embedding_table.find(token_id);
		if (it != input.embedding_table.end())
		{
			for (size_t d = 0; d < config::token_dim; ++d)
			{
				window[(start_token_idx + i) * config::token_dim + d] =
				    (d < it->second.size()) ? it->second[d] : static_cast<std::bfloat16_t>(0.0f);
			}
		}
	}
	return window;
}

static void print_progress_bar(const std::string& filename,
                               const std::string& action,
                               uintmax_t current_bytes,
                               uintmax_t total_bytes)
{
	const double pct =
	    (total_bytes > 0)
	        ? std::min(
	              100.0,
	              (static_cast<double>(current_bytes) / static_cast<double>(total_bytes)) * 100.0)
	        : 100.0;
	constexpr int bar_width = config::progress_bar_width;
	const int filled = static_cast<int>((pct / 100.0) * bar_width);

	std::string bar = "[";
	for (int i = 0; i < bar_width; ++i)
	{
		if (i < filled)
		{
			bar += '=';
		}
		else if (i == filled && filled < bar_width)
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
		std::cout << "\r\033[K  [..] " << action << " " << filename << " " << bar << " "
		          << std::fixed << std::setprecision(1) << pct << "% ("
		          << format_file_size(current_bytes) << " / " << format_file_size(total_bytes)
		          << ")" << std::flush;
	}
}

enum class BulkModality
{
	Document,
	Image,
	Video,
	Audio,
	Binary
};

static BulkModality classify_bulk_modality(const std::filesystem::path& file_path,
                                           const IdentifiedFile& id_file,
                                           std::string& lowercase_ext)
{
	lowercase_ext = file_path.extension().string();
	for (char& c : lowercase_ext)
	{
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}

	const bool is_text_ext =
	    (lowercase_ext == ".txt" || lowercase_ext == ".text" || lowercase_ext == ".md" ||
		 lowercase_ext == ".markdown" || lowercase_ext == ".json" || lowercase_ext == ".csv" ||
		 lowercase_ext == ".log" || lowercase_ext == ".c" || lowercase_ext == ".cpp" ||
		 lowercase_ext == ".h" || lowercase_ext == ".hpp" || lowercase_ext == ".cu" ||
		 lowercase_ext == ".cuh" || lowercase_ext == ".py" || lowercase_ext == ".html" ||
		 lowercase_ext == ".htm" || lowercase_ext == ".xml" || lowercase_ext == ".yaml" ||
		 lowercase_ext == ".yml" || lowercase_ext == ".ini" || lowercase_ext == ".cfg" ||
		 lowercase_ext == ".conf" || lowercase_ext == ".sql" || lowercase_ext == ".rs" ||
		 lowercase_ext == ".go" || lowercase_ext == ".java" || lowercase_ext == ".ts" ||
		 lowercase_ext == ".js" || lowercase_ext == ".sh" || lowercase_ext == ".bat" ||
		 lowercase_ext == ".ps1");

	if (id_file.modality == ModalityCategory::DOCUMENT || is_text_ext || lowercase_ext == ".pdf" ||
	    lowercase_ext == ".docx")
	{
		return BulkModality::Document;
	}
	if (id_file.modality == ModalityCategory::IMAGE || lowercase_ext == ".jpg" ||
	    lowercase_ext == ".jpeg" || lowercase_ext == ".png" || lowercase_ext == ".bmp" ||
	    lowercase_ext == ".webp" || lowercase_ext == ".gif" || lowercase_ext == ".tiff" ||
	    lowercase_ext == ".tif")
	{
		return BulkModality::Image;
	}
	if (id_file.modality == ModalityCategory::VIDEO || lowercase_ext == ".mp4" ||
	    lowercase_ext == ".mkv" || lowercase_ext == ".avi" || lowercase_ext == ".mov" ||
	    lowercase_ext == ".webm" || lowercase_ext == ".wmv")
	{
		return BulkModality::Video;
	}
	if (id_file.modality == ModalityCategory::AUDIO || lowercase_ext == ".ogg" ||
	    lowercase_ext == ".wav" || lowercase_ext == ".mp3" || lowercase_ext == ".flac" ||
	    lowercase_ext == ".aac" || lowercase_ext == ".m4a" || lowercase_ext == ".wma" ||
	    lowercase_ext == ".opus")
	{
		return BulkModality::Audio;
	}
	return BulkModality::Binary;
}

static bool copy_token_range(std::ifstream& in_file,
                             size_t count,
                             std::vector<uint32_t>& scratch,
                             std::ofstream* out_file,
                             std::vector<uint32_t>* out_vec)
{
	size_t remaining = count;
	while (remaining > 0)
	{
		const size_t batch = std::min<size_t>(scratch.size(), remaining);
		in_file.read(reinterpret_cast<char*>(scratch.data()),
		             static_cast<std::streamsize>(batch * sizeof(uint32_t)));
		if (static_cast<size_t>(in_file.gcount()) != batch * sizeof(uint32_t))
		{
			return false;
		}
		if (out_file)
		{
			out_file->write(reinterpret_cast<const char*>(scratch.data()),
			                static_cast<std::streamsize>(batch * sizeof(uint32_t)));
			if (!(*out_file))
			{
				return false;
			}
		}
		if (out_vec)
		{
			out_vec->insert(out_vec->end(), scratch.begin(), scratch.begin() + batch);
		}
		remaining -= batch;
	}
	return true;
}

size_t Parser::bulk_tokenize_directory(const std::filesystem::path& dir_path,
                                       Input& input,
                                       size_t max_files,
                                       uint32_t min_frequency,
                                       const std::filesystem::path& ocean_path,
                                       bool shuffle_files,
                                       uint32_t shuffle_seed,
                                       size_t* total_tokens,
                                       bool preserve_vocabulary)
{
	last_bulk_files_.clear();
	if (total_tokens)
	{
		*total_tokens = 0;
	}

	std::error_code ec;
	if (!std::filesystem::exists(dir_path, ec) || !std::filesystem::is_directory(dir_path, ec))
	{
		std::cerr << "[!] Invalid or non-existent asset directory: " << dir_path << "\n";
		return 0;
	}

	std::vector<std::filesystem::path> files;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(dir_path, ec))
	{
		if (entry.is_regular_file(ec))
		{
			std::filesystem::path rel = entry.path().lexically_relative(dir_path);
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
			std::string fname = entry.path().filename().string();
			if (!fname.empty() && fname.front() != '.')
			{
				files.push_back(entry.path());
			}
		}
	}

	if (files.empty())
	{
		std::cout << "[!] No files found in " << dir_path << "\n";
		return 0;
	}

	std::sort(files.begin(), files.end());
	if (shuffle_files && files.size() > 1)
	{
		std::mt19937 file_rng(shuffle_seed);
		std::shuffle(files.begin(), files.end(), file_rng);
	}
	std::cout << "\n[+] Discovered " << files.size() << " asset file(s) in " << dir_path.string()
	          << ":\n";

	// Pass 1: ICU4C NFKC corpus word extraction + 256 base byte tokens (zero <UNK>, lossless UTF-8)
	std::unordered_map<std::string, std::string> cached_document_texts;
	size_t cached_text_bytes = 0;
	constexpr size_t max_cached_text_bytes = config::mmap_chunk_bytes;
	bool has_documents = false;

	{
		std::unordered_map<std::string, uint64_t> word_counts;
		size_t scan_count = 0;

		for (const auto& fpath : files)
		{
			if (max_files > 0 && scan_count >= max_files)
			{
				std::cerr << "[!] Document scan reached max_files limit (" << max_files
				          << "); skipping remaining " << (files.size() - scan_count)
				          << " file(s).\n";
				break;
			}
			++scan_count;

			std::string ext;
			IdentifiedFile id_file = Identifier::identify(fpath);

			if (classify_bulk_modality(fpath, id_file, ext) == BulkModality::Document)
			{
				has_documents = true;

				// ! here here here
				std::string extracted_text = DecompressDocument::extract_text(fpath);

				const uint64_t estimated_parameters = estimate_parameters(extracted_text);

				if (estimated_parameters == 0ULL)
				{
					std::cerr << "[!] Parameter estimation failed for empty document: "
					          << fpath.filename().string() << "\n";
					continue;
				}

				Global::estimated_parameters = estimated_parameters;

				AxiomTokenizer::count_corpus_words(extracted_text, word_counts);

				if (cached_text_bytes + extracted_text.size() <= max_cached_text_bytes)
				{
					cached_text_bytes += extracted_text.size();
					cached_document_texts[fpath.string()] = std::move(extracted_text);
				}
			}
		}

		if (has_documents)
		{
			const size_t words_added =
			    AxiomTokenizer::build_vocabulary(input,
				                                 word_counts,
				                                 min_frequency,
				                                 config::default_token_budget,
				                                 preserve_vocabulary);
			if (input.byte_pair_enabled && (developer_mode || words_added > 0))
			{
				std::cout << "  [+] AxiomTokenizer (Byte-Level BPE + ICU NFKC, min count >= "
				          << std::max<uint32_t>(1U, min_frequency)
				          << "): " << input.main_dictionary.size() << " active tokens (+"
				          << words_added << " BPE merges, 256 base bytes, 0 <UNK>)\n";
			}
		}
	}

	std::array<uint32_t, 256> active_byte_tokens {};
	const bool byte_encoder_ready =
	    input.byte_pair_enabled && AxiomTokenizer::resolve_byte_tokens(input, active_byte_tokens);
	std::vector<uint32_t> encoded_document_tokens;

	struct StreamSinkGuard
	{
		Parser& parser;
		bool active = false;
		~StreamSinkGuard()
		{
			if (active)
			{
				parser.flush_ocean_buffer();
				if (parser.active_ocean_stream_.is_open())
				{
					parser.active_ocean_stream_.close();
				}
				parser.active_ocean_buffer_.clear();
				parser.streaming_to_disk_ = false;
			}
		}
	} sink_guard {*this, false};

	active_ocean_buffer_.clear();
	active_ocean_count_ = 0;
	streaming_to_disk_ = false;
	stream_write_failed_ = false;

	if (!ocean_path.empty())
	{
		if (!ocean_path.parent_path().empty())
		{
			std::error_code dir_ec;
			std::filesystem::create_directories(ocean_path.parent_path(), dir_ec);
		}
		active_ocean_stream_.open(ocean_path, std::ios::binary | std::ios::trunc);
		if (!active_ocean_stream_)
		{
			std::cerr << "[!] Failed to open staging ocean file for writing: "
			          << ocean_path.string() << "\n";
			return 0;
		}
		active_ocean_buffer_.reserve(config::chunk_token_count * config::ocean_batch_multiplier);
		streaming_to_disk_ = true;
		sink_guard.active = true;
	}

	size_t files_processed = 0;
	size_t eos_delimiters = 0;
	const size_t total_files =
	    (max_files > 0 && max_files < files.size()) ? max_files : files.size();

	auto report_file_done = [&](const std::filesystem::path& fpath,
	                            uintmax_t fsize,
	                            const std::string& modality_tag,
	                            size_t added_tokens)
	{
		++files_processed;
		last_bulk_files_.push_back(fpath);

		if (developer_mode)
		{
			std::cout << "  [OK] " << fpath.filename().string() << " (" << format_file_size(fsize)
			          << ") -> " << modality_tag << ": " << added_tokens << " tokens mapped\n";
		}
		else
		{
			const double pct =
			    (total_files > 0)
			        ? std::min(100.0, (static_cast<double>(files_processed) * 100.0 / total_files))
			        : 100.0;
			constexpr int bar_w = config::progress_bar_width;
			int filled = static_cast<int>((pct / 100.0) * bar_w);
			if (filled > bar_w)
				filled = bar_w;
			std::string bar = "[";
			for (int b = 0; b < bar_w; ++b)
			{
				if (b < filled)
					bar += '=';
				else if (b == filled && filled < bar_w)
					bar += '>';
				else
					bar += ' ';
			}
			bar += "]";

			std::string fname = fpath.filename().string();
			if (fname.size() > 20)
				fname = fname.substr(0, 17) + "...";

			{
				FormatGuard fmt(std::cout);
				std::cout << "\r\033[K  [..] Ingesting assets " << bar << " " << std::fixed
				          << std::setprecision(1) << pct << "% (" << files_processed << "/"
				          << total_files << " files | " << active_token_count(input) << " tokens | "
				          << fname << ")   " << std::flush;
			}
		}
	};

	for (const auto& fpath : files)
	{
		if (max_files > 0 && files_processed >= max_files)
		{
			break;
		}
		if (stream_write_failed_)
		{
			break;
		}

		IdentifiedFile id_file = Identifier::identify(fpath);
		std::string ext;
		const BulkModality modality = classify_bulk_modality(fpath, id_file, ext);

		uintmax_t fsize = std::filesystem::file_size(fpath, ec);
		if (ec)
			fsize = 0;

		const size_t initial_tokens = active_token_count(input);

		if (modality == BulkModality::Document)
		{
			// Reuse cached extraction from Pass 1 when available to avoid double PDF/DOCX decompression
			std::string extracted_text;
			auto cache_it = cached_document_texts.find(fpath.string());
			if (cache_it != cached_document_texts.end())
			{
				extracted_text = std::move(cache_it->second);
				cached_document_texts.erase(cache_it);
			}
			else
			{
				extracted_text = DecompressDocument::extract_text(fpath);
			}
			if (byte_encoder_ready)
			{
				// Emit section-level <EOS> delimiters at major Markdown chapter headings (# / ##)
				// outside fenced code blocks once a section reaches >= 256 tokens.
				constexpr size_t min_section_tokens = 256U;
				const bool split_md_sections = (ext == ".md" || ext == ".markdown");
				if (!split_md_sections)
				{
					AxiomTokenizer::encode_text_stream(
					    input, active_byte_tokens, extracted_text, encoded_document_tokens);
					for (uint32_t token_id : encoded_document_tokens)
					{
						emit_token(input, token_id);
					}
				}
				else
				{
					bool in_fence = false;
					size_t section_start = 0;
					size_t section_tokens = 0;
					size_t cursor = 0;
					const size_t text_len = extracted_text.size();

					auto flush_section = [&](size_t end_pos, bool append_eos)
					{
						if (end_pos <= section_start)
						{
							return;
						}
						const std::string_view slice(extracted_text.data() + section_start,
						                             end_pos - section_start);
						AxiomTokenizer::encode_text_stream(
						    input, active_byte_tokens, slice, encoded_document_tokens);
						for (uint32_t token_id : encoded_document_tokens)
						{
							emit_token(input, token_id);
						}
						section_tokens += encoded_document_tokens.size();
						section_start = end_pos;
						if (append_eos && section_tokens >= min_section_tokens)
						{
							emit_token(input, vocab::EOS);
							++eos_delimiters;
							section_tokens = 0;
						}
					};

					while (cursor < text_len)
					{
						size_t nl = extracted_text.find('\n', cursor);
						const size_t line_end = (nl == std::string::npos) ? text_len : (nl + 1);
						const std::string_view line(extracted_text.data() + cursor,
						                            line_end - cursor);
						size_t first_non_ws = 0;
						while (first_non_ws < line.size() &&
						       (line[first_non_ws] == ' ' || line[first_non_ws] == '\t'))
						{
							++first_non_ws;
						}
						const std::string_view trimmed = line.substr(first_non_ws);
						if (trimmed.starts_with("```") || trimmed.starts_with("~~~"))
						{
							in_fence = !in_fence;
						}
						else if (!in_fence && cursor > section_start &&
						         (trimmed.starts_with("# ") || trimmed.starts_with("## ")))
						{
							flush_section(cursor, true);
						}
						cursor = line_end;
					}
					flush_section(text_len, false);
				}
			}
			else
			{
				// Defensive fallback only when vocabulary partition was pre-exhausted
				std::istringstream iss(extracted_text);
				std::string word;
				while (iss >> word)
				{
					std::string clean = AxiomTokenizer::normalize_legacy_word(word);
					if (!clean.empty())
					{
						auto it = input.main_dictionary.find(clean);
						emit_token(
						    input,
						    (it != input.main_dictionary.end() && it->second <= vocab::TEXT_MAX_ID)
						        ? it->second
								: vocab::UNK);
					}
				}
			}
			const size_t added = active_token_count(input) - initial_tokens;
			std::string tag =
			    (ext == ".pdf") ? "PDF Document" : ((ext == ".docx") ? "DOCX Document" : "Text");
			report_file_done(fpath, fsize, tag, added);
		}
		else if (modality == BulkModality::Image || modality == BulkModality::Video ||
		         modality == BulkModality::Audio)
		{
			std::ifstream in(fpath, std::ios::binary);
			if (!in)
			{
				std::cerr << "  [!] Failed to open " << fpath.filename().string() << "\n";
				continue;
			}
			auto& dict = (modality == BulkModality::Image)
			                 ? input.image_dictionary
			                 : ((modality == BulkModality::Video) ? input.video_dictionary
			                                                      : input.voice_dictionary);
			uint32_t& next_id = (modality == BulkModality::Image)
			                        ? input.next_image_id
			                        : ((modality == BulkModality::Video) ? input.next_video_id
			                                                             : input.next_voice_id);
			const char* bar_label =
			    (modality == BulkModality::Image)
			        ? "Ingesting Image"
			        : ((modality == BulkModality::Video) ? "Tokenizing Video" : "Ingesting Audio");
			const char* done_label =
			    (modality == BulkModality::Image)
			        ? "Image"
			        : ((modality == BulkModality::Video) ? "Video" : "Voice/Audio");

			char buf[config::io_buffer_bytes];
			uintmax_t bytes_read = 0;
			uintmax_t last_progress_bytes = 0;
			const bool show_progress = (fsize >= config::progress_min_file_bytes);

			while (in.read(buf, sizeof(buf)) || in.gcount() > 0)
			{
				std::streamsize n = in.gcount();
				for (std::streamsize i = 0; i < n; ++i)
				{
					add_assign_increase(static_cast<uint8_t>(buf[i]), dict, next_id, input);
				}
				bytes_read += static_cast<uintmax_t>(n);
				if (show_progress &&
				    (bytes_read - last_progress_bytes >= config::progress_step_bytes ||
				     bytes_read >= fsize))
				{
					last_progress_bytes = bytes_read;
					print_progress_bar(fpath.filename().string(), bar_label, bytes_read, fsize);
				}
			}
			const size_t added = active_token_count(input) - initial_tokens;
			if (show_progress)
			{
				std::cout << "\r\033[K";
			}
			report_file_done(fpath, fsize, done_label, added);
		}
		else
		{
			// Phase 1.3: Non-media binary assets are NOT streamed into image_dictionary
			report_file_done(fpath, fsize, "Binary Asset (Skipped Raw Streaming)", 0);
		}

		// Mark document/asset boundary so unrelated files never bleed across a context window
		if (active_token_count(input) > initial_tokens)
		{
			emit_token(input, vocab::EOS);
			++eos_delimiters;
		}
	}

	if (streaming_to_disk_)
	{
		flush_ocean_buffer();
		active_ocean_stream_.close();
		if (!active_ocean_stream_)
		{
			stream_write_failed_ = true;
		}
	}

	const size_t final_token_count = active_token_count(input);
	if (stream_write_failed_)
	{
		std::cerr << "[!] Write failure while streaming ingested tokens to " << ocean_path.string()
		          << "\n";
		std::error_code rm_ec;
		std::filesystem::remove(ocean_path, rm_ec);
		return 0;
	}

	if (total_tokens)
	{
		*total_tokens = final_token_count;
	}

	if (!developer_mode && files_processed > 0)
	{
		std::cout << "\r\033[K  [OK] Ingesting assets [========================] 100.0% ("
		          << files_processed << "/" << total_files << " files | " << final_token_count
		          << " tokens";
		if (eos_delimiters > 0)
		{
			std::cout << " | " << eos_delimiters << " <EOS> delimiters";
		}
		std::cout << ")\n" << std::flush;
	}

	return files_processed;
}

bool Parser::prepare_training_ocean(const std::filesystem::path& staging_path,
                                    const std::filesystem::path& ocean_path,
                                    size_t context_window,
                                    size_t pool_capacity,
                                    uint32_t shuffle_seed,
                                    std::vector<uint32_t>& validation_tokens,
                                    size_t& train_tokens_out) const
{
	validation_tokens.clear();
	train_tokens_out = 0;

	std::error_code ec;
	const uintmax_t staging_bytes = std::filesystem::file_size(staging_path, ec);
	if (ec || staging_bytes < sizeof(uint32_t))
	{
		std::cerr << "[!] Staging ocean missing or empty: " << staging_path.string() << "\n";
		return false;
	}
	size_t total_tokens = static_cast<size_t>(staging_bytes / sizeof(uint32_t));

	// Repeat tiny corpora in-place so continuous autoregressive training has >= 1 window
	const size_t min_training_tokens = context_window + 1;
	if (total_tokens < min_training_tokens)
	{
		std::cout
		    << "[..] Dataset sequence (" << total_tokens
		    << " tokens) is shorter than context window (" << context_window
		    << " tokens). Repeating sequence to enable continuous autoregressive training...\n";
		std::vector<uint32_t> tiny_tokens(total_tokens);
		{
			std::ifstream tiny_in(staging_path, std::ios::binary);
			if (!tiny_in)
			{
				return false;
			}
			tiny_in.read(reinterpret_cast<char*>(tiny_tokens.data()),
			             static_cast<std::streamsize>(total_tokens * sizeof(uint32_t)));
			if (static_cast<size_t>(tiny_in.gcount()) != total_tokens * sizeof(uint32_t))
			{
				return false;
			}
		}
		const size_t target_tokens = context_window * config::tiny_corpus_multiplier;
		std::vector<uint32_t> expanded;
		expanded.reserve(target_tokens);
		while (expanded.size() < target_tokens)
		{
			for (size_t i = 0; i < tiny_tokens.size() && expanded.size() < target_tokens; ++i)
			{
				expanded.push_back(tiny_tokens[i]);
			}
			if (expanded.size() < target_tokens && !expanded.empty() &&
			    expanded.back() != vocab::EOS)
			{
				expanded.push_back(vocab::EOS);
			}
		}
		if (!save_token_ocean(ocean_path, expanded))
		{
			return false;
		}
		std::filesystem::remove(staging_path, ec);
		train_tokens_out = expanded.size();
		return true;
	}

	const std::filesystem::path raw_train_path = ocean_path.string() + ".raw.tmp";
	auto cleanup_temps = [&]()
	{
		std::error_code rm_ec;
		std::filesystem::remove(raw_train_path, rm_ec);
	};

	const size_t stream_batch_tokens = config::chunk_token_count * config::ocean_batch_multiplier;
	std::vector<uint32_t> scratch(stream_batch_tokens);
	const bool has_validation_corpus = (total_tokens >= context_window * 4);
	size_t train_count = 0;

	if (has_validation_corpus)
	{
		const size_t min_val_tokens = context_window + 1;
		const size_t val_budget = std::max(
		    min_val_tokens,
		    std::min<size_t>(total_tokens / config::validation_split_divisor, pool_capacity));
		if (total_tokens > val_budget + min_val_tokens)
		{
			const size_t max_blocks = total_tokens / (min_val_tokens * 2);
			const size_t num_blocks =
			    std::max<size_t>(1, std::min<size_t>(config::max_validation_blocks, max_blocks));
			const size_t seg_len = total_tokens / num_blocks;
			const size_t separator_tokens = (num_blocks > 1) ? (num_blocks - 1) : 0;
			const size_t usable_val_budget =
			    (val_budget > separator_tokens) ? (val_budget - separator_tokens) : val_budget;
			const size_t block_val_len = std::min(
			    seg_len - min_val_tokens, std::max(min_val_tokens, usable_val_budget / num_blocks));

			std::ifstream staging_in(staging_path, std::ios::binary);
			std::ofstream raw_out(raw_train_path, std::ios::binary | std::ios::trunc);
			if (!staging_in || !raw_out)
			{
				cleanup_temps();
				return false;
			}

			validation_tokens.reserve(num_blocks * (block_val_len + 1));

			for (size_t b = 0; b < num_blocks; ++b)
			{
				const size_t seg_begin = b * seg_len;
				const size_t seg_end = (b + 1 == num_blocks) ? total_tokens : (b + 1) * seg_len;
				const size_t val_begin = seg_begin + (seg_end - seg_begin - block_val_len) / 2;
				const size_t val_end = val_begin + block_val_len;

				if (!copy_token_range(
				        staging_in, val_begin - seg_begin, scratch, &raw_out, nullptr))
				{
					cleanup_temps();
					return false;
				}
				train_count += (val_begin - seg_begin);

				const uint32_t seam_eos = vocab::EOS;
				raw_out.write(reinterpret_cast<const char*>(&seam_eos), sizeof(uint32_t));
				if (!raw_out)
				{
					cleanup_temps();
					return false;
				}
				++train_count;

				if (!validation_tokens.empty())
				{
					validation_tokens.push_back(vocab::EOS);
				}
				if (!copy_token_range(
				        staging_in, val_end - val_begin, scratch, nullptr, &validation_tokens))
				{
					cleanup_temps();
					return false;
				}
				if (!copy_token_range(staging_in, seg_end - val_end, scratch, &raw_out, nullptr))
				{
					cleanup_temps();
					return false;
				}
				train_count += (seg_end - val_end);
			}

			raw_out.close();
			staging_in.close();
			if (!raw_out)
			{
				cleanup_temps();
				return false;
			}
			std::filesystem::remove(staging_path, ec);

			std::cout << "[OK] Stratified validation split (" << num_blocks
			          << " blocks): " << train_count << " train tokens | "
			          << validation_tokens.size() << " held-out validation tokens.\n";
		}
	}

	std::filesystem::path source_train_path = raw_train_path;
	if (train_count == 0)
	{
		train_count = total_tokens;
		source_train_path = staging_path;
	}

	// Single-pool corpus (<= pool_capacity): Pool 1 holds 100% of data and shuffles globally in RAM
	if (train_count <= pool_capacity)
	{
		std::filesystem::remove(ocean_path, ec);
		ec.clear();
		std::filesystem::rename(source_train_path, ocean_path, ec);
		if (ec)
		{
			std::error_code copy_error;
			std::filesystem::copy_file(source_train_path,
			                           ocean_path,
			                           std::filesystem::copy_options::overwrite_existing,
			                           copy_error);
			std::error_code remove_error;
			std::filesystem::remove(source_train_path, remove_error);
			if (copy_error)
			{
				cleanup_temps();
				return false;
			}
		}
		train_tokens_out = train_count;
		const uintmax_t ocean_bytes = static_cast<uintmax_t>(train_count) * sizeof(uint32_t);
		std::cout << "[OK] Token ocean streamed to disk: " << train_count << " tokens ("
		          << format_file_size(ocean_bytes) << ") -> " << ocean_path.filename().string()
		          << "\n"
		          << std::flush;
		return true;
	}

	// Multi-pool corpus (> pool_capacity): globally shuffle dynamically scaled blocks + tail
	const size_t unit_align = std::max<size_t>(1, context_window);
	const size_t scaled_target =
	    std::min<size_t>(config::chunk_token_count, std::max<size_t>(unit_align, train_count / 8));
	size_t block_tokens =
	    (scaled_target >= unit_align) ? ((scaled_target / unit_align) * unit_align) : unit_align;
	if (block_tokens == 0)
	{
		block_tokens = unit_align;
	}
	const size_t num_full_blocks = train_count / block_tokens;
	const size_t tail_tokens = train_count % block_tokens;

	struct OceanBlock
	{
		uint64_t offset_tokens = 0;
		size_t length_tokens = 0;
		uint32_t original_index = 0;
	};
	std::vector<OceanBlock> blocks;
	blocks.reserve(num_full_blocks + (tail_tokens > 0 ? 1 : 0));
	for (size_t b = 0; b < num_full_blocks; ++b)
	{
		blocks.push_back(
		    {static_cast<uint64_t>(b) * block_tokens, block_tokens, static_cast<uint32_t>(b)});
	}
	if (tail_tokens > 0)
	{
		blocks.push_back({static_cast<uint64_t>(num_full_blocks) * block_tokens,
		                  tail_tokens,
		                  static_cast<uint32_t>(num_full_blocks)});
	}

	std::mt19937 block_rng(shuffle_seed);
	std::shuffle(blocks.begin(), blocks.end(), block_rng);

	std::ifstream train_in(source_train_path, std::ios::binary);
	std::ofstream ocean_out(ocean_path, std::ios::binary | std::ios::trunc);
	if (!train_in || !ocean_out)
	{
		cleanup_temps();
		return false;
	}

	std::vector<uint32_t> block_buf(block_tokens);
	size_t written_train_tokens = 0;
	uint32_t prev_original_index = UINT32_MAX;
	uint32_t prev_last_token = vocab::EOS;

	for (size_t k = 0; k < blocks.size(); ++k)
	{
		const OceanBlock& blk = blocks[k];
		if (k > 0 && blk.original_index != prev_original_index + 1 && prev_last_token != vocab::EOS)
		{
			const uint32_t eos_sep = vocab::EOS;
			ocean_out.write(reinterpret_cast<const char*>(&eos_sep), sizeof(uint32_t));
			if (!ocean_out)
			{
				ocean_out.close();
				std::filesystem::remove(ocean_path, ec);
				cleanup_temps();
				return false;
			}
			++written_train_tokens;
		}

		const std::streamoff offset_bytes =
		    static_cast<std::streamoff>(blk.offset_tokens * sizeof(uint32_t));
		const std::streamsize read_bytes =
		    static_cast<std::streamsize>(blk.length_tokens * sizeof(uint32_t));
		train_in.seekg(offset_bytes, std::ios::beg);
		train_in.read(reinterpret_cast<char*>(block_buf.data()), read_bytes);
		if (train_in.gcount() != read_bytes)
		{
			ocean_out.close();
			std::filesystem::remove(ocean_path, ec);
			cleanup_temps();
			return false;
		}
		ocean_out.write(reinterpret_cast<const char*>(block_buf.data()), read_bytes);
		if (!ocean_out)
		{
			ocean_out.close();
			std::filesystem::remove(ocean_path, ec);
			cleanup_temps();
			return false;
		}
		written_train_tokens += blk.length_tokens;
		prev_original_index = blk.original_index;
		prev_last_token = block_buf[blk.length_tokens - 1];
	}

	train_in.close();
	ocean_out.close();
	if (!ocean_out)
	{
		std::filesystem::remove(ocean_path, ec);
		cleanup_temps();
		return false;
	}
	std::filesystem::remove(source_train_path, ec);
	cleanup_temps();

	train_tokens_out = written_train_tokens;
	const uintmax_t ocean_bytes = static_cast<uintmax_t>(written_train_tokens) * sizeof(uint32_t);
	std::cout << "[OK] Globally block-shuffled token ocean (" << blocks.size() << " x ~"
	          << block_tokens << "-token blocks): " << written_train_tokens << " tokens ("
	          << format_file_size(ocean_bytes) << ") -> " << ocean_path.filename().string() << "\n"
	          << std::flush;
	return true;
}

bool Parser::save_token_ocean(const std::filesystem::path& target_path,
                              const std::vector<uint32_t>& token_stream) const
{
	if (token_stream.empty())
	{
		std::cerr << "[!] Cannot write empty token ocean to " << target_path.string() << "\n";
		return false;
	}

	if (!target_path.parent_path().empty())
	{
		std::error_code dir_error;
		std::filesystem::create_directories(target_path.parent_path(), dir_error);
	}

	std::ofstream output_file(target_path, std::ios::binary | std::ios::trunc);
	if (!output_file)
	{
		std::cerr << "[!] Fatal: Failed to open " << target_path.string()
		          << " for writing token ocean.\n";
		return false;
	}

	const size_t total_tokens = token_stream.size();
	size_t written_tokens = 0;
	while (written_tokens < total_tokens)
	{
		const size_t batch_count =
		    std::min<size_t>(config::chunk_token_count, total_tokens - written_tokens);
		output_file.write(reinterpret_cast<const char*>(token_stream.data() + written_tokens),
		                  static_cast<std::streamsize>(batch_count * sizeof(uint32_t)));
		if (!output_file)
		{
			std::cerr << "[!] Write failure while streaming token ocean to " << target_path.string()
			          << "\n";
			output_file.close();
			std::error_code remove_error;
			std::filesystem::remove(target_path, remove_error);
			return false;
		}
		written_tokens += batch_count;
	}

	output_file.close();
	if (!output_file)
	{
		std::cerr << "[!] Failed to flush token ocean to " << target_path.string() << "\n";
		std::error_code remove_error;
		std::filesystem::remove(target_path, remove_error);
		return false;
	}

	const uintmax_t total_bytes = static_cast<uintmax_t>(total_tokens) * sizeof(uint32_t);
	std::cout << "[OK] Token ocean streamed to disk: " << total_tokens << " tokens ("
	          << format_file_size(total_bytes) << ") -> " << target_path.filename().string() << "\n"
	          << std::flush;
	return true;
}

bool Parser::save_vocabulary(const std::filesystem::path& filepath, const Input& input)
{
	return AxiomTokenizer::save_vocabulary(filepath, input);
}

bool Parser::save_vocabulary_JSON(const std::filesystem::path& filepath,
                                  const std::filesystem::path& dir,
                                  const Input& input)
{
	return AxiomTokenizer::save_vocabulary_json(filepath, dir, input);
}

bool Parser::load_vocabulary(const std::filesystem::path& filepath, Input& input)
{
	if (!AxiomTokenizer::load_vocabulary(filepath, input))
	{
		return false;
	}
	build_embedding_table(input);
	return true;
}

// Computes total transformer parameter count for the active training profile
uint64_t Parser::estimate_parameters(std::string_view ingested_text)
{
	if (ingested_text.empty())
	{
		std::cerr << "[!] Cannot estimate parameters: ingested text buffer is empty.\n";
		return 0ULL;
	}

	// P_total = (1 + t)*V*d + d + L*(2*d*(n_h*d_h + n_kv*d_h) + b*(n_h*d_h + 2*n_kv*d_h) + m*d*d_ff + 2*d)
	constexpr uint64_t untied_head_flag = 0ULL;    // t: 0 = tied LM head, 1 = untied
	constexpr uint64_t attention_bias_flag = 1ULL; // b: 1 = Q/K/V biases present
	constexpr uint64_t ffn_matrix_count = 3ULL;    // m: 3 = SwiGLU (gate, up, down)

	constexpr uint64_t vocabulary_size = static_cast<uint64_t>(config::default_vocabulary_size);

	constexpr uint64_t model_dimension = static_cast<uint64_t>(config::token_dim);

	constexpr uint64_t layer_count = static_cast<uint64_t>(config::training_layer_count);

	constexpr uint64_t query_dimension =
	    static_cast<uint64_t>(axiom::NUM_HEADS) * static_cast<uint64_t>(axiom::HEAD_DIM);

	constexpr uint64_t kv_dimension =
	    static_cast<uint64_t>(axiom::NUM_KV_HEADS) * static_cast<uint64_t>(axiom::HEAD_DIM);

	constexpr uint64_t feedforward_dimension = static_cast<uint64_t>(axiom::FFN_DIM);

	constexpr uint64_t embedding_parameters =
	    (1ULL + untied_head_flag) * vocabulary_size * model_dimension + model_dimension;

	constexpr uint64_t layer_parameters =
	    2ULL * model_dimension * (query_dimension + kv_dimension) +
	    attention_bias_flag * (query_dimension + 2ULL * kv_dimension) +
	    ffn_matrix_count * model_dimension * feedforward_dimension + 2ULL * model_dimension;

	return embedding_parameters + layer_count * layer_parameters;
}
