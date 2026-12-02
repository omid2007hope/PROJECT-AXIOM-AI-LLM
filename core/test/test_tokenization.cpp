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

#include "../include/parser.hpp"
#include "test_header.hpp"

bool test_tokenization() {
	std::cout << "\n=== Tokenization & Modality Test Suite ===\n";
	int s_pass = 0, s_fail = 0;

	Input input;
	Test test = make_test_data();
	Parser parser(true, test_embedded_path(), test_asset_dirs());

	std::vector<uint32_t> tokenized = parser.tokenization(input, test);
	test_check(!tokenized.empty(), "Tokenized stream is non-empty", s_pass, s_fail);
	test_check_eq(tokenized.size(), input.tokenized_data.size(), "Parser output matches input.tokenized_data", s_pass, s_fail);

	// Modality dictionaries must be populated
	test_check(!input.main_dictionary.empty(), "Main vocabulary populated", s_pass, s_fail);
	test_check(!input.image_dictionary.empty(), "Image vocabulary populated", s_pass, s_fail);
	test_check(!input.video_dictionary.empty(), "Video vocabulary populated", s_pass, s_fail);
	test_check(!input.voice_dictionary.empty(), "Voice vocabulary populated", s_pass, s_fail);

	// Generate and verify embeddings
	std::vector<std::bfloat16_t> embedded = parser.embedding(input, test);
	const uintmax_t expected_disk_bytes =
		static_cast<uintmax_t>(tokenized.size()) * config::token_dim * sizeof(std::bfloat16_t);
	const bool embedded_ok =
		(!embedded.empty() && embedded.size() == tokenized.size() * config::token_dim) ||
		(std::filesystem::exists(test_embedded_path()) &&
		 std::filesystem::file_size(test_embedded_path()) == expected_disk_bytes);
	test_check(embedded_ok, "Embedded output matches tokens * token_dim", s_pass, s_fail);
	test_check(!input.embedding_table.empty(), "Embedding lookup table is populated", s_pass, s_fail);

	// Bulk directory tokenization verification
	Input bulk_input;
	const std::filesystem::path bulk_test_dir = test_core_dir() / "test_sandbox_assets";
	Parser bulk_parser(false, test_embedded_path(), {bulk_test_dir});
	size_t files_processed = bulk_parser.bulk_tokenize_directory(bulk_test_dir, bulk_input);
	test_check(files_processed > 0, "bulk_tokenize_directory processes files in test_sandbox_assets", s_pass, s_fail);
	test_check(!bulk_input.tokenized_data.empty(), "bulk_tokenize_directory produces non-empty token stream", s_pass, s_fail);
	test_check(!bulk_input.image_dictionary.empty(), "bulk_tokenize_directory populates image namespace", s_pass, s_fail);
	test_check(!bulk_input.video_dictionary.empty(), "bulk_tokenize_directory populates video namespace", s_pass, s_fail);
	test_check(!bulk_input.voice_dictionary.empty(), "bulk_tokenize_directory populates voice namespace", s_pass, s_fail);
	test_check_eq(bulk_parser.get_last_bulk_files().size(), files_processed, "bulk_parser tracks all processed bulk files", s_pass, s_fail);

	// Test archive exclusion: files placed in archive/ are ignored
	std::error_code ec;
	const std::filesystem::path test_archive_dir = bulk_test_dir / "archive";
	std::filesystem::create_directories(test_archive_dir, ec);
	const std::filesystem::path dummy_archive_file = test_archive_dir / "ignored_dummy.txt";
	{
		std::ofstream dummy_out(dummy_archive_file);
		dummy_out << "archived content should be ignored by bulk tokenizer";
	}
	Input archive_test_input;
	size_t archive_test_processed = bulk_parser.bulk_tokenize_directory(bulk_test_dir, archive_test_input);
	test_check_eq(archive_test_processed, files_processed, "bulk_tokenize_directory strictly ignores archive folder", s_pass, s_fail);
	std::filesystem::remove(dummy_archive_file, ec);
	std::filesystem::remove(test_archive_dir, ec);

	// Non-existent directory handling
	Input missing_input;
	size_t missing_processed = bulk_parser.bulk_tokenize_directory("non_existent_folder_xyz", missing_input);
	test_check_eq(missing_processed, static_cast<size_t>(0), "bulk_tokenize_directory safely returns 0 on missing dir", s_pass, s_fail);

	// Vocabulary serialization & persistence roundtrip tests
	const std::filesystem::path test_vocab_file = "test_serialization.vocab";
	test_check(parser.save_vocabulary(test_vocab_file, input), "parser.save_vocabulary() succeeds", s_pass, s_fail);
	test_check(std::filesystem::exists(test_vocab_file), "Serialized vocabulary file exists on disk", s_pass, s_fail);

	Input restored_input;
	test_check(parser.load_vocabulary(test_vocab_file, restored_input), "parser.load_vocabulary() succeeds", s_pass, s_fail);
	test_check_eq(restored_input.main_dictionary.size(), input.main_dictionary.size(), "Loaded main_dictionary size matches original", s_pass, s_fail);
	test_check_eq(restored_input.reverse_main_dictionary.size(), input.main_dictionary.size(), "reverse_main_dictionary populated with all tokens", s_pass, s_fail);

	bool all_tokens_match = true;
	for (const auto& [word, id] : input.main_dictionary) {
		auto it = restored_input.main_dictionary.find(word);
		if (it == restored_input.main_dictionary.end() || it->second != id) {
			all_tokens_match = false;
			break;
		}
		auto rev_it = restored_input.reverse_main_dictionary.find(id);
		if (rev_it == restored_input.reverse_main_dictionary.end() || rev_it->second != word) {
			all_tokens_match = false;
			break;
		}
	}
	test_check(all_tokens_match, "Every token and reverse mapping restored bit-for-bit", s_pass, s_fail);
	test_check_eq(restored_input.embedding_table.size(), restored_input.main_dictionary.size(), "Embedding table automatically reconstructed on load", s_pass, s_fail);

	// Rejection of invalid magic bytes
	const std::filesystem::path corrupt_vocab_file = "test_corrupt.vocab";
	{
		std::ofstream corrupt_out(corrupt_vocab_file, std::ios::binary);
		corrupt_out.write("BADK", 4);
		uint64_t dummy_sz = 10;
		corrupt_out.write(reinterpret_cast<const char*>(&dummy_sz), sizeof(uint64_t));
	}
	Input corrupt_input;
	test_check(!parser.load_vocabulary(corrupt_vocab_file, corrupt_input), "load_vocabulary() rejects invalid magic bytes", s_pass, s_fail);

	// Rejection of truncated vocab file
	const std::filesystem::path trunc_vocab_file = "test_trunc.vocab";
	{
		std::ofstream trunc_out(trunc_vocab_file, std::ios::binary);
		trunc_out.write("AX", 2); // only 2 bytes instead of 4+8
	}
	Input trunc_input;
	test_check(!parser.load_vocabulary(trunc_vocab_file, trunc_input), "load_vocabulary() rejects truncated file header", s_pass, s_fail);

	// Rejection of non-existent file
	Input nonexist_input;
	test_check(!parser.load_vocabulary("non_existent_vocab_file.axiom", nonexist_input), "load_vocabulary() fails cleanly on missing file", s_pass, s_fail);

	// Empty text dictionary preserves pre-existing file on disk
	uintmax_t orig_vocab_size = std::filesystem::file_size(test_vocab_file, ec);
	Input empty_in;
	test_check(parser.save_vocabulary(test_vocab_file, empty_in), "save_vocabulary() with empty input returns true without error", s_pass, s_fail);
	test_check_eq(std::filesystem::file_size(test_vocab_file, ec), orig_vocab_size, "save_vocabulary() preserves existing file size on empty dictionary", s_pass, s_fail);

	// 0-token vocabulary file preserves initialized in-memory dictionary
	const std::filesystem::path zero_vocab_file = "test_zero.vocab";
	{
		std::ofstream zero_out(zero_vocab_file, std::ios::binary);
		zero_out.write("AXVK", 4);
		uint64_t zero_sz = 0;
		zero_out.write(reinterpret_cast<const char*>(&zero_sz), sizeof(uint64_t));
	}
	Input preloaded_in;
	preloaded_in.main_dictionary["preserved_token"] = 101;
	preloaded_in.reverse_main_dictionary[101] = "preserved_token";
	test_check(parser.load_vocabulary(zero_vocab_file, preloaded_in), "load_vocabulary() succeeds on 0-token file", s_pass, s_fail);
	test_check_eq(preloaded_in.main_dictionary.size(), static_cast<size_t>(1), "load_vocabulary() preserves in-memory dictionary on 0-token file", s_pass, s_fail);

	// Clean up test files
	std::filesystem::remove(test_vocab_file, ec);
	std::filesystem::remove(corrupt_vocab_file, ec);
	std::filesystem::remove(trunc_vocab_file, ec);
	std::filesystem::remove(zero_vocab_file, ec);

	// ── Phase 1.3: Vocabulary Bounding & Frequency Filtering Invariants ────────
	std::cout << "\n[+] Phase 1.3: Vocabulary Bounding & Frequency Filtering Invariants\n";
	const std::filesystem::path freq_test_dir = test_core_dir() / "test_sandbox_freq";
	std::filesystem::create_directories(freq_test_dir, ec);
	const std::filesystem::path freq_sample_file = freq_test_dir / "frequency_corpus.txt";
	{
		std::ofstream freq_out(freq_sample_file);
		freq_out << "common common common common common\n";
		freq_out << "frequent frequent frequent\n";
		freq_out << "rare rare\n";
		freq_out << "singleton\n";
	}

	Input freq_input;
	Parser freq_parser(true, test_embedded_path(), {freq_test_dir});
	size_t freq_files = freq_parser.bulk_tokenize_directory(freq_test_dir, freq_input, 0, 3);

	test_check_eq(freq_files, static_cast<size_t>(1), "bulk_tokenize_directory processed frequency corpus", s_pass, s_fail);
	test_check(freq_input.main_dictionary.find("common") != freq_input.main_dictionary.end(), "Frequent word 'common' (count 5) admitted into vocabulary", s_pass, s_fail);
	test_check(freq_input.main_dictionary.find("frequent") != freq_input.main_dictionary.end(), "Frequent word 'frequent' (count 3) admitted into vocabulary", s_pass, s_fail);
	test_check(freq_input.main_dictionary.find("rare") == freq_input.main_dictionary.end(), "Rare word 'rare' (count 2) rejected from vocabulary", s_pass, s_fail);
	test_check(freq_input.main_dictionary.find("singleton") == freq_input.main_dictionary.end(), "Singleton word 'singleton' (count 1) rejected from vocabulary", s_pass, s_fail);

	uint32_t common_id = freq_input.main_dictionary["common"];
	uint32_t frequent_id = freq_input.main_dictionary["frequent"];
	test_check(common_id >= vocab::TEXT_START_ID && common_id <= vocab::TEXT_MAX_ID,
		   "'common' token ID in text partition [TEXT_START_ID, TEXT_MAX_ID]", s_pass, s_fail);
	test_check(frequent_id >= vocab::TEXT_START_ID && frequent_id <= vocab::TEXT_MAX_ID,
		   "'frequent' token ID in text partition [TEXT_START_ID, TEXT_MAX_ID]", s_pass, s_fail);

	size_t unk_tokens = 0;
	for (uint32_t id : freq_input.tokenized_data) {
		if (id == vocab::UNK) {
			++unk_tokens;
		}
	}
	test_check_eq(unk_tokens, static_cast<size_t>(3), "Sub-threshold words (2 'rare' + 1 'singleton') safely mapped to <UNK> (ID 1)", s_pass, s_fail);

	// Capacity overflow test: when next_text_id exceeds TEXT_MAX_ID, words cleanly map to <UNK>
	Input full_input;
	full_input.next_text_id = vocab::TEXT_MAX_ID + 1;
	freq_parser.bulk_tokenize_directory(freq_test_dir, full_input, 0, 1);
	bool full_in_bounds = true;
	for (const auto& [word, id] : full_input.main_dictionary) {
		if (id > vocab::TEXT_MAX_ID && id != vocab::UNK) {
			full_in_bounds = false;
			break;
		}
	}
	test_check(full_in_bounds, "Capacity boundary: Tokens safely map to <UNK> when dictionary partition reaches capacity", s_pass, s_fail);

	// Continual-training vocabulary freeze: existing IDs never shift when adding new documents
	{
		const std::filesystem::path cont_dir = test_core_dir() / "test_sandbox_continual";
		std::filesystem::create_directories(cont_dir, ec);
		{
			std::ofstream f1(cont_dir / "doc_a.txt");
			f1 << "alpha alpha alpha beta beta beta\n";
		}
		Input cont_input;
		Parser cont_parser(true, test_embedded_path(), {cont_dir});
		cont_parser.bulk_tokenize_directory(cont_dir, cont_input, 0, 2);
		const uint32_t alpha_orig = cont_input.main_dictionary["alpha"];
		const uint32_t beta_orig = cont_input.main_dictionary["beta"];
		{
			std::ofstream f2(cont_dir / "doc_b.txt");
			f2 << "gamma gamma gamma gamma gamma gamma alpha beta\n";
		}
		cont_parser.bulk_tokenize_directory(cont_dir, cont_input, 0, 2, {}, false,
						    config::random_seed, nullptr, true);
		test_check_eq(cont_input.main_dictionary["alpha"], alpha_orig,
			      "preserve_vocabulary keeps existing 'alpha' ID immutable", s_pass, s_fail);
		test_check_eq(cont_input.main_dictionary["beta"], beta_orig,
			      "preserve_vocabulary keeps existing 'beta' ID immutable", s_pass, s_fail);
		test_check(cont_input.main_dictionary.count("gamma") == 1 &&
			   cont_input.main_dictionary["gamma"] > std::max(alpha_orig, beta_orig),
			   "preserve_vocabulary appends unseen 'gamma' strictly after existing IDs",
			   s_pass, s_fail);
		std::filesystem::remove_all(cont_dir, ec);
	}

	// Clean up frequency test folder
	std::filesystem::remove(freq_sample_file, ec);
	std::filesystem::remove(freq_test_dir, ec);

	// ── Streaming Ingestion + Globally Block-Shuffled Ocean Split ────────────
	std::cout << "\n[+] Streaming Ingestion & Block-Shuffled Ocean Pipeline\n";
	const std::filesystem::path stream_dir = test_core_dir() / "test_sandbox_stream";
	std::filesystem::create_directories(stream_dir, ec);
	{
		for (int f = 0; f < 4; ++f) {
			std::ofstream f_out(stream_dir / ("doc_" + std::to_string(f) + ".txt"));
			for (int r = 0; r < 12000; ++r) {
				f_out << "token" << f << " word" << (r % 50) << " alpha" << f << "\n";
			}
		}
	}

	Input stream_input;
	Parser stream_parser(true, test_embedded_path(), {stream_dir});
	const std::filesystem::path staging_bin =
		test_core_dir() / config::database_folder / "test_stream_staging.bin";
	const std::filesystem::path shuffled_bin =
		test_core_dir() / config::database_folder / "test_stream_ocean.bin";
	size_t streamed_total = 0;
	const size_t stream_files = stream_parser.bulk_tokenize_directory(
		stream_dir, stream_input, 0, 1, staging_bin, true, config::random_seed,
		&streamed_total);

	test_check_eq(stream_files, static_cast<size_t>(4), "Streaming ingestion processed 4 files", s_pass, s_fail);
	test_check(stream_input.tokenized_data.empty(), "Streaming ingestion avoids buffering tokens in input.tokenized_data", s_pass, s_fail);
	test_check(streamed_total > 140000, "Streaming ingestion wrote > 140k tokens directly to disk", s_pass, s_fail);
	test_check_eq(std::filesystem::file_size(staging_bin, ec),
		      static_cast<uintmax_t>(streamed_total * sizeof(uint32_t)),
		      "Staging file size matches exact streamed token count (4 B/token)", s_pass, s_fail);

	std::vector<uint32_t> val_split;
	size_t train_ocean_tokens = 0;
	constexpr size_t small_pool_cap = 70000;
	const bool prep_ok = stream_parser.prepare_training_ocean(
		staging_bin, shuffled_bin, config::context_window_size, small_pool_cap,
		config::random_seed, val_split, train_ocean_tokens);
	test_check(prep_ok, "prepare_training_ocean() splits validation and block-shuffles multi-pool Ocean", s_pass, s_fail);
	test_check(!std::filesystem::exists(staging_bin, ec), "Staging temporary file deleted after ocean split", s_pass, s_fail);
	test_check(!val_split.empty() && val_split.size() <= small_pool_cap,
		   "Validation split bounded within pool_capacity", s_pass, s_fail);
	test_check(train_ocean_tokens > small_pool_cap, "Multi-pool train ocean exceeds pool_capacity", s_pass, s_fail);
	test_check_eq(std::filesystem::file_size(shuffled_bin, ec),
		      static_cast<uintmax_t>(train_ocean_tokens * sizeof(uint32_t)),
		      "Block-shuffled ocean file preserves exact train token count", s_pass, s_fail);

	bool no_pad_in_val = true;
	for (uint32_t tok : val_split) {
		if (tok == vocab::PAD) {
			no_pad_in_val = false;
			break;
		}
	}
	test_check(no_pad_in_val, "Validation split uses EOS delimiters (zero PAD corruption)", s_pass, s_fail);

	std::filesystem::remove(shuffled_bin, ec);
	std::filesystem::remove_all(stream_dir, ec);

	std::cout << "=== Tokenization & Modality Test Suite: " << s_pass << " passed, " << s_fail << " failed ===\n";
	return s_fail == 0;
}