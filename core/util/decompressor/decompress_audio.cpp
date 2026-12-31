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

#include "decompressor/decompress_audio.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>

#include "Identifier.hpp"

namespace
{
uint32_t read_audio_u32(const uint8_t* bytes)
{
	uint32_t value = 0;
	std::memcpy(&value, bytes, sizeof(uint32_t));
	return value;
}
uint64_t read_audio_integer(const uint8_t* bytes)
{
	uint64_t value = 0;
	std::memcpy(&value, bytes, sizeof(uint64_t));
	return value;
}
} // namespace

DecodedAudio DecompressAudio::decompress_wav(const std::filesystem::path& file_path)
{
	DecodedAudio audio;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return audio;
	}

	char riff_header[12];
	in.read(riff_header, 12);
	if (in.gcount() < 12 || std::memcmp(riff_header, "RIFF", 4) != 0 ||
	    std::memcmp(riff_header + 8, "WAVE", 4) != 0)
	{
		return audio;
	}

	bool found_fmt = false;
	bool found_data = false;

	while (in)
	{
		char chunk_id[4];
		uint32_t chunk_size = 0;
		in.read(chunk_id, 4);
		in.read(reinterpret_cast<char*>(&chunk_size), 4);
		if (in.gcount() < 4)
		{
			break;
		}

		if (std::memcmp(chunk_id, "fmt ", 4) == 0 && chunk_size >= 16)
		{
			uint16_t audio_format = 0;
			uint16_t num_channels = 0;
			uint32_t sample_rate = 0;
			uint32_t byte_rate = 0;
			uint16_t block_align = 0;
			uint16_t bits_per_sample = 0;

			in.read(reinterpret_cast<char*>(&audio_format), 2);
			in.read(reinterpret_cast<char*>(&num_channels), 2);
			in.read(reinterpret_cast<char*>(&sample_rate), 4);
			in.read(reinterpret_cast<char*>(&byte_rate), 4);
			in.read(reinterpret_cast<char*>(&block_align), 2);
			in.read(reinterpret_cast<char*>(&bits_per_sample), 2);

			// Reject impossible formats instead of labelling arbitrary bytes as PCM
			const bool valid_bits = bits_per_sample == 8 || bits_per_sample == 16 ||
			                        bits_per_sample == 24 || bits_per_sample == 32;
			if (num_channels == 0 || num_channels > 32 || sample_rate == 0 ||
			    sample_rate > 1000000 || !valid_bits)
			{
				return DecodedAudio {};
			}

			audio.channels = num_channels;
			audio.sample_rate = sample_rate;
			audio.bits_per_sample = bits_per_sample;
			found_fmt = true;

			// Skip extra fmt bytes if chunk_size > 16 (chunks are padded to even length)
			const uint32_t remaining_bytes = (chunk_size - 16) + (chunk_size & 1u);
			if (remaining_bytes > 0)
			{
				in.seekg(remaining_bytes, std::ios::cur);
			}
		}
		else if (std::memcmp(chunk_id, "data", 4) == 0)
		{
			if (!found_fmt)
			{
				// PCM without a format description cannot be interpreted
				return DecodedAudio {};
			}
			const size_t max_pcm_alloc = 256 * 1024 * 1024;
			const size_t safe_size = std::min<size_t>(chunk_size, max_pcm_alloc);
			audio.pcm_bytes.resize(safe_size);
			in.read(reinterpret_cast<char*>(audio.pcm_bytes.data()), safe_size);
			audio.pcm_bytes.resize(static_cast<size_t>(in.gcount()));
			found_data = true;
			break;
		}
		else
		{
			// Skip unrecognized chunk (chunks are padded to even length)
			in.seekg(static_cast<std::streamoff>(chunk_size) + (chunk_size & 1u), std::ios::cur);
		}
	}

	audio.compressed_bitstream = false;
	audio.is_valid = (found_fmt && found_data && !audio.pcm_bytes.empty());
	if (audio.is_valid)
	{
		const size_t bytes_per_frame =
		    static_cast<size_t>(audio.channels) * static_cast<size_t>(audio.bits_per_sample / 8);
		if (audio.sample_rate > 0 && bytes_per_frame > 0)
		{
			audio.duration_seconds = static_cast<double>(audio.pcm_bytes.size()) /
			                         static_cast<double>(audio.sample_rate * bytes_per_frame);
		}
	}
	return audio;
}

