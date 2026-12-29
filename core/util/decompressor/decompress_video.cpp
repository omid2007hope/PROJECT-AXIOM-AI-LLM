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

#include "decompressor/decompress_video.hpp"

#include <cstring>
#include <fstream>
#include <iostream>

#include "Identifier.hpp"

DecodedVideo DecompressVideo::decompress_mp4(const std::filesystem::path& file_path)
{
	DecodedVideo video;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return video;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 16)
	{
		return video;
	}

	size_t pos = 0;
	const size_t len = buffer.size();

	// Parse ISO Base Media File Format (MP4 atoms / boxes)
	while (pos + 8 <= len)
	{
		uint32_t box_size = (buffer[pos] << 24) | (buffer[pos + 1] << 16) | (buffer[pos + 2] << 8) |
		                    buffer[pos + 3];
		char box_type[5] = {0};
		std::memcpy(box_type, buffer.data() + pos + 4, 4);

		if (box_size == 0)
		{
			box_size = static_cast<uint32_t>(len - pos);
		}
		else if (box_size == 1 && pos + 16 <= len)
		{
			// Extended 64-bit size
			uint64_t large_size = 0;
			for (int b = 0; b < 8; ++b)
			{
				large_size = (large_size << 8) | buffer[pos + 8 + b];
			}
			box_size = static_cast<uint32_t>(std::min<uint64_t>(large_size, len - pos));
		}

		if (box_size < 8)
		{
			break;
		}
		if (pos + box_size > len)
		{
			box_size = static_cast<uint32_t>(len - pos);
		}

		// Locate Track Header Box ('tkhd') inside 'moov' for width and height
		if (std::memcmp(box_type, "moov", 4) == 0)
		{
			size_t sub = pos + 8;
			size_t moov_end = pos + box_size;
			while (sub + 8 <= moov_end)
			{
				uint32_t sub_size = (buffer[sub] << 24) | (buffer[sub + 1] << 16) |
				                    (buffer[sub + 2] << 8) | buffer[sub + 3];
				if (sub_size < 8 || sub + sub_size > moov_end)
					break;

				if (std::memcmp(buffer.data() + sub + 4, "trak", 4) == 0)
				{
					// Inside trak, search for tkhd
					size_t trak_sub = sub + 8;
					size_t trak_end = sub + sub_size;
					while (trak_sub + 8 <= trak_end)
					{
						uint32_t t_size = (buffer[trak_sub] << 24) | (buffer[trak_sub + 1] << 16) |
						                  (buffer[trak_sub + 2] << 8) | buffer[trak_sub + 3];
						if (t_size < 8 || trak_sub + t_size > trak_end)
							break;

						if (std::memcmp(buffer.data() + trak_sub + 4, "tkhd", 4) == 0 &&
						    video.width == 0)
						{
							// width/height are 16.16 fixed-point values at the end of
							// tkhd: version 0 places them at box offsets 84/88, version 1
							// (64-bit times) at 96/100. Audio tracks store 0 and are skipped.
							const size_t width_offset = (buffer[trak_sub + 8] == 1) ? 96 : 84;
							if (t_size >= width_offset + 8 && trak_sub + width_offset + 8 <= len)
							{
								uint32_t fixed_width = (buffer[trak_sub + width_offset] << 8) |
								                       buffer[trak_sub + width_offset + 1];
								uint32_t fixed_height = (buffer[trak_sub + width_offset + 4] << 8) |
								                        buffer[trak_sub + width_offset + 5];
								if (fixed_width > 0 && fixed_height > 0)
								{
									video.width = static_cast<int>(fixed_width);
									video.height = static_cast<int>(fixed_height);
								}
							}
						}
						trak_sub += t_size;
					}
				}
				sub += sub_size;
			}
		}

		// Locate Media Data Box ('mdat') containing sequential video frames
		if (std::memcmp(box_type, "mdat", 4) == 0 && box_size > 8)
		{
			size_t mdat_payload_size = box_size - 8;
			video.raw_frames.insert(video.raw_frames.end(),
			                        buffer.begin() + pos + 8,
			                        buffer.begin() + pos + 8 + mdat_payload_size);
		}

		pos += box_size;
	}

	if (video.width == 0)
		video.width = 1920;
	if (video.height == 0)
		video.height = 1080;
	video.fps = 30.0;
	video.compressed_bitstream = true;
	video.frame_count = video.raw_frames.empty() ? 0 : 1;

	video.is_valid = !video.raw_frames.empty();
	return video;
}

DecodedVideo DecompressVideo::decompress_mkv(const std::filesystem::path& file_path)
{
	DecodedVideo video;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return video;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 16 || buffer[0] != 0x1A || buffer[1] != 0x45 || buffer[2] != 0xDF ||
	    buffer[3] != 0xA3)
	{
		return video;
	}

	video.width = 1920;
	video.height = 1080;
	video.fps = 30.0;
	video.compressed_bitstream = true;
	video.raw_frames = std::move(buffer);
	video.frame_count = 1;
	video.is_valid = !video.raw_frames.empty();

	return video;
}

DecodedVideo DecompressVideo::decode_video(const std::filesystem::path& file_path)
{
	IdentifiedFile info = Identifier::identify(file_path);
	switch (info.format)
	{
		case FileFormat::MKV:
		case FileFormat::WEBM:
			return decompress_mkv(file_path);
		case FileFormat::MP4:
			return decompress_mp4(file_path);
		default:
			return DecodedVideo {};
	}
}
