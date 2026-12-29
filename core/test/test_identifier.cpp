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

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "../include/Identifier.hpp"
#include "test_header.hpp"

bool test_identifier()
{
	int s_pass = 0;
	int s_fail = 0;

	std::cout << "\n=== Identifier & Format Switchboard Test Suite ===\n\n";

	// 1. Direct asset_sample file identification (Live physical assets)
	std::cout << "[1] Physical Asset Identification (asset_sample/)\n";
	std::filesystem::path asset_dir = test_asset_dirs()[0];

	std::filesystem::path photo_path = asset_dir / "Photo.jpeg";
	if (!std::filesystem::exists(photo_path))
	{
		photo_path = test_core_dir() / "test_sandbox_assets" / "Photo.jpeg";
	}
	if (std::filesystem::exists(photo_path))
	{
		IdentifiedFile info = Identifier::identify(photo_path);
		test_check(info.is_valid, "Photo.jpeg is valid file", s_pass, s_fail);
		test_check(info.format == FileFormat::JPEG,
		           "Photo.jpeg identified as FileFormat::JPEG",
		           s_pass,
		           s_fail);
		test_check(info.modality == ModalityCategory::IMAGE,
		           "Photo.jpeg modality is IMAGE",
		           s_pass,
		           s_fail);
		test_check(Identifier::is_image(info.format),
		           "Identifier::is_image returns true for JPEG",
		           s_pass,
		           s_fail);
	}

	std::filesystem::path video_path = asset_dir / "Video.mp4";
	if (!std::filesystem::exists(video_path))
	{
		video_path = test_core_dir() / "test_sandbox_assets" / "Video.mp4";
	}
	if (std::filesystem::exists(video_path))
	{
		IdentifiedFile info = Identifier::identify(video_path);
		test_check(info.is_valid, "Video.mp4 is valid file", s_pass, s_fail);
		test_check(info.format == FileFormat::MP4,
		           "Video.mp4 identified as FileFormat::MP4",
		           s_pass,
		           s_fail);
		test_check(info.modality == ModalityCategory::VIDEO,
		           "Video.mp4 modality is VIDEO",
		           s_pass,
		           s_fail);
		test_check(Identifier::is_video(info.format),
		           "Identifier::is_video returns true for MP4",
		           s_pass,
		           s_fail);
	}

	std::filesystem::path voice_path = asset_dir / "Voice.ogg";
	if (!std::filesystem::exists(voice_path))
	{
		voice_path = test_core_dir() / "test_sandbox_assets" / "Voice.ogg";
	}
	if (std::filesystem::exists(voice_path))
	{
		IdentifiedFile info = Identifier::identify(voice_path);
		test_check(info.is_valid, "Voice.ogg is valid file", s_pass, s_fail);
		test_check(info.format == FileFormat::OGG,
		           "Voice.ogg identified as FileFormat::OGG",
		           s_pass,
		           s_fail);
		test_check(info.modality == ModalityCategory::AUDIO,
		           "Voice.ogg modality is AUDIO",
		           s_pass,
		           s_fail);
		test_check(Identifier::is_audio(info.format),
		           "Identifier::is_audio returns true for OGG",
		           s_pass,
		           s_fail);
	}

	// 2. Synthetic magic bytes testing
	std::cout << "\n[2] Magic Bytes Inspection\n";
	std::filesystem::path temp_dir = test_core_dir() / "test_temp_identifier";
	std::filesystem::create_directories(temp_dir);

	// Synthetic PDF
	{
		std::filesystem::path p = temp_dir / "sample.pdf";
		std::ofstream out(p, std::ios::binary);
		out << "%PDF-1.7\n1 0 obj\n<<>>\nendobj\ntrailer\n<<>>\n%%EOF";
		out.close();

		IdentifiedFile info = Identifier::identify(p);
		test_check(
		    info.format == FileFormat::PDF, "Magic byte %PDF identified as PDF", s_pass, s_fail);
		test_check(info.modality == ModalityCategory::DOCUMENT,
		           "PDF modality is DOCUMENT",
		           s_pass,
		           s_fail);
		test_check(
		    Identifier::is_document(info.format), "is_document(PDF) is true", s_pass, s_fail);
	}

	// Synthetic PNG
	{
		std::filesystem::path p = temp_dir / "sample.png";
		std::ofstream out(p, std::ios::binary);
		const uint8_t png_sig[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00};
		out.write(reinterpret_cast<const char*>(png_sig), sizeof(png_sig));
		out.close();

		IdentifiedFile info = Identifier::identify(p);
		test_check(info.format == FileFormat::PNG,
		           "Magic byte PNG signature identified as PNG",
		           s_pass,
		           s_fail);
		test_check(
		    info.modality == ModalityCategory::IMAGE, "PNG modality is IMAGE", s_pass, s_fail);
	}

	// Synthetic WAV (RIFF....WAVE)
	{
		std::filesystem::path p = temp_dir / "sample.wav";
		std::ofstream out(p, std::ios::binary);
		const char wav_header[] = "RIFF\x24\x00\x00\x00WAVEfmt ";
		out.write(wav_header, 16);
		out.close();

		IdentifiedFile info = Identifier::identify(p);
		test_check(info.format == FileFormat::WAV,
		           "Magic byte RIFF/WAVE identified as WAV",
		           s_pass,
		           s_fail);
		test_check(
		    info.modality == ModalityCategory::AUDIO, "WAV modality is AUDIO", s_pass, s_fail);
	}

	// Synthetic DOCX (PK\x03\x04 with .docx ext)
	{
		std::filesystem::path p = temp_dir / "sample.docx";
		std::ofstream out(p, std::ios::binary);
		const uint8_t zip_sig[] = {0x50, 0x4B, 0x03, 0x04, 0x14, 0x00};
		out.write(reinterpret_cast<const char*>(zip_sig), sizeof(zip_sig));
		out.close();

		IdentifiedFile info = Identifier::identify(p);
		test_check(info.format == FileFormat::DOCX,
		           "Magic byte PK with .docx ext identified as DOCX",
		           s_pass,
		           s_fail);
		test_check(info.modality == ModalityCategory::DOCUMENT,
		           "DOCX modality is DOCUMENT",
		           s_pass,
		           s_fail);
	}

	// Synthetic MKV / WebM
	{
		std::filesystem::path p = temp_dir / "sample.mkv";
		std::ofstream out(p, std::ios::binary);
		const uint8_t mkv_sig[] = {0x1A, 0x45, 0xDF, 0xA3, 0x93, 0x42};
		out.write(reinterpret_cast<const char*>(mkv_sig), sizeof(mkv_sig));
		out.close();

		IdentifiedFile info = Identifier::identify(p);
		test_check(
		    info.format == FileFormat::MKV, "EBML signature identified as MKV", s_pass, s_fail);
		test_check(
		    info.modality == ModalityCategory::VIDEO, "MKV modality is VIDEO", s_pass, s_fail);
	}

	// Clean up temp test files
	std::error_code ec;
	std::filesystem::remove_all(temp_dir, ec);

	// 3. Invalid & Edge Cases
	std::cout << "\n[3] Boundary & Rejection Resilience\n";
	IdentifiedFile non_existent = Identifier::identify("this_file_does_not_exist_at_all.xyz");
	test_check(!non_existent.is_valid, "Non-existent file marked invalid", s_pass, s_fail);
	test_check(non_existent.format == FileFormat::UNKNOWN,
	           "Non-existent file format is UNKNOWN",
	           s_pass,
	           s_fail);
	test_check(non_existent.modality == ModalityCategory::UNKNOWN,
	           "Non-existent file modality is UNKNOWN",
	           s_pass,
	           s_fail);

	// 4. Deterministic Directory Scanning (non-recursive & recursive modes)
	std::cout << "\n[4] Deterministic Directory Scanning (non-recursive & recursive)\n";
	std::filesystem::path scan_dir = test_core_dir() / "test_temp_identifier_scan";
	std::filesystem::path nested_dir = scan_dir / "nested";
	std::filesystem::create_directories(nested_dir);
	{
		std::ofstream(scan_dir / "top_doc.txt") << "Deterministic corpus document text.\n";
		const uint8_t png_sig[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00};
		std::ofstream(scan_dir / "top_img.png", std::ios::binary)
		    .write(reinterpret_cast<const char*>(png_sig), sizeof(png_sig));
		const uint8_t mkv_sig[] = {0x1A, 0x45, 0xDF, 0xA3, 0x93, 0x42};
		std::ofstream(scan_dir / "top_vid.mkv", std::ios::binary)
		    .write(reinterpret_cast<const char*>(mkv_sig), sizeof(mkv_sig));
		const char wav_hdr[] = "RIFF\x24\x00\x00\x00WAVEfmt ";
		std::ofstream(scan_dir / "top_aud.wav", std::ios::binary).write(wav_hdr, 16);

		std::ofstream(nested_dir / "nested_doc.pdf", std::ios::binary)
		    << "%PDF-1.7\n1 0 obj\n<<>>\nendobj\n%%EOF";
		std::ofstream(nested_dir / "nested_notes.md") << "# Nested Markdown\nBody text.\n";
		std::ofstream(nested_dir / "nested_img.png", std::ios::binary)
		    .write(reinterpret_cast<const char*>(png_sig), sizeof(png_sig));
	}

	auto count_modalities = [](const std::vector<IdentifiedFile>& files,
	                           size_t& docs,
	                           size_t& imgs,
	                           size_t& vids,
	                           size_t& auds)
	{
		docs = imgs = vids = auds = 0;
		for (const auto& f : files)
		{
			if (f.modality == ModalityCategory::DOCUMENT)
				docs++;
			else if (f.modality == ModalityCategory::IMAGE)
				imgs++;
			else if (f.modality == ModalityCategory::VIDEO)
				vids++;
			else if (f.modality == ModalityCategory::AUDIO)
				auds++;
		}
	};

	auto shallow_files = Identifier::identify_directory(scan_dir, false);
	size_t doc_count = 0, img_count = 0, vid_count = 0, aud_count = 0;
	count_modalities(shallow_files, doc_count, img_count, vid_count, aud_count);
	test_check_eq(shallow_files.size(),
	              static_cast<size_t>(4),
	              "Non-recursive identify_directory finds exact 4 top-level files",
	              s_pass,
	              s_fail);
	test_check_eq(
	    doc_count, static_cast<size_t>(1), "Non-recursive document count == 1", s_pass, s_fail);
	test_check_eq(
	    img_count, static_cast<size_t>(1), "Non-recursive image count == 1", s_pass, s_fail);
	test_check_eq(
	    vid_count, static_cast<size_t>(1), "Non-recursive video count == 1", s_pass, s_fail);
	test_check_eq(
	    aud_count, static_cast<size_t>(1), "Non-recursive audio count == 1", s_pass, s_fail);

	auto deep_files = Identifier::identify_directory(scan_dir, true);
	count_modalities(deep_files, doc_count, img_count, vid_count, aud_count);
	test_check_eq(deep_files.size(),
	              static_cast<size_t>(7),
	              "Recursive identify_directory finds exact 7 total files",
	              s_pass,
	              s_fail);
	test_check_eq(
	    doc_count, static_cast<size_t>(3), "Recursive document count == 3", s_pass, s_fail);
	test_check_eq(img_count, static_cast<size_t>(2), "Recursive image count == 2", s_pass, s_fail);
	test_check_eq(vid_count, static_cast<size_t>(1), "Recursive video count == 1", s_pass, s_fail);
	test_check_eq(aud_count, static_cast<size_t>(1), "Recursive audio count == 1", s_pass, s_fail);

	std::filesystem::remove_all(scan_dir, ec);

	std::cout << "=== Identifier Test Suite: " << s_pass << " passed, " << s_fail
	          << " failed ===\n";
	return (s_fail == 0);
}
