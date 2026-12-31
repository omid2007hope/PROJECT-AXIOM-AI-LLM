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

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>

#include "../include/ai.hpp"
#include "../include/decompressor/decompress_audio.hpp"
#include "../include/decompressor/decompress_document.hpp"
#include "../include/Identifier.hpp"
#include "../include/parser.hpp"

namespace
{

struct EngineSession
{
	std::unique_ptr<AI> model;
	Parser parser {true, "database/embedded_data.bin", {}};
	Input vocabulary_state {};
	Elements weight_elements {};
	bool trained_checkpoint = false;
	std::mutex session_mutex;
};

std::mutex engine_mutex;
std::unique_ptr<EngineSession> default_session;

size_t clamp_utf8_boundary(const std::string& text, size_t max_bytes)
{
	if (text.size() <= max_bytes)
	{
		return text.size();
	}
	size_t cut = max_bytes;
	while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0u) == 0x80u)
	{
		--cut;
	}
	if (cut < max_bytes)
	{
		const unsigned char lead = static_cast<unsigned char>(text[cut]);
		size_t sequence_length = 1;
		if ((lead & 0xE0u) == 0xC0u)
		{
			sequence_length = 2;
		}
		else if ((lead & 0xF0u) == 0xE0u)
		{
			sequence_length = 3;
		}
		else if ((lead & 0xF8u) == 0xF0u)
		{
			sequence_length = 4;
		}
		if (cut + sequence_length <= max_bytes)
		{
			cut += sequence_length;
		}
	}
	return cut;
}

std::filesystem::path utf8_to_path(const char* utf8_path)
{
	if (!utf8_path || utf8_path[0] == '\0')
	{
		return {};
	}
	return std::filesystem::path(reinterpret_cast<const char8_t*>(utf8_path));
}

int extract_document_content(const char* filepath, std::string& output)
{
	const std::filesystem::path file_path = utf8_to_path(filepath);
	if (file_path.empty())
	{
		return -1;
	}
	IdentifiedFile info = Identifier::identify(file_path);
	if (!info.is_valid ||
	    (!Identifier::is_document(info.format) && !Identifier::is_audio(info.format)))
	{
		return -2;
	}

	if (Identifier::is_document(info.format))
	{
		output = DecompressDocument::extract_text(file_path);
	}
	else if (Identifier::is_audio(info.format))
	{
		DecodedAudio audio = DecompressAudio::decode_audio(file_path);
		if (audio.is_valid)
		{
			std::ostringstream stream;
			double duration_seconds = audio.duration_seconds;
			if (duration_seconds <= 0.0 && !audio.compressed_bitstream)
			{
				const int sample_bytes =
				    (audio.bits_per_sample > 0 ? audio.bits_per_sample / 8 : 2) *
				    (audio.channels > 0 ? audio.channels : 1);
				if (audio.sample_rate > 0 && sample_bytes > 0)
				{
					duration_seconds = static_cast<double>(audio.pcm_bytes.size()) /
					                   static_cast<double>(audio.sample_rate * sample_bytes);
				}
			}
			const char* payload_label =
			    audio.compressed_bitstream ? " | Bitstream Payload: " : " | PCM Payload: ";
			stream << "[AXIOM AUDIO FORENSICS] Format: "
			       << Identifier::format_to_string(info.format)
			       << " | Sample Rate: " << audio.sample_rate << " Hz"
			       << " | Channels: " << audio.channels << " | Bit Depth: " << audio.bits_per_sample
			       << "-bit" << payload_label << audio.pcm_bytes.size() << " bytes"
			       << " | Duration: " << duration_seconds << "s";
			output = stream.str();
		}
	}
	return 0;
}

