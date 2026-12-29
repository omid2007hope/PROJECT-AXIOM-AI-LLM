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

#include "decompressor/decompress_image.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <zlib.h>

#include "Identifier.hpp"

namespace
{
uint16_t read_little_u16(const uint8_t* bytes)
{
	uint16_t value = 0;
	std::memcpy(&value, bytes, sizeof(uint16_t));
	return value;
}
uint32_t read_little_u32(const uint8_t* bytes)
{
	uint32_t value = 0;
	std::memcpy(&value, bytes, sizeof(uint32_t));
	return value;
}
int32_t read_little_i32(const uint8_t* bytes)
{
	int32_t value = 0;
	std::memcpy(&value, bytes, sizeof(int32_t));
	return value;
}
uint8_t paeth_predictor(int left, int above, int upper_left)
{
	int estimate = left + above - upper_left;
	int dist_left = std::abs(estimate - left);
	int dist_above = std::abs(estimate - above);
	int dist_diag = std::abs(estimate - upper_left);
	if (dist_left <= dist_above && dist_left <= dist_diag)
	{
		return static_cast<uint8_t>(left);
	}
	if (dist_above <= dist_diag)
	{
		return static_cast<uint8_t>(above);
	}
	return static_cast<uint8_t>(upper_left);
}
} // namespace

DecodedImage DecompressImage::decompress_bmp(const std::filesystem::path& file_path)
{
	DecodedImage img;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return img;
	}

	uint8_t file_header[14];
	in.read(reinterpret_cast<char*>(file_header), 14);
	if (in.gcount() < 14 || file_header[0] != 'B' || file_header[1] != 'M')
	{
		return img;
	}

	uint32_t pixel_offset = read_little_u32(&file_header[10]);

	uint8_t info_header[40];
	in.read(reinterpret_cast<char*>(info_header), 40);
	if (in.gcount() < 40)
	{
		return img;
	}

	uint32_t dib_size = read_little_u32(&info_header[0]);
	int32_t width = read_little_i32(&info_header[4]);
	int32_t height = read_little_i32(&info_header[8]);
	uint16_t bpp = read_little_u16(&info_header[14]);
	uint32_t compression = read_little_u32(&info_header[16]);

	// Only uncompressed BITMAPINFOHEADER-or-later pixel data is decoded: RLE/bitfield
	// payloads or OS/2 headers would be misread as pixels
	if (dib_size < 40 || compression != 0 || width <= 0 || width > 32768 || height == 0 ||
	    height == INT32_MIN || (bpp != 24 && bpp != 32 && bpp != 8))
	{
		return img;
	}

	bool top_down = (height < 0);
	height = (height < 0) ? -height : height;
	if (height > 32768)
	{
		return img;
	}

	// The pixel array must fit inside the file, otherwise the header is lying about the
	// size and would force a huge allocation
	const size_t row_stride = ((static_cast<size_t>(width) * bpp + 31) / 32) * 4;
	const std::uintmax_t file_size = std::filesystem::file_size(file_path);
	if (pixel_offset < 54 || pixel_offset > file_size ||
	    row_stride * static_cast<size_t>(height) > file_size - pixel_offset)
	{
		return img;
	}

	img.width = width;
	img.height = height;
	img.channels = 3;

	in.seekg(pixel_offset);
	if (!in)
	{
		return img;
	}

	std::vector<uint8_t> row_buffer(row_stride);
	img.pixels.resize(static_cast<size_t>(width) * height * 3);

	for (int y = 0; y < height; ++y)
	{
		in.read(reinterpret_cast<char*>(row_buffer.data()), row_stride);
		if (in.gcount() < static_cast<std::streamsize>(row_stride))
		{
			break;
		}

		int target_y = top_down ? y : (height - 1 - y);
		size_t out_row_start = static_cast<size_t>(target_y) * width * 3;

		if (bpp == 24)
		{
			for (int x = 0; x < width; ++x)
			{
				uint8_t b = row_buffer[x * 3];
				uint8_t g = row_buffer[x * 3 + 1];
				uint8_t r = row_buffer[x * 3 + 2];
				img.pixels[out_row_start + x * 3] = r;
				img.pixels[out_row_start + x * 3 + 1] = g;
				img.pixels[out_row_start + x * 3 + 2] = b;
			}
		}
		else if (bpp == 32)
		{
			for (int x = 0; x < width; ++x)
			{
				uint8_t b = row_buffer[x * 4];
				uint8_t g = row_buffer[x * 4 + 1];
				uint8_t r = row_buffer[x * 4 + 2];
				img.pixels[out_row_start + x * 3] = r;
				img.pixels[out_row_start + x * 3 + 1] = g;
				img.pixels[out_row_start + x * 3 + 2] = b;
			}
		}
		else if (bpp == 8)
		{
			for (int x = 0; x < width; ++x)
			{
				uint8_t gray = row_buffer[x];
				img.pixels[out_row_start + x * 3] = gray;
				img.pixels[out_row_start + x * 3 + 1] = gray;
				img.pixels[out_row_start + x * 3 + 2] = gray;
			}
		}
	}

	img.is_valid = true;
	return img;
}

