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
    : input_elements_x_total(axiom::FAN_IN_DIM),
      target_elements_y_total(axiom::TOKEN_DIM),
      weight_min(config::weight_min),
      weight_max(config::weight_max)
{
	vocab_size = config::default_vocab_size;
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
    : input_elements_x_total(input_elements_x_total),
      target_elements_y_total(target_elements_y_total),
      weight_min(weight_min),
      weight_max(weight_max)
{
	if (allocate_legacy_flat)
	{
		elements.weight_elements = input_elements_x_total * target_elements_y_total;
		elements.bias_elements = target_elements_y_total;
		host_weights.resize(elements.weight_elements);
		host_bias.resize(elements.bias_elements);
	}
	else
	{
		elements.weight_elements = 0;
		elements.bias_elements = 0;
	}

	vocab_size = config::default_vocab_size;
	embedding_dim = target_elements_y_total;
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

	// Uniform distribution between weight_min and weight_max
	std::uniform_real_distribution<float> dis(weight_min, weight_max);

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
	pending_optimizer_steps = 0;

	if (enable_transformer)
	{
		if (layer_weights.empty())
		{
			const TransformerLayout layout = resolve_transformer_layout();
			uint32_t seed_base =
			    config::default_transformer_randomizer_seed + (random_seed++ * 257U);
			if (seed_base == 0U)
				seed_base = 1U;
			if (!build_transformer_block(layout.model_dimension,
			                             layout.head_count,
			                             layout.feedforward_dimension,
			                             layout.layer_count,
			                             seed_base))
			{
				std::cerr << "[AI Brain] Warning: failed to rebuild transformer layers on reset.\n";
			}
		}
		else
		{
			const size_t layer_count = layer_weights.size();
			const uint32_t seed_base =
			    config::default_transformer_randomizer_seed + (random_seed++ * 257U);
			for (size_t l = 0; l < layer_count; ++l)
			{
				if (layer_weights[l].d_query_weights != nullptr)
				{
					uint32_t layer_seed = seed_base + static_cast<uint32_t>(l);
					if (layer_seed == 0U)
						layer_seed = 1U;
					if (!allocate_transformer_weights(&layer_weights[l],
					                                  layer_weights[l].transformer_dim,
					                                  layer_weights[l].transformer_ffn,
					                                  layer_count,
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
	layout.model_dimension = (embedding_dim > 0)
	                             ? embedding_dim
	                             : ((target_elements_y_total > 0) ? target_elements_y_total
	                                                              : axiom::TOKEN_DIM);

	const size_t dim = layout.model_dimension;
	auto valid_head_count = [dim](size_t candidate) -> bool
	{
		return candidate > 0 && (dim % candidate) == 0 &&
		       (dim / candidate) <= axiom::MAX_HEAD_DIM;
	};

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
		layout.layer_count = layer_weights.size();
	}
	else if (training_layers > 0)
	{
		layout.layer_count = training_layers;
	}
	else
	{
		layout.layer_count = config::default_training_layers;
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
	release_inference_model();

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
		        host_weights, host_bias, pending_steps, gpu_weights, gpu_activations))
		{
			return false;
		}
	}
	else
	{
		float stale_loss = 0.0f;
		download_loss(&gpu_activations, &stale_loss);
		pending_steps = 0;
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

bool AI::ensure_training_embeddings(bool populate_host)
{
	if (vocab_size == 0)
		vocab_size = config::default_vocab_size;
	if (vocab_size > axiom::VOCAB_SIZE)
		vocab_size = axiom::VOCAB_SIZE;
	if (embedding_dim == 0)
		embedding_dim = (target_elements_y_total > 0) ? target_elements_y_total : axiom::TOKEN_DIM;

	const size_t total_elements = vocab_size * embedding_dim;
	const bool gpu_ready =
	    (gpu_embeddings.d_table != nullptr && gpu_embeddings.d_table_master != nullptr &&
	     gpu_embeddings.vocab_size == vocab_size && gpu_embeddings.embedding_dim == embedding_dim);

	if (!gpu_ready)
	{
		if (!allocate_gpu_embeddings(&gpu_embeddings, vocab_size, embedding_dim))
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

	if (populate_host && host_embeddings.size() != total_elements)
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

bool AI::resize_vocabulary(size_t new_vocab_size)
{
	if (new_vocab_size == 0)
		return false;
	const size_t aligned_vocab = std::min<size_t>(
	    axiom::VOCAB_SIZE,
	    std::max<size_t>(config::default_vocab_size, ((new_vocab_size + 7U) / 8U) * 8U));
	if (embedding_dim == 0)
		embedding_dim = (target_elements_y_total > 0) ? target_elements_y_total : axiom::TOKEN_DIM;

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
		std::memcpy(
		    merged.data(), old_table.data(), copy_rows * embedding_dim * sizeof(float));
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

	const size_t layer_count = layer_weights.size();
	const size_t dim = layer_weights[0].transformer_dim;
	const size_t vocab_bound = (active_vocab_size > 0 && active_vocab_size <= vocab_size)
	                               ? active_vocab_size
	                               : vocab_size;
	if (dim == 0 || vocab_bound == 0)
	{
		return false;
	}

	const bool kv_ready = (trained_key_caches.size() == layer_count &&
	                       trained_value_caches.size() == layer_count &&
	                       trained_cache_capacity >= max_seq_len && trained_cache_dim == dim);
	if (!kv_ready)
	{
		release_trained_cache();
		const size_t cache_bytes = max_seq_len * dim * sizeof(uint16_t);
		trained_key_caches.assign(layer_count, nullptr);
		trained_value_caches.assign(layer_count, nullptr);
		for (size_t l = 0; l < layer_count; ++l)
		{
			trained_key_caches[l] = allocate_device_memory(cache_bytes);
			trained_value_caches[l] = allocate_device_memory(cache_bytes);
			if (!trained_key_caches[l] || !trained_value_caches[l])
			{
				release_trained_cache();
				return false;
			}
		}
		trained_cache_capacity = max_seq_len;
		trained_cache_dim = dim;
	}

	if (!trained_logits_buffer || trained_logits_capacity < vocab_bound)
	{
		if (trained_logits_buffer)
		{
			free_device_memory(trained_logits_buffer);
			trained_logits_buffer = nullptr;
			trained_logits_capacity = 0;
		}
		trained_logits_buffer = allocate_device_memory(vocab_bound * sizeof(float));
		if (!trained_logits_buffer)
		{
			release_trained_cache();
			return false;
		}
		trained_logits_capacity = vocab_bound;
	}

	return true;
}

void AI::release_trained_cache()
{
	for (void* ptr : trained_key_caches)
	{
		if (ptr)
			free_device_memory(ptr);
	}
	for (void* ptr : trained_value_caches)
	{
		if (ptr)
			free_device_memory(ptr);
	}
	trained_key_caches.clear();
	trained_value_caches.clear();
	trained_cache_capacity = 0;
	trained_cache_dim = 0;

	if (trained_logits_buffer)
	{
		free_device_memory(trained_logits_buffer);
		trained_logits_buffer = nullptr;
		trained_logits_capacity = 0;
	}
}

bool AI::step_trained_transformer(uint32_t token_id,
                                  size_t token_pos,
                                  std::vector<float>* out_logits)
{
	if (!enable_transformer || layer_weights.empty() || gpu_embeddings.d_table == nullptr)
	{
		return false;
	}
	if (token_pos >= trained_cache_capacity)
	{
		return false;
	}

	const TransformerLayout layout = resolve_transformer_layout();
	const size_t vocab_bound = (active_vocab_size > 0 && active_vocab_size <= vocab_size)
	                               ? active_vocab_size
	                               : vocab_size;
	gpu_embeddings.active_vocab_size = vocab_bound;
	gpu_embeddings.temperature = config::default_gpu_embedding_temperature;

	float* logits_ptr = out_logits ? static_cast<float*>(trained_logits_buffer) : nullptr;
	if (out_logits && (!logits_ptr || trained_logits_capacity < vocab_bound))
	{
		return false;
	}

	if (!forward_trained_step(token_id,
	                          static_cast<int>(token_pos),
	                          &gpu_embeddings,
	                          layer_weights.data(),
	                          layer_weights.size(),
	                          layout.head_count,
	                          layout.feedforward_dimension,
	                          trained_key_caches.data(),
	                          trained_value_caches.data(),
	                          trained_cache_capacity,
	                          &gpu_activations,
	                          logits_ptr,
	                          compute_stream_))
	{
		return false;
	}

	if (out_logits)
	{
		sync_cuda_stream(compute_stream_);
		out_logits->resize(vocab_bound);
		if (!download_device_buffer(
		        out_logits->data(), trained_logits_buffer, vocab_bound * sizeof(float)))
		{
			return false;
		}
	}
	return true;
}

void AI::release_inference_model()
{
	void** device_buffers[] = {&d_weights_arena_,
	                           &d_residual_stream_, &d_normed_x_, &d_q_, &d_k_, &d_v_,
	                           &d_attn_out_, &d_proj_tmp_, &d_gate_buf_, &d_up_buf_, &d_act_buf_,
	                           &d_pred_id_, &d_logits_, &d_block_table_};
	for (void** ptr : device_buffers)
	{
		if (*ptr)
		{
			free_device_memory(*ptr);
			*ptr = nullptr;
		}
	}
	for (void* ptr : d_k_cache_)
	{
		if (ptr)
			free_device_memory(ptr);
	}
	for (void* ptr : d_v_cache_)
	{
		if (ptr)
			free_device_memory(ptr);
	}
	d_k_cache_.clear();
	d_v_cache_.clear();
	d_embed_tokens_ = nullptr;
	d_final_norm_weight_ = nullptr;
	d_lm_head_weight_ = nullptr;
	layers_.clear();
	cached_tokens_.clear();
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

	LegacyWeightHeader base_header {};
	in.read(reinterpret_cast<char*>(&base_header), sizeof(base_header));
	if (in.gcount() != static_cast<std::streamsize>(sizeof(base_header)))
	{
		std::cerr << "[AI Brain] Incomplete or corrupt header in weight file: " << path << "\n";
		return false;
	}

	if (std::memcmp(base_header.magic, "AXIOM_V2", 8) == 0)
	{
		uint64_t stored_checksum = 0ULL;
		in.read(reinterpret_cast<char*>(&stored_checksum), sizeof(stored_checksum));
		if (in.gcount() != static_cast<std::streamsize>(sizeof(stored_checksum)))
		{
			std::cerr << "[AI Brain] Incomplete AXIOM_V2 header in weight file: " << path << "\n";
			return false;
		}
		if (file_vocabulary_checksum)
		{
			*file_vocabulary_checksum = stored_checksum;
		}
		if (expected_vocabulary_checksum != 0ULL && stored_checksum != expected_vocabulary_checksum)
		{
			FormatGuard fmt(std::cerr);
			std::cerr << "[AI Brain] Vocabulary checksum mismatch in " << path
			          << ": checkpoint=0x" << std::hex << std::setfill('0') << std::setw(16)
			          << stored_checksum << ", vocabulary=0x" << std::setw(16)
			          << expected_vocabulary_checksum
			          << ". Refusing mismatched weights/vocab pair.\n";
			return false;
		}
		return true;
	}

	if (std::memcmp(base_header.magic, "AXIOM_V1", 8) == 0)
	{
		if (expected_vocabulary_checksum != 0ULL)
		{
			std::cerr << "[AI Brain] Legacy AXIOM_V1 checkpoint " << path
			          << " has no vocabulary checksum; re-save to upgrade to AXIOM_V2.\n";
		}
		return true;
	}

	std::cerr << "[AI Brain] Invalid magic header in " << path
	          << " (expected 'AXIOM_V2' or 'AXIOM_V1')\n";
	return false;
}

bool AI::load_weights(const std::string& path, uint64_t expected_vocabulary_checksum)
{
	std::ifstream in(path, std::ios::binary);

	if (!in.is_open())
	{
		std::cerr << "[AI Brain] Failed to open weight file: " << path << "\n";
		return false;
	}

	LegacyWeightHeader base_header {};
	in.read(reinterpret_cast<char*>(&base_header), sizeof(base_header));
	if (in.gcount() != static_cast<std::streamsize>(sizeof(base_header)))
	{
		std::cerr << "[AI Brain] Incomplete or corrupt header in weight file: " << path << "\n";
		return false;
	}

	AxiomWeightHeader header {};
	std::memcpy(header.magic, base_header.magic, 8);
	header.input_elements_x_total = base_header.input_elements_x_total;
	header.target_elements_y_total = base_header.target_elements_y_total;
	header.weight_count = base_header.weight_count;
	header.bias_count = base_header.bias_count;
	header.vocab_size = base_header.vocab_size;
	header.embedding_dim = base_header.embedding_dim;
	header.vocabulary_checksum = 0ULL;

	// Validate magic bytes (AXIOM_V2 stores 64-bit vocabulary checksum; AXIOM_V1 is legacy 56-byte)
	if (std::memcmp(header.magic, "AXIOM_V2", 8) == 0)
	{
		in.read(reinterpret_cast<char*>(&header.vocabulary_checksum),
		        sizeof(header.vocabulary_checksum));
		if (in.gcount() != static_cast<std::streamsize>(sizeof(header.vocabulary_checksum)))
		{
			std::cerr << "[AI Brain] Incomplete AXIOM_V2 header in weight file: " << path << "\n";
			return false;
		}
		if (expected_vocabulary_checksum != 0ULL &&
		    header.vocabulary_checksum != expected_vocabulary_checksum)
		{
			FormatGuard fmt(std::cerr);
			std::cerr << "[AI Brain] Vocabulary checksum mismatch in " << path
			          << ": checkpoint=0x" << std::hex << std::setfill('0') << std::setw(16)
			          << header.vocabulary_checksum << ", vocabulary=0x" << std::setw(16)
			          << expected_vocabulary_checksum
			          << ". Refusing mismatched weights/vocab pair.\n";
			return false;
		}
	}
	else if (std::memcmp(header.magic, "AXIOM_V1", 8) == 0)
	{
		if (expected_vocabulary_checksum != 0ULL)
		{
			std::cerr << "[AI Brain] Legacy AXIOM_V1 checkpoint " << path
			          << " has no vocabulary checksum; re-save to upgrade to AXIOM_V2.\n";
		}
	}
	else
	{
		std::cerr << "[AI Brain] Invalid magic header in " << path
		          << " (expected 'AXIOM_V2' or 'AXIOM_V1')\n";
		return false;
	}

	// Validate model dimensions
	if (header.input_elements_x_total != input_elements_x_total ||
	    header.target_elements_y_total != target_elements_y_total)
	{
		std::cerr << "[AI Brain] Dimension mismatch in " << path << ": file has ("
		          << header.input_elements_x_total << " -> " << header.target_elements_y_total
		          << "), model expects (" << input_elements_x_total << " -> "
		          << target_elements_y_total << ")\n";
		return false;
	}

	const bool has_legacy_payload = (header.weight_count != 0 || header.bias_count != 0);

	if (has_legacy_payload &&
	    (header.weight_count != input_elements_x_total * target_elements_y_total ||
	     header.bias_count != target_elements_y_total))
	{
		std::cerr << "[AI Brain] Element count mismatch in " << path << "\n";
		return false;
	}

	if (header.embedding_dim != 0 && header.embedding_dim != target_elements_y_total)
	{
		std::cerr << "[AI Brain] Embedding dimension mismatch in " << path << ": file has "
		          << header.embedding_dim << ", model expects " << target_elements_y_total << "\n";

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
	uint64_t xform_layers = 0;
	uint64_t xform_dim = 0;
	uint64_t xform_ffn = 0;
	struct LayerPayload
	{
		std::vector<float> q, k, v, o;
		std::vector<float> gate, up, down;
		std::vector<float> attention_scale;
		std::vector<float> feedforward_scale;
	};
	std::vector<LayerPayload> loaded_layers;
	std::vector<float> loaded_final_scale;

	uint64_t xform_magic = 0;
	if (in.read(reinterpret_cast<char*>(&xform_magic), sizeof(xform_magic)))
	{
		if (xform_magic == config::xform_magic)
		{
			xform_layers = 1;
		}
		else if (xform_magic == config::xform_v2_magic || xform_magic == config::xform_v3_magic)
		{
			has_norm_scales = (xform_magic == config::xform_v3_magic);
			if (!in.read(reinterpret_cast<char*>(&xform_layers), sizeof(xform_layers)) ||
			    xform_layers == 0 || xform_layers > 256)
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

		if (!in.read(reinterpret_cast<char*>(&xform_dim), sizeof(xform_dim)) ||
		    !in.read(reinterpret_cast<char*>(&xform_ffn), sizeof(xform_ffn)) || xform_dim == 0 ||
		    xform_ffn == 0)
		{
			std::cerr << "[AI Brain] Corrupt transformer header in " << path << "\n";
			return false;
		}

		if (target_elements_y_total > 0 && xform_dim != target_elements_y_total)
		{
			std::cerr << "[AI Brain] Transformer dimension mismatch in " << path << ": file has "
			          << xform_dim << ", model expects " << target_elements_y_total << "\n";
			return false;
		}

		const uint64_t max_float_elems =
		    static_cast<uint64_t>(std::numeric_limits<size_t>::max() / sizeof(float));
		if (xform_dim > max_float_elems / xform_dim || xform_ffn > max_float_elems / xform_dim)
		{
			std::cerr << "[AI Brain] Transformer dimensions overflow in " << path << "\n";
			return false;
		}

		const size_t dd_elements = static_cast<size_t>(xform_dim * xform_dim);
		const size_t df_elements = static_cast<size_t>(xform_dim * xform_ffn);

		auto read_vec = [&](std::vector<float>& vec) -> bool
		{
			const std::streamsize bytes = static_cast<std::streamsize>(vec.size() * sizeof(float));
			in.read(reinterpret_cast<char*>(vec.data()), bytes);
			return in.gcount() == bytes;
		};

		loaded_final_scale.assign(static_cast<size_t>(xform_dim), 1.0f);
		if (has_norm_scales)
		{
			if (!read_vec(loaded_final_scale) || !check_finite(loaded_final_scale))
			{
				std::cerr << "[AI Brain] Corrupt final RMSNorm scale in " << path << "\n";
				return false;
			}
		}

		loaded_layers.resize(static_cast<size_t>(xform_layers));
		for (size_t l = 0; l < static_cast<size_t>(xform_layers); ++l)
		{
			auto& lp = loaded_layers[l];
			lp.q.resize(dd_elements);
			lp.k.resize(dd_elements);
			lp.v.resize(dd_elements);
			lp.o.resize(dd_elements);
			lp.gate.resize(df_elements);
			lp.up.resize(df_elements);
			lp.down.resize(df_elements);
			lp.attention_scale.assign(static_cast<size_t>(xform_dim), 1.0f);
			lp.feedforward_scale.assign(static_cast<size_t>(xform_dim), 1.0f);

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
		has_xform_payload = true;
	}

	if (!has_legacy_payload && !has_xform_payload)
	{
		std::cerr << "[AI Brain] Checkpoint contains neither flat nor transformer weights: " << path
		          << "\n";
		return false;
	}

	if (has_xform_payload && target_elements_y_total > 0 && xform_dim != target_elements_y_total)
	{
		std::cerr << "[AI Brain] Transformer dimension mismatch in " << path << ": file has "
		          << xform_dim << ", model expects " << target_elements_y_total << "\n";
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
	release_inference_model();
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

	if (!loaded_embeddings.empty())
	{
		if (!allocate_gpu_embeddings(&staged_embeddings, header.vocab_size, header.embedding_dim))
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
		const size_t layer_count = static_cast<size_t>(xform_layers);
		staged_layers.resize(layer_count);
		staged_acts.resize(layer_count);
		for (size_t l = 0; l < layer_count; ++l)
		{
			if (!allocate_transformer_weights(
			        &staged_layers[l],
			        static_cast<size_t>(xform_dim),
			        static_cast<size_t>(xform_ffn),
			        layer_count,
			        config::default_transformer_randomizer_seed + static_cast<uint32_t>(l)))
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
			                                static_cast<size_t>(xform_dim),
			                                static_cast<size_t>(xform_ffn)) ||
			    !upload_norm_scales(lp.attention_scale.data(),
			                        lp.feedforward_scale.data(),
			                        &staged_layers[l],
			                        static_cast<size_t>(xform_dim)))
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
		        loaded_weights, loaded_bias, pending_steps, gpu_weights, gpu_activations))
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
		pending_steps = 0;
	}

	// Commit new GPU embeddings & transformer layers
	if (used_staged_embeddings)
	{
		gpu_embeddings = staged_embeddings;
		vocab_size = header.vocab_size;
		embedding_dim = header.embedding_dim;
		host_embeddings = std::move(loaded_embeddings);
	}

	if (has_xform_payload)
	{
		const size_t layer_count = static_cast<size_t>(xform_layers);
		embedding_dim = static_cast<size_t>(xform_dim);
		ffn_dimension = static_cast<size_t>(xform_ffn);
		training_layers = layer_count;
		enable_transformer = true;
		layer_weights = std::move(staged_layers);
		layer_activations = std::move(staged_acts);
		const TransformerLayout layout = resolve_transformer_layout();
		num_heads = layout.head_count;
		gpu_weights.step_count = 0;
		std::cout << "[AI Brain] Loaded " << layer_count
		          << "-layer transformer attention & SwiGLU weights from checkpoint.\n";
	}
	else
	{
		enable_transformer = false;
	}

	accumulation_micro_step = 0;
	pending_optimizer_steps = 0;
	vocabulary_checksum = header.vocabulary_checksum;
	release_trained_cache();

	std::cout << "[AI Brain] Successfully loaded weights and embeddings from " << path
	          << " and synced to GPU.\n"
	          << std::flush;
	return true;
}

bool AI::build_transformer_block(size_t hidden_dim,
                                 size_t heads,
                                 size_t feedforward_network_dimension,
                                 size_t transformer_layer_count,
                                 uint32_t transformer_randomizer_seed)
{
	if (hidden_dim == 0 || heads == 0 || feedforward_network_dimension == 0 ||
	    transformer_layer_count == 0 || transformer_randomizer_seed == 0)
		return false;

	free_training_layers();

	this->num_heads = heads;
	this->ffn_dimension = feedforward_network_dimension;
	this->training_layers = transformer_layer_count;
	this->enable_transformer = true;

	layer_weights.resize(transformer_layer_count);
	layer_activations.resize(transformer_layer_count);

	for (size_t l = 0; l < transformer_layer_count; ++l)
	{
		if (!allocate_transformer_weights(
		        &layer_weights[l],
		        hidden_dim,
		        feedforward_network_dimension,
		        transformer_layer_count,
		        transformer_randomizer_seed + static_cast<uint32_t>(l)))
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
	    layer_weights[0].d_query_weights == nullptr ||
	    (grad_output.size() % sequence_length) != 0)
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
                             size_t feedforward_network_dimension,
                             size_t num_experts)
{
	if (hidden_dim == 0 || feedforward_network_dimension == 0 || num_experts == 0)
		return false;
	this->ffn_dimension = feedforward_network_dimension;
	return allocate_expert_weights(
	    &gpu_weights, hidden_dim, feedforward_network_dimension, num_experts);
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

bool AI::load_vocabulary(const std::string& vocab_path)
{
	std::ifstream file(vocab_path, std::ios::binary);
	if (!file.is_open())
	{
		std::cerr << "[Axiom Engine] Failed to open vocab file: " << vocab_path << "\n";
		return false;
	}
	uint32_t count = 0;
	if (!file.read(reinterpret_cast<char*>(&count), sizeof(uint32_t)) || count > 2000000U)
	{
		return false;
	}
	axiom_vocab_.clear();
	axiom_reverse_vocab_.clear();
	axiom_vocab_.reserve(count);
	axiom_reverse_vocab_.reserve(count);

	for (uint32_t i = 0; i < count; ++i)
	{
		uint32_t token_id = 0;
		uint32_t str_len = 0;
		if (!file.read(reinterpret_cast<char*>(&token_id), sizeof(uint32_t)))
			break;
		if (!file.read(reinterpret_cast<char*>(&str_len), sizeof(uint32_t)) || str_len > 1048576U)
			break;
		std::string token_str(str_len, '\0');
		if (str_len > 0)
		{
			if (!file.read(&token_str[0], str_len))
				break;
		}
		axiom_vocab_[token_str] = token_id;
		axiom_reverse_vocab_[token_id] = token_str;
	}
	std::cout << "[Axiom Engine] Successfully loaded " << axiom_vocab_.size()
	          << " vocabulary entries.\n";
	return !axiom_vocab_.empty();
}

bool AI::load_axiom_model_mmap(const char* filepath)
{
	if (!filepath || filepath[0] == '\0')
	{
		std::cerr << "[Axiom Engine] Empty model file path.\n";
		return false;
	}

	struct MappedReadOnlyFile
	{
		const uint8_t* data = nullptr;
		size_t size = 0;
#ifdef _WIN32
		HANDLE file_handle = INVALID_HANDLE_VALUE;
		HANDLE map_handle = nullptr;
#else
		int fd = -1;
#endif

		bool open_map(const char* path)
		{
#ifdef _WIN32
			const int wide_len =
			    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
			if (wide_len > 0)
			{
				std::wstring wide_path(static_cast<size_t>(wide_len), L'\0');
				if (MultiByteToWideChar(
				        CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide_path.data(), wide_len) > 0)
				{
					file_handle = CreateFileW(wide_path.c_str(),
					                          GENERIC_READ,
					                          FILE_SHARE_READ,
					                          nullptr,
					                          OPEN_EXISTING,
					                          FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
					                          nullptr);
				}
			}
			else
			{
				file_handle = CreateFileA(path,
				                          GENERIC_READ,
				                          FILE_SHARE_READ,
				                          nullptr,
				                          OPEN_EXISTING,
				                          FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
				                          nullptr);
			}
			if (file_handle == INVALID_HANDLE_VALUE)
			{
				return false;
			}
			LARGE_INTEGER file_size {};
			if (!GetFileSizeEx(file_handle, &file_size) || file_size.QuadPart <= 0 ||
			    static_cast<uint64_t>(file_size.QuadPart) >
			        static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
			{
				close_map();
				return false;
			}
			size = static_cast<size_t>(file_size.QuadPart);
			map_handle = CreateFileMappingW(file_handle, nullptr, PAGE_READONLY, 0, 0, nullptr);
			if (!map_handle)
			{
				close_map();
				return false;
			}
			data = static_cast<const uint8_t*>(MapViewOfFile(map_handle, FILE_MAP_READ, 0, 0, 0));
			if (!data)
			{
				close_map();
				return false;
			}
			return true;
#else
			fd = ::open(path, O_RDONLY);
			if (fd < 0)
			{
				return false;
			}
			struct stat st {};
			if (::fstat(fd, &st) != 0 || st.st_size <= 0 ||
			    static_cast<uint64_t>(st.st_size) >
			        static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
			{
				close_map();
				return false;
			}
			size = static_cast<size_t>(st.st_size);
			void* mapped = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
			if (mapped == MAP_FAILED)
			{
				close_map();
				return false;
			}
			data = static_cast<const uint8_t*>(mapped);
			return true;
#endif
		}

		void close_map()
		{
#ifdef _WIN32
			if (data)
			{
				UnmapViewOfFile(data);
				data = nullptr;
			}
			if (map_handle)
			{
				CloseHandle(map_handle);
				map_handle = nullptr;
			}
			if (file_handle != INVALID_HANDLE_VALUE)
			{
				CloseHandle(file_handle);
				file_handle = INVALID_HANDLE_VALUE;
			}
#else
			if (data)
			{
				::munmap(const_cast<uint8_t*>(data), size);
				data = nullptr;
			}
			if (fd >= 0)
			{
				::close(fd);
				fd = -1;
			}
#endif
			size = 0;
		}

		~MappedReadOnlyFile()
		{
			close_map();
		}
	};

	MappedReadOnlyFile mapped_file;
	if (!mapped_file.open_map(filepath))
	{
		std::cerr << "[Axiom Engine] Cannot open or map model file: " << filepath << "\n";
		return false;
	}

	const size_t total_bytes = mapped_file.size;
	const uint8_t* mapped_base = mapped_file.data;
	if (total_bytes <= config::axiom_model_header_bytes ||
	    total_bytes < sizeof(AxiomModelConfig))
	{
		return false;
	}

	if (std::memcmp(mapped_base, "AXIOM_V1", 8) == 0 ||
	    std::memcmp(mapped_base, "AXIOM_V2", 8) == 0)
	{
		std::cerr << "[Axiom Engine] Checkpoint " << filepath
		          << " is an AXIOM training checkpoint (GQA mmap format expects 0x4D4F4958).\n";
		return false;
	}

	std::memcpy(&config_, mapped_base, sizeof(AxiomModelConfig));
	if (config_.magic != config::axiom_model_magic || config_.version == 0U ||
	    config_.version > config::axiom_model_version || config_.num_layers == 0U ||
	    config_.num_layers > 1024U || config_.hidden_dim == 0U || config_.head_dim < 2U ||
	    config_.head_dim > 256U || (config_.head_dim & 1U) != 0U || config_.num_q_heads == 0U ||
	    config_.num_kv_heads == 0U || (config_.num_q_heads % config_.num_kv_heads) != 0U ||
	    config_.feedforward_network_dimension == 0U || config_.vocab_size == 0U ||
	    config_.max_seq_len == 0U || !std::isfinite(config_.rms_norm_eps) ||
	    config_.rms_norm_eps <= 0.0f || !std::isfinite(config_.rope_theta) ||
	    config_.rope_theta <= 0.0f)
	{
		std::cerr << "[Axiom Engine] Invalid .axiom model header in: " << filepath << "\n";
		return false;
	}
	if (config_.max_seq_len > config::max_seq_len_cap)
	{
		config_.max_seq_len = config::max_seq_len_cap;
	}
	const uint8_t* host_weights_ptr = mapped_base + config::axiom_model_header_bytes;
	const size_t weights_bytes = total_bytes - config::axiom_model_header_bytes;

	auto checked_mul = [](size_t a, size_t b, size_t& out) -> bool
	{
		if (a != 0U && b > (std::numeric_limits<size_t>::max() / a))
		{
			return false;
		}
		out = a * b;
		return true;
	};
	auto checked_add = [](size_t a, size_t b, size_t& out) -> bool
	{
		if (b > (std::numeric_limits<size_t>::max() - a))
		{
			return false;
		}
		out = a + b;
		return true;
	};

	const size_t D = config_.hidden_dim;
	const size_t FFN = config_.feedforward_network_dimension;
	const size_t V = config_.vocab_size;
	size_t Qd = 0;
	size_t KVd = 0;
	size_t qd_d = 0;
	size_t kvd_d = 0;
	size_t ffn_d = 0;
	size_t v_d = 0;
	size_t per_layer_elements = 0;
	size_t all_layers_elements = 0;
	size_t min_required_elements = 0;
	size_t min_required_bytes = 0;

	const bool sizes_valid =
	    checked_mul(config_.num_q_heads, config_.head_dim, Qd) &&
	    checked_mul(config_.num_kv_heads, config_.head_dim, KVd) &&
	    checked_mul(Qd, D, qd_d) &&
	    checked_mul(KVd, D, kvd_d) &&
	    checked_mul(FFN, D, ffn_d) &&
	    checked_mul(V, D, v_d) &&
	    checked_add(D, qd_d, per_layer_elements) &&
	    checked_add(per_layer_elements, Qd, per_layer_elements) &&
	    checked_add(per_layer_elements, kvd_d, per_layer_elements) &&
	    checked_add(per_layer_elements, KVd, per_layer_elements) &&
	    checked_add(per_layer_elements, kvd_d, per_layer_elements) &&
	    checked_add(per_layer_elements, KVd, per_layer_elements) &&
	    checked_add(per_layer_elements, qd_d, per_layer_elements) &&
	    checked_add(per_layer_elements, D, per_layer_elements) &&
	    checked_add(per_layer_elements, ffn_d, per_layer_elements) &&
	    checked_add(per_layer_elements, ffn_d, per_layer_elements) &&
	    checked_add(per_layer_elements, ffn_d, per_layer_elements) &&
	    checked_mul(static_cast<size_t>(config_.num_layers), per_layer_elements,
	                all_layers_elements) &&
	    checked_add(v_d, all_layers_elements, min_required_elements) &&
	    checked_add(min_required_elements, D, min_required_elements) &&
	    checked_mul(min_required_elements, sizeof(uint16_t), min_required_bytes);

	size_t untied_elements = 0;
	size_t untied_bytes = 0;
	const bool untied_valid = sizes_valid &&
	                          checked_add(min_required_elements, v_d, untied_elements) &&
	                          checked_mul(untied_elements, sizeof(uint16_t), untied_bytes);

	const size_t block_size = (config::paged_block_size > 0U) ? config::paged_block_size : 16U;
	const size_t num_blocks_sz =
	    (static_cast<size_t>(config_.max_seq_len) + block_size - 1U) / block_size;
	size_t kv_slots = 0;
	size_t kv_cache_elems = 0;
	size_t kv_cache_bytes = 0;
	size_t logits_bytes = 0;
	size_t ffn_bytes = 0;
	size_t max_proj_bytes = 0;
	const bool buffers_valid =
	    sizes_valid && num_blocks_sz > 0U &&
	    num_blocks_sz <= static_cast<size_t>(std::numeric_limits<int>::max()) &&
	    checked_mul(num_blocks_sz, block_size, kv_slots) &&
	    checked_mul(kv_slots, KVd, kv_cache_elems) &&
	    checked_mul(kv_cache_elems, sizeof(uint16_t), kv_cache_bytes) &&
	    checked_mul(V, sizeof(float), logits_bytes) &&
	    checked_mul(FFN, sizeof(uint16_t), ffn_bytes) &&
	    checked_mul(std::max(D, Qd), sizeof(uint16_t), max_proj_bytes);

	if (!buffers_valid)
	{
		std::cerr << "[Axiom Engine] Model dimension overflow in: " << filepath << "\n";
		return false;
	}
	if (weights_bytes < min_required_bytes)
	{
		std::cerr << "[Axiom Engine] Truncated .axiom weights payload in: " << filepath << "\n";
		return false;
	}

	// Free unused training / legacy / previous inference VRAM before allocating the mmap arena
	release_legacy_weights();
	release_training_embeddings();
	free_training_layers();
	free_gpu_activations(&gpu_activations);
	release_inference_model();

	d_weights_arena_ = allocate_device_memory(weights_bytes);
	if (!d_weights_arena_)
	{
		std::cerr << "[Axiom Engine] Failed to allocate device memory for weights arena ("
		          << (weights_bytes >> 20) << " MB)\n";
		return false;
	}

	const size_t chunk_bytes = config::mmap_chunk_bytes;
	for (size_t offset = 0; offset < weights_bytes; offset += chunk_bytes)
	{
		size_t to_copy = std::min(chunk_bytes, weights_bytes - offset);
		if (!upload_device_buffer(static_cast<uint8_t*>(d_weights_arena_) + offset,
		                          host_weights_ptr + offset,
		                          to_copy))
		{
			std::cerr << "[Axiom Engine] Failed to upload weights chunk to VRAM at offset "
			          << (offset >> 20) << " MB.\n";
			release_inference_model();
			return false;
		}
	}

	mapped_file.close_map();

	const uint16_t* cursor = static_cast<const uint16_t*>(d_weights_arena_);

	d_embed_tokens_ = cursor;
	cursor += v_d;
	layers_.resize(config_.num_layers);

	for (uint32_t l = 0; l < config_.num_layers; ++l)
	{
		layers_[l].d_input_layernorm = cursor;
		cursor += D;
		layers_[l].d_q_proj_weight = cursor;
		cursor += qd_d;
		layers_[l].d_q_proj_bias = cursor;
		cursor += Qd;
		layers_[l].d_k_proj_weight = cursor;
		cursor += kvd_d;
		layers_[l].d_k_proj_bias = cursor;
		cursor += KVd;
		layers_[l].d_v_proj_weight = cursor;
		cursor += kvd_d;
		layers_[l].d_v_proj_bias = cursor;
		cursor += KVd;
		layers_[l].d_o_proj_weight = cursor;
		cursor += qd_d;
		layers_[l].d_post_attn_layernorm = cursor;
		cursor += D;
		layers_[l].d_gate_proj_weight = cursor;
		cursor += ffn_d;
		layers_[l].d_up_proj_weight = cursor;
		cursor += ffn_d;
		layers_[l].d_down_proj_weight = cursor;
		cursor += ffn_d;
	}

	d_final_norm_weight_ = cursor;
	cursor += D;
	d_lm_head_weight_ = (untied_valid && weights_bytes >= untied_bytes) ? cursor : d_embed_tokens_;

	// Allocate working activation buffers
	d_pred_id_ = allocate_device_memory(sizeof(uint32_t));
	d_logits_ = allocate_device_memory(logits_bytes);
	d_residual_stream_ = allocate_device_memory(D * sizeof(uint16_t));
	d_normed_x_ = allocate_device_memory(D * sizeof(uint16_t));
	d_q_ = allocate_device_memory(Qd * sizeof(uint16_t));
	d_k_ = allocate_device_memory(KVd * sizeof(uint16_t));
	d_v_ = allocate_device_memory(KVd * sizeof(uint16_t));
	d_attn_out_ = allocate_device_memory(Qd * sizeof(uint16_t));
	d_proj_tmp_ = allocate_device_memory(max_proj_bytes);
	d_gate_buf_ = allocate_device_memory(ffn_bytes);
	d_up_buf_ = allocate_device_memory(ffn_bytes);
	d_act_buf_ = allocate_device_memory(ffn_bytes);

	// Allocate Paged KV Cache and physical block table (aligned to block_size * num_blocks_sz)
	std::vector<int32_t> h_block_table(num_blocks_sz);
	for (size_t i = 0; i < num_blocks_sz; ++i)
	{
		h_block_table[i] = static_cast<int32_t>(i);
	}
	d_block_table_ = allocate_device_memory(num_blocks_sz * sizeof(int32_t));
	d_k_cache_.assign(config_.num_layers, nullptr);
	d_v_cache_.assign(config_.num_layers, nullptr);

	if (!d_pred_id_ || !d_logits_ || !d_residual_stream_ || !d_normed_x_ || !d_q_ || !d_k_ ||
	    !d_v_ || !d_attn_out_ || !d_proj_tmp_ || !d_gate_buf_ || !d_up_buf_ || !d_act_buf_ ||
	    !d_block_table_ ||
	    !upload_device_buffer(d_block_table_, h_block_table.data(), num_blocks_sz * sizeof(int32_t)))
	{
		std::cerr << "[Axiom Engine] Out of VRAM: Activation buffer allocation failed.\n";
		release_inference_model();
		return false;
	}

	for (uint32_t l = 0; l < config_.num_layers; ++l)
	{
		d_k_cache_[l] = allocate_device_memory(kv_cache_bytes);
		d_v_cache_[l] = allocate_device_memory(kv_cache_bytes);
		if (!d_k_cache_[l] || !d_v_cache_[l])
		{
			std::cerr << "[Axiom Engine] Out of VRAM: KV cache allocation failed at layer " << l
			          << "\n";
			release_inference_model();
			return false;
		}
	}

	cached_tokens_.clear();

	std::cout << "[Axiom Engine] Loaded model: " << config_.num_layers
	          << " layers, hidden_dim=" << config_.hidden_dim
	          << ", feedforward_network_dimension=" << config_.feedforward_network_dimension << " ("
	          << (weights_bytes >> 20) << " MB VRAM)\n";
	return true;
}

void AI::forward_transformer_step(int token_id, int token_pos, float* d_out_logits, void* stream)
{
	const uint32_t D = config_.hidden_dim;
	const uint32_t Qd = config_.num_q_heads * config_.head_dim;
	const uint32_t KVd = config_.num_kv_heads * config_.head_dim;
	const uint32_t FFN = config_.feedforward_network_dimension;

	gather_single_token(static_cast<uint32_t>(token_id),
	                    d_embed_tokens_,
	                    d_residual_stream_,
	                    D,
	                    config_.vocab_size,
	                    stream);

	for (uint32_t l = 0; l < config_.num_layers; ++l)
	{
		const auto& w = layers_[l];

		launch_rmsnorm_bf16(d_residual_stream_,
		                    w.d_input_layernorm,
		                    d_normed_x_,
		                    1,
		                    D,
		                    config_.rms_norm_eps,
		                    stream);

		launch_cutlass_gemm_bf16(
		    1, Qd, D, d_normed_x_, w.d_q_proj_weight, w.d_q_proj_bias, d_q_, stream);
		launch_cutlass_gemm_bf16(
		    1, KVd, D, d_normed_x_, w.d_k_proj_weight, w.d_k_proj_bias, d_k_, stream);
		launch_cutlass_gemm_bf16(
		    1, KVd, D, d_normed_x_, w.d_v_proj_weight, w.d_v_proj_bias, d_v_, stream);

		rotate_single_position(d_q_,
		                       d_k_,
		                       token_pos,
		                       static_cast<int>(config_.num_q_heads),
		                       static_cast<int>(config_.num_kv_heads),
		                       static_cast<int>(config_.head_dim),
		                       config_.rope_theta,
		                       stream);

		launch_append_paged_kv(d_k_,
		                       d_v_,
		                       d_k_cache_[l],
		                       d_v_cache_[l],
		                       static_cast<const int32_t*>(d_block_table_),
		                       token_pos,
		                       config_.num_kv_heads,
		                       config_.head_dim,
		                       stream);

		float scale = 1.0f / std::sqrt(static_cast<float>(config_.head_dim));
		launch_paged_gqa_decode(d_q_,
		                        d_k_cache_[l],
		                        d_v_cache_[l],
		                        static_cast<const int32_t*>(d_block_table_),
		                        d_attn_out_,
		                        token_pos + 1,
		                        config_.num_q_heads,
		                        config_.num_kv_heads,
		                        config_.head_dim,
		                        scale,
		                        stream);

		launch_cutlass_gemm_bf16(
		    1, D, Qd, d_attn_out_, w.d_o_proj_weight, nullptr, d_proj_tmp_, stream);
		launch_residual_add_bf16(d_residual_stream_, d_proj_tmp_, D, stream);

		launch_rmsnorm_bf16(d_residual_stream_,
		                    w.d_post_attn_layernorm,
		                    d_normed_x_,
		                    1,
		                    D,
		                    config_.rms_norm_eps,
		                    stream);

		launch_cutlass_gemm_bf16(
		    1, FFN, D, d_normed_x_, w.d_gate_proj_weight, nullptr, d_gate_buf_, stream);
		launch_cutlass_gemm_bf16(
		    1, FFN, D, d_normed_x_, w.d_up_proj_weight, nullptr, d_up_buf_, stream);
		launch_swiglu_bf16(d_gate_buf_, d_up_buf_, d_act_buf_, FFN, stream);
		launch_cutlass_gemm_bf16(
		    1, D, FFN, d_act_buf_, w.d_down_proj_weight, nullptr, d_proj_tmp_, stream);
		launch_residual_add_bf16(d_residual_stream_, d_proj_tmp_, D, stream);
	}

	launch_rmsnorm_bf16(
	    d_residual_stream_, d_final_norm_weight_, d_normed_x_, 1, D, config_.rms_norm_eps, stream);
	if (d_out_logits)
	{
		launch_tied_logits_bf16(
		    d_normed_x_, d_lm_head_weight_, d_out_logits, 1, config_.vocab_size, D, stream);
	}
}

bool AI::generate(const std::string& prompt,
                  size_t max_new_tokens,
                  float temperature,
                  int top_k,
                  float top_p,
                  std::function<void(const std::string&)> token_callback)
{
	std::lock_guard<std::mutex> lock(inference_mutex_);
	if (!d_weights_arena_ || axiom_vocab_.empty())
	{
		std::cerr << "[Axiom Engine] Cannot generate: model or vocabulary not loaded.\n";
		return false;
	}

	std::vector<uint32_t> prompt_tokens = Parser::tokenize_exact_code(prompt, axiom_vocab_);
	if (prompt_tokens.empty())
	{
		return false;
	}

	// Reserve room for generation while allowing full VRAM context window (up to max_seq_len)
	const size_t reserve_tokens = std::min<size_t>(max_new_tokens + 64, config_.max_seq_len / 2);
	const size_t max_allowed_prompt = (config_.max_seq_len > reserve_tokens)
	                                      ? (config_.max_seq_len - reserve_tokens)
	                                      : (config_.max_seq_len / 2);

	if (prompt_tokens.size() > max_allowed_prompt)
	{
		size_t excess = prompt_tokens.size() - max_allowed_prompt;
		// Keep the head (system instructions + tool schema) and the tail (active file context + user query)
		const size_t head_keep = max_allowed_prompt / 3;
		prompt_tokens.erase(prompt_tokens.begin() + head_keep,
		                    prompt_tokens.begin() + head_keep + excess);
	}

	size_t logits_bytes = config_.vocab_size * sizeof(float);
	float* d_logits = static_cast<float*>(d_logits_);
	bool allocated_local_logits = false;
	if (!d_logits)
	{
		d_logits = static_cast<float*>(allocate_device_memory(logits_bytes));
		allocated_local_logits = true;
	}
	if (!d_logits)
		return false;

	std::vector<float> h_logits(config_.vocab_size);

	// KV Prefix Cache: reuse already-prefilled tokens across multi-turn requests
	size_t prefix_match = 0;
	const size_t max_prefix = std::min(cached_tokens_.size(), prompt_tokens.size());
	while (prefix_match < max_prefix && cached_tokens_[prefix_match] == prompt_tokens[prefix_match])
	{
		++prefix_match;
	}
	// Always re-run at least the final prompt token to produce fresh d_logits
	if (prefix_match >= prompt_tokens.size() && !prompt_tokens.empty())
	{
		prefix_match = prompt_tokens.size() - 1;
	}

	// 1. Prefill only the uncached suffix of the prompt
	for (size_t i = prefix_match; i < prompt_tokens.size(); ++i)
	{
		float* target_logits = (i + 1 == prompt_tokens.size()) ? d_logits : nullptr;
		forward_transformer_step(
		    prompt_tokens[i], static_cast<int>(i), target_logits, compute_stream_);
	}
	sync_cuda_stream(compute_stream_);

	cached_tokens_ = prompt_tokens;

	int current_pos = static_cast<int>(prompt_tokens.size());
	std::random_device rd;
	std::mt19937 rng(rd());
	std::vector<std::pair<float, uint32_t>> candidates;
	std::string generated_so_far;

	// 2. Autoregressive decode
	for (size_t step = 0; step < max_new_tokens; ++step)
	{
		if (current_pos >= static_cast<int>(config_.max_seq_len))
			break;

		uint32_t next_token = 0;
		if (temperature <= 0.01f && d_pred_id_)
		{
			launch_softmax_argmax(
			    d_logits, static_cast<uint32_t*>(d_pred_id_), config_.vocab_size, compute_stream_);
			sync_cuda_stream(compute_stream_);
			download_device_buffer(&h_pred_id_, d_pred_id_, sizeof(uint32_t));
			next_token = h_pred_id_;
			if (step == 0 &&
			    (next_token == vocab::ENDOFTEXT_TOKEN_ID ||
			     next_token == vocab::IM_START_TOKEN_ID || next_token == vocab::IM_END_TOKEN_ID))
			{
				download_device_buffer(h_logits.data(), d_logits, logits_bytes);
				float best_val = -1e30f;
				for (uint32_t v = 0; v < config_.vocab_size; ++v)
				{
					if (v >= vocab::ENDOFTEXT_TOKEN_ID && v <= vocab::IM_END_TOKEN_ID)
						continue;
					if (std::isfinite(h_logits[v]) && h_logits[v] > best_val)
					{
						best_val = h_logits[v];
						next_token = v;
					}
				}
			}
		}
		else
		{
			download_device_buffer(h_logits.data(), d_logits, logits_bytes);
			if (step == 0 && config_.vocab_size > vocab::IM_END_TOKEN_ID)
			{
				h_logits[vocab::ENDOFTEXT_TOKEN_ID] = -1e30f;
				h_logits[vocab::IM_START_TOKEN_ID] = -1e30f;
				h_logits[vocab::IM_END_TOKEN_ID] = -1e30f;
			}
			float inv_temp = 1.0f / std::max(temperature, 0.01f);
			candidates.clear();

			// Fast threshold filter: track running max to avoid sorting all 151,936 logits
			float max_scaled = -1e30f;
			for (uint32_t v = 0; v < config_.vocab_size; ++v)
			{
				if (std::isfinite(h_logits[v]))
				{
					float scaled = h_logits[v] * inv_temp;
					if (scaled > max_scaled)
						max_scaled = scaled;
				}
			}
			// Any logit more than 20.0 below max_scaled has exp(-20) < 2e-9 probability
			const float cutoff_logit = max_scaled - 20.0f;
			for (uint32_t v = 0; v < config_.vocab_size; ++v)
			{
				if (std::isfinite(h_logits[v]))
				{
					float scaled = h_logits[v] * inv_temp;
					if (scaled >= cutoff_logit)
					{
						candidates.emplace_back(scaled, v);
					}
				}
			}

			if (candidates.empty())
			{
				next_token = 0;
			}
			else
			{
				const size_t effective_k =
				    (top_k > 0) ? std::min(static_cast<size_t>(top_k), candidates.size())
					            : std::min<size_t>(64, candidates.size());
				if (effective_k < candidates.size())
				{
					std::partial_sort(candidates.begin(),
					                  candidates.begin() + effective_k,
					                  candidates.end(),
					                  [](const auto& a, const auto& b)
					                  { return a.first > b.first; });
					candidates.resize(effective_k);
				}
				else
				{
					std::sort(candidates.begin(),
					          candidates.end(),
					          [](const auto& a, const auto& b) { return a.first > b.first; });
				}

				float max_val = candidates[0].first;
				float sum_exp = 0.0f;
				for (auto& c : candidates)
				{
					c.first = std::exp(c.first - max_val);
					sum_exp += c.first;
				}
				if (sum_exp > 0.0f && top_p > 0.0f && top_p < 1.0f)
				{
					float cumulative = 0.0f;
					size_t cutoff = candidates.size();
					for (size_t idx = 0; idx < candidates.size(); ++idx)
					{
						cumulative += candidates[idx].first / sum_exp;
						if (cumulative >= top_p)
						{
							cutoff = idx + 1;
							break;
						}
					}
					candidates.resize(cutoff);
					sum_exp = 0.0f;
					for (const auto& c : candidates)
					{
						sum_exp += c.first;
					}
				}
				std::uniform_real_distribution<float> dist(0.0f, sum_exp);
				float r = dist(rng);
				float accum = 0.0f;
				next_token = candidates[0].second;
				for (const auto& c : candidates)
				{
					accum += c.first;
					if (accum >= r)
					{
						next_token = c.second;
						break;
					}
				}
			}
		}

		// Check EOS (<|endoftext|>, <|im_start|>, <|im_end|>)
		if (next_token == vocab::ENDOFTEXT_TOKEN_ID || next_token == vocab::IM_START_TOKEN_ID ||
		    next_token == vocab::IM_END_TOKEN_ID)
		{
			break;
		}

		cached_tokens_.push_back(next_token);

		auto it = axiom_reverse_vocab_.find(next_token);
		if (it != axiom_reverse_vocab_.end())
		{
			generated_so_far += it->second;
			if (token_callback)
				token_callback(it->second);
		}

		forward_transformer_step(next_token, current_pos, d_logits, compute_stream_);
		sync_cuda_stream(compute_stream_);
		current_pos++;
	}

	if (allocated_local_logits)
	{
		free_device_memory(d_logits);
	}
	return true;
}
