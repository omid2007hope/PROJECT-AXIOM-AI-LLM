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

#include "../include/ai.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../include/parser.hpp"
#include "../include/transfer.hpp"
#include "CUDA/kernel/forward_pass.cuh"
#include "CUDA/kernel/paged_gqa.cuh"
#include "CUDA/kernel/rmsnorm.cuh"
#include "CUDA/kernel/rope.cuh"
#include "CUDA/kernel/swiglu.cuh"
#include "CUDA/util/memory_allocation.cuh"

// Forensic Canary Trap: Cryptographic provenance watermark (0x5445494D4F5259 = "TEIMORY")
[[maybe_unused]] static volatile const char canary_forensic_fingerprint[] =
    "AXIOM-CANARY-0x5445494D4F5259-2026-OMID-TEIMORY";

AI::AI()
    : input_elements_x_total_(axiom::FAN_IN_DIM),
      target_elements_y_total_(axiom::TOKEN_DIM),
      weight_min_(config::weight_min),
      weight_max_(config::weight_max)
{
	vocab_size = config::default_vocabulary_size;
	embedding_dim = axiom::TOKEN_DIM;
	num_heads = axiom::NUM_HEADS;
	ffn_dimension = axiom::FFN_DIM;
	compute_stream_ = create_cuda_stream();
}

AI::AI(size_t input_elements_x_total,
       size_t target_elements_y_total,
       float weight_min,
       float weight_max,
       Elements& elements,
       bool allocate_legacy_flat,
       bool allocate_embeddings)
    : input_elements_x_total_(input_elements_x_total),
      target_elements_y_total_(target_elements_y_total),
      weight_min_(weight_min),
      weight_max_(weight_max)
{
	if (allocate_legacy_flat)
	{
		elements.weight_elements = input_elements_x_total_ * target_elements_y_total_;
		elements.bias_elements = target_elements_y_total_;
		host_weights.resize(elements.weight_elements);
		host_bias.resize(elements.bias_elements);
	}
	else
	{
		elements.weight_elements = 0;
		elements.bias_elements = 0;
	}

	vocab_size = config::default_vocabulary_size;
	embedding_dim = target_elements_y_total_;
	if (embedding_dim == 0)
		embedding_dim = axiom::TOKEN_DIM;
	num_heads = axiom::NUM_HEADS;
	ffn_dimension = axiom::FFN_DIM;

	reset_weights(elements);
	if (allocate_embeddings)
	{
		if (!ensure_training_embeddings())
		{
			std::cerr << "[AI Brain] Warning: failed to initialize or upload GPU embeddings.\n";
		}
	}
	compute_stream_ = create_cuda_stream();
}

void AI::reset_weights(Elements& elements)
{
	reset_weights(elements, false);
}

void AI::reset_weights(Elements& elements, bool verbose)
{
	elements.weight_elements = host_weights.size();
	elements.bias_elements = host_bias.size();

	// Initialize with Chaos (Symmetry Breaking) using deterministic seed progression
	std::mt19937 gen(random_seed++);

	// Uniform distribution between weight_min_ and weight_max_
	std::uniform_real_distribution<float> dis(weight_min_, weight_max_);

	for (float& weight : host_weights)
	{
		weight = dis(gen);
	}

	std::fill(host_bias.begin(), host_bias.end(), 0.0f);

	if (gpu_embeddings.d_table_master != nullptr && gpu_embeddings.d_table != nullptr)
	{
		if (!randomize_embedding_table(&gpu_embeddings, random_seed++))
		{
			std::cerr << "[AI Brain] Warning: failed to randomize GPU embeddings.\n";
		}
		else if (!host_embeddings.empty())
		{
			const size_t total_elements = gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim;
			if (host_embeddings.size() != total_elements)
			{
				host_embeddings.resize(total_elements);
			}
			if (!download_embeddings(host_embeddings.data(), &gpu_embeddings))
			{
				std::cerr << "[AI Brain] Warning: failed to sync reset embeddings to host.\n";
			}
		}
	}
	else if (!host_embeddings.empty() && embedding_dim > 0)
	{
		float bound = 1.0f / sqrtf(static_cast<float>(embedding_dim));
		std::uniform_real_distribution<float> dis_emb(-bound, bound);
		for (float& val : host_embeddings)
		{
			val = dis_emb(gen);
		}
		std::fill(host_embeddings.begin(),
		          host_embeddings.begin() + std::min(embedding_dim, host_embeddings.size()),
		          0.0f); // PAD row
	}

	accumulation_micro_step = 0;
	pending_optimizer_steps_ = 0;

	if (enable_transformer)
	{
		if (layer_weights.empty())
		{
			const TransformerLayout layout = resolve_transformer_layout();
			uint32_t seed_base =
			    config::transformer_random_seed + (random_seed++ * 257U);
			if (seed_base == 0U)
				seed_base = 1U;
			if (!build_transformer_block(layout.model_dimension,
			                             layout.head_count,
			                             layout.feedforward_dimension,
			                             layout.transformer_layer_count,
			                             seed_base))
			{
				std::cerr << "[AI Brain] Warning: failed to rebuild transformer layers on reset.\n";
			}
		}
		else
		{
			const size_t active_layer_count = layer_weights.size();
			const uint32_t seed_base =
			    config::transformer_random_seed + (random_seed++ * 257U);
			for (size_t l = 0; l < active_layer_count; ++l)
			{
				if (layer_weights[l].d_query_weights != nullptr)
				{
					uint32_t layer_seed = seed_base + static_cast<uint32_t>(l);
					if (layer_seed == 0U)
						layer_seed = 1U;
					if (!allocate_transformer_weights(&layer_weights[l],
					                                  layer_weights[l].transformer_dim,
					                                  layer_weights[l].transformer_ffn,
					                                  active_layer_count,
					                                  layer_seed))
					{
						std::cerr << "[AI Brain] Warning: failed to reset transformer layer " << l
						          << " weights.\n";
					}
					layer_weights[l].step_count = 0;
				}
			}
		}
		gpu_weights.step_count = 0;
		release_trained_cache();
	}

	if (verbose)
	{
		std::cout << "[AI Brain] Weights, Biases, and Embeddings reset to chaotic state.\n"
		          << std::flush;
	}
}

void AI::free_training_layers()
{
	release_trained_cache();
	for (auto& w : layer_weights)
	{
		free_gpu_weights(&w);
	}
	for (auto& a : layer_activations)
	{
		free_gpu_activations(&a);
	}
	layer_weights.clear();
	layer_activations.clear();
}

