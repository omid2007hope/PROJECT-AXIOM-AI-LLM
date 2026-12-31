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
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "../include/ai.hpp"
#include "../include/optimizer.hpp"
#include "../src/CUDA/transfer.cuh"

TrainStatus AI::train(Optimizer& optimizer, Portion& portion)
{
	// Sync the stream to ensure the GPU is done with this buffer before we overwrite it.
	synchronize_stream(&gpu_portion, portion.buffer_index);

	bool has_data = optimizer.load_context_window(portion);
	if (!has_data)
	{
		return TrainStatus::NoData;
	}

	int buffer_index = portion.buffer_index;
	float learning_rate = optimizer.learning_rate;

	if (portion.has_token_ids && portion.context_token_ids[buffer_index] != nullptr &&
	    gpu_embeddings.d_table != nullptr)
	{
		const size_t sequence_length = std::min<size_t>(portion.context_window_size, 2048);

		// Transfer token IDs across PCIe per context window
		if (!upload_tokens_to_gpu(portion.context_token_ids[buffer_index],
		                          sequence_length,
		                          portion.target_tokens[buffer_index],
		                          portion.target_elements,
		                          &gpu_portion,
		                          buffer_index))
		{
			std::cerr << "[AI Brain] Failed to upload tokens to GPU.\n";
			return TrainStatus::Failed;
		}

		gpu_embeddings.active_vocab_size = active_vocab_size;
		gpu_embeddings.temperature = 1.0f;

		if (enable_transformer)
		{
			if (!wait_previous_step(&gpu_portion, buffer_index))
			{
				std::cerr << "[AI Brain] Failed to synchronize previous CUDA step.\n";
				return TrainStatus::Failed;
			}

			const TransformerLayout layout = resolve_transformer_layout();
			const size_t model_dim = layout.model_dimension;
			const size_t heads = layout.head_count;
			const size_t feedforward_dimension = layout.feedforward_dimension;

			bool layers_ready =
			    (layer_weights.size() == layout.transformer_layer_count && !layer_weights.empty());
			for (size_t l = 0; layers_ready && l < layer_weights.size(); ++l)
			{
				if (layer_weights[l].d_query_weights == nullptr ||
				    layer_weights[l].transformer_dim != model_dim ||
				    layer_weights[l].transformer_ffn != feedforward_dimension)
				{
					layers_ready = false;
				}
			}
			if (!layers_ready)
			{
				if (!build_transformer_block(model_dim,
				                             heads,
				                             feedforward_dimension,
				                             layout.transformer_layer_count,
				                             config::transformer_random_seed))
				{
					std::cerr << "[AI Brain] Failed to build transformer block.\n";
					return TrainStatus::Failed;
				}
			}

			void* stream = gpu_portion.stream[buffer_index];
			const size_t sequence_elements = sequence_length * model_dim;

			const bool resized_context = (gpu_portion.context_elements != input_elements_x_total_);
			for (size_t i = 0; i < gpu_portion.context_ptr; ++i)
			{
				if (resized_context || !gpu_portion.d_context_window[i])
				{
					if (gpu_portion.d_context_window[i])
					{
						free_vram(gpu_portion.d_context_window[i], gpu_portion.stream[i]);
						gpu_portion.d_context_window[i] = nullptr;
					}
					gpu_portion.d_context_window[i] = allocate_vram(
					    input_elements_x_total_ * sizeof(std::bfloat16_t), gpu_portion.stream[i]);
				}
				if (resized_context && gpu_portion.d_dx[i])
				{
					free_vram(gpu_portion.d_dx[i], gpu_portion.stream[i]);
					gpu_portion.d_dx[i] = nullptr;
				}
			}
			gpu_portion.context_elements = input_elements_x_total_;

			if (!gpu_portion.d_dx[buffer_index])
			{
				gpu_portion.d_dx[buffer_index] =
				    allocate_vram(sequence_elements * sizeof(float), stream);
			}
			if (!gpu_portion.d_context_window[buffer_index] || !gpu_portion.d_dx[buffer_index])
			{
				std::cerr << "[AI Brain] Failed to allocate sequence buffers in VRAM.\n";
				return TrainStatus::Failed;
			}

			// Gather [M = S x D] token embeddings into context buffer
			launch_gather_embeddings_batched(
			    static_cast<const uint32_t*>(gpu_portion.d_token_ids[buffer_index]),
			    gpu_embeddings.d_table,
			    gpu_portion.d_context_window[buffer_index],
			    static_cast<uint32_t>(sequence_length),
			    static_cast<uint32_t>(model_dim),
			    static_cast<uint32_t>(vocab_size),
			    stream);

#ifdef AXIOM_DEBUG_PROBES
			static bool probed_protocol_1 = false;
			if (!probed_protocol_1)
			{
				probed_protocol_1 = true;
				std::cout << "\n========================================================"
				          << "\n  PROTOCOL 1: PIPELINE AUDIT (Step 1)"
				          << "\n========================================================\n";
				const uint32_t* host_tokens = portion.context_token_ids[buffer_index];
				std::cout << "Context Window (First 8 tokens): ";
				for (size_t i = 0; i < 8 && i < sequence_length; ++i)
				{
					std::cout << host_tokens[i] << " ";
				}
				std::cout << "\nContext Window (Last 8 tokens):  ";
				for (size_t i = (sequence_length > 8 ? sequence_length - 8 : 0);
				     i < sequence_length;
				     ++i)
				{
					std::cout << host_tokens[i] << " ";
				}
				uint32_t target_tok =
				    *reinterpret_cast<const uint32_t*>(portion.target_tokens[buffer_index]);
				std::cout << "\nTarget Token Y (Sequence + 1):   " << target_tok << "\n";
				std::cout << "========================================================\n"
				          << std::flush;
			}
#endif

			// Sequence-parallel Multi-Layer Transformer Forward Stack (l = 0 .. L-1)
			for (size_t l = 0; l < layer_weights.size(); ++l)
			{
				if (!transformer_forward_block(gpu_portion.d_context_window[buffer_index],
				                               &layer_weights[l],
				                               &layer_activations[l],
				                               sequence_length,
				                               model_dim,
				                               heads,
				                               feedforward_dimension,
				                               stream))
				{
					std::cerr << "[AI Brain] Transformer forward block failed at layer " << l
					          << ".\n";
					return TrainStatus::Failed;
				}
			}

			// Readout forward projection: gather_embeddings and single-token probs skipped in S-token training
			const bool fwd_ok = forward_pass_with_embeddings(&gpu_portion,
			                                                 &gpu_embeddings,
			                                                 &layer_weights[0],
			                                                 &gpu_activations,
			                                                 input_elements_x_total_,
			                                                 target_elements_y_total_,
			                                                 buffer_index,
			                                                 false /* gather_embeddings */,
			                                                 false /* compute_output_probs */);
			if (!fwd_ok)
			{
				std::cerr << "[AI Brain] Forward pass with embeddings failed.\n";
				return TrainStatus::Failed;
			}

			// Readout loss, telemetry, and upstream gradient d_dx computation; accumulate into d_grad_table
			const size_t accum_steps = std::max<size_t>(1, gradient_accumulation_steps);
			const bool is_first_micro = (accumulation_micro_step == 0);
			const float grad_scale = 1.0f / static_cast<float>(accum_steps);

			if (!backward_pass_with_embeddings(&gpu_portion,
			                                   &gpu_embeddings,
			                                   &layer_weights[0],
			                                   &gpu_activations,
			                                   input_elements_x_total_,
			                                   target_elements_y_total_,
			                                   learning_rate,
			                                   buffer_index,
			                                   true /* use_adamw */,
			                                   true /* scatter_embeddings */,
			                                   true /* defer_embedding_update */,
			                                   !is_first_micro /* accumulate_existing */,
			                                   grad_scale))
			{
				std::cerr << "[AI Brain] Backward pass with embeddings failed.\n";
				return TrainStatus::Failed;
			}

			// Sequence-parallel Multi-Layer Transformer Backward Stack (l = L-1 .. 0)
			// Accumulates per-layer weight gradients for unified global L2 clipping
			for (size_t idx = layer_weights.size(); idx-- > 0;)
			{
				layer_weights[idx].step_count = gpu_weights.step_count;
				if (!transformer_backward_block(gpu_portion.d_dx[buffer_index],
				                                gpu_portion.d_dx[buffer_index],
				                                nullptr,
				                                &layer_weights[idx],
				                                &layer_activations[idx],
				                                sequence_length,
				                                model_dim,
				                                heads,
				                                feedforward_dimension,
				                                learning_rate,
				                                stream,
				                                false /* advance_step */,
				                                &gpu_activations,
				                                true /* accumulate_gradients */,
				                                is_first_micro /* reset_accumulators */,
				                                grad_scale))
				{
					std::cerr << "[AI Brain] Transformer backward block failed at layer " << idx
					          << ".\n";
					return TrainStatus::Failed;
				}
			}

			// Accumulate post-transformer input gradient onto output-head gradient
			if (!backward_scatter_embeddings(&gpu_portion,
			                                 &gpu_embeddings,
			                                 gpu_portion.d_dx[buffer_index],
			                                 sequence_length,
			                                 model_dim,
			                                 learning_rate,
			                                 buffer_index,
			                                 stream,
			                                 &gpu_activations,
			                                 &gpu_weights,
			                                 false /* apply_adamw */,
			                                 true /* accumulate_only */,
			                                 grad_scale))
			{
				std::cerr << "[AI Brain] Backward scatter embeddings failed.\n";
				return TrainStatus::Failed;
			}

			++accumulation_micro_step;
			if (accumulation_micro_step >= accum_steps)
			{
				if (!apply_global_adamw(&gpu_embeddings,
				                        layer_weights.data(),
				                        layer_weights.size(),
				                        &gpu_activations,
				                        learning_rate,
				                        config::max_gradient_norm,
				                        true /* use_adamw */,
				                        stream,
				                        &gpu_portion,
				                        buffer_index))
				{
					std::cerr << "[AI Brain] Global clipped AdamW step failed.\n";
					return TrainStatus::Failed;
				}
				gpu_weights.step_count = layer_weights[0].step_count;
				accumulation_micro_step = 0;
				++pending_optimizer_steps_;
			}
		}
		else
		{
			// Launch CUDA gather kernel + CUTLASS EVT GEMM forward pass
			if (!forward_pass_with_embeddings(&gpu_portion,
			                                  &gpu_embeddings,
			                                  &gpu_weights,
			                                  &gpu_activations,
			                                  input_elements_x_total_,
			                                  target_elements_y_total_,
			                                  buffer_index))
			{
				std::cerr << "[AI Brain] Forward pass with embeddings failed.\n";
				return TrainStatus::Failed;
			}

			// Launch CUDA fused AdamW + backward scatter embedding update
			if (!backward_pass_with_embeddings(&gpu_portion,
			                                   &gpu_embeddings,
			                                   &gpu_weights,
			                                   &gpu_activations,
			                                   input_elements_x_total_,
			                                   target_elements_y_total_,
			                                   learning_rate,
			                                   buffer_index,
			                                   true /* use_adamw */))
			{
				std::cerr << "[AI Brain] Backward pass with embeddings failed.\n";
				return TrainStatus::Failed;
			}
		}
	}
	else
	{
		// Fallback for float-based training
		if (!upload_to_gpu(portion.context_window_tokens[buffer_index],
		                   portion.all_elements,
		                   portion.target_tokens[buffer_index],
		                   portion.target_elements,
		                   &gpu_portion,
		                   buffer_index))
		{
			std::cerr << "[AI Brain] Failed to upload portion to GPU.\n";
			return TrainStatus::Failed;
		}

		if (!forward_pass(&gpu_portion,
		                  &gpu_weights,
		                  &gpu_activations,
		                  input_elements_x_total_,
		                  target_elements_y_total_,
		                  buffer_index))
		{
			std::cerr << "[AI Brain] Forward pass failed.\n";
			return TrainStatus::Failed;
		}

		if (!backward_pass(&gpu_portion,
		                   &gpu_weights,
		                   &gpu_activations,
		                   input_elements_x_total_,
		                   target_elements_y_total_,
		                   learning_rate,
		                   buffer_index))
		{
			std::cerr << "[AI Brain] Backward pass failed.\n";
			return TrainStatus::Failed;
		}
	}

	// Slide to the next buffer for the next training step
	portion.buffer_index = 1 - portion.buffer_index;
	++pending_steps_;

	return TrainStatus::Trained;
}

