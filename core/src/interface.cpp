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
#include <cmath>
#include <iostream>
#include <mutex>
#include <random>
#include <string>

#include "../include/ai.hpp"
#include "../include/parser.hpp"
#include "../src/CUDA/transfer.cuh"

namespace
{

constexpr const char* replacement_sequence = "\xEF\xBF\xBD";

size_t expected_utf8_length(unsigned char lead_byte)
{
	if (lead_byte <= 0x7FU)
	{
		return 1U;
	}
	if (lead_byte >= 0xC2U && lead_byte <= 0xDFU)
	{
		return 2U;
	}
	if (lead_byte >= 0xE0U && lead_byte <= 0xEFU)
	{
		return 3U;
	}
	if (lead_byte >= 0xF0U && lead_byte <= 0xF4U)
	{
		return 4U;
	}
	return 0U;
}

bool valid_utf8_continuation(unsigned char first_byte, unsigned char current_byte, size_t offset)
{
	if (offset == 1U)
	{
		if (first_byte == 0xE0U)
		{
			return current_byte >= 0xA0U && current_byte <= 0xBFU;
		}
		if (first_byte == 0xEDU)
		{
			return current_byte >= 0x80U && current_byte <= 0x9FU;
		}
		if (first_byte == 0xF0U)
		{
			return current_byte >= 0x90U && current_byte <= 0xBFU;
		}
		if (first_byte == 0xF4U)
		{
			return current_byte >= 0x80U && current_byte <= 0x8FU;
		}
	}
	return current_byte >= 0x80U && current_byte <= 0xBFU;
}

class Utf8StreamDecoder
{
public:
	std::string decode_chunk(const std::string& bytes)
	{
		std::string output;
		output.reserve(bytes.size() + pending_bytes_.size());

		for (size_t index = 0; index < bytes.size();)
		{
			const unsigned char current_byte = static_cast<unsigned char>(bytes[index]);
			if (pending_bytes_.empty())
			{
				const size_t sequence_length = expected_utf8_length(current_byte);
				if (sequence_length == 1U)
				{
					output.push_back(static_cast<char>(current_byte));
				}
				else if (sequence_length > 1U)
				{
					pending_bytes_.push_back(static_cast<char>(current_byte));
					expected_length_ = sequence_length;
				}
				else
				{
					output.append(replacement_sequence);
				}
				++index;
				continue;
			}

			const unsigned char first_byte = static_cast<unsigned char>(pending_bytes_[0]);
			if (valid_utf8_continuation(first_byte, current_byte, pending_bytes_.size()))
			{
				pending_bytes_.push_back(static_cast<char>(current_byte));
				if (pending_bytes_.size() == expected_length_)
				{
					output.append(pending_bytes_);
					pending_bytes_.clear();
					expected_length_ = 0U;
				}
				++index;
			}
			else
			{
				output.append(replacement_sequence);
				pending_bytes_.clear();
				expected_length_ = 0U;
			}
		}

		return output;
	}

	std::string flush_pending()
	{
		if (pending_bytes_.empty())
		{
			return {};
		}
		pending_bytes_.clear();
		expected_length_ = 0U;
		return replacement_sequence;
	}

private:
	std::string pending_bytes_;
	size_t expected_length_ = 0U;
};

} // namespace