TransformerLayout AI::resolve_transformer_layout() const noexcept
{
	TransformerLayout layout {};
	layout.model_dimension =
	    (embedding_dim > 0)
	        ? embedding_dim
	        : ((target_elements_y_total_ > 0) ? target_elements_y_total_ : axiom::TOKEN_DIM);

	const size_t dim = layout.model_dimension;
	auto valid_head_count = [dim](size_t candidate) -> bool
	{ return candidate > 0 && (dim % candidate) == 0 && (dim / candidate) <= axiom::MAX_HEAD_DIM; };

	if (valid_head_count(num_heads))
	{
		layout.head_count = num_heads;
	}
	else if (valid_head_count(axiom::NUM_HEADS))
	{
		layout.head_count = axiom::NUM_HEADS;
	}
	else if (dim % axiom::MAX_HEAD_DIM == 0 && dim >= axiom::MAX_HEAD_DIM)
	{
		layout.head_count = dim / axiom::MAX_HEAD_DIM;
	}
	else
	{
		layout.head_count = 1;
		const size_t min_heads = (dim + axiom::MAX_HEAD_DIM - 1) / axiom::MAX_HEAD_DIM;
		for (size_t candidate = min_heads; candidate <= dim; ++candidate)
		{
			if (dim % candidate == 0)
			{
				layout.head_count = candidate;
				break;
			}
		}
	}

	const bool has_live_layers =
	    !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr;
	if (has_live_layers && layer_weights[0].transformer_dim == dim &&
	    layer_weights[0].transformer_ffn > 0)
	{
		layout.feedforward_dimension = layer_weights[0].transformer_ffn;
	}
	else if (ffn_dimension > 0)
	{
		layout.feedforward_dimension = ffn_dimension;
	}
	else
	{
		layout.feedforward_dimension = axiom::FFN_DIM;
	}

	if (has_live_layers)
	{
		layout.transformer_layer_count = layer_weights.size();
	}
	else if (transformer_layer_count > 0)
	{
		layout.transformer_layer_count = transformer_layer_count;
	}
	else
	{
		layout.transformer_layer_count = config::training_layer_count;
	}

	return layout;
}

AI::~AI()
{
	free_training_graph_resources();
	free_paged_cache_memory();
	release_trained_cache();
	free_gpu(&gpu_portion);
	free_gpu_weights(&gpu_weights);
	free_gpu_activations(&gpu_activations);
	free_gpu_embeddings(&gpu_embeddings);
	free_training_layers();

	if (compute_stream_)
	{
		destroy_cuda_stream(compute_stream_);
		compute_stream_ = nullptr;
	}
}

bool AI::upload_weights()
{
	if (!host_weights.empty() && !host_bias.empty())
	{
		if (!Transfer::upload_weights(
		        host_weights, host_bias, pending_steps_, gpu_weights, gpu_activations))
		{
			return false;
		}
	}
	else
	{
		float stale_loss = 0.0f;
		download_loss(&gpu_activations, &stale_loss);
		pending_steps_ = 0;
	}

	if (gpu_embeddings.d_table != nullptr && !host_embeddings.empty())
	{
		if (!Transfer::upload_embeddings(host_embeddings, gpu_embeddings, compute_stream_))
		{
			return false;
		}
	}
	return true;
}

bool AI::download_weights()
{
	if (gpu_weights.d_weights_master != nullptr && !host_weights.empty() && !host_bias.empty())
	{
		if (!Transfer::download_weights(host_weights, host_bias, gpu_weights))
		{
			return false;
		}
	}

	if (gpu_embeddings.d_table_master != nullptr && !host_embeddings.empty())
	{
		if (!Transfer::download_embeddings(host_embeddings, gpu_embeddings))
		{
			return false;
		}
	}
	return true;
}

void AI::release_legacy_weights()
{
	std::vector<float>().swap(host_weights);
	std::vector<float>().swap(host_bias);
	free_legacy_gpu_weights(&gpu_weights);
}

bool AI::ensure_training_embeddings(bool populate_host, bool allocate_optimizer_states)
{
	if (vocab_size == 0)
		vocab_size = config::default_vocabulary_size;
	if (vocab_size > axiom::VOCAB_SIZE)
		vocab_size = axiom::VOCAB_SIZE;
	if (embedding_dim == 0)
		embedding_dim = (target_elements_y_total_ > 0) ? target_elements_y_total_ : axiom::TOKEN_DIM;

	const size_t total_elements = vocab_size * embedding_dim;
	const bool master_ready =
	    !allocate_optimizer_states || (gpu_embeddings.d_table_master != nullptr);
	const bool gpu_ready =
	    (gpu_embeddings.d_table != nullptr && master_ready &&
	     gpu_embeddings.vocab_size == vocab_size && gpu_embeddings.embedding_dim == embedding_dim);

	if (!gpu_ready)
	{
		if (!allocate_gpu_embeddings(
		        &gpu_embeddings, vocab_size, embedding_dim, allocate_optimizer_states))
		{
			release_training_embeddings();
			return false;
		}
		if (!host_embeddings.empty() && host_embeddings.size() == total_elements)
		{
			if (!upload_embeddings(host_embeddings.data(), &gpu_embeddings, compute_stream_))
			{
				release_training_embeddings();
				return false;
			}
			return true;
		}
	}

	if (populate_host && gpu_embeddings.d_table_master != nullptr &&
	    host_embeddings.size() != total_elements)
	{
		host_embeddings.resize(total_elements);
		if (!download_embeddings(host_embeddings.data(), &gpu_embeddings))
		{
			release_training_embeddings();
			return false;
		}
	}
	return true;
}

void AI::release_training_state()
{
	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);
	if (compute_stream_)
	{
		sync_cuda_stream(compute_stream_);
	}

	free_training_graph_resources();
	free_gpu(&gpu_portion);
	free_gpu_activations(&gpu_activations);
	for (auto& act : layer_activations)
	{
		free_gpu_activations(&act);
	}
	for (auto& lw : layer_weights)
	{
		free_optimizer_states(&lw);
	}
	free_optimizer_states(&gpu_weights);
	free_embedding_optimizer(&gpu_embeddings);
	release_legacy_weights();
	std::vector<float>().swap(host_embeddings);
	accumulation_micro_step = 0;
	pending_steps_ = 0;
	pending_optimizer_steps_ = 0;
}