bool AI::flush_accumulated_gradients(float learning_rate)
{
	if (!enable_transformer || accumulation_micro_step == 0 || layer_weights.empty())
	{
		accumulation_micro_step = 0;
		return true;
	}
	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);
	void* stream = gpu_portion.stream[0];
	if (!apply_global_adamw(&gpu_embeddings,
	                        layer_weights.data(),
	                        layer_weights.size(),
	                        &gpu_activations,
	                        learning_rate,
	                        config::max_gradient_norm,
	                        true /* use_adamw */,
	                        stream,
	                        &gpu_portion,
	                        0))
	{
		return false;
	}
	gpu_weights.step_count = layer_weights[0].step_count;
	accumulation_micro_step = 0;
	++pending_optimizer_steps_;
	synchronize_stream(&gpu_portion, 0);
	return true;
}

bool AI::save_weights(const std::string& path, uint64_t checkpoint_checksum)
{
	// 1. Synchronize CUDA streams to ensure in-flight work completes
	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);

	// 2. Download latest trained weights and embeddings from GPU if allocated
	const bool had_host_embeddings = !host_embeddings.empty();
	if (gpu_embeddings.d_table_master != nullptr && gpu_embeddings.vocab_size > 0 &&
	    gpu_embeddings.embedding_dim > 0)
	{
		const size_t gpu_embedding_count = gpu_embeddings.vocab_size * gpu_embeddings.embedding_dim;
		if (host_embeddings.size() != gpu_embedding_count)
		{
			host_embeddings.resize(gpu_embedding_count);
		}
		vocab_size = gpu_embeddings.vocab_size;
		embedding_dim = gpu_embeddings.embedding_dim;
	}
	if (gpu_weights.d_weights_master != nullptr || gpu_embeddings.d_table_master != nullptr)
	{
		if (!download_weights())
		{
			if (!had_host_embeddings)
			{
				std::vector<float>().swap(host_embeddings);
			}
			std::cerr << "[AI Brain] Failed to download weights from GPU before saving.\n";
			return false;
		}
	}

	// 3. Populate binary AXIOM_V2 header with 64-bit vocabulary checksum
	const bool has_embeddings = (!host_embeddings.empty() && vocab_size > 0 && embedding_dim > 0 &&
	                             host_embeddings.size() == vocab_size * embedding_dim);
	const uint64_t active_checksum =
	    (checkpoint_checksum != 0ULL) ? checkpoint_checksum : vocabulary_checksum;
	AxiomWeightHeader header {};
	std::memcpy(header.magic, "AXIOM_V2", 8);
	header.input_elements_x_total = input_elements_x_total_;
	header.target_elements_y_total = target_elements_y_total_;
	header.weight_count = host_weights.size();
	header.bias_count = host_bias.size();
	header.vocab_size = has_embeddings ? vocab_size : 0;
	header.embedding_dim = has_embeddings ? embedding_dim : 0;
	header.vocabulary_checksum = active_checksum;

	const bool has_legacy_flat = !host_weights.empty() || !host_bias.empty();
	const bool expect_legacy_flat = !enable_transformer || has_legacy_flat;
	if (expect_legacy_flat &&
	    (header.weight_count != input_elements_x_total_ * target_elements_y_total_ ||
	     header.bias_count != target_elements_y_total_))
	{
		std::cerr << "[AI Brain] Weight or bias dimension mismatch during serialization.\n";
		return false;
	}

	for (float w : host_weights)
	{
		if (!std::isfinite(w))
		{
			std::cerr
			    << "[AI Brain] Refusing to save corrupt checkpoint: weights contain NaN or Inf.\n";
			return false;
		}
	}
	for (float b : host_bias)
	{
		if (!std::isfinite(b))
		{
			std::cerr
			    << "[AI Brain] Refusing to save corrupt checkpoint: biases contain NaN or Inf.\n";
			return false;
		}
	}
	for (float e_val : host_embeddings)
	{
		if (!std::isfinite(e_val))
		{
			std::cerr
			    << "[AI Brain] Refusing to save corrupt checkpoint: embeddings contain NaN or Inf.\n";
			return false;
		}
	}

	// 4. Atomic write: write to temporary file first (.tmp)
	std::filesystem::path target_p(path);
	if (!target_p.parent_path().empty())
	{
		std::error_code dir_ec;
		std::filesystem::create_directories(target_p.parent_path(), dir_ec);
	}

	std::string temp_path = path + ".tmp";
	std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
	if (!out.is_open())
	{
		std::cerr << "[AI Brain] Failed to open temporary file for writing: " << temp_path << "\n";
		return false;
	}

	out.write(reinterpret_cast<const char*>(&header), sizeof(header));
	if (header.weight_count > 0)
	{
		out.write(reinterpret_cast<const char*>(host_weights.data()),
		          header.weight_count * sizeof(float));
	}
	if (header.bias_count > 0)
	{
		out.write(reinterpret_cast<const char*>(host_bias.data()),
		          header.bias_count * sizeof(float));
	}
	if (has_embeddings)
	{
		out.write(reinterpret_cast<const char*>(host_embeddings.data()),
		          header.vocab_size * header.embedding_dim * sizeof(float));
	}

	// If transformer stack is allocated, serialize transformer attention & SwiGLU weights
	const bool has_transformer =
	    (enable_transformer && !layer_weights.empty() &&
	     layer_weights[0].d_query_weights != nullptr && layer_weights[0].transformer_dim > 0 &&
	     layer_weights[0].transformer_ffn > 0);
	const size_t saved_layer_count = has_transformer ? layer_weights.size() : 0;
	const size_t saved_embedding_dimension = has_transformer ? layer_weights[0].transformer_dim : 0;
	const size_t saved_feedforward_dimension =
	    has_transformer ? layer_weights[0].transformer_ffn : 0;
	if (has_transformer)
	{
		const size_t dd_elements = saved_embedding_dimension * saved_embedding_dimension;
		const size_t df_elements = saved_embedding_dimension * saved_feedforward_dimension;

		std::vector<float> host_q(dd_elements);
		std::vector<float> host_k(dd_elements);
		std::vector<float> host_v(dd_elements);
		std::vector<float> host_o(dd_elements);
		std::vector<float> host_gate(df_elements);
		std::vector<float> host_up(df_elements);
		std::vector<float> host_down(df_elements);
		std::vector<float> host_attn_scale(saved_embedding_dimension, 1.0f);
		std::vector<float> host_ffn_scale(saved_embedding_dimension, 1.0f);
		std::vector<float> host_final_scale(saved_embedding_dimension, 1.0f);

		auto check_finite = [](const std::vector<float>& vec)
		{
			for (float val : vec)
			{
				if (!std::isfinite(val))
					return false;
			}
			return true;
		};

		if (gpu_embeddings.final_scale_master != nullptr &&
		    gpu_embeddings.embedding_dim == saved_embedding_dimension)
		{
			if (!download_final_scale(host_final_scale.data(), &gpu_embeddings) ||
			    !check_finite(host_final_scale))
			{
				std::cerr << "[AI Brain] Refusing to save corrupt checkpoint: final RMSNorm scale "
				          << "download failed or contains NaN/Inf.\n";
				out.close();
				std::error_code ec;
				std::filesystem::remove(temp_path, ec);
				return false;
			}
		}

		const uint64_t transformer_magic_v3 = config::transformer_magic_v3;
		const uint64_t serialized_layer_count = saved_layer_count;
		const uint64_t serialized_embedding_dimension = saved_embedding_dimension;
		const uint64_t serialized_feedforward_dimension = saved_feedforward_dimension;
		out.write(reinterpret_cast<const char*>(&transformer_magic_v3),
		          sizeof(transformer_magic_v3));
		out.write(reinterpret_cast<const char*>(&serialized_layer_count),
		          sizeof(serialized_layer_count));
		out.write(reinterpret_cast<const char*>(&serialized_embedding_dimension),
		          sizeof(serialized_embedding_dimension));
		out.write(reinterpret_cast<const char*>(&serialized_feedforward_dimension),
		          sizeof(serialized_feedforward_dimension));
		out.write(reinterpret_cast<const char*>(host_final_scale.data()),
		          saved_embedding_dimension * sizeof(float));

		for (size_t l = 0; l < saved_layer_count; ++l)
		{
			if (!download_transformer_weights(&layer_weights[l],
			                                  host_q.data(),
			                                  host_k.data(),
			                                  host_v.data(),
			                                  host_o.data(),
			                                  host_gate.data(),
			                                  host_up.data(),
			                                  host_down.data(),
			                                  saved_embedding_dimension,
			                                  saved_feedforward_dimension))
			{
				std::cerr << "[AI Brain] Failed to download transformer layer " << l
				          << " weights from GPU.\n";
				out.close();
				std::error_code ec;
				std::filesystem::remove(temp_path, ec);
				return false;
			}

			if (layer_weights[l].attention_scale_master != nullptr &&
			    layer_weights[l].feedforward_scale_master != nullptr)
			{
				if (!download_norm_scales(host_attn_scale.data(),
				                          host_ffn_scale.data(),
				                          &layer_weights[l],
				                          saved_embedding_dimension))
				{
					std::cerr << "[AI Brain] Failed to download transformer layer " << l
					          << " RMSNorm scales from GPU.\n";
					out.close();
					std::error_code ec;
					std::filesystem::remove(temp_path, ec);
					return false;
				}
			}
			else
			{
				std::fill(host_attn_scale.begin(), host_attn_scale.end(), 1.0f);
				std::fill(host_ffn_scale.begin(), host_ffn_scale.end(), 1.0f);
			}

			if (!check_finite(host_q) || !check_finite(host_k) || !check_finite(host_v) ||
			    !check_finite(host_o) || !check_finite(host_gate) || !check_finite(host_up) ||
			    !check_finite(host_down) || !check_finite(host_attn_scale) ||
			    !check_finite(host_ffn_scale))
			{
				std::cerr << "[AI Brain] Refusing to save corrupt checkpoint: transformer layer "
				          << l << " weights contain NaN or Inf.\n";
				out.close();
				std::error_code ec;
				std::filesystem::remove(temp_path, ec);
				return false;
			}

			out.write(reinterpret_cast<const char*>(host_q.data()), dd_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_k.data()), dd_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_v.data()), dd_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_o.data()), dd_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_gate.data()), df_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_up.data()), df_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_down.data()), df_elements * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_attn_scale.data()),
			          saved_embedding_dimension * sizeof(float));
			out.write(reinterpret_cast<const char*>(host_ffn_scale.data()),
			          saved_embedding_dimension * sizeof(float));
		}
	}

	out.flush();
	if (!out.good())
	{
		std::cerr << "[AI Brain] Stream error while writing weights to: " << temp_path << "\n";
		out.close();
		std::error_code ec;
		std::filesystem::remove(temp_path, ec);
		return false;
	}
	out.close();

	// 5. Atomically replace the target file
	std::error_code ec;
	if (std::filesystem::exists(path, ec))
	{
		std::filesystem::remove(path, ec);
	}
	ec.clear();
	std::filesystem::rename(temp_path, path, ec);
	if (ec)
	{
		std::error_code copy_ec;
		std::filesystem::copy_file(
		    temp_path, path, std::filesystem::copy_options::overwrite_existing, copy_ec);
		std::error_code remove_ec;
		std::filesystem::remove(temp_path, remove_ec);
		if (copy_ec)
		{
			std::cerr << "[AI Brain] Failed to rename/copy " << temp_path << " to " << path << ": "
			          << copy_ec.message() << "\n";
			return false;
		}
	}

	vocabulary_checksum = header.vocabulary_checksum;
	if (has_transformer)
	{
		const size_t xform_total =
		    saved_layer_count *
		    (4 * (saved_embedding_dimension * saved_embedding_dimension) +
		     3 * (saved_embedding_dimension * saved_feedforward_dimension));
		std::cout << "[AI Brain] Saved " << header.weight_count << " weights, " << header.bias_count
		          << " biases, " << (header.vocab_size * header.embedding_dim)
		          << " embeddings, and " << xform_total << " transformer weights ("
		          << saved_layer_count << " layers) to " << path << "\n"
		          << std::flush;
	}
	else
	{
		std::cout << "[AI Brain] Saved " << header.weight_count << " weights, " << header.bias_count
		          << " biases, and " << (header.vocab_size * header.embedding_dim)
		          << " embeddings to " << path << "\n"
		          << std::flush;
	}
	if (!had_host_embeddings && !host_embeddings.empty())
	{
		std::vector<float>().swap(host_embeddings);
	}
	return true;
}