bool AI::predict(const std::vector<std::bfloat16_t>& context_window,
                 std::vector<float>& output_prediction)
{
	if (context_window.size() != input_elements_x_total_)
	{
		std::cerr << "[AI Brain] Input context dimension (" << context_window.size()
		          << ") does not match model in_dim (" << input_elements_x_total_ << ").\n";
		return false;
	}

	synchronize_stream(&gpu_portion, 0);

	std::vector<std::bfloat16_t> dummy_target(target_elements_y_total_,
	                                          static_cast<std::bfloat16_t>(0.0f));

	if (!upload_to_gpu(context_window.data(),
	                   context_window.size(),
	                   dummy_target.data(),
	                   dummy_target.size(),
	                   &gpu_portion,
	                   0))
	{
		std::cerr << "[AI Brain] Failed to upload context vector to GPU for prediction.\n";
		return false;
	}

	gpu_embeddings.active_vocab_size = active_vocab_size;
	const GpuEmbeddings* embeddings_pointer =
	    (gpu_embeddings.d_table != nullptr) ? &gpu_embeddings : nullptr;
	if (!forward_pass_with_embeddings(&gpu_portion,
	                                  embeddings_pointer,
	                                  &gpu_weights,
	                                  &gpu_activations,
	                                  input_elements_x_total_,
	                                  target_elements_y_total_,
	                                  0))
	{
		std::cerr << "[AI Brain] Forward pass failed during prediction.\n";
		return false;
	}

	synchronize_stream(&gpu_portion, 0);

	return read_prediction(output_prediction);
}

bool AI::predict_tokens(const std::vector<uint32_t>& context_ids,
                        std::vector<float>& output_prediction)
{
	const size_t context_token_count = input_elements_x_total_ / embedding_dim;
	if (context_ids.size() != context_token_count)
	{
		std::cerr << "[AI Brain] Context token count (" << context_ids.size()
		          << ") does not match model window (" << context_token_count << ").\n";
		return false;
	}
	if (gpu_embeddings.d_table == nullptr)
	{
		std::cerr << "[AI Brain] GPU embedding table is not allocated.\n";
		return false;
	}

	synchronize_stream(&gpu_portion, 0);

	std::vector<std::bfloat16_t> dummy_target(target_elements_y_total_,
	                                          static_cast<std::bfloat16_t>(0.0f));

	// Same path as training: IDs cross PCIe, the GPU gathers the trained embeddings
	if (!upload_tokens_to_gpu(context_ids.data(),
	                          context_ids.size(),
	                          dummy_target.data(),
	                          dummy_target.size(),
	                          &gpu_portion,
	                          0))
	{
		std::cerr << "[AI Brain] Failed to upload token IDs to GPU for prediction.\n";
		return false;
	}

	gpu_embeddings.active_vocab_size = active_vocab_size;
	if (enable_transformer && !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr)
	{
		if (gpu_portion.d_context_window[0] == nullptr ||
		    gpu_portion.context_elements != input_elements_x_total_)
		{
			if (gpu_portion.d_context_window[0])
			{
				free_vram(gpu_portion.d_context_window[0], gpu_portion.stream[0]);
			}
			gpu_portion.d_context_window[0] = allocate_vram(
			    input_elements_x_total_ * sizeof(std::bfloat16_t), gpu_portion.stream[0]);
			if (!gpu_portion.d_context_window[0])
			{
				std::cerr << "[AI Brain] Failed to allocate context window buffer in VRAM.\n";
				return false;
			}
			gpu_portion.context_elements = input_elements_x_total_;
		}

		const TransformerLayout layout = resolve_transformer_layout();
		const size_t model_dim = layout.model_dimension;
		const size_t sequence_length = context_ids.size();
		const size_t heads = layout.head_count;
		const size_t feedforward_dimension = layout.feedforward_dimension;

		for (size_t l = 0; l < layer_weights.size(); ++l)
		{
			if (layer_weights[l].d_query_weights == nullptr ||
			    layer_weights[l].transformer_dim != model_dim ||
			    layer_weights[l].transformer_ffn != feedforward_dimension)
			{
				std::cerr << "[AI Brain] Transformer dimension mismatch at layer " << l
				          << " during prediction.\n";
				return false;
			}
		}

		launch_gather_embeddings_batched(static_cast<const uint32_t*>(gpu_portion.d_token_ids[0]),
		                                 gpu_embeddings.d_table,
		                                 gpu_portion.d_context_window[0],
		                                 static_cast<uint32_t>(sequence_length),
		                                 static_cast<uint32_t>(model_dim),
		                                 static_cast<uint32_t>(vocab_size),
		                                 gpu_portion.stream[0]);

		for (size_t l = 0; l < layer_weights.size(); ++l)
		{
			if (!transformer_forward_block(gpu_portion.d_context_window[0],
			                               &layer_weights[l],
			                               &layer_activations[l],
			                               sequence_length,
			                               model_dim,
			                               heads,
			                               feedforward_dimension,
			                               gpu_portion.stream[0]))
			{
				std::cerr
				    << "[AI Brain] Transformer forward block failed during prediction at layer "
				    << l << ".\n";
				return false;
			}
		}

		gpu_portion.token_ids_active[0] = false;
		const bool fwd_ok = forward_pass_with_embeddings(&gpu_portion,
		                                                 &gpu_embeddings,
		                                                 &layer_weights[0],
		                                                 &gpu_activations,
		                                                 input_elements_x_total_,
		                                                 target_elements_y_total_,
		                                                 0);
		gpu_portion.token_ids_active[0] = true;
		if (!fwd_ok)
		{
			std::cerr << "[AI Brain] Forward pass failed during prediction.\n";
			return false;
		}
	}
	else if (!forward_pass_with_embeddings(&gpu_portion,
	                                       &gpu_embeddings,
	                                       &gpu_weights,
	                                       &gpu_activations,
	                                       input_elements_x_total_,
	                                       target_elements_y_total_,
	                                       0))
	{
		std::cerr << "[AI Brain] Forward pass failed during prediction.\n";
		return false;
	}

	synchronize_stream(&gpu_portion, 0);

	return read_prediction(output_prediction);
}