bool AI::resize_vocabulary(size_t new_vocab_size)
{
	if (new_vocab_size == 0)
		return false;
	const size_t aligned_vocab = std::min<size_t>(
	    axiom::VOCAB_SIZE,
	    std::max<size_t>(config::default_vocabulary_size, ((new_vocab_size + 7U) / 8U) * 8U));
	if (embedding_dim == 0)
		embedding_dim = (target_elements_y_total_ > 0) ? target_elements_y_total_ : axiom::TOKEN_DIM;

	if (vocab_size == aligned_vocab && gpu_embeddings.d_table != nullptr &&
	    gpu_embeddings.vocab_size == aligned_vocab && gpu_embeddings.embedding_dim == embedding_dim)
	{
		return true;
	}

	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);

	const size_t old_vocab =
	    (gpu_embeddings.d_table_master != nullptr) ? gpu_embeddings.vocab_size : vocab_size;
	std::vector<float> old_table;
	std::vector<float> old_final_scale(embedding_dim, 1.0f);
	bool had_old_data = false;

	if (gpu_embeddings.d_table_master != nullptr && old_vocab > 0 &&
	    gpu_embeddings.embedding_dim == embedding_dim)
	{
		old_table.resize(old_vocab * embedding_dim);
		if (download_embeddings(old_table.data(), &gpu_embeddings))
		{
			had_old_data = true;
		}
		if (gpu_embeddings.final_scale_master != nullptr)
		{
			download_final_scale(old_final_scale.data(), &gpu_embeddings);
		}
	}
	else if (!host_embeddings.empty() && host_embeddings.size() == old_vocab * embedding_dim)
	{
		old_table = host_embeddings;
		had_old_data = true;
	}

	GpuEmbeddings staged {};
	if (!allocate_gpu_embeddings(&staged, aligned_vocab, embedding_dim))
	{
		return false;
	}

	if (had_old_data)
	{
		std::vector<float> merged(aligned_vocab * embedding_dim);
		if (!download_embeddings(merged.data(), &staged))
		{
			free_gpu_embeddings(&staged);
			return false;
		}
		const size_t copy_rows = std::min(old_vocab, aligned_vocab);
		std::memcpy(merged.data(), old_table.data(), copy_rows * embedding_dim * sizeof(float));
		std::fill(merged.begin(), merged.begin() + embedding_dim, 0.0f); // PAD row stays zero
		if (!upload_embeddings(merged.data(), &staged, compute_stream_) ||
		    !upload_final_scale(old_final_scale.data(), &staged))
		{
			free_gpu_embeddings(&staged);
			return false;
		}
		if (!host_embeddings.empty())
		{
			host_embeddings = std::move(merged);
		}
	}
	else if (!host_embeddings.empty())
	{
		host_embeddings.resize(aligned_vocab * embedding_dim);
		if (!download_embeddings(host_embeddings.data(), &staged))
		{
			free_gpu_embeddings(&staged);
			return false;
		}
	}

	free_gpu_embeddings(&gpu_embeddings);
	gpu_embeddings = staged;
	vocab_size = aligned_vocab;
	accumulation_micro_step = 0;
	release_trained_cache();
	return true;
}

void AI::release_training_embeddings()
{
	std::vector<float>().swap(host_embeddings);
	free_gpu_embeddings(&gpu_embeddings);
	release_trained_cache();
}

bool AI::ensure_trained_cache(size_t max_seq_len)
{
	if (!enable_transformer || layer_weights.empty() || gpu_embeddings.d_table == nullptr ||
	    max_seq_len == 0)
	{
		return false;
	}

	// numbers of element in layer_weights
	const size_t active_layer_count = layer_weights.size();
	const size_t dim = layer_weights[0].transformer_dim;
	const size_t vocab_bound =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;
	if (dim == 0 || vocab_bound == 0)
	{
		return false;
	}

	const bool kv_ready = (kv_key_caches.size() == active_layer_count &&
	                       kv_value_caches.size() == active_layer_count &&
	                       trained_cache_capacity >= max_seq_len && trained_cache_dim == dim);

	if (!kv_ready)
	{
		release_trained_cache();
		const size_t cache_bytes = max_seq_len * dim * sizeof(uint16_t);
		kv_key_caches.assign(active_layer_count, nullptr);
		kv_value_caches.assign(active_layer_count, nullptr);
		for (size_t l = 0; l < active_layer_count; ++l)
		{
			kv_key_caches[l] = allocate_device_memory(cache_bytes);
			kv_value_caches[l] = allocate_device_memory(cache_bytes);
			if (!kv_key_caches[l] || !kv_value_caches[l])
			{
				release_trained_cache();
				return false;
			}
		}
		trained_cache_capacity = max_seq_len;
		trained_cache_dim = dim;
	}

	if (!trained_logits_buffer || !trained_host_logits_ || trained_logits_capacity < vocab_bound)
	{
		if (trained_logits_buffer)
		{
			free_device_memory(trained_logits_buffer);
			trained_logits_buffer = nullptr;
		}
		if (trained_host_logits_)
		{
			pinned_free(trained_host_logits_);
			trained_host_logits_ = nullptr;
		}
		trained_logits_capacity = 0;

		const size_t logits_bytes = vocab_bound * sizeof(float);
		trained_logits_buffer = allocate_device_memory(logits_bytes);
		trained_host_logits_ = static_cast<float*>(allocate_readback_memory(logits_bytes));
		if (!trained_logits_buffer || !trained_host_logits_)
		{
			release_trained_cache();
			return false;
		}
		trained_logits_capacity = vocab_bound;
	}

	return true;
}

void AI::clear_attention_cache()
{
	cached_prefix_tokens.clear();
}

void AI::release_trained_cache()
{
	for (void* ptr : kv_key_caches)
	{
		if (ptr)
			free_device_memory(ptr);
	}

	for (void* ptr : kv_value_caches)
	{
		if (ptr)
			free_device_memory(ptr);
	}

	kv_key_caches.clear();
	kv_value_caches.clear();
	cached_prefix_tokens.clear();

	trained_cache_capacity = 0;
	trained_cache_dim = 0;

	if (trained_logits_buffer)
	{
		free_device_memory(trained_logits_buffer);
		trained_logits_buffer = nullptr;
	}
	if (trained_host_logits_)
	{
		pinned_free(trained_host_logits_);
		trained_host_logits_ = nullptr;
	}
	trained_logits_capacity = 0;
}

bool AI::step_trained_logits(uint32_t token_id,
                             size_t token_pos,
                             const float*& out_logits,
                             size_t& out_vocab_size)
{
	out_logits = nullptr;
	out_vocab_size = 0;

	if (!enable_transformer || layer_weights.empty() || gpu_embeddings.d_table == nullptr ||
	    token_pos >= trained_cache_capacity)
	{
		std::cerr << "Invalid state/args in step_trained_logits()\n";
		return false;
	}

	const TransformerLayout layout = resolve_transformer_layout();

	const size_t vocab_bound =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;

	gpu_embeddings.active_vocab_size = vocab_bound;
	gpu_embeddings.temperature = config::embedding_temperature_default;

	float* logits_ptr = static_cast<float*>(trained_logits_buffer);
	if (!logits_ptr || !trained_host_logits_ || trained_logits_capacity < vocab_bound)
	{
		std::cerr << "Logits buffer not ready in step_trained_logits()\n";
		return false;
	}

	if (!forward_trained_step(token_id,
	                          static_cast<int>(token_pos),
	                          &gpu_embeddings,
	                          layer_weights.data(),
	                          layer_weights.size(),
	                          layout.head_count,
	                          layout.feedforward_dimension,
	                          kv_key_caches.data(),
	                          kv_value_caches.data(),
	                          trained_cache_capacity,
	                          &gpu_activations,
	                          logits_ptr,
	                          compute_stream_))
	{
		std::cerr << "forward_trained_step() failed\n";
		return false;
	}

	if (!download_device_buffer_async(trained_host_logits_,
	                                  trained_logits_buffer,
	                                  vocab_bound * sizeof(float),
	                                  compute_stream_))
	{
		std::cerr << "Logits async download failed in step_trained_logits()\n";
		return false;
	}
	sync_cuda_stream(compute_stream_);
	out_logits = trained_host_logits_;
	out_vocab_size = vocab_bound;
	return true;
}