bool load_session_checkpoint(EngineSession& session, const char* model_path, const char* vocab_path)
{
	std::lock_guard<std::mutex> lock(session.session_mutex);

	const std::filesystem::path model_file = utf8_to_path(model_path);
	const std::filesystem::path vocab_file = utf8_to_path(vocab_path);

	bool is_trained_format = false;
	bool is_v2_format = false;
	if (!model_file.empty())
	{
		std::ifstream probe(model_file, std::ios::binary);
		char header_bytes[8] = {};
		if (probe.read(header_bytes, sizeof(header_bytes)))
		{
			is_v2_format = (std::memcmp(header_bytes, "AXIOM_V2", 8) == 0);
			is_trained_format = (is_v2_format || std::memcmp(header_bytes, "AXIOM_V1", 8) == 0);
		}
		else
		{
			return false;
		}
	}

	if (is_v2_format && vocab_file.empty())
	{
		return false;
	}

	if (is_trained_format)
	{
		const size_t input_dimension = config::context_window_size * config::token_dim;
		const size_t output_dimension = config::token_dim;
		Elements staged_elements {};
		auto staged_model = std::make_unique<AI>(input_dimension,
		                                         output_dimension,
		                                         config::weight_min,
		                                         config::weight_max,
		                                         staged_elements,
		                                         false,
		                                         false);
		Input staged_vocabulary {};
		if (!vocab_file.empty())
		{
			if (!session.parser.load_vocabulary(vocab_file, staged_vocabulary))
			{
				return false;
			}
		}
		const uint64_t expected_checksum = compute_vocabulary_checksum(staged_vocabulary);
		if (!staged_model->load_weights(model_path, expected_checksum, true /* inference_only */))
		{
			return false;
		}
		const size_t active_bound =
		    compute_active_vocabulary(staged_vocabulary, staged_model->vocab_size);
		if (active_bound > 0)
		{
			staged_model->active_vocab_size = active_bound;
		}
		session.model = std::move(staged_model);
		session.vocabulary_state = std::move(staged_vocabulary);
		session.weight_elements = staged_elements;
		session.trained_checkpoint = true;
		return true;
	}

	return false;
}

int generate_session_text(EngineSession& session,
                          const char* prompt,
                          char* out_buffer,
                          int max_buffer_len,
                          int max_new_tokens,
                          float temperature)
{
	if (!prompt || !out_buffer || max_buffer_len <= 0)
	{
		return 0;
	}
	if (max_new_tokens <= 0)
	{
		out_buffer[0] = '\0';
		return 0;
	}

	std::lock_guard<std::mutex> lock(session.session_mutex);
	if (!session.model)
	{
		out_buffer[0] = '\0';
		return 0;
	}

	std::string result;
	bool succeeded = false;
	if (session.trained_checkpoint)
	{
		SamplingConfig sampling {temperature, config::default_top_k, config::default_top_p, 0ULL};
		bool first_piece = true;
		succeeded = session.model->generate(
		    prompt,
		    session.parser,
		    session.vocabulary_state,
		    static_cast<size_t>(max_new_tokens),
		    sampling,
		    [&](const std::string& token_text)
		    {
			    if (!first_piece && !session.vocabulary_state.byte_pair_enabled)
			    {
				    result += ' ';
			    }
			    result += token_text;
			    first_piece = false;
		    });
	}
	if (!succeeded)
	{
		out_buffer[0] = '\0';
		return 0;
	}

	const size_t copy_bytes = clamp_utf8_boundary(result, static_cast<size_t>(max_buffer_len - 1));
	std::memcpy(out_buffer, result.data(), copy_bytes);
	out_buffer[copy_bytes] = '\0';
	return static_cast<int>(copy_bytes);
}

} // namespace