bool AI::read_prediction(std::vector<float>& output_prediction)
{
	std::vector<std::bfloat16_t> output_activations(target_elements_y_total_);
	if (!download_output(&gpu_activations, output_activations.data(), target_elements_y_total_))
	{
		std::cerr << "[AI Brain] Failed to download prediction activations from GPU.\n";
		return false;
	}

	uint32_t gpu_token = 0;
	if (download_pred_token(&gpu_activations, &gpu_token))
	{
		last_predicted_token_id = gpu_token;
	}
	else
	{
		last_predicted_token_id = 0;
	}

	output_prediction.resize(target_elements_y_total_);
	for (size_t i = 0; i < target_elements_y_total_; ++i)
	{
		output_prediction[i] = static_cast<float>(output_activations[i]);
	}

	return true;
}

bool AI::generate(const std::string& prompt,
                  Parser& parser,
                  Input& input,
                  size_t max_new_tokens,
                  const SamplingConfig& config,
                  std::function<void(const std::string&)> token_callback)
{
	std::lock_guard<std::mutex> inference_lock(inference_mutex_);

	struct TemperatureGuard
	{
		float& target;
		float saved;
		~TemperatureGuard()
		{
			target = saved;
		}
	} temperature_guard {gpu_embeddings.temperature, gpu_embeddings.temperature};

	gpu_embeddings.temperature = (config.temperature > 1e-4f)
	                                 ? config.temperature
	                                 : config::embedding_temperature_fallback;

	if (prompt.empty() || max_new_tokens == 0)
	{
		last_stop_reason = "error";
		return false;
	}

	last_stop_reason = "max_tokens";

	std::vector<uint32_t> tokens = parser.tokenize_for_inference(input, prompt);
	if (tokens.empty())
	{
		return false;
	}

	const size_t active_bound = compute_active_vocabulary(input, vocab_size);
	if (active_bound > 0)
	{
		active_vocab_size = active_bound;
	}
	const size_t vocabulary_size =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;
	if (vocabulary_size <= 1)
	{
		return false;
	}

	// Build allowed-token mask: active text (and optional media) tokens only (mask specials [0..7] and dormant EXP slots)
	std::vector<uint8_t> allowed_token(vocabulary_size, 0U);
	size_t allowed_count = 0;
	auto allow_id = [&](uint32_t id)
	{
		if (!config.allow_media_tokens && id >= vocab::VISUAL_START_ID &&
		    id <= vocab::ACOUSTIC_END_ID)
		{
			return;
		}
		if (id < vocabulary_size && id > vocab::END_OF_TURN && id <= vocab::TEXT_MAX_ID &&
		    allowed_token[id] == 0U)
		{
			allowed_token[id] = 1U;
			++allowed_count;
		}
	};
	for (const auto& [id, word] : input.reverse_main_dictionary)
	{
		(void)word;
		allow_id(id);
	}
	for (const auto& [word, id] : input.main_dictionary)
	{
		(void)word;
		allow_id(id);
	}
	if (config.allow_media_tokens)
	{
		for (const auto& [byte_val, id] : input.image_dictionary)
		{
			(void)byte_val;
			allow_id(id);
		}
		for (const auto& [byte_val, id] : input.video_dictionary)
		{
			(void)byte_val;
			allow_id(id);
		}
		for (const auto& [byte_val, id] : input.voice_dictionary)
		{
			(void)byte_val;
			allow_id(id);
		}
	}
	if (allowed_count == 0)
	{
		const size_t fallback_start =
		    (vocabulary_size > vocab::TEXT_START_ID) ? vocab::TEXT_START_ID : (vocab::END_OF_TURN + 1U);
		const size_t fallback_end =
		    std::min<size_t>(vocabulary_size, static_cast<size_t>(vocab::TEXT_MAX_ID) + 1ULL);
		for (size_t id = fallback_start; id < fallback_end; ++id)
		{
			if (!config.allow_media_tokens && id >= vocab::VISUAL_START_ID &&
			    id <= vocab::ACOUSTIC_END_ID)
			{
				continue;
			}
			allowed_token[id] = 1U;
			++allowed_count;
		}
	}
	const bool allow_stop_tokens = (vocab::EOS < vocabulary_size);
	auto is_stop_token = [](uint32_t id) -> bool
	{ return id == vocab::EOS || id == vocab::IM_END || id == vocab::END_OF_TURN; };

	// Hoist PRNG, candidate buffer, and flat repetition-stamp table outside token loop (INF-06)
	std::mt19937_64 rng(config.seed != 0 ? config.seed : std::random_device {}());
	std::vector<std::pair<float, uint32_t>> candidates;
	candidates.reserve(std::min<size_t>(vocabulary_size, allowed_count + 1));
	std::vector<uint32_t> recent_stamp(vocabulary_size, 0U);
	uint32_t stamp_id = 0U;

	auto mark_recent_window = [&](const std::vector<uint32_t>& token_window) -> uint32_t
	{
		if (config.temperature <= 1e-4f || config.repetition_penalty <= 1.0f ||
		    config.repetition_window == 0 || token_window.empty())
		{
			return 0U;
		}
		if (++stamp_id == 0U)
		{
			std::fill(recent_stamp.begin(), recent_stamp.end(), 0U);
			stamp_id = 1U;
		}
		const size_t lookback = std::min<size_t>(token_window.size(), config.repetition_window);
		for (size_t k = token_window.size() - lookback; k < token_window.size(); ++k)
		{
			const uint32_t id = token_window[k];
			if (id != vocab::PAD && id < vocabulary_size)
			{
				recent_stamp[id] = stamp_id;
			}
		}
		return stamp_id;
	};

	auto sample_from_scores = [&](const float* scores,
	                              size_t score_count,
	                              bool is_logits,
	                              size_t step_index,
	                              uint32_t active_stamp) -> uint32_t
	{
		const size_t active_limit = std::min<size_t>(vocabulary_size, score_count);
		if (!scores || active_limit <= 1)
		{
			return 0;
		}

		const float inv_temp = (config.temperature > 1e-4f) ? (1.0f / config.temperature) : 1.0f;

		const bool stop_allowed_now = (allow_stop_tokens && step_index >= 1);

		if (config.temperature <= 1e-4f)
		{
			float best_score = -1e30f;

			uint32_t best_id = 0;

			for (uint32_t id = 1; id < active_limit; ++id)
			{
				const bool valid = is_stop_token(id) ? stop_allowed_now : (allowed_token[id] != 0U);
				if (!valid)
					continue;

				float val = scores[id];

				if (!std::isfinite(val))
					continue;

				if (val > best_score)
				{
					best_score = val;
					best_id = id;
				}
			}
			return best_id;
		}

		const float penalty = (config.repetition_penalty > 1.0f) ? config.repetition_penalty : 1.0f;

		candidates.clear();

		if (is_logits)
		{
			float max_scaled = -1e30f;

			for (uint32_t id = 1; id < active_limit; ++id)
			{
				const bool valid = is_stop_token(id) ? stop_allowed_now : (allowed_token[id] != 0U);

				if (!valid || !std::isfinite(scores[id]))
					continue;

				float val = scores[id];

				if (penalty > 1.0f && active_stamp != 0U && recent_stamp[id] == active_stamp)
				{
					val = (val > 0.0f) ? (val / penalty) : (val * penalty);
				}

				float scaled = val * inv_temp;

				if (scaled > max_scaled)
					max_scaled = scaled;
				candidates.emplace_back(scaled, id);
			}
			if (candidates.empty())
				return 0;

			if (config.top_k > 0 && static_cast<size_t>(config.top_k) < candidates.size())
			{
				std::partial_sort(candidates.begin(),
				                  candidates.begin() + config.top_k,
				                  candidates.end(),
				                  [](const auto& a, const auto& b) { return a.first > b.first; });
				candidates.resize(config.top_k);
			}
			else
			{
				std::sort(candidates.begin(),
				          candidates.end(),
				          [](const auto& a, const auto& b) { return a.first > b.first; });
			}

			// Re-normalize Top-K probabilities BEFORE Top-P nucleus cutoff
			float sum_topk = 0.0f;
			for (auto& c : candidates)
			{
				c.first = std::exp(std::max(-80.0f, c.first - max_scaled));
				sum_topk += c.first;
			}
			if (sum_topk <= 0.0f)
			{
				return candidates.front().second;
			}
			for (auto& c : candidates)
			{
				c.first /= sum_topk;
			}
		}
		else
		{
			for (uint32_t id = 1; id < active_limit; ++id)
			{
				const bool valid = is_stop_token(id) ? stop_allowed_now : (allowed_token[id] != 0U);
				if (!valid)
					continue;

				float p = scores[id];

				if (std::isfinite(p) && p > 0.0f)
				{
					if (penalty > 1.0f && active_stamp != 0U && recent_stamp[id] == active_stamp)
					{
						p /= penalty;
					}

					candidates.emplace_back(p, id);
				}
			}
			if (candidates.empty())
				return 0;

			if (config.top_k > 0 && static_cast<size_t>(config.top_k) < candidates.size())
			{
				std::partial_sort(candidates.begin(),
				                  candidates.begin() + config.top_k,
				                  candidates.end(),
				                  [](const auto& a, const auto& b) { return a.first > b.first; });
				candidates.resize(config.top_k);
			}
			else
			{
				std::sort(candidates.begin(),
				          candidates.end(),
				          [](const auto& a, const auto& b) { return a.first > b.first; });
			}

			// Re-normalize Top-K probabilities BEFORE Top-P nucleus cutoff
			float sum_topk = 0.0f;
			for (const auto& c : candidates)
			{
				sum_topk += c.first;
			}
			if (sum_topk <= 0.0f)
			{
				return candidates.front().second;
			}
			for (auto& c : candidates)
			{
				c.first /= sum_topk;
			}
		}

		// Top-P nucleus truncation on re-normalized Top-K distribution
		if (config.top_p > 0.0f && config.top_p < 1.0f)
		{
			float cumulative = 0.0f;
			size_t nucleus_size = 0;

			for (const auto& c : candidates)
			{
				cumulative += c.first;
				++nucleus_size;
				if (cumulative >= config.top_p && nucleus_size >= 1)
				{
					break;
				}
			}

			candidates.resize(nucleus_size);
		}

		float sum_prob = 0.0f;

		for (const auto& c : candidates)
		{
			sum_prob += c.first;
		}

		if (sum_prob <= 0.0f)
		{
			return candidates.front().second;
		}

		std::uniform_real_distribution<float> dist(0.0f, sum_prob);

		const float r = dist(rng);

		float running_sum = 0.0f;

		for (const auto& c : candidates)
		{
			running_sum += c.first;
			if (r <= running_sum)
			{
				return c.second;
			}
		}

		return candidates.front().second;
	};

	Utf8StreamDecoder utf8_decoder;
	size_t max_stop_sequence_bytes = 0;
	for (const std::string& stop_seq : config.stop_sequences)
	{
		if (stop_seq.size() > max_stop_sequence_bytes)
		{
			max_stop_sequence_bytes = stop_seq.size();
		}
	}
	std::string stop_holdback;
	bool stop_sequence_hit = false;

	auto emit_token = [&](const std::string& raw_token) -> bool
	{
		const std::string decoded_chunk = utf8_decoder.decode_chunk(raw_token);
		if (decoded_chunk.empty())
		{
			return true;
		}
		if (max_stop_sequence_bytes == 0)
		{
			if (token_callback)
			{
				token_callback(decoded_chunk);
			}
			return true;
		}

		stop_holdback += decoded_chunk;
		size_t earliest_stop = std::string::npos;
		for (const std::string& stop_seq : config.stop_sequences)
		{
			if (stop_seq.empty())
			{
				continue;
			}
			const size_t pos = stop_holdback.find(stop_seq);
			if (pos != std::string::npos && pos < earliest_stop)
			{
				earliest_stop = pos;
			}
		}
		if (earliest_stop != std::string::npos)
		{
			if (token_callback && earliest_stop > 0)
			{
				token_callback(stop_holdback.substr(0, earliest_stop));
			}
			stop_holdback.clear();
			stop_sequence_hit = true;
			return false;
		}

		const size_t retain = max_stop_sequence_bytes - 1U;
		if (stop_holdback.size() > retain)
		{
			const size_t emit_len = stop_holdback.size() - retain;
			if (token_callback)
			{
				token_callback(stop_holdback.substr(0, emit_len));
			}
			stop_holdback.erase(0, emit_len);
		}
		return true;
	};
	auto flush_tokens = [&]()
	{
		const std::string trailing_chunk = utf8_decoder.flush_pending();
		if (max_stop_sequence_bytes == 0)
		{
			if (token_callback && !trailing_chunk.empty())
			{
				token_callback(trailing_chunk);
			}
			return;
		}
		if (stop_sequence_hit)
		{
			stop_holdback.clear();
			return;
		}
		stop_holdback += trailing_chunk;
		if (!stop_holdback.empty() && token_callback)
		{
			token_callback(stop_holdback);
		}
		stop_holdback.clear();
	};

	const bool use_trained_kv_cache =
	    (enable_transformer && !layer_weights.empty() &&
	     layer_weights[0].d_query_weights != nullptr && gpu_embeddings.d_table != nullptr);

	if (use_trained_kv_cache)
	{
		const size_t max_cache_len = (tokens.size() < config::maximum_sequence_tokens &&
		                              max_new_tokens < config::maximum_sequence_tokens - tokens.size())
		                                 ? (tokens.size() + max_new_tokens + 1U)
		                                 : config::maximum_sequence_tokens;
		size_t target_capacity = trained_cache_capacity;
		if (target_capacity < max_cache_len)
		{
			target_capacity = std::max<size_t>(config::context_window_size, max_cache_len);
			if (trained_cache_capacity > 0U)
			{
				const size_t doubled_capacity =
				    (trained_cache_capacity <= config::maximum_sequence_tokens / 2U)
				        ? (trained_cache_capacity * 2U)
				        : config::maximum_sequence_tokens;
				target_capacity = std::max<size_t>(target_capacity, doubled_capacity);
			}
			target_capacity = std::min<size_t>(config::maximum_sequence_tokens, target_capacity);
		}
		if (!ensure_trained_cache(target_capacity) &&
		    (target_capacity == max_cache_len || !ensure_trained_cache(max_cache_len)))
		{
			return false;
		}

		std::vector<uint32_t> history = tokens;

		if (history.size() >= max_cache_len)
		{
			history.erase(history.begin(),
			              history.begin() + (history.size() - (max_cache_len - 1U)));
		}

		const auto mismatch = std::ranges::mismatch(history, cached_prefix_tokens);

		size_t prefix_match = static_cast<size_t>(mismatch.in1 - history.begin());

		if (!history.empty())
		{
			prefix_match = std::min(prefix_match, history.size() - 1);
		}

		if (prefix_match < cached_prefix_tokens.size())
		{
			cached_prefix_tokens.resize(prefix_match);
		}

		const float* logits_view = nullptr;
		size_t logits_count = 0;

		if (!step_chat_logits(history.data() + prefix_match,
		                      history.size() - prefix_match,
		                      prefix_match,
		                      logits_view,
		                      logits_count))
		{
			return false;
		}

		cached_prefix_tokens.insert(
		    cached_prefix_tokens.end(), history.begin() + prefix_match, history.end());

		size_t current_pos = history.size();

		for (size_t step = 0; step < max_new_tokens; ++step)
		{
			const uint32_t active_stamp = mark_recent_window(history);

			uint32_t token_id =
			    sample_from_scores(logits_view, logits_count, true, step, active_stamp);
			if (token_id == 0)
			{
				last_stop_reason = "null_token";
				break;
			}
			if (is_stop_token(token_id) && step >= 1)
			{
				last_stop_reason = (token_id == vocab::EOS)
				                       ? "eos"
				                       : ((token_id == vocab::IM_END) ? "im_end" : "end_of_turn");
				break;
			}

			last_predicted_token_id = token_id;

			if (!emit_token(parser.token_to_string(input, token_id)))
			{
				last_stop_reason = "stop_sequence";
				break;
			}

			history.push_back(token_id);
			if (step + 1 < max_new_tokens)
			{
				if (current_pos >= max_cache_len)
				{
					break;
				}
				if (!step_trained_logits(token_id, current_pos, logits_view, logits_count))
				{
					return false;
				}
				cached_prefix_tokens.push_back(token_id);
				++current_pos;
			}
		}
		flush_tokens();
		return true;
	}

	const size_t context_token_count = input_elements_x_total_ / embedding_dim;
	std::vector<uint32_t> context_ids = parser.build_context_ids(tokens, context_token_count);
	std::vector<float> prediction(target_elements_y_total_, 0.0f);
	std::vector<float> probabilities(vocabulary_size, 0.0f);

	for (size_t step = 0; step < max_new_tokens; ++step)
	{
		if (!predict_tokens(context_ids, prediction))
		{
			return false;
		}

		const uint32_t active_stamp = mark_recent_window(context_ids);

		uint32_t token_id = 0;
		if (download_probabilities(&gpu_activations, probabilities.data(), vocabulary_size))
		{
			token_id = sample_from_scores(
			    probabilities.data(), probabilities.size(), false, step, active_stamp);
		}
		if (token_id == 0 && !input.embedding_table.empty())
		{
			token_id = parser.decode_token(input, prediction);
		}
		if (token_id == 0)
		{
			last_stop_reason = "null_token";
			break;
		}
		if (is_stop_token(token_id) && step >= 1)
		{
			last_stop_reason = (token_id == vocab::EOS)
			                       ? "eos"
			                       : ((token_id == vocab::IM_END) ? "im_end" : "end_of_turn");
			break;
		}

		if (!emit_token(parser.token_to_string(input, token_id)))
		{
			last_stop_reason = "stop_sequence";
			break;
		}

		std::rotate(context_ids.begin(), context_ids.begin() + 1, context_ids.end());
		context_ids.back() = token_id;
	}

	flush_tokens();
	return true;
}