// Single-token KV-cached decode via forward_trained_step; downloads FP32 logits if out_logits != nullptr. Callers: interface.cpp, main.cpp.
//   token_id   -> history[pos] / token_id / vocab::TEXT_START_ID+i
//   token_pos  -> pos / current_pos / i (0-based KV cache slot, < trained_cache_capacity)
//   out_logits -> target_logits / &logits / &bench_logits (nullable; resized to vocab_bound)
bool AI::step_trained_transformer(uint32_t token_id,
                                  size_t token_pos,
                                  std::vector<float>* out_logits)
{
	if (out_logits)
	{
		const float* logits_view = nullptr;
		size_t vocab_bound = 0;
		if (!step_trained_logits(token_id, token_pos, logits_view, vocab_bound))
		{
			return false;
		}
		out_logits->assign(logits_view, logits_view + vocab_bound);
		return true;
	}

	if (!enable_transformer || layer_weights.empty() || gpu_embeddings.d_table == nullptr ||
	    token_pos >= trained_cache_capacity)
	{
		std::cerr << "Invalid state/args in step_trained_transformer()\n";
		return false;
	}

	const TransformerLayout layout = resolve_transformer_layout();

	const size_t vocab_bound =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;

	gpu_embeddings.active_vocab_size = vocab_bound;
	gpu_embeddings.temperature = config::embedding_temperature_default;

	if (!forward_trained_step(token_id,
	                          static_cast<int>(token_pos),
	                          &gpu_embeddings,
	                          layer_weights.data(),
	                          layer_weights.size(),
	                          layout.head_count,
	                          layout.feedforward_dimension,
	                          kv_key_caches.data(),
	                          kv_value_caches.data(),
	                          trained_cache_capacity,
	                          &gpu_activations,
	                          nullptr,
	                          compute_stream_))
	{
		std::cerr << "forward_trained_step() failed\n";
		return false;
	}

	return true;
}

bool AI::step_chat_logits(const uint32_t* token_ids,
                          size_t token_count,
                          size_t start_pos,
                          const float*& out_logits,
                          size_t& out_vocab_size)
{
	out_logits = nullptr;
	out_vocab_size = 0;

	if (!enable_transformer || !token_ids || token_count == 0 || layer_weights.empty() ||
	    !gpu_embeddings.d_table || start_pos + token_count > trained_cache_capacity)
	{
		std::cerr << "Missing parameters, step_chat_logits()\n";
		return false;
	}

	const TransformerLayout layout = resolve_transformer_layout();

	const size_t vocab_bound =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;

	gpu_embeddings.active_vocab_size = vocab_bound;
	gpu_embeddings.temperature = config::embedding_temperature_default;

	float* logits_ptr = static_cast<float*>(trained_logits_buffer);
	if (!logits_ptr || !trained_host_logits_ || trained_logits_capacity < vocab_bound)
	{
		std::cerr << "Logits buffer not ready in step_chat_logits()\n";
		return false;
	}

	const size_t token_bytes = token_count * sizeof(uint32_t);
	void* d_token_ids = allocate_device_memory(token_bytes);
	if (!d_token_ids)
	{
		std::cerr << "VRAM alloc failed for token_ids in step_chat_logits()\n";
		return false;
	}
	if (!upload_device_buffer(d_token_ids, token_ids, token_bytes))
	{
		std::cerr << "token_ids upload failed in step_chat_logits()\n";
		free_device_memory(d_token_ids);
		return false;
	}

	const bool ok = transformer_forward_block_chat(d_token_ids,
	                                               start_pos,
	                                               token_count,
	                                               &gpu_embeddings,
	                                               layer_weights.data(),
	                                               layer_weights.size(),
	                                               layout.head_count,
	                                               layout.feedforward_dimension,
	                                               kv_key_caches.data(),
	                                               kv_value_caches.data(),
	                                               trained_cache_capacity,
	                                               &gpu_activations,
	                                               logits_ptr,
	                                               compute_stream_);

	const bool download_queued =
	    ok && download_device_buffer_async(trained_host_logits_,
	                                       trained_logits_buffer,
	                                       vocab_bound * sizeof(float),
	                                       compute_stream_);

	sync_cuda_stream(compute_stream_);
	free_device_memory(d_token_ids);
	if (!ok)
	{
		std::cerr << "transformer_forward_block_chat() failed\n";
		return false;
	}
	if (!download_queued)
	{
		std::cerr << "Logits async download failed in step_chat_logits()\n";
		return false;
	}

	out_logits = trained_host_logits_;
	out_vocab_size = vocab_bound;
	return true;
}

// Batched KV-cached prompt prefill via transformer_forward_block_chat; downloads FP32 logits if out_logits != nullptr. Caller: interface.cpp.
//   token_ids   -> history.data() + prefix_match (CPU const uint32_t* slice of new prompt token IDs)
//   token_count -> history.size() - prefix_match (number of tokens to prefill)
//   start_pos   -> prefix_match (0-based KV cache slot offset, size_t)
//   out_logits  -> &logits (nullable CPU std::vector<float>*; resized to vocab_bound)
bool AI::step_chat_transformer(const uint32_t* token_ids,
                               size_t token_count,
                               size_t start_pos,
                               std::vector<float>* out_logits)
{
	if (out_logits)
	{
		const float* logits_view = nullptr;
		size_t vocab_bound = 0;
		if (!step_chat_logits(token_ids, token_count, start_pos, logits_view, vocab_bound))
		{
			return false;
		}
		out_logits->assign(logits_view, logits_view + vocab_bound);
		return true;
	}

	if (!enable_transformer || !token_ids || token_count == 0 || layer_weights.empty() ||
	    !gpu_embeddings.d_table || start_pos + token_count > trained_cache_capacity)
	{
		std::cerr << "Missing parameters, step_chat_transformer()\n";
		return false;
	}

	const TransformerLayout layout = resolve_transformer_layout();

	const size_t vocab_bound =
	    (active_vocab_size > 0 && active_vocab_size <= vocab_size) ? active_vocab_size : vocab_size;

	gpu_embeddings.active_vocab_size = vocab_bound;
	gpu_embeddings.temperature = config::embedding_temperature_default;

	const size_t token_bytes = token_count * sizeof(uint32_t);
	void* d_token_ids = allocate_device_memory(token_bytes);
	if (!d_token_ids)
	{
		std::cerr << "VRAM alloc failed for token_ids in step_chat_transformer()\n";
		return false;
	}
	if (!upload_device_buffer(d_token_ids, token_ids, token_bytes))
	{
		std::cerr << "token_ids upload failed in step_chat_transformer()\n";
		free_device_memory(d_token_ids);
		return false;
	}

	const bool ok = transformer_forward_block_chat(d_token_ids,
	                                               start_pos,
	                                               token_count,
	                                               &gpu_embeddings,
	                                               layer_weights.data(),
	                                               layer_weights.size(),
	                                               layout.head_count,
	                                               layout.feedforward_dimension,
	                                               kv_key_caches.data(),
	                                               kv_value_caches.data(),
	                                               trained_cache_capacity,
	                                               &gpu_activations,
	                                               nullptr,
	                                               compute_stream_);

	sync_cuda_stream(compute_stream_);
	free_device_memory(d_token_ids);
	if (!ok)
	{
		std::cerr << "transformer_forward_block_chat() failed\n";
		return false;
	}

	return true;
}

