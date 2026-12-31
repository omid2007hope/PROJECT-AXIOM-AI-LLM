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

#ifndef INCLUDE_AI_HPP
#define INCLUDE_AI_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stdfloat>
#include <string>
#include <unordered_map>
#include <vector>

#include "../src/CUDA/transfer.cuh"
#include "config.hpp"
#include "optimizer.hpp"
#include "paged_cache.hpp"

class Parser;
struct Input;

struct TransformerLayout
{
	size_t model_dimension = 0;
	size_t head_count = 0;
	size_t feedforward_dimension = 0;
	size_t transformer_layer_count = 0;
};

class AI
{
private:
	size_t input_elements_x_total_ = 0;
	size_t target_elements_y_total_ = 0;

	// Bounds of the uniform distribution used to initialize the weights
	float weight_min_ = 0;
	float weight_max_ = 0;

	// Training steps launched since the last read_loss()
	size_t pending_steps_ = 0;
	size_t pending_optimizer_steps_ = 0;

	// Copies the last forward pass output and the GPU-argmax token to the host
	bool read_prediction(std::vector<float>& output_prediction);

public:
	AI(const AI&) = delete;
	AI& operator=(const AI&) = delete;
	AI(AI&&) = delete;
	AI& operator=(AI&&) = delete;

	size_t vocab_size = config::default_vocabulary_size;
	size_t embedding_dim = axiom::TOKEN_DIM;
	size_t active_vocab_size = 0;
	uint64_t vocabulary_checksum = 0;
	uint32_t random_seed = config::random_seed;
	size_t gradient_accumulation_steps = 1;
	size_t accumulation_micro_step = 0;

	// Milestone 3: Discrete Autoregressive Token Classification
	uint32_t last_predicted_token_id = 0;
	std::string last_stop_reason = "unknown";

	// Phase 3: Transformer Multi-Head Attention & SwiGLU FFN
	bool enable_transformer = false;
	size_t num_heads = axiom::NUM_HEADS;
	size_t ffn_dimension = axiom::FFN_DIM;

	// CPU Memory (High precision float for initialization and updates)
	std::vector<float> host_weights;
	std::vector<float> host_bias;
	std::vector<float> host_embeddings;

	// ***********************
	// Multi Layer Transformer

	// Transformer layer memory Allocation
	size_t transformer_layer_count = config::training_layer_count;

	// Multi-Layered Transformer
	std::vector<GpuWeights> layer_weights;
	std::vector<GpuActivations> layer_activations;

	// ***********************

	// GPU Memory State (The pointers for the VRAM)
	GpuWeights gpu_weights;
	GpuActivations gpu_activations;
	GpuPortion gpu_portion; // Reused across iterations to prevent reallocation
	GpuEmbeddings gpu_embeddings;
	GpuPagedCache gpu_paged_cache;
	// CPU-side owning smart pointer to PagedBlockManager (type: std::unique_ptr<PagedBlockManager>).
	// Origin: created in AI::build_paged_cache (paged_cache.cpp), reset in AI::free_paged_cache_memory.
	std::unique_ptr<PagedBlockManager> block_manager;
	GpuGraphExecution gpu_graph_execution;

	// Default constructor for standalone inference/serving
	AI();

	// Constructor: Takes dimensions and initializes with Chaos (Randomness)
	// inside [weight_min, weight_max]
	AI(size_t input_elements_x_total,
	   size_t target_elements_y_total,
	   float weight_min,
	   float weight_max,
	   Elements& elements,
	   bool allocate_legacy_flat = true,
	   bool allocate_embeddings = true);

	~AI();

	// Method to move memory to GPU
	bool upload_weights();

	// Method to copy the trained weights back into host_weights / host_bias
	bool download_weights();

	// Free unused legacy flat input->output weights when using transformer readout
	void release_legacy_weights();

	// Allocate or release training embedding table on demand
	bool ensure_training_embeddings(bool populate_host = true,
	                                bool allocate_optimizer_states = true);
	bool resize_vocabulary(size_t new_vocab_size);
	void release_training_embeddings();
	void release_training_state();

	// Canonical transformer dimensions shared across training, validation, and inference
	TransformerLayout resolve_transformer_layout() const noexcept;

