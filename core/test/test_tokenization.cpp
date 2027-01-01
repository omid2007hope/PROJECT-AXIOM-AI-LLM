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
#include "../include/parser.hpp"
#include "../include/tokenizer.hpp"
#include "test_header.hpp"

bool test_tokenization()
{
	std::cout << "\n=== Tokenization & Modality Test Suite ===\n";
	int s_pass = 0, s_fail = 0;

	Input input;
	Test test = make_test_data();
	Parser parser(true, test_embedded_path(), test_asset_dirs());

	std::vector<uint32_t> tokenized = parser.tokenization(input, test);
	test_check(!tokenized.empty(), "Tokenized stream is non-empty", s_pass, s_fail);
	test_check_eq(tokenized.size(),
	              input.tokenized_data.size(),
	              "Parser output matches input.tokenized_data",
	              s_pass,
	              s_fail);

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
	test_check(
	    !input.embedding_table.empty(), "Embedding lookup table is populated", s_pass, s_fail);

	// Bulk directory tokenization verification
	Input bulk_input;
	const std::filesystem::path bulk_test_dir = test_core_dir() / "test_sandbox_assets";
	Parser bulk_parser(false, test_embedded_path(), {bulk_test_dir});
	size_t files_processed = bulk_parser.bulk_tokenize_directory(bulk_test_dir, bulk_input);
	test_check(files_processed > 0,
	           "bulk_tokenize_directory processes files in test_sandbox_assets",
	           s_pass,
	           s_fail);
	test_check(!bulk_input.tokenized_data.empty(),
	           "bulk_tokenize_directory produces non-empty token stream",
	           s_pass,
	           s_fail);
	test_check(!bulk_input.image_dictionary.empty(),
	           "bulk_tokenize_directory populates image namespace",
	           s_pass,
	           s_fail);
	test_check(!bulk_input.video_dictionary.empty(),
	           "bulk_tokenize_directory populates video namespace",
	           s_pass,
	           s_fail);
	test_check(!bulk_input.voice_dictionary.empty(),
	           "bulk_tokenize_directory populates voice namespace",
	           s_pass,
	           s_fail);
	test_check_eq(bulk_parser.get_last_bulk_files().size(),
	              files_processed,
	              "bulk_parser tracks all processed bulk files",
	              s_pass,
	              s_fail);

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
	size_t archive_test_processed =
	    bulk_parser.bulk_tokenize_directory(bulk_test_dir, archive_test_input);
	test_check_eq(archive_test_processed,
	              files_processed,
	              "bulk_tokenize_directory strictly ignores archive folder",
	              s_pass,
	              s_fail);
	std::filesystem::remove(dummy_archive_file, ec);
	std::filesystem::remove(test_archive_dir, ec);

	// Non-existent directory handling
	Input missing_input;
	size_t missing_processed =
	    bulk_parser.bulk_tokenize_directory("non_existent_folder_xyz", missing_input);
	test_check_eq(missing_processed,
	              static_cast<size_t>(0),
	              "bulk_tokenize_directory safely returns 0 on missing dir",
	              s_pass,
	              s_fail);

	// Vocabulary serialization & persistence roundtrip tests
	const std::filesystem::path test_vocab_file = "test_serialization.vocab";
	test_check(parser.save_vocabulary(test_vocab_file, input),
	           "parser.save_vocabulary() succeeds",
	           s_pass,
	           s_fail);
	test_check(std::filesystem::exists(test_vocab_file),
	           "Serialized vocabulary file exists on disk",
	           s_pass,
	           s_fail);

	Input restored_input;
	test_check(parser.load_vocabulary(test_vocab_file, restored_input),
	           "parser.load_vocabulary() succeeds",
	           s_pass,
	           s_fail);
	test_check_eq(restored_input.main_dictionary.size(),
	              input.main_dictionary.size(),
	              "Loaded main_dictionary size matches original",
	              s_pass,
	              s_fail);
	test_check_eq(restored_input.reverse_main_dictionary.size(),
	              input.main_dictionary.size(),
	              "reverse_main_dictionary populated with all tokens",
	              s_pass,
	              s_fail);

	bool all_tokens_match = true;
	for (const auto& [word, id] : input.main_dictionary)
	{
		auto it = restored_input.main_dictionary.find(word);
		if (it == restored_input.main_dictionary.end() || it->second != id)
		{
			all_tokens_match = false;
			break;
		}
		auto rev_it = restored_input.reverse_main_dictionary.find(id);
		if (rev_it == restored_input.reverse_main_dictionary.end() || rev_it->second != word)
		{
			all_tokens_match = false;
			break;
		}
	}
	test_check(
	    all_tokens_match, "Every token and reverse mapping restored bit-for-bit", s_pass, s_fail);
	test_check_eq(restored_input.embedding_table.size(),
	              restored_input.main_dictionary.size(),
	              "Embedding table automatically reconstructed on load",
	              s_pass,
	              s_fail);

	// Rejection of invalid magic bytes
	const std::filesystem::path corrupt_vocab_file = "test_corrupt.vocab";
	{
		std::ofstream corrupt_out(corrupt_vocab_file, std::ios::binary);
		corrupt_out.write("BADK", 4);
		uint64_t dummy_sz = 10;
		corrupt_out.write(reinterpret_cast<const char*>(&dummy_sz), sizeof(uint64_t));
	}
	Input corrupt_input;
	test_check(!parser.load_vocabulary(corrupt_vocab_file, corrupt_input),
	           "load_vocabulary() rejects invalid magic bytes",
	           s_pass,
	           s_fail);

	// Rejection of truncated vocab file
	const std::filesystem::path trunc_vocab_file = "test_trunc.vocab";
	{
		std::ofstream trunc_out(trunc_vocab_file, std::ios::binary);
		trunc_out.write("AX", 2); // only 2 bytes instead of 4+8
	}
	Input trunc_input;
	test_check(!parser.load_vocabulary(trunc_vocab_file, trunc_input),
	           "load_vocabulary() rejects truncated file header",
	           s_pass,
	           s_fail);

	// Rejection of non-existent file
	Input nonexist_input;
	test_check(!parser.load_vocabulary("non_existent_vocab_file.axiom", nonexist_input),
	           "load_vocabulary() fails cleanly on missing file",
	           s_pass,
	           s_fail);

	// Empty text dictionary preserves pre-existing file on disk
	uintmax_t orig_vocab_size = std::filesystem::file_size(test_vocab_file, ec);
	Input empty_in;
	test_check(parser.save_vocabulary(test_vocab_file, empty_in),
	           "save_vocabulary() with empty input returns true without error",
	           s_pass,
	           s_fail);
	test_check_eq(std::filesystem::file_size(test_vocab_file, ec),
	              orig_vocab_size,
	              "save_vocabulary() preserves existing file size on empty dictionary",
	              s_pass,
	              s_fail);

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
	test_check(parser.load_vocabulary(zero_vocab_file, preloaded_in),
	           "load_vocabulary() succeeds on 0-token file",
	           s_pass,
	           s_fail);
	test_check_eq(preloaded_in.main_dictionary.size(),
	              static_cast<size_t>(1),
	              "load_vocabulary() preserves in-memory dictionary on 0-token file",
	              s_pass,
	              s_fail);

	// Clean up test files
	std::filesystem::remove(test_vocab_file, ec);
	std::filesystem::remove(corrupt_vocab_file, ec);
	std::filesystem::remove(trunc_vocab_file, ec);
	std::filesystem::remove(zero_vocab_file, ec);

	// ── Phase 1.3: Native Byte-Level BPE, Zero-<UNK> Lossless Roundtrip & Freeze ─
	std::cout << "\n[+] Phase 1.3: Native Byte-Level BPE & Zero-<UNK> Invariants\n";
	const std::filesystem::path freq_test_dir = test_core_dir() / "test_sandbox_freq";
	std::filesystem::create_directories(freq_test_dir, ec);
	const std::filesystem::path freq_sample_file = freq_test_dir / "frequency_corpus.txt";
	const std::string original_corpus =
	    "common common common common common\n"
	    "frequent frequent frequent\n"
	    "rare rarely singleton unbelievably\n"
	    "std::vector<uint32_t> caf\xC3\xA9 na\xC3\xAFve \xCE\x94=42;\n";
	{
		std::ofstream freq_out(freq_sample_file, std::ios::binary);
		freq_out.write(original_corpus.data(),
		               static_cast<std::streamsize>(original_corpus.size()));
	}

	Input freq_input;
	Parser freq_parser(true, test_embedded_path(), {freq_test_dir});
	size_t freq_files = freq_parser.bulk_tokenize_directory(freq_test_dir, freq_input, 0, 3);

	test_check_eq(freq_files,
	              static_cast<size_t>(1),
	              "bulk_tokenize_directory processed AxiomTokenizer corpus",
	              s_pass,
	              s_fail);
	test_check(freq_input.byte_pair_enabled,
	           "bulk_tokenize_directory enables lossless byte-backed AxiomTokenizer",
	           s_pass,
	           s_fail);
	test_check(freq_input.main_dictionary.size() > 256,
	           "Vocabulary includes 256 base bytes plus clean corpus words",
	           s_pass,
	           s_fail);
	test_check(freq_input.main_dictionary.contains("common") &&
	               freq_input.main_dictionary.contains("frequent") &&
	               !freq_input.main_dictionary.contains("rare"),
	           "AxiomTokenizer promotes frequent words (count >= 3) and skips rare words",
	           s_pass,
	           s_fail);

	bool ascii_prefix_exact = true;
	for (size_t idx = 0; idx < AxiomTokenizer::base_ascii_characters.size(); ++idx)
	{
		const uint32_t expected_id = vocab::TEXT_START_ID + static_cast<uint32_t>(idx);
		auto rev_it = freq_input.reverse_main_dictionary.find(expected_id);
		if (rev_it == freq_input.reverse_main_dictionary.end() || rev_it->second.size() != 1 ||
		    rev_it->second[0] != AxiomTokenizer::base_ascii_characters[idx])
		{
			ascii_prefix_exact = false;
			break;
		}
	}
	test_check(ascii_prefix_exact,
	           "All 97 printable ASCII chars mapped at [TEXT_START_ID..TEXT_START_ID+96]",
	           s_pass,
	           s_fail);

	std::array<uint32_t, 256> resolved_bytes {};
	const bool all_base_bytes_in_partition =
	    AxiomTokenizer::resolve_byte_tokens(freq_input, resolved_bytes) &&
	    std::all_of(resolved_bytes.begin(),
	                resolved_bytes.end(),
	                [](uint32_t id)
	                { return id >= vocab::TEXT_START_ID && id < vocab::TEXT_START_ID + 256U; });
	test_check(all_base_bytes_in_partition,
	           "All 256 base bytes mapped uniquely inside [TEXT_START_ID..TEXT_START_ID+255]",
	           s_pass,
	           s_fail);

	bool all_bpe_ids_in_bounds = true;
	for (const auto& [word, id] : freq_input.main_dictionary)
	{
		(void)word;
		if (id < vocab::TEXT_START_ID || id > vocab::TEXT_MAX_ID)
		{
			all_bpe_ids_in_bounds = false;
			break;
		}
	}
	test_check(all_bpe_ids_in_bounds,
	           "All BPE token IDs strictly in [TEXT_START_ID, TEXT_MAX_ID]",
	           s_pass,
	           s_fail);

	size_t unk_tokens = 0;
	for (uint32_t id : freq_input.tokenized_data)
	{
		if (id == vocab::UNK)
		{
			++unk_tokens;
		}
	}
	test_check_eq(unk_tokens,
	              static_cast<size_t>(0),
	              "Native byte-level BPE emits 0 <UNK> tokens across rare/inflected/UTF-8 text",
	              s_pass,
	              s_fail);
	test_check(
	    freq_parser.decode_byte_tokens(freq_input, freq_input.tokenized_data) == original_corpus,
	    "Byte-level BPE corpus decode matches original UTF-8 text byte-for-byte",
	    s_pass,
	    s_fail);

	// Unseen rare/inflected/UTF-8 prompt at inference: zero <UNK>, zero vocab mutation, lossless roundtrip
	const std::string unseen_prompt =
	    "Supercalifragilisticexpialidocious -> na\xC3\xAFve_caf\xC3\xA9(0xFF) == \xCE\x94\n";
	const size_t dict_size_before = freq_input.main_dictionary.size();
	const std::vector<uint32_t> unseen_tokens =
	    freq_parser.tokenize_for_inference(freq_input, unseen_prompt);
	size_t unseen_unk_count = 0;
	for (uint32_t id : unseen_tokens)
	{
		if (id == vocab::UNK)
		{
			++unseen_unk_count;
		}
	}
	test_check(!unseen_tokens.empty() && unseen_unk_count == 0,
	           "tokenize_for_inference encodes unseen rare/UTF-8 text with 0 <UNK>",
	           s_pass,
	           s_fail);
	test_check_eq(freq_input.main_dictionary.size(),
	              dict_size_before,
	              "tokenize_for_inference keeps BPE vocabulary read-only",
	              s_pass,
	              s_fail);
	test_check(freq_parser.decode_byte_tokens(freq_input, unseen_tokens) == unseen_prompt,
	           "tokenize_for_inference + decode_byte_tokens roundtrips unseen UTF-8 losslessly",
	           s_pass,
	           s_fail);

	// BPE vocabulary save/load roundtrip preserves merges, checksum, and exact encoding
	const std::filesystem::path bpe_vocab_file = "test_bpe_roundtrip.vocab";
	const uint64_t original_checksum = compute_vocabulary_checksum(freq_input);
	test_check(original_checksum != 0ULL,
	           "compute_vocabulary_checksum returns non-zero 64-bit hash",
	           s_pass,
	           s_fail);
	test_check(freq_parser.save_vocabulary(bpe_vocab_file, freq_input),
	           "save_vocabulary() persists BPE1 merge table cleanly",
	           s_pass,
	           s_fail);
	Input loaded_bpe_input;
	test_check(freq_parser.load_vocabulary(bpe_vocab_file, loaded_bpe_input),
	           "load_vocabulary() restores BPE1 vocabulary cleanly",
	           s_pass,
	           s_fail);
	test_check(loaded_bpe_input.byte_pair_enabled,
	           "Loaded BPE vocabulary enables byte_pair_enabled",
	           s_pass,
	           s_fail);
	test_check_eq(loaded_bpe_input.byte_pair_merges.size(),
	              freq_input.byte_pair_merges.size(),
	              "Loaded BPE merge table count matches original",
	              s_pass,
	              s_fail);
	test_check_eq(compute_vocabulary_checksum(loaded_bpe_input),
	              original_checksum,
	              "Vocabulary checksum is bit-for-bit identical after save/load roundtrip",
	              s_pass,
	              s_fail);
	test_check(freq_parser.tokenize_for_inference(loaded_bpe_input, unseen_prompt) == unseen_tokens,
	           "Restored BPE tokenizer produces identical token IDs",
	           s_pass,
	           s_fail);
	std::filesystem::remove(bpe_vocab_file, ec);

	// Capacity boundary test: preserved vocabulary at TEXT_MAX_ID never allocates past capacity
	Input full_input;
	full_input.next_text_id = vocab::TEXT_MAX_ID + 1;
	freq_parser.bulk_tokenize_directory(
	    freq_test_dir, full_input, 0, 1, {}, false, config::random_seed, nullptr, true);
	bool full_in_bounds = true;
	for (const auto& [word, id] : full_input.main_dictionary)
	{
		(void)word;
		if (id > vocab::TEXT_MAX_ID && id != vocab::UNK)
		{
			full_in_bounds = false;
			break;
		}
	}
	test_check(full_in_bounds,
	           "Capacity boundary: preserved dictionary never exceeds TEXT_MAX_ID",
	           s_pass,
	           s_fail);

	// Continual-training BPE vocabulary freeze: prior IDs and merges stay immutable when adding new documents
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
		const auto prior_dictionary = cont_input.main_dictionary;
		const auto prior_merges = cont_input.byte_pair_merges;
		const uint64_t prior_checksum = compute_vocabulary_checksum(cont_input);
		{
			std::ofstream f2(cont_dir / "doc_b.txt");
			f2 << "gamma gamma gamma gamma gamma gamma alpha beta\n";
		}
		cont_parser.bulk_tokenize_directory(
		    cont_dir, cont_input, 0, 2, {}, false, config::random_seed, nullptr, true);

		bool prior_ids_immutable = true;
		for (const auto& [token_text, token_id] : prior_dictionary)
		{
			auto it = cont_input.main_dictionary.find(token_text);
			if (it == cont_input.main_dictionary.end() || it->second != token_id)
			{
				prior_ids_immutable = false;
				break;
			}
		}
		bool prior_merges_immutable = (cont_input.byte_pair_merges.size() >= prior_merges.size());
		for (size_t i = 0; prior_merges_immutable && i < prior_merges.size(); ++i)
		{
			if (cont_input.byte_pair_merges[i].left_token != prior_merges[i].left_token ||
			    cont_input.byte_pair_merges[i].right_token != prior_merges[i].right_token ||
			    cont_input.byte_pair_merges[i].merged_token != prior_merges[i].merged_token)
			{
				prior_merges_immutable = false;
			}
		}
		test_check(prior_ids_immutable,
		           "preserve_vocabulary keeps every existing token ID immutable",
		           s_pass,
		           s_fail);
		test_check(prior_merges_immutable,
		           "preserve_vocabulary keeps existing merge table immutable",
		           s_pass,
		           s_fail);
		test_check(cont_input.main_dictionary.size() > prior_dictionary.size() &&
		               cont_input.main_dictionary.contains("gamma") &&
		               compute_vocabulary_checksum(cont_input) != prior_checksum,
		           "preserve_vocabulary appends new words and updates vocabulary checksum",
		           s_pass,
		           s_fail);
		const std::string cont_probe = "alpha beta gamma unseenneologism!";
		const std::vector<uint32_t> cont_tokens =
		    cont_parser.tokenize_for_inference(cont_input, cont_probe);
		test_check(
		    std::find(cont_tokens.begin(), cont_tokens.end(), vocab::UNK) == cont_tokens.end() &&
		        cont_parser.decode_byte_tokens(cont_input, cont_tokens) == cont_probe,
		    "Continual AxiomTokenizer encodes old + new + unseen terms losslessly with 0 <UNK>",
		    s_pass,
		    s_fail);
		std::filesystem::remove_all(cont_dir, ec);
	}

	// ── AxiomTokenizer ICU NFKC, Filter Hygiene, Chat Tokens & Compact Active Bound ─
	std::cout << "\n[+] AxiomTokenizer ICU NFKC, Filter Hygiene & Slot Integrity\n";
	{
		Input hygiene_input;
		Parser hygiene_parser(true, test_embedded_path(), {freq_test_dir});
		const std::string hygiene_corpus =
		    "\xEF\xAC\x81le \xEF\xAC\x81le doesn't didn't isn't can't can can "
		    "aaabbb technicallly baaad std cpp ptr";
		hygiene_parser.train_byte_tokenizer(hygiene_input, {hygiene_corpus}, 1);

		test_check(hygiene_input.main_dictionary.contains("file"),
		           "ICU NFKC decomposes ligature 'ﬁle' -> 'file'",
		           s_pass,
		           s_fail);
		test_check(!hygiene_input.main_dictionary.contains("doesn") &&
		               !hygiene_input.main_dictionary.contains("didn") &&
		               !hygiene_input.main_dictionary.contains("isn") &&
		               hygiene_input.main_dictionary.contains("can"),
		           "Contraction 't stems rejected while standalone 'can' is kept",
		           s_pass,
		           s_fail);
		test_check(!hygiene_input.main_dictionary.contains("aaabbb") &&
		               !hygiene_input.main_dictionary.contains("technicallly") &&
		               !hygiene_input.main_dictionary.contains("baaad") &&
		               hygiene_input.main_dictionary.contains("std") &&
		               hygiene_input.main_dictionary.contains("cpp") &&
		               hygiene_input.main_dictionary.contains("ptr"),
		           "Triple-repeat garbage rejected while tech acronyms (std/cpp/ptr) are kept",
		           s_pass,
		           s_fail);
		test_check(
		    compute_active_vocabulary(hygiene_input, axiom::VOCAB_SIZE) < vocab::EXPANSION_START_ID,
		    "compute_active_vocabulary stays compact (not inflated by dormant EXP slots)",
		    s_pass,
		    s_fail);

		const std::string chat_probe = "<|im_start|>std<|im_end|><|assistance|><|end_of_turn|>";
		const std::vector<uint32_t> chat_tokens =
		    hygiene_parser.tokenize_for_inference(hygiene_input, chat_probe);
		test_check(chat_tokens.size() == 5 && chat_tokens[0] == vocab::IM_START &&
		               chat_tokens[2] == vocab::IM_END && chat_tokens[3] == vocab::ASSISTANCE &&
		               chat_tokens[4] == vocab::END_OF_TURN,
		           "Chat control wire markers map directly to IDs [4..7]",
		           s_pass,
		           s_fail);
		test_check(
		    hygiene_parser.token_to_string(hygiene_input, vocab::IM_START) == "<|im_start|>" &&
		        hygiene_parser.token_to_string(hygiene_input, vocab::END_OF_TURN) ==
		            "<|end_of_turn|>",
		    "token_to_string decodes chat control IDs [4..7]",
		    s_pass,
		    s_fail);
	}

	// ── Case-Preserving Byte-Level BPE: Capitalized Words, Acronyms, Space-Folding & C++ Ops ─
	std::cout << "\n[+] Case-Preserving Byte-Level BPE (Capitalization, RAII, C++, Space-Folding)\n";
	{
		Input bpe_case_input;
		Parser bpe_case_parser(true, test_embedded_path(), {freq_test_dir});
		std::string cpp_corpus;
		for (int i = 0; i < 6; ++i)
		{
			cpp_corpus +=
			    "What is RAII in C++? RAII binds File and Base lifetime via std::unique_ptr->get().\n"
			    "Does With Final work in C++ templates? Yes, std::vector<int> works cleanly.\n";
		}
		bpe_case_parser.train_byte_tokenizer(bpe_case_input, {cpp_corpus}, 3);

		test_check(!bpe_case_input.byte_pair_merges.empty(),
		           "True Byte-Level BPE populates ranked byte_pair_merges table",
		           s_pass,
		           s_fail);
		test_check(bpe_case_input.main_dictionary.contains("What") &&
		               bpe_case_input.main_dictionary.contains("RAII") &&
		               bpe_case_input.main_dictionary.contains("File") &&
		               bpe_case_input.main_dictionary.contains("Base") &&
		               bpe_case_input.main_dictionary.contains("Does") &&
		               bpe_case_input.main_dictionary.contains("With") &&
		               bpe_case_input.main_dictionary.contains("Final"),
		           "Capitalized words and acronyms (What, RAII, File, Base, Does, With, Final) stay whole tokens",
		           s_pass,
		           s_fail);
		test_check(bpe_case_input.main_dictionary.contains(" RAII") &&
		               bpe_case_input.main_dictionary.contains(" File") &&
		               bpe_case_input.main_dictionary.contains("++") &&
		               bpe_case_input.main_dictionary.contains("::") &&
		               bpe_case_input.main_dictionary.contains("->"),
		           "Leading spaces fold into words (' RAII', ' File') and C++ operators ('++', '::', '->') merge cleanly",
		           s_pass,
		           s_fail);

		const std::string raii_prompt = "What is RAII in C++? File and Base use std::unique_ptr->get().";
		const std::vector<uint32_t> raii_tokens =
		    bpe_case_parser.tokenize_for_inference(bpe_case_input, raii_prompt);
		const uint32_t space_raii_id = bpe_case_input.main_dictionary.at(" RAII");
		test_check(std::find(raii_tokens.begin(), raii_tokens.end(), space_raii_id) !=
		               raii_tokens.end(),
		           "Prompt hits learned ' RAII' token directly instead of shattering into R-A-I-I bytes",
		           s_pass,
		           s_fail);
		test_check(raii_tokens.size() < 25U,
		           "Space-folding BPE compresses 62-byte C++ prompt into < 25 tokens",
		           s_pass,
		           s_fail);
		test_check(bpe_case_parser.decode_byte_tokens(bpe_case_input, raii_tokens) == raii_prompt,
		           "Case-preserving BPE prompt roundtrips byte-for-byte with 0 <UNK>",
		           s_pass,
		           s_fail);
	}

	// Clean up frequency test folder
	std::filesystem::remove(freq_sample_file, ec);
	std::filesystem::remove(freq_test_dir, ec);

	// ── Streaming Ingestion + Globally Block-Shuffled Ocean Split ────────────
	std::cout << "\n[+] Streaming Ingestion & Block-Shuffled Ocean Pipeline\n";
	const std::filesystem::path stream_dir = test_core_dir() / "test_sandbox_stream";
	std::filesystem::create_directories(stream_dir, ec);
	{
		for (int f = 0; f < 4; ++f)
		{
			std::ofstream f_out(stream_dir / ("doc_" + std::to_string(f) + ".txt"));
			for (int r = 0; r < 12000; ++r)
			{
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
	    stream_dir, stream_input, 0, 1, staging_bin, true, config::random_seed, &streamed_total);

	test_check_eq(stream_files,
	              static_cast<size_t>(4),
	              "Streaming ingestion processed 4 files",
	              s_pass,
	              s_fail);
	test_check(stream_input.tokenized_data.empty(),
	           "Streaming ingestion avoids buffering tokens in input.tokenized_data",
	           s_pass,
	           s_fail);
	test_check(streamed_total > 140000,
	           "Streaming ingestion wrote > 140k tokens directly to disk",
	           s_pass,
	           s_fail);
	test_check_eq(std::filesystem::file_size(staging_bin, ec),
	              static_cast<uintmax_t>(streamed_total * sizeof(uint32_t)),
	              "Staging file size matches exact streamed token count (4 B/token)",
	              s_pass,
	              s_fail);

	std::vector<uint32_t> val_split;
	size_t train_ocean_tokens = 0;
	constexpr size_t small_pool_cap = 70000;
	const bool prep_ok = stream_parser.prepare_training_ocean(staging_bin,
	                                                          shuffled_bin,
	                                                          config::context_window_size,
	                                                          small_pool_cap,
	                                                          config::random_seed,
	                                                          val_split,
	                                                          train_ocean_tokens);
	test_check(prep_ok,
	           "prepare_training_ocean() splits validation and block-shuffles multi-pool Ocean",
	           s_pass,
	           s_fail);
	test_check(!std::filesystem::exists(staging_bin, ec),
	           "Staging temporary file deleted after ocean split",
	           s_pass,
	           s_fail);
	test_check(!val_split.empty() && val_split.size() <= small_pool_cap,
	           "Validation split bounded within pool_capacity",
	           s_pass,
	           s_fail);
	test_check(train_ocean_tokens > small_pool_cap,
	           "Multi-pool train ocean exceeds pool_capacity",
	           s_pass,
	           s_fail);
	test_check_eq(std::filesystem::file_size(shuffled_bin, ec),
	              static_cast<uintmax_t>(train_ocean_tokens * sizeof(uint32_t)),
	              "Block-shuffled ocean file preserves exact train token count",
	              s_pass,
	              s_fail);

	bool no_pad_in_val = true;
	for (uint32_t tok : val_split)
	{
		if (tok == vocab::PAD)
		{
			no_pad_in_val = false;
			break;
		}
	}
	test_check(no_pad_in_val,
	           "Validation split uses EOS delimiters (zero PAD corruption)",
	           s_pass,
	           s_fail);

	// JSON vocabulary export: unique keys, unique IDs, and no out-of-band EXP_* slots
	{
		const std::filesystem::path test_json_name = "test_vocab_export_check.json";
		const std::filesystem::path test_json_full =
		    std::filesystem::path(config::core_path) / config::json_folder / test_json_name;
		test_check(stream_parser.save_vocabulary_JSON(
		               test_json_name, config::json_folder, stream_input),
		           "save_vocabulary_JSON() succeeds",
		           s_pass,
		           s_fail);
		std::ifstream json_in(test_json_full);
		std::string line;
		std::unordered_map<std::string, uint32_t> seen_keys;
		std::unordered_map<uint32_t, std::string> seen_ids;
		bool dup_key = false;
		bool dup_id = false;
		bool has_exp_slot = false;
		while (std::getline(json_in, line))
		{
			const size_t first_quote = line.find('"');
			const size_t last_quote = line.rfind("\": ");
			if (first_quote == std::string::npos || last_quote == std::string::npos ||
			    last_quote <= first_quote)
			{
				continue;
			}
			const std::string key = line.substr(first_quote + 1, last_quote - first_quote - 1);
			const uint32_t id = static_cast<uint32_t>(std::stoul(line.substr(last_quote + 3)));
			if (seen_keys.contains(key))
			{
				dup_key = true;
			}
			if (seen_ids.contains(id))
			{
				dup_id = true;
			}
			if (id >= vocab::EXPANSION_START_ID || key.starts_with("EXP_"))
			{
				has_exp_slot = true;
			}
			seen_keys[key] = id;
			seen_ids[id] = key;
		}
		json_in.close();
		std::filesystem::remove(test_json_full, ec);
		test_check(!seen_keys.empty() && !dup_key && !dup_id,
		           "vocab.json export guarantees 100% unique keys and unique IDs",
		           s_pass,
		           s_fail);
		test_check(!has_exp_slot,
		           "vocab.json export omits out-of-band EXP_* expansion slots",
		           s_pass,
		           s_fail);
	}

	// Stage 0 Corpus Scrubber: strips TOC/Bibliography/duplicates while keeping valid chapters & code fences
	{
		const std::string dirty_doc =
		    "## Table of Contents\n"
		    "Chapter 1 ........ 12\n"
		    "Chapter 2 ........ 44\n"
		    "## References and Borrowing\n"
		    "Rust ownership guarantees memory safety without garbage collection across every pointer and borrow in systems code.\n\n"
		    "Rust ownership guarantees memory safety without garbage collection across every pointer and borrow in systems code.\n\n"
		    "```cpp\n"
		    "## Bibliography\n"
		    "int* p = &x; // keep code verbatim\n"
		    "```\n\n"
		    "## Bibliography\n"
		    "Smith, J. (1999). Example Citation.\n"
		    "## Chapter 2: Pointers\n"
		    "A pointer stores a memory address.\n";
		std::unordered_set<uint64_t> seen_hashes;
		ScrubStats scrub_stats {};
		const std::string clean_doc =
		    CorpusScrubber::scrub_document(dirty_doc, seen_hashes, scrub_stats);
		test_check(clean_doc.find("## Table of Contents") == std::string::npos &&
		               clean_doc.find("Chapter 1 ........ 12") == std::string::npos &&
		               clean_doc.find("Smith, J. (1999)") == std::string::npos,
		           "CorpusScrubber strips TOC, dotted leaders, and Bibliography sections",
		           s_pass,
		           s_fail);
		test_check(clean_doc.find("## References and Borrowing") != std::string::npos &&
		               clean_doc.find("## Chapter 2: Pointers") != std::string::npos &&
		               clean_doc.find("int* p = &x; // keep code verbatim") != std::string::npos,
		           "CorpusScrubber preserves valid chapters ('References and Borrowing') and fenced code",
		           s_pass,
		           s_fail);
		test_check(scrub_stats.duplicate_paragraphs_dropped == 1 &&
		               scrub_stats.sections_stripped == 2,
		           "CorpusScrubber deduplicates exact paragraphs and counts stripped sections",
		           s_pass,
		           s_fail);
	}

	// Section-level <EOS> emission on Markdown chapter headings (>= 256 tokens per section)
	{
		const std::filesystem::path md_eos_dir = test_core_dir() / "test_sandbox_md_eos";
		std::filesystem::create_directories(md_eos_dir, ec);
		{
			std::ofstream md_out(md_eos_dir / "chapters.md");
			md_out << "# Chapter 1\n";
			for (int i = 0; i < 120; ++i)
			{
				md_out << "pointer memory address reference allocation stack heap value " << i
				       << "\n";
			}
			md_out << "## Chapter 2\n";
			for (int i = 0; i < 120; ++i)
			{
				md_out << "template class vector iterator container algorithm range " << i << "\n";
			}
		}
		Input md_input;
		Parser md_parser(true, test_embedded_path(), {md_eos_dir});
		md_parser.bulk_tokenize_directory(md_eos_dir, md_input, 0, 2);
		size_t md_eos_count = 0;
		for (uint32_t tok : md_input.tokenized_data)
		{
			if (tok == vocab::EOS)
			{
				++md_eos_count;
			}
		}
		test_check(md_eos_count >= 2U,
		           "Markdown bulk ingestion emits section-level <EOS> at chapter headings",
		           s_pass,
		           s_fail);
		std::filesystem::remove_all(md_eos_dir, ec);
	}

	std::filesystem::remove(shuffled_bin, ec);
	std::filesystem::remove_all(stream_dir, ec);

	std::cout << "=== Tokenization & Modality Test Suite: " << s_pass << " passed, " << s_fail
	          << " failed ===\n";
	return s_fail == 0;
}