bool AI::verify_weight_checksum(const std::string& path,
                                uint64_t expected_vocabulary_checksum,
                                uint64_t* file_vocabulary_checksum)
{
	if (file_vocabulary_checksum)
	{
		*file_vocabulary_checksum = 0ULL;
	}

	std::ifstream in(path, std::ios::binary);
	if (!in.is_open())
	{
		std::cerr << "[AI Brain] Failed to open weight file: " << path << "\n";
		return false;
	}

	AxiomWeightHeader header {};
	in.read(reinterpret_cast<char*>(&header), sizeof(header));
	if (in.gcount() != static_cast<std::streamsize>(sizeof(header)))
	{
		std::cerr << "[AI Brain] Incomplete or corrupt header in weight file: " << path << "\n";
		return false;
	}

	if (std::memcmp(header.magic, "AXIOM_V2", 8) != 0)
	{
		std::cerr << "[AI Brain] Invalid magic header in " << path << " (expected 'AXIOM_V2')\n";
		return false;
	}

	if (file_vocabulary_checksum)
	{
		*file_vocabulary_checksum = header.vocabulary_checksum;
	}
	if (expected_vocabulary_checksum != 0ULL &&
	    header.vocabulary_checksum != expected_vocabulary_checksum)
	{
		FormatGuard fmt(std::cerr);
		std::cerr << "[AI Brain] Vocabulary checksum mismatch in " << path << ": checkpoint=0x"
		          << std::hex << std::setfill('0') << std::setw(16) << header.vocabulary_checksum
		          << ", vocabulary=0x" << std::setw(16) << expected_vocabulary_checksum
		          << ". Refusing mismatched weights/vocab pair.\n";
		return false;
	}
	return true;
}