	// KV cache for trained AXIOM_V1 transformer decoding
	// Per-layer GPU Key cache [max_seq_len * dim]; host vector of opaque device pointers (underlying: __nv_bfloat16*).
	// Origin: allocated in AI::ensure_trained_cache (ai.cpp), written from scratch->d_key in forward_trained_step (forward_pass.cu).
	std::vector<void*> kv_key_caches;
	// Per-layer GPU Value cache [max_seq_len * dim]; host vector of opaque device pointers (underlying: __nv_bfloat16*).
	// Origin: allocated in AI::ensure_trained_cache (ai.cpp), written from scratch->d_value in forward_trained_step (forward_pass.cu).
	std::vector<void*> kv_value_caches;
	// Prefix-cache token IDs currently mirrored in the KV cache; CPU-side std::vector<uint32_t> for fast prefix matching.
	// Origin: added for INF-01 (sprint_1.md); cleared in AI::clear_attention_cache and AI::release_trained_cache (ai.cpp).
	std::vector<uint32_t> cached_prefix_tokens;

	size_t trained_cache_capacity = 0;
	size_t trained_cache_dim = 0;

	size_t trained_logits_capacity = 0;

	// GPU output logits buffer [vocab_bound]; opaque device pointer (underlying: float*).
	// Origin: allocated in AI::ensure_trained_cache (ai.cpp), written by forward_trained_step (forward_pass.cu), freed in AI::release_trained_cache.
	void* trained_logits_buffer = nullptr;
	// Persistent pinned host readback buffer [vocab_bound] for async D2H logits download (INF-06).
	// Origin: allocated via allocate_readback_memory in AI::ensure_trained_cache, freed via pinned_free in AI::release_trained_cache.
	float* trained_host_logits_ = nullptr;
	bool ensure_trained_cache(size_t max_seq_len);
	void clear_attention_cache();
	void release_trained_cache();

	// Single-token KV-cached decode via forward_trained_step; downloads FP32 logits if out_logits != nullptr. Callers: interface.cpp, main.cpp.
	//   token_id   -> history[pos] / token_id / vocab::TEXT_START_ID+i
	//   token_pos  -> pos / current_pos / i (0-based KV cache slot, < trained_cache_capacity)
	//   out_logits -> target_logits / &logits / &bench_logits (nullable; resized to vocab_bound)
	bool step_trained_transformer(uint32_t token_id,
	                              size_t token_pos,
	                              std::vector<float>* out_logits = nullptr);

	// Zero-copy view variant into persistent pinned trained_host_logits_ (avoids per-step std::vector copy).
	bool step_trained_logits(uint32_t token_id,
	                         size_t token_pos,
	                         const float*& out_logits,
	                         size_t& out_vocab_size);

	// Batched KV-cached prompt prefill via transformer_forward_block_chat; downloads FP32 logits if out_logits != nullptr. Caller: interface.cpp.
	//   token_ids  -> history.data() + prefix_match (CPU const uint32_t* slice of new prompt token IDs)
	//   token_count -> history.size() - prefix_match (number of tokens to prefill)
	//   start_pos  -> prefix_match (0-based KV cache slot offset)
	//   out_logits -> &logits (nullable CPU std::vector<float>*; resized to vocab_bound)
	bool step_chat_transformer(const uint32_t* token_ids,
	                           size_t token_count,
	                           size_t start_pos,
	                           std::vector<float>* out_logits = nullptr);

	// Zero-copy batched prefill view into persistent pinned trained_host_logits_.
	bool step_chat_logits(const uint32_t* token_ids,
	                      size_t token_count,
	                      size_t start_pos,
	                      const float*& out_logits,
	                      size_t& out_vocab_size);

	// Method to reset all parameters/weights back to chaotic state
	void reset_weights(Elements& elements);
	void reset_weights(Elements& elements, bool verbose);

	// Method to free transformer training layers
	void free_training_layers();

	// The Training Loop Orchestrator
	TrainStatus train(Optimizer& optimizer, Portion& portion);
	bool flush_accumulated_gradients(float learning_rate);

	// Mean training loss (0.5 * squared error per step, measured before each update)
	// over the steps since the previous call. `steps` receives how many that was.
	// Waits for the GPU to finish, so call it once per report interval, not per step.
	bool read_loss(double& mean_loss, size_t& steps);