bool AI::read_loss(double& mean_loss, size_t& steps)
{
	TrainingTelemetry telemetry {};
	if (!read_telemetry(telemetry))
	{
		return false;
	}
	mean_loss = telemetry.mean_loss;
	steps = telemetry.steps;
	return true;
}

bool AI::read_telemetry(TrainingTelemetry& telemetry)
{
	// index:  0 1 2 3 4
	float slots[telemetry_slot_count] = {};

	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);

	// unable to download data from GPU
	if (!download_telemetry(&gpu_activations, slots))
	{
		return false;
	}

	telemetry.steps = pending_steps_;
	const size_t opt_steps = pending_optimizer_steps_;
	pending_steps_ = 0;
	pending_optimizer_steps_ = 0;

	const double step_count = (telemetry.steps > 0) ? static_cast<double>(telemetry.steps) : 1.0;
	const double grad_divisor = (opt_steps > 0) ? static_cast<double>(opt_steps) : step_count;

	const double output_count =
	    static_cast<double>((telemetry.steps > 0 ? telemetry.steps : 1) *
	                        (target_elements_y_total_ > 0 ? target_elements_y_total_ : 1));

	telemetry.mean_loss =
	    (telemetry.steps > 0) ? static_cast<double>(slots[telemetry_loss]) / step_count : 0.0;

	telemetry.gradient_norm =
	    std::sqrt(static_cast<double>(slots[telemetry_gradient_square]) / grad_divisor);
	telemetry.nonfinite_count = static_cast<size_t>(slots[telemetry_nonfinite]);
	telemetry.dead_fraction = static_cast<double>(slots[telemetry_dead_output]) / output_count;
	telemetry.activation_magnitude =
	    std::sqrt(static_cast<double>(slots[telemetry_activation_square]) / output_count);

	return true;
}