bool AI::load_weights(const std::string& path,
                      uint64_t expected_vocabulary_checksum,
                      bool inference_only)
{
	std::ifstream in(path, std::ios::binary);

	if (!in.is_open())
	{
		std::cerr << "[AI Brain] Failed to open weight file: " << path << "\n";
		return false;
	}

	AxiomWeightHeader header {};
	in.read(reinterpret_cast<char*>(&header), sizeof(header));
	if (in.gcount() != static_cast<std::streamsize>(sizeof(header)))
	{
		std::cerr << "[AI Brain] Incomplete or corrupt header in weight file: " << path << "\n";
		return false;
	}

	if (std::memcmp(header.magic, "AXIOM_V2", 8) != 0)
	{
		std::cerr << "[AI Brain] Invalid magic header in " << path << " (expected 'AXIOM_V2')\n";
		return false;
	}

	if (expected_vocabulary_checksum != 0ULL &&
	    header.vocabulary_checksum != expected_vocabulary_checksum)
	{
		FormatGuard fmt(std::cerr);
		std::cerr << "[AI Brain] Vocabulary checksum mismatch in " << path << ": checkpoint=0x"
		          << std::hex << std::setfill('0') << std::setw(16) << header.vocabulary_checksum
		          << ", vocabulary=0x" << std::setw(16) << expected_vocabulary_checksum
		          << ". Refusing mismatched weights/vocab pair.\n";
		return false;
	}

	// Validate model dimensions
	if (header.input_elements_x_total != input_elements_x_total_ ||
	    header.target_elements_y_total != target_elements_y_total_)
	{
		std::cerr << "[AI Brain] Dimension mismatch in " << path << ": file has ("
		          << header.input_elements_x_total << " -> " << header.target_elements_y_total
		          << "), model expects (" << input_elements_x_total_ << " -> "
		          << target_elements_y_total_ << ")\n";
		return false;
	}

	const bool has_legacy_payload = (header.weight_count != 0 || header.bias_count != 0);

	if (has_legacy_payload &&
	    (header.weight_count != input_elements_x_total_ * target_elements_y_total_ ||
	     header.bias_count != target_elements_y_total_))
	{
		std::cerr << "[AI Brain] Element count mismatch in " << path << "\n";
		return false;
	}

	if (header.embedding_dim != 0 && header.embedding_dim != target_elements_y_total_)
	{
		std::cerr << "[AI Brain] Embedding dimension mismatch in " << path << ": file has "
		          << header.embedding_dim << ", model expects " << target_elements_y_total_ << "\n";

		return false;
	}
	if (header.vocab_size > axiom::VOCAB_SIZE)
	{
		std::cerr << "[AI Brain] Vocabulary size " << header.vocab_size << " exceeds maximum "
		          << axiom::VOCAB_SIZE << " in " << path << "\n";
		return false;
	}

	std::vector<float> loaded_weights(header.weight_count);
	std::vector<float> loaded_bias(header.bias_count);
	std::vector<float> loaded_embeddings;

	if (header.weight_count > 0)
	{
		in.read(reinterpret_cast<char*>(loaded_weights.data()),
		        header.weight_count * sizeof(float));

		if (in.gcount() != static_cast<std::streamsize>(header.weight_count * sizeof(float)))
		{
			std::cerr << "[AI Brain] Incomplete weight data in " << path << "\n";
			return false;
		}
	}

	if (header.bias_count > 0)
	{
		in.read(reinterpret_cast<char*>(loaded_bias.data()), header.bias_count * sizeof(float));

		if (in.gcount() != static_cast<std::streamsize>(header.bias_count * sizeof(float)))
		{
			std::cerr << "[AI Brain] Incomplete bias data in " << path << "\n";

			return false;
		}
	}

	if (header.vocab_size > 0 && header.embedding_dim > 0)
	{
		if (header.embedding_dim >
		    (std::numeric_limits<size_t>::max() / sizeof(float)) / header.vocab_size)
		{
			std::cerr << "[AI Brain] Embedding payload size overflow in " << path << "\n";
			return false;
		}
		size_t embedding_count = header.vocab_size * header.embedding_dim;
		loaded_embeddings.resize(embedding_count);
		in.read(reinterpret_cast<char*>(loaded_embeddings.data()), embedding_count * sizeof(float));

		if (in.gcount() != static_cast<std::streamsize>(embedding_count * sizeof(float)))
		{
			std::cerr << "[AI Brain] Incomplete embedding data in " << path << "\n";
			return false;
		}
	}

	auto check_finite = [](const std::vector<float>& vec)
	{
		for (float val : vec)
		{
			if (!std::isfinite(val))
				return false;
		}
		return true;
	};

	if (!check_finite(loaded_weights))
	{
		std::cerr << "[AI Brain] Corrupt weights in " << path
		          << ": contains NaN or Inf. Rejecting load.\n";
		return false;
	}
	if (!check_finite(loaded_bias))
	{
		std::cerr << "[AI Brain] Corrupt biases in " << path
		          << ": contains NaN or Inf. Rejecting load.\n";
		return false;
	}
	if (!check_finite(loaded_embeddings))
	{
		std::cerr << "[AI Brain] Corrupt embeddings in " << path
		          << ": contains NaN or Inf. Rejecting load.\n";
		return false;
	}

	// Read and validate optional transformer payload before mutating live weights
	bool has_xform_payload = false;
	bool has_norm_scales = false;
	uint64_t checkpoint_layer_count = 0;
	uint64_t loaded_embedding_dimension = 0;
	uint64_t loaded_feedforward_dimension = 0;
	struct LayerPayload
	{
		std::vector<float> q, k, v, o;
		std::vector<float> gate, up, down;
		std::vector<float> attention_scale;
		std::vector<float> feedforward_scale;
	};
	std::vector<LayerPayload> loaded_layers;
	std::vector<float> loaded_final_scale;

	uint64_t transformer_magic = 0;
	if (in.read(reinterpret_cast<char*>(&transformer_magic), sizeof(transformer_magic)))
	{
		if (transformer_magic == config::transformer_magic_v1)
		{
			checkpoint_layer_count = 1;
		}
		else if (transformer_magic == config::transformer_magic_v2 || transformer_magic == config::transformer_magic_v3)
		{
			has_norm_scales = (transformer_magic == config::transformer_magic_v3);
			if (!in.read(reinterpret_cast<char*>(&checkpoint_layer_count),
			             sizeof(checkpoint_layer_count)) ||
			    checkpoint_layer_count == 0 || checkpoint_layer_count > 256)
			{
				std::cerr << "[AI Brain] Corrupt transformer layer count in " << path << "\n";
				return false;
			}
		}
		else
		{
			std::cerr << "[AI Brain] Invalid transformer section magic in " << path << "\n";
			return false;
		}

		if (!in.read(reinterpret_cast<char*>(&loaded_embedding_dimension), sizeof(loaded_embedding_dimension)) ||
		    !in.read(reinterpret_cast<char*>(&loaded_feedforward_dimension), sizeof(loaded_feedforward_dimension)) || loaded_embedding_dimension == 0 ||
		    loaded_feedforward_dimension == 0)
		{
			std::cerr << "[AI Brain] Corrupt transformer header in " << path << "\n";
			return false;
		}

		if (target_elements_y_total_ > 0 && loaded_embedding_dimension != target_elements_y_total_)
		{
			std::cerr << "[AI Brain] Transformer dimension mismatch in " << path << ": file has "
			          << loaded_embedding_dimension << ", model expects " << target_elements_y_total_ << "\n";
			return false;
		}

		const uint64_t max_float_elems =
		    static_cast<uint64_t>(std::numeric_limits<size_t>::max() / sizeof(float));
		if (loaded_embedding_dimension > max_float_elems / loaded_embedding_dimension || loaded_feedforward_dimension > max_float_elems / loaded_embedding_dimension)
		{
			std::cerr << "[AI Brain] Transformer dimensions overflow in " << path << "\n";
			return false;
		}

		const size_t dd_elements = static_cast<size_t>(loaded_embedding_dimension * loaded_embedding_dimension);
		const size_t df_elements = static_cast<size_t>(loaded_embedding_dimension * loaded_feedforward_dimension);

		auto read_vec = [&](std::vector<float>& vec) -> bool
		{
			const std::streamsize bytes = static_cast<std::streamsize>(vec.size() * sizeof(float));
			in.read(reinterpret_cast<char*>(vec.data()), bytes);
			return in.gcount() == bytes;
		};

		loaded_final_scale.assign(static_cast<size_t>(loaded_embedding_dimension), 1.0f);
		if (has_norm_scales)
		{
			if (!read_vec(loaded_final_scale) || !check_finite(loaded_final_scale))
			{
				std::cerr << "[AI Brain] Corrupt final RMSNorm scale in " << path << "\n";
				return false;
			}
		}

		loaded_layers.resize(static_cast<size_t>(checkpoint_layer_count));
		for (size_t l = 0; l < static_cast<size_t>(checkpoint_layer_count); ++l)
		{
			auto& lp = loaded_layers[l];
			lp.q.resize(dd_elements);
			lp.k.resize(dd_elements);
			lp.v.resize(dd_elements);
			lp.o.resize(dd_elements);
			lp.gate.resize(df_elements);
			lp.up.resize(df_elements);
			lp.down.resize(df_elements);
			lp.attention_scale.assign(static_cast<size_t>(loaded_embedding_dimension), 1.0f);
			lp.feedforward_scale.assign(static_cast<size_t>(loaded_embedding_dimension), 1.0f);

			if (!read_vec(lp.q) || !read_vec(lp.k) || !read_vec(lp.v) || !read_vec(lp.o) ||
			    !read_vec(lp.gate) || !read_vec(lp.up) || !read_vec(lp.down))
			{
				std::cerr << "[AI Brain] Incomplete transformer payload (layer " << l << ") in "
				          << path << "\n";
				return false;
			}
			if (has_norm_scales &&
			    (!read_vec(lp.attention_scale) || !read_vec(lp.feedforward_scale)))
			{
				std::cerr << "[AI Brain] Incomplete transformer RMSNorm scales (layer " << l
				          << ") in " << path << "\n";
				return false;
			}
			if (!check_finite(lp.q) || !check_finite(lp.k) || !check_finite(lp.v) ||
			    !check_finite(lp.o) || !check_finite(lp.gate) || !check_finite(lp.up) ||
			    !check_finite(lp.down) || !check_finite(lp.attention_scale) ||
			    !check_finite(lp.feedforward_scale))
			{
				std::cerr << "[AI Brain] Corrupt transformer weights (layer " << l << ") in "
				          << path << ": contains NaN or Inf. Rejecting load.\n";
				return false;
			}
		}
		if (in.peek() != std::char_traits<char>::eof())
		{
			std::cerr << "[AI Brain] Trailing unexpected bytes after transformer payload in "
			          << path << "\n";
			return false;
		}
		has_xform_payload = true;
	}
	else if (in.gcount() > 0)
	{
		std::cerr << "[AI Brain] Trailing corrupt bytes after embeddings in " << path << "\n";
		return false;
	}

	if (!has_legacy_payload && !has_xform_payload)
	{
		std::cerr << "[AI Brain] Checkpoint contains neither flat nor transformer weights: " << path
		          << "\n";
		return false;
	}

	if (has_xform_payload && target_elements_y_total_ > 0 && loaded_embedding_dimension != target_elements_y_total_)
	{
		std::cerr << "[AI Brain] Transformer dimension mismatch in " << path << ": file has "
		          << loaded_embedding_dimension << ", model expects " << target_elements_y_total_ << "\n";
		return false;
	}

	// All CPU validations (magic, checksum, dimensions, payload finiteness) succeeded.
	// Release resident VRAM before allocating new buffers to avoid 2x VRAM double-allocation OOM.
	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);
	if (compute_stream_)
	{
		sync_cuda_stream(compute_stream_);
	}
	release_trained_cache();
	free_training_layers();
	enable_transformer = false;
	if (!loaded_embeddings.empty())
	{
		free_gpu_embeddings(&gpu_embeddings);
		std::vector<float>().swap(host_embeddings);
	}
	if (has_legacy_payload)
	{
		free_legacy_gpu_weights(&gpu_weights);
	}
	else
	{
		release_legacy_weights();
	}

	GpuEmbeddings staged_embeddings {};
	bool used_staged_embeddings = false;
	std::vector<GpuWeights> staged_layers;
	std::vector<GpuActivations> staged_acts;

	auto rollback_staged = [&]()
	{
		if (used_staged_embeddings)
		{
			free_gpu_embeddings(&staged_embeddings);
		}
		for (auto& w : staged_layers)
		{
			free_gpu_weights(&w);
		}
		for (auto& a : staged_acts)
		{
			free_gpu_activations(&a);
		}
	};

	const bool allocate_optimizer_states = !inference_only;
	if (!loaded_embeddings.empty())
	{
		if (!allocate_gpu_embeddings(
		        &staged_embeddings, header.vocab_size, header.embedding_dim, allocate_optimizer_states))
		{
			std::cerr << "[AI Brain] Failed to allocate GPU embeddings for checkpoint.\n";
			return false;
		}
		used_staged_embeddings = true;
		if (!upload_embeddings(loaded_embeddings.data(), &staged_embeddings, compute_stream_))
		{
			std::cerr << "[AI Brain] Failed to upload checkpoint embeddings to GPU VRAM.\n";
			rollback_staged();
			return false;
		}
		if (has_xform_payload && !loaded_final_scale.empty() &&
		    staged_embeddings.embedding_dim == loaded_final_scale.size())
		{
			if (!upload_final_scale(loaded_final_scale.data(), &staged_embeddings))
			{
				std::cerr << "[AI Brain] Failed to upload final RMSNorm scale to GPU VRAM.\n";
				rollback_staged();
				return false;
			}
		}
	}

	if (has_xform_payload)
	{
		const size_t loaded_layer_count = static_cast<size_t>(checkpoint_layer_count);
		staged_layers.resize(loaded_layer_count);
		staged_acts.resize(loaded_layer_count);
		for (size_t l = 0; l < loaded_layer_count; ++l)
		{
			if (!allocate_transformer_weights(
			        &staged_layers[l],
			        static_cast<size_t>(loaded_embedding_dimension),
			        static_cast<size_t>(loaded_feedforward_dimension),
			        loaded_layer_count,
			        config::transformer_random_seed + static_cast<uint32_t>(l),
			        allocate_optimizer_states))
			{
				std::cerr << "[AI Brain] Failed to allocate transformer layer " << l
				          << " for checkpoint.\n";
				rollback_staged();
				return false;
			}
			const auto& lp = loaded_layers[l];
			if (!upload_transformer_weights(&staged_layers[l],
			                                lp.q.data(),
			                                lp.k.data(),
			                                lp.v.data(),
			                                lp.o.data(),
			                                lp.gate.data(),
			                                lp.up.data(),
			                                lp.down.data(),
			                                static_cast<size_t>(loaded_embedding_dimension),
			                                static_cast<size_t>(loaded_feedforward_dimension)) ||
			    !upload_norm_scales(lp.attention_scale.data(),
			                        lp.feedforward_scale.data(),
			                        &staged_layers[l],
			                        static_cast<size_t>(loaded_embedding_dimension)))
			{
				std::cerr << "[AI Brain] Failed to upload transformer layer " << l
				          << " weights from checkpoint.\n";
				rollback_staged();
				return false;
			}
			staged_layers[l].step_count = 0;
		}
	}

	// Upload legacy flat weights if present (still before releasing live transformer/embedding state)
	if (has_legacy_payload)
	{
		if (!Transfer::upload_weights(
		        loaded_weights, loaded_bias, pending_steps_, gpu_weights, gpu_activations))
		{
			std::cerr << "[AI Brain] Failed to upload loaded flat weights to GPU VRAM.\n";
			rollback_staged();
			return false;
		}
		host_weights = std::move(loaded_weights);
		host_bias = std::move(loaded_bias);
	}
	if (!has_legacy_payload)
	{
		float stale_loss = 0.0f;
		download_loss(&gpu_activations, &stale_loss);
		pending_steps_ = 0;
	}

	// Commit new GPU embeddings & transformer layers
	if (used_staged_embeddings)
	{
		gpu_embeddings = staged_embeddings;
		vocab_size = header.vocab_size;
		embedding_dim = header.embedding_dim;
		if (inference_only)
		{
			std::vector<float>().swap(host_embeddings);
		}
		else
		{
			host_embeddings = std::move(loaded_embeddings);
		}
	}

	if (has_xform_payload)
	{
		const size_t loaded_layer_count = static_cast<size_t>(checkpoint_layer_count);
		embedding_dim = static_cast<size_t>(loaded_embedding_dimension);
		ffn_dimension = static_cast<size_t>(loaded_feedforward_dimension);
		transformer_layer_count = loaded_layer_count;
		enable_transformer = true;
		layer_weights = std::move(staged_layers);
		layer_activations = std::move(staged_acts);
		const TransformerLayout layout = resolve_transformer_layout();
		num_heads = layout.head_count;
		gpu_weights.step_count = 0;
		std::cout << "[AI Brain] Loaded " << loaded_layer_count
		          << "-layer transformer attention & SwiGLU weights from checkpoint.\n";
	}
	else
	{
		enable_transformer = false;
	}

	accumulation_micro_step = 0;
	pending_optimizer_steps_ = 0;
	vocabulary_checksum = header.vocabulary_checksum;
	release_trained_cache();

	std::cout << "[AI Brain] Successfully loaded weights and embeddings from " << path
	          << " and synced to GPU.\n"
	          << std::flush;
	return true;
}