DecodedImage DecompressImage::decompress_jpeg(const std::filesystem::path& file_path)
{
	DecodedImage img;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return img;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 4 || buffer[0] != 0xFF || buffer[1] != 0xD8)
	{
		return img;
	}

	img.channels = 3;

	// Parse JPEG markers to find SOF0/SOF2 (Start Of Frame) for exact resolution
	size_t pos = 2;
	const size_t len = buffer.size();

	while (pos + 4 < len)
	{
		if (buffer[pos] != 0xFF)
		{
			pos++;
			continue;
		}

		uint8_t marker = buffer[pos + 1];
		pos += 2;

		// Skip fill bytes and standalone markers without length payload
		if (marker == 0xFF || marker == 0x00 || marker == 0x01 ||
		    (marker >= 0xD0 && marker <= 0xD8))
		{
			continue;
		}

		// End of Image
		if (marker == 0xD9)
		{
			break;
		}

		// SOF0 (Baseline) or SOF2 (Progressive)
		if (marker == 0xC0 || marker == 0xC2)
		{
			if (pos + 6 < len)
			{
				pos += 2; // skip length
				pos += 1; // skip precision
				img.height = (buffer[pos] << 8) | buffer[pos + 1];
				img.width = (buffer[pos + 2] << 8) | buffer[pos + 3];
				break;
			}
		}

		// Variable length marker
		if (pos + 2 <= len)
		{
			uint16_t block_len = (buffer[pos] << 8) | buffer[pos + 1];
			if (block_len < 2)
			{
				break;
			}
			pos += block_len;
		}
		else
		{
			break;
		}
	}

	// A JPEG without a Start-Of-Frame marker has no image dimensions and is not decodable
	if (img.width <= 0 || img.height <= 0)
	{
		return DecodedImage {};
	}

	// Store raw image scan data (compressed bitstream flagged explicitly)
	img.compressed_bitstream = true;
	img.pixels = std::move(buffer);
	img.is_valid = true;
	return img;
}