bool AI::evaluate_validation(const std::vector<uint32_t>& validation_tokens,
                             size_t window_size,
                             double& validation_loss)
{
	if (window_size == 0 || validation_tokens.size() <= window_size ||
	    gpu_embeddings.d_table == nullptr)
	{
		return false;
	}

	synchronize_stream(&gpu_portion, 0);
	synchronize_stream(&gpu_portion, 1);

	const size_t total_windows = validation_tokens.size() - window_size;
	const size_t max_windows = std::min<size_t>(32, total_windows);
	const size_t stride = (total_windows > max_windows) ? (total_windows / max_windows) : 1;
	const size_t vocab_bound = (active_vocab_size > 0) ? active_vocab_size : vocab_size;

	std::vector<std::bfloat16_t> dummy_target(target_elements_y_total_,
	                                          static_cast<std::bfloat16_t>(0.0f));
	std::vector<float> probabilities;
	if (!enable_transformer)
	{
		probabilities.assign(vocab_bound, 0.0f);
	}

	double total_loss = 0.0;
	size_t evaluated = 0;

	gpu_embeddings.active_vocab_size = active_vocab_size;
	gpu_embeddings.temperature = 1.0f;

	const TransformerLayout layout = resolve_transformer_layout();
	if (enable_transformer)
	{
		const size_t model_dim = layout.model_dimension;
		const size_t heads = layout.head_count;
		const size_t feedforward_dimension = layout.feedforward_dimension;

		bool layers_ready =
		    (layer_weights.size() == layout.transformer_layer_count && !layer_weights.empty());
		for (size_t l = 0; layers_ready && l < layer_weights.size(); ++l)
		{
			if (layer_weights[l].d_query_weights == nullptr ||
			    layer_weights[l].transformer_dim != model_dim ||
			    layer_weights[l].transformer_ffn != feedforward_dimension)
			{
				layers_ready = false;
			}
		}
		if (!layers_ready)
		{
			if (!build_transformer_block(model_dim,
			                             heads,
			                             feedforward_dimension,
			                             layout.transformer_layer_count,
			                             config::transformer_random_seed))
			{
				return false;
			}
		}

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
				return false;
			}
			gpu_portion.context_elements = input_elements_x_total_;
		}
	}

	for (size_t idx = 0; idx < max_windows; ++idx)
	{
		const size_t start = idx * stride;
		if (start + window_size >= validation_tokens.size())
		{
			break;
		}
		const uint32_t target_id = validation_tokens[start + window_size];
		if (target_id == vocab::PAD || target_id == vocab::UNK || target_id >= vocab_bound)
		{
			continue;
		}
		if (dummy_target.size() * sizeof(std::bfloat16_t) >= sizeof(uint32_t))
		{
			std::memcpy(dummy_target.data(), &target_id, sizeof(uint32_t));
		}

		if (!upload_tokens_to_gpu(validation_tokens.data() + start,
		                          window_size,
		                          dummy_target.data(),
		                          dummy_target.size(),
		                          &gpu_portion,
		                          0))
		{
			return false;
		}

		if (enable_transformer && !layer_weights.empty() &&
		    layer_weights[0].d_query_weights != nullptr &&
		    gpu_portion.d_context_window[0] != nullptr)
		{
			const size_t model_dim = layout.model_dimension;
			const size_t heads = layout.head_count;
			const size_t feedforward_dimension = layout.feedforward_dimension;

			launch_gather_embeddings_batched(
			    static_cast<const uint32_t*>(gpu_portion.d_token_ids[0]),
			    gpu_embeddings.d_table,
			    gpu_portion.d_context_window[0],
			    static_cast<uint32_t>(window_size),
			    static_cast<uint32_t>(model_dim),
			    static_cast<uint32_t>(vocab_size),
			    gpu_portion.stream[0]);

			for (size_t l = 0; l < layer_weights.size(); ++l)
			{
				if (!transformer_forward_block(gpu_portion.d_context_window[0],
				                               &layer_weights[l],
				                               &layer_activations[l],
				                               window_size,
				                               model_dim,
				                               heads,
				                               feedforward_dimension,
				                               gpu_portion.stream[0]))
				{
					return false;
				}
			}

			const bool fwd_ok = forward_pass_with_embeddings(&gpu_portion,
			                                                 &gpu_embeddings,
			                                                 &layer_weights[0],
			                                                 &gpu_activations,
			                                                 input_elements_x_total_,
			                                                 target_elements_y_total_,
			                                                 0,
			                                                 false /* gather_embeddings */,
			                                                 false /* compute_output_probs */);
			if (!fwd_ok)
			{
				return false;
			}

			double window_loss = 0.0;
			if (!evaluate_sequence_loss(&gpu_portion,
			                            &gpu_embeddings,
			                            &gpu_activations,
			                            window_size,
			                            model_dim,
			                            0,
			                            &window_loss))
			{
				return false;
			}
			total_loss += window_loss;
			++evaluated;
		}
		else
		{
			if (!forward_pass_with_embeddings(&gpu_portion,
			                                  &gpu_embeddings,
			                                  &gpu_weights,
			                                  &gpu_activations,
			                                  input_elements_x_total_,
			                                  target_elements_y_total_,
			                                  0))
			{
				return false;
			}

			synchronize_stream(&gpu_portion, 0);

			if (!download_probabilities(&gpu_activations, probabilities.data(), vocab_bound))
			{
				return false;
			}

			const uint32_t safe_target = (target_id < vocab_bound) ? target_id : 0U;
			const float target_prob = std::max(probabilities[safe_target], 1e-35f);
			total_loss += static_cast<double>(-std::log(target_prob));
			++evaluated;
		}
	}

	if (evaluated == 0)
	{
		return false;
	}

	validation_loss = total_loss / static_cast<double>(evaluated);
	return true;
}