bool AI::build_transformer_block(size_t hidden_dim,
                                 size_t heads,
                                 size_t feedforward_dimension,
                                 size_t transformer_layer_count,
                                 uint32_t transformer_randomizer_seed,
                                 bool allocate_optimizer_states)
{
	if (hidden_dim == 0 || heads == 0 || feedforward_dimension == 0 ||
	    transformer_layer_count == 0 || transformer_randomizer_seed == 0)
		return false;

	free_training_layers();

	this->num_heads = heads;
	this->ffn_dimension = feedforward_dimension;
	this->transformer_layer_count = transformer_layer_count;
	this->enable_transformer = true;

	layer_weights.resize(transformer_layer_count);
	layer_activations.resize(transformer_layer_count);

	for (size_t l = 0; l < transformer_layer_count; ++l)
	{
		if (!allocate_transformer_weights(&layer_weights[l],
		                                  hidden_dim,
		                                  feedforward_dimension,
		                                  transformer_layer_count,
		                                  transformer_randomizer_seed + static_cast<uint32_t>(l),
		                                  allocate_optimizer_states))
		{
			free_training_layers();
			return false;
		}
		layer_weights[l].step_count = 0;
	}

	return true;
}

bool AI::forward_transformer(std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length)
{
	if (hidden_states.empty() || sequence_length == 0 || layer_weights.empty() ||
	    layer_weights[0].d_query_weights == nullptr ||
	    (hidden_states.size() % sequence_length) != 0)
		return false;
	const size_t hidden_dim = hidden_states.size() / sequence_length;
	const TransformerLayout layout = resolve_transformer_layout();
	if (hidden_dim != layer_weights[0].transformer_dim)
		return false;

	size_t bytes = hidden_states.size() * sizeof(std::bfloat16_t);
	void* d_temp = allocate_device_memory(bytes);
	if (!d_temp)
		return false;
	upload_device_buffer(d_temp, hidden_states.data(), bytes);

	bool ok = true;
	for (size_t l = 0; l < layer_weights.size(); ++l)
	{
		if (!transformer_forward_block(d_temp,
		                               &layer_weights[l],
		                               &layer_activations[l],
		                               sequence_length,
		                               hidden_dim,
		                               layout.head_count,
		                               layout.feedforward_dimension,
		                               0))
		{
			ok = false;
			break;
		}
	}
	if (ok)
	{
		download_device_buffer(hidden_states.data(), d_temp, bytes);
	}

	free_device_memory(d_temp);

	return ok;
}