DecodedAudio DecompressAudio::decompress_ogg(const std::filesystem::path& file_path)
{
	DecodedAudio audio;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return audio;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 28 || std::memcmp(buffer.data(), "OggS", 4) != 0)
	{
		return audio;
	}

	// Parse Ogg pages, Vorbis/Opus identification header, and granule position for exact duration
	size_t pos = 0;
	const size_t len = buffer.size();
	uint64_t max_granule = 0;
	bool is_opus = false;

	while (pos + 27 < len)
	{
		if (std::memcmp(buffer.data() + pos, "OggS", 4) != 0)
		{
			pos++;
			continue;
		}

		uint64_t granule = read_audio_integer(buffer.data() + pos + 6);
		if (granule != UINT64_MAX && granule > max_granule)
		{
			max_granule = granule;
		}

		uint8_t n_segments = buffer[pos + 26];
		if (pos + 27 + n_segments > len)
		{
			break;
		}

		size_t page_data_size = 0;
		for (size_t s = 0; s < n_segments; ++s)
		{
			page_data_size += buffer[pos + 27 + s];
		}

		size_t data_offset = pos + 27 + n_segments;
		if (data_offset + page_data_size > len)
		{
			break;
		}

		bool is_header_packet = false;
		if (page_data_size >= 16 && std::memcmp(buffer.data() + data_offset, "\x01vorbis", 7) == 0)
		{
			audio.channels = buffer[data_offset + 11];
			audio.sample_rate = static_cast<int>(read_audio_u32(buffer.data() + data_offset + 12));
			audio.bits_per_sample = 16;
			is_header_packet = true;
		}
		else if (page_data_size >= 7 &&
		         (std::memcmp(buffer.data() + data_offset, "\x03vorbis", 7) == 0 ||
		          std::memcmp(buffer.data() + data_offset, "\x05vorbis", 7) == 0))
		{
			is_header_packet = true;
		}
		else if (page_data_size >= 19 &&
		         std::memcmp(buffer.data() + data_offset, "OpusHead", 8) == 0)
		{
			audio.channels = buffer[data_offset + 9];
			audio.sample_rate = 48000;
			audio.bits_per_sample = 16;
			is_opus = true;
			is_header_packet = true;
		}
		else if (page_data_size >= 8 &&
		         std::memcmp(buffer.data() + data_offset, "OpusTags", 8) == 0)
		{
			is_header_packet = true;
		}

		if (!is_header_packet && page_data_size > 0)
		{
			audio.pcm_bytes.insert(
			    audio.pcm_bytes.end(),
			    buffer.begin() + static_cast<std::ptrdiff_t>(data_offset),
			    buffer.begin() + static_cast<std::ptrdiff_t>(data_offset + page_data_size));
		}

		pos = data_offset + page_data_size;
	}

	if (audio.sample_rate <= 0)
		audio.sample_rate = 44100;
	if (audio.channels <= 0)
		audio.channels = 2;
	audio.compressed_bitstream = true;
	const double granule_rate = is_opus ? 48000.0 : static_cast<double>(audio.sample_rate);
	if (max_granule > 0 && granule_rate > 0.0)
	{
		audio.duration_seconds = static_cast<double>(max_granule) / granule_rate;
	}
	audio.is_valid = !audio.pcm_bytes.empty();

	return audio;
}

DecodedAudio DecompressAudio::decompress_mp3(const std::filesystem::path& file_path)
{
	DecodedAudio audio;
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return audio;
	}

	std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
	                            std::istreambuf_iterator<char>());
	if (buffer.size() < 10)
	{
		return audio;
	}

	size_t start_pos = 0;

	// Skip ID3v2 header if present
	if (std::memcmp(buffer.data(), "ID3", 3) == 0)
	{
		uint32_t tag_size = ((buffer[6] & 0x7F) << 21) | ((buffer[7] & 0x7F) << 14) |
		                    ((buffer[8] & 0x7F) << 7) | (buffer[9] & 0x7F);
		start_pos = 10 + tag_size;
	}

	if (start_pos >= buffer.size())
	{
		return audio;
	}

	// Scan for first valid MPEG-1/2 Layer III sync frame to extract real sample rate, channels, and bitrate
	static constexpr int mpeg1_layer3_kbps[16] = {
	    0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
	static constexpr int mpeg2_layer3_kbps[16] = {
	    0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
	static constexpr int mpeg1_rates[4] = {44100, 48000, 32000, 0};

	int bitrate_kbps = 128;
	bool found_sync = false;
	for (size_t i = start_pos; i + 4 <= buffer.size(); ++i)
	{
		if (buffer[i] == 0xFF && (buffer[i + 1] & 0xE0) == 0xE0)
		{
			const int version_id = (buffer[i + 1] >> 3) & 0x03;
			const int layer_id = (buffer[i + 1] >> 1) & 0x03;
			const int bitrate_idx = (buffer[i + 2] >> 4) & 0x0F;
			const int rate_idx = (buffer[i + 2] >> 2) & 0x03;
			const int chan_mode = (buffer[i + 3] >> 6) & 0x03;
			if (version_id != 1 && layer_id != 0 && bitrate_idx > 0 && bitrate_idx < 15 &&
			    rate_idx < 3)
			{
				int base_rate = mpeg1_rates[rate_idx];
				if (version_id == 2)
					base_rate /= 2;
				else if (version_id == 0)
					base_rate /= 4;
				audio.sample_rate = base_rate;
				audio.channels = (chan_mode == 3) ? 1 : 2;
				bitrate_kbps = (version_id == 3) ? mpeg1_layer3_kbps[bitrate_idx]
				                                 : mpeg2_layer3_kbps[bitrate_idx];
				start_pos = i;
				found_sync = true;
				break;
			}
		}
	}

	if (!found_sync)
	{
		audio.sample_rate = 44100;
		audio.channels = 2;
	}
	audio.bits_per_sample = 16;
	audio.compressed_bitstream = true;
	audio.pcm_bytes.assign(buffer.begin() + static_cast<std::ptrdiff_t>(start_pos), buffer.end());
	if (bitrate_kbps > 0 && !audio.pcm_bytes.empty())
	{
		audio.duration_seconds = (static_cast<double>(audio.pcm_bytes.size()) * 8.0) /
		                         (static_cast<double>(bitrate_kbps) * 1000.0);
	}
	audio.is_valid = !audio.pcm_bytes.empty();

	return audio;
}

DecodedAudio DecompressAudio::decode_audio(const std::filesystem::path& file_path)
{
	IdentifiedFile info = Identifier::identify(file_path);
	switch (info.format)
	{
		case FileFormat::WAV:
			return decompress_wav(file_path);
		case FileFormat::MP3:
			return decompress_mp3(file_path);
		case FileFormat::OGG:
			return decompress_ogg(file_path);
		default:
			return DecodedAudio {};
	}
}