DecodedImage DecompressImage::decompress_png(const std::filesystem::path& file_path)
{
	DecodedImage img;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return img;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 33)
	{
		return img;
	}

	// Verify PNG signature
	const uint8_t png_sig[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
	if (std::memcmp(buffer.data(), png_sig, 8) != 0)
	{
		return img;
	}

	// Parse IHDR chunk (always at offset 8): a valid PNG starts with a 13-byte IHDR
	const uint32_t ihdr_length = (static_cast<uint32_t>(buffer[8]) << 24) | (buffer[9] << 16) |
	                             (buffer[10] << 8) | buffer[11];
	if (ihdr_length != 13 || buffer[12] != 'I' || buffer[13] != 'H' || buffer[14] != 'D' ||
	    buffer[15] != 'R')
	{
		return img;
	}
	const uint32_t png_width = (static_cast<uint32_t>(buffer[16]) << 24) | (buffer[17] << 16) |
	                           (buffer[18] << 8) | buffer[19];
	const uint32_t png_height = (static_cast<uint32_t>(buffer[20]) << 24) | (buffer[21] << 16) |
	                            (buffer[22] << 8) | buffer[23];
	const uint8_t bit_depth = buffer[24];
	const uint8_t color_type = buffer[25];
	const uint8_t interlace_method = buffer[28];
	if (png_width == 0 || png_height == 0 || png_width > 32768u || png_height > 32768u)
	{
		return img;
	}
	img.width = static_cast<int>(png_width);
	img.height = static_cast<int>(png_height);
	img.channels = 3;

	// Concatenate IDAT compressed stream chunks and inflate into raw scanlines when non-interlaced 8-bit
	std::vector<uint8_t> idat_stream;
	size_t chunk_pos = 8;
	while (chunk_pos + 12 <= buffer.size())
	{
		const uint32_t chunk_len = (static_cast<uint32_t>(buffer[chunk_pos]) << 24) |
		                           (static_cast<uint32_t>(buffer[chunk_pos + 1]) << 16) |
		                           (static_cast<uint32_t>(buffer[chunk_pos + 2]) << 8) |
		                           buffer[chunk_pos + 3];
		if (chunk_len > buffer.size() - chunk_pos - 12)
		{
			break;
		}
		const uint8_t* type_ptr = buffer.data() + chunk_pos + 4;
		if (std::memcmp(type_ptr, "IDAT", 4) == 0 && chunk_len > 0)
		{
			idat_stream.insert(
			    idat_stream.end(),
			    buffer.begin() + static_cast<std::ptrdiff_t>(chunk_pos + 8),
			    buffer.begin() + static_cast<std::ptrdiff_t>(chunk_pos + 8 + chunk_len));
		}
		else if (std::memcmp(type_ptr, "IEND", 4) == 0)
		{
			break;
		}
		chunk_pos += 12 + static_cast<size_t>(chunk_len);
	}

	int sample_channels = 0;
	if (bit_depth == 8 && interlace_method == 0)
	{
		if (color_type == 0)
			sample_channels = 1;
		else if (color_type == 2)
			sample_channels = 3;
		else if (color_type == 4)
			sample_channels = 2;
		else if (color_type == 6)
			sample_channels = 4;
	}

	if (sample_channels > 0 && !idat_stream.empty())
	{
		const size_t row_bytes = static_cast<size_t>(png_width) * sample_channels;
		const size_t expected_inflated = (row_bytes + 1) * static_cast<size_t>(png_height);
		if (expected_inflated <= 256ULL * 1024ULL * 1024ULL)
		{
			std::vector<uint8_t> raw_scanlines(expected_inflated);
			uLongf dest_len = static_cast<uLongf>(expected_inflated);
			if (uncompress(raw_scanlines.data(),
			               &dest_len,
			               idat_stream.data(),
			               static_cast<uLong>(idat_stream.size())) == Z_OK &&
			    dest_len == expected_inflated)
			{
				std::vector<uint8_t> prev_row(row_bytes, 0);
				std::vector<uint8_t> curr_row(row_bytes, 0);
				img.pixels.resize(static_cast<size_t>(png_width) * png_height * 3);

				for (uint32_t y = 0; y < png_height; ++y)
				{
					const uint8_t* src = raw_scanlines.data() + y * (row_bytes + 1);
					const uint8_t filter = src[0];
					const uint8_t* filtered = src + 1;

					for (size_t x = 0; x < row_bytes; ++x)
					{
						const int left = (x >= static_cast<size_t>(sample_channels))
						                     ? curr_row[x - sample_channels]
						                     : 0;
						const int above = prev_row[x];
						const int upper_left = (x >= static_cast<size_t>(sample_channels))
						                           ? prev_row[x - sample_channels]
						                           : 0;
						uint8_t recon = filtered[x];
						if (filter == 1)
						{
							recon = static_cast<uint8_t>(recon + left);
						}
						else if (filter == 2)
						{
							recon = static_cast<uint8_t>(recon + above);
						}
						else if (filter == 3)
						{
							recon = static_cast<uint8_t>(recon + ((left + above) >> 1));
						}
						else if (filter == 4)
						{
							recon = static_cast<uint8_t>(recon +
							                             paeth_predictor(left, above, upper_left));
						}
						curr_row[x] = recon;
					}

					uint8_t* dst = img.pixels.data() + static_cast<size_t>(y) * png_width * 3;
					for (uint32_t px = 0; px < png_width; ++px)
					{
						if (sample_channels == 1 || sample_channels == 2)
						{
							uint8_t gray = curr_row[px * sample_channels];
							dst[px * 3 + 0] = gray;
							dst[px * 3 + 1] = gray;
							dst[px * 3 + 2] = gray;
						}
						else
						{
							dst[px * 3 + 0] = curr_row[px * sample_channels + 0];
							dst[px * 3 + 1] = curr_row[px * sample_channels + 1];
							dst[px * 3 + 2] = curr_row[px * sample_channels + 2];
						}
					}
					prev_row.swap(curr_row);
				}

				img.compressed_bitstream = false;
				img.is_valid = true;
				return img;
			}
		}
	}

	img.compressed_bitstream = true;
	img.pixels = std::move(buffer);
	img.is_valid = true;
	return img;
}