bool AI::backward_transformer(const std::vector<float>& grad_output,
                              std::vector<float>& grad_input,
                              const std::vector<std::bfloat16_t>& hidden_states,
                              size_t sequence_length,
                              float learning_rate)
{
	(void)hidden_states;
	if (grad_output.empty() || sequence_length == 0 || layer_weights.empty() ||
	    layer_weights[0].d_query_weights == nullptr || (grad_output.size() % sequence_length) != 0)
		return false;
	const size_t hidden_dim = grad_output.size() / sequence_length;
	const TransformerLayout layout = resolve_transformer_layout();
	if (hidden_dim != layer_weights[0].transformer_dim)
		return false;
	grad_input.resize(grad_output.size());

	size_t f_bytes = grad_output.size() * sizeof(float);
	void* d_grad_out = allocate_device_memory(f_bytes);
	if (!d_grad_out)
		return false;

	upload_device_buffer(d_grad_out, grad_output.data(), f_bytes);

	bool ok = true;
	for (size_t idx = layer_weights.size(); idx-- > 0;)
	{
		if (!transformer_backward_block(d_grad_out,
		                                d_grad_out,
		                                nullptr,
		                                &layer_weights[idx],
		                                &layer_activations[idx],
		                                sequence_length,
		                                hidden_dim,
		                                layout.head_count,
		                                layout.feedforward_dimension,
		                                learning_rate,
		                                0,
		                                true,
		                                &layer_activations[0]))
		{
			ok = false;
			break;
		}
	}
	if (ok)
	{
		download_device_buffer(grad_input.data(), d_grad_out, f_bytes);
	}
	free_device_memory(d_grad_out);
	return ok;
}

bool AI::build_expert_layers(size_t hidden_dim,
                             size_t feedforward_dimension,
                             size_t num_experts)
{
	if (hidden_dim == 0 || feedforward_dimension == 0 || num_experts == 0)
		return false;
	this->ffn_dimension = feedforward_dimension;
	return allocate_expert_weights(
	    &gpu_weights, hidden_dim, feedforward_dimension, num_experts);
}

bool AI::forward_mixture_experts(std::vector<std::bfloat16_t>& hidden_states,
                                 size_t sequence_length,
                                 std::vector<int>& routing_histogram)
{
	if (hidden_states.empty() || sequence_length == 0 || gpu_weights.d_router_weights == nullptr)
		return false;

	size_t hidden_dim = hidden_states.size() / sequence_length;
	size_t bytes = hidden_states.size() * sizeof(std::bfloat16_t);

	void* d_temp = allocate_device_memory(bytes);
	if (!d_temp)
		return false;
	upload_device_buffer(d_temp, hidden_states.data(), bytes);

	bool ok = ::forward_mixture_experts(
	    d_temp, &gpu_weights, &gpu_activations, sequence_length, hidden_dim, ffn_dimension, 0);
	if (ok)
	{
		download_device_buffer(hidden_states.data(), d_temp, bytes);
		routing_histogram.resize(gpu_weights.expert_count, 0);
		download_expert_counts(
		    &gpu_activations, routing_histogram.data(), gpu_weights.expert_count);
	}
	free_device_memory(d_temp);
	return ok;
}

bool AI::verify_routing_balance(const std::vector<int>& routing_histogram,
                                size_t total_tokens,
                                size_t num_experts)
{
	if (routing_histogram.size() != num_experts || total_tokens == 0 || num_experts == 0)
		return false;

	int sum_tokens = 0;
	int min_tokens = routing_histogram[0];
	int max_tokens = routing_histogram[0];

	for (int count : routing_histogram)
	{
		sum_tokens += count;
		if (count < min_tokens)
			min_tokens = count;
		if (count > max_tokens)
			max_tokens = count;
	}

	// Each token is routed to exactly 2 experts
	if (sum_tokens != static_cast<int>(total_tokens * 2))
		return false;

	// Zero dead experts allowed
	if (min_tokens <= 0)
		return false;

	// Maximum load imbalance ratio must be within reasonable bound (< 3.0x average)
	float avg_load = static_cast<float>(sum_tokens) / static_cast<float>(num_experts);
	float max_ratio = static_cast<float>(max_tokens) / avg_load;

	return max_ratio < 3.0f;
}