extern "C"
{
	__declspec(dllexport) int axiom_required_size(const char* filepath)
	{
		try
		{
			std::string extracted;
			const int status = extract_document_content(filepath, extracted);
			if (status < 0)
			{
				return status;
			}
			if (extracted.size() > static_cast<size_t>(std::numeric_limits<int>::max() - 1))
			{
				return std::numeric_limits<int>::max() - 1;
			}
			return static_cast<int>(extracted.size());
		}
		catch (...)
		{
			return -3;
		}
	}

	__declspec(dllexport) int axiom_extract_document(const char* filepath,
	                                                 char* out_buffer,
	                                                 int out_buffer_capacity)
	{
		try
		{
			if (!filepath)
			{
				return -1;
			}
			if (!out_buffer && out_buffer_capacity == 0)
			{
				return axiom_required_size(filepath);
			}
			if (!out_buffer || out_buffer_capacity <= 1)
			{
				return -1;
			}

			std::string extracted;
			const int status = extract_document_content(filepath, extracted);
			if (status < 0)
			{
				return status;
			}
			if (extracted.empty())
			{
				out_buffer[0] = '\0';
				return 0;
			}

			const size_t copy_bytes =
			    clamp_utf8_boundary(extracted, static_cast<size_t>(out_buffer_capacity - 1));
			std::memcpy(out_buffer, extracted.data(), copy_bytes);
			out_buffer[copy_bytes] = '\0';
			return static_cast<int>(copy_bytes);
		}
		catch (...)
		{
			if (out_buffer && out_buffer_capacity > 0)
			{
				out_buffer[0] = '\0';
			}
			return -3;
		}
	}

	__declspec(dllexport) void* axiom_create_engine()
	{
		try
		{
			return new EngineSession();
		}
		catch (...)
		{
			return nullptr;
		}
	}

	__declspec(dllexport) void axiom_destroy_engine(void* engine_handle)
	{
		try
		{
			delete static_cast<EngineSession*>(engine_handle);
		}
		catch (...)
		{
		}
	}

	__declspec(dllexport) bool axiom_load_engine(void* engine_handle,
	                                             const char* model_path,
	                                             const char* vocab_path)
	{
		try
		{
			if (!engine_handle)
			{
				return false;
			}
			return load_session_checkpoint(
			    *static_cast<EngineSession*>(engine_handle), model_path, vocab_path);
		}
		catch (...)
		{
			return false;
		}
	}

	__declspec(dllexport) int axiom_generate_engine(void* engine_handle,
	                                                const char* prompt,
	                                                char* out_buffer,
	                                                int max_buffer_len,
	                                                int max_new_tokens,
	                                                float temperature)
	{
		try
		{
			if (!engine_handle)
			{
				if (out_buffer && max_buffer_len > 0)
				{
					out_buffer[0] = '\0';
				}
				return 0;
			}
			return generate_session_text(*static_cast<EngineSession*>(engine_handle),
			                             prompt,
			                             out_buffer,
			                             max_buffer_len,
			                             max_new_tokens,
			                             temperature);
		}
		catch (...)
		{
			if (out_buffer && max_buffer_len > 0)
			{
				out_buffer[0] = '\0';
			}
			return -1;
		}
	}

	__declspec(dllexport) bool axiom_load_model(const char* model_path, const char* vocab_path)
	{
		try
		{
			std::lock_guard<std::mutex> lock(engine_mutex);
			if (!default_session)
			{
				default_session = std::make_unique<EngineSession>();
			}
			return load_session_checkpoint(*default_session, model_path, vocab_path);
		}
		catch (...)
		{
			return false;
		}
	}

	__declspec(dllexport) int axiom_generate_text(const char* prompt,
	                                              char* out_buffer,
	                                              int max_buffer_len,
	                                              int max_new_tokens,
	                                              float temperature)
	{
		try
		{
			std::lock_guard<std::mutex> lock(engine_mutex);
			if (!default_session)
			{
				if (out_buffer && max_buffer_len > 0)
				{
					out_buffer[0] = '\0';
				}
				return 0;
			}
			return generate_session_text(
			    *default_session, prompt, out_buffer, max_buffer_len, max_new_tokens, temperature);
		}
		catch (...)
		{
			if (out_buffer && max_buffer_len > 0)
			{
				out_buffer[0] = '\0';
			}
			return -1;
		}
	}

	__declspec(dllexport) void axiom_free_model()
	{
		try
		{
			std::lock_guard<std::mutex> lock(engine_mutex);
			default_session.reset();
		}
		catch (...)
		{
		}
	}
}