DecodedImage DecompressImage::decompress_webp(const std::filesystem::path& file_path)
{
	DecodedImage img;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return img;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 30 || std::memcmp(buffer.data(), "RIFF", 4) != 0 ||
	    std::memcmp(buffer.data() + 8, "WEBP", 4) != 0)
	{
		return img;
	}

	if (std::memcmp(buffer.data() + 12, "VP8 ", 4) == 0 && buffer.size() >= 30)
	{
		if (buffer[23] == 0x9D && buffer[24] == 0x01 && buffer[25] == 0x2A)
		{
			img.width = read_little_u16(buffer.data() + 26) & 0x3FFFu;
			img.height = read_little_u16(buffer.data() + 28) & 0x3FFFu;
		}
	}
	else if (std::memcmp(buffer.data() + 12, "VP8L", 4) == 0 && buffer.size() >= 25)
	{
		if (buffer[20] == 0x2F)
		{
			uint32_t packed = read_little_u32(buffer.data() + 21);
			img.width = static_cast<int>((packed & 0x3FFFu) + 1u);
			img.height = static_cast<int>(((packed >> 14) & 0x3FFFu) + 1u);
		}
	}
	else if (std::memcmp(buffer.data() + 12, "VP8X", 4) == 0 && buffer.size() >= 30)
	{
		uint32_t w_minus_1 = static_cast<uint32_t>(buffer[24]) |
		                     (static_cast<uint32_t>(buffer[25]) << 8) |
		                     (static_cast<uint32_t>(buffer[26]) << 16);
		uint32_t h_minus_1 = static_cast<uint32_t>(buffer[27]) |
		                     (static_cast<uint32_t>(buffer[28]) << 8) |
		                     (static_cast<uint32_t>(buffer[29]) << 16);
		img.width = static_cast<int>(w_minus_1 + 1u);
		img.height = static_cast<int>(h_minus_1 + 1u);
	}

	if (img.width <= 0 || img.height <= 0)
	{
		return DecodedImage {};
	}

	img.channels = 3;
	img.compressed_bitstream = true;
	img.pixels = std::move(buffer);
	img.is_valid = true;
	return img;
}

DecodedImage DecompressImage::decode_image(const std::filesystem::path& file_path)
{
	IdentifiedFile info = Identifier::identify(file_path);
	switch (info.format)
	{
		case FileFormat::BMP:
			return decompress_bmp(file_path);
		case FileFormat::PNG:
			return decompress_png(file_path);
		case FileFormat::WEBP:
			return decompress_webp(file_path);
		case FileFormat::JPEG:
			return decompress_jpeg(file_path);
		default:
			return DecodedImage {};
	}
}