	bool read_telemetry(TrainingTelemetry& telemetry);

	bool evaluate_validation(const std::vector<uint32_t>& validation_tokens,
	                         size_t window_size,
	                         double& validation_loss);

	// Weight persistence methods (AXIOM_V2 header stores 64-bit vocabulary checksum)
	bool save_weights(const std::string& path = config::weights_file,
	                  uint64_t checkpoint_checksum = 0);

	bool load_weights(const std::string& path = config::weights_file,
	                  uint64_t expected_vocabulary_checksum = 0,
	                  bool inference_only = false);

	// file_vocabulary_checksum -> nullable CPU uint64_t* output receiving the checksum stored in the checkpoint header.
	static bool verify_weight_checksum(const std::string& path,
	                                   uint64_t expected_vocabulary_checksum,
	                                   uint64_t* file_vocabulary_checksum = nullptr);

	// Forward Inference Engine (no gradient updates)
	bool predict(const std::vector<std::bfloat16_t>& context_window,
	             std::vector<float>& output_prediction);

	// Forward Inference from token IDs (right-aligned, PAD = 0): the GPU gathers the
	// trained embeddings, so inference sees the same inputs as training.
	bool predict_tokens(const std::vector<uint32_t>& context_ids,
	                    std::vector<float>& output_prediction);

	// Autoregressive generation loop with real-time streaming
	bool generate(const std::string& prompt,
	              Parser& parser,
	              Input& input,
	              size_t max_new_tokens = config::max_output_tokens,
	              const SamplingConfig& config = {},
	              std::function<void(const std::string&)> token_callback = nullptr);

	// Phase 3: Transformer Block Construction and Execution
	bool build_transformer_block(
	    size_t hidden_dim,
	    size_t heads = axiom::NUM_HEADS,
	    size_t feedforward_dimension = axiom::FFN_DIM,
	    size_t transformer_layer_count = config::training_layer_count,
	    uint32_t transformer_randomizer_seed = config::transformer_random_seed,
	    bool allocate_optimizer_states = true);

	bool forward_transformer(std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length);

	bool backward_transformer(const std::vector<float>& grad_output,
	                          std::vector<float>& grad_input,
	                          const std::vector<std::bfloat16_t>& hidden_states,
	                          size_t sequence_length,
	                          float learning_rate);

	// Phase 4: PagedAttention KV-Cache & Block Management
	bool build_paged_cache(size_t total_blocks = config::cache_block_count,
	                       size_t block_size = config::cache_block_tokens);
	void free_paged_cache_memory();
	bool fork_sequence_context(const SequenceContext& parent, SequenceContext& child);
	bool append_sequence_token(SequenceContext& sequence,
	                           const std::vector<std::bfloat16_t>& key,
	                           const std::vector<std::bfloat16_t>& value);
	void release_sequence_context(SequenceContext& sequence);
	bool forward_paged_attention(const SequenceContext& sequence,
	                             const std::vector<std::bfloat16_t>& query,
	                             std::vector<std::bfloat16_t>& output,
	                             size_t query_length);

	// Phase 5: Zero-Overhead Hardware Saturation via CUDA Graphs
	bool build_training_graph(Optimizer& optimizer, Portion& portion);
	bool launch_training_graph_step();
	void free_training_graph_resources();
	float benchmark_graph_launch_latency(
	    int iterations = config::graph_benchmark_iterations);

	// Phase 6: Sparse Mixture of Experts (MoE) Routing
	bool build_expert_layers(size_t hidden_dim,
	                         size_t feedforward_dimension,
	                         size_t num_experts = config::default_expert_count);

	bool forward_mixture_experts(std::vector<std::bfloat16_t>& hidden_states,
	                             size_t sequence_length,
	                             std::vector<int>& routing_histogram);

	bool verify_routing_balance(const std::vector<int>& routing_histogram,
	                            size_t total_tokens,
	                            size_t num_experts = config::default_expert_count);

	// Opaque CUDA stream handle for ordering AI compute/transfers (underlying: cudaStream_t).
	// Origin: created via create_cuda_stream() in AI constructors (ai.cpp), destroyed via destroy_cuda_stream() in ~AI.
	void* compute_stream_ = nullptr;
	mutable std::mutex inference_mutex_;
};

#endif // INCLUDE_AI_HPP
