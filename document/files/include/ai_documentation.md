<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/ai.hpp` — Core `AI` Engine Class & State Declaration

- **Source File:** `core/include/ai.hpp` ([View Source](../../../core/include/ai.hpp))
- **Line Count:** `307` lines
- **Language / Standard:** C++23 header (`INCLUDE_AI_HPP`; uses `<stdfloat>` / `std::bfloat16_t`, compiled with `-std=c++23` per [Makefile](../../../core/Makefile))
- **Subsystem:** Core Neural Engine Interface (`AI` Class, Dual Training/Inference State, Paged KV Cache, CUDA Graphs, MoE & `XIOM` Native Stacked Pipeline)
- **Implementing Sources:** [ai.cpp](../../../core/src/ai.cpp), [training.cpp](../../../core/src/training.cpp), [interface.cpp](../../../core/src/interface.cpp), [paged_cache.cpp](../../../core/src/paged_cache.cpp), [cuda_graph.cpp](../../../core/src/cuda_graph.cpp)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The primary object-oriented facade (`class AI`) and layout descriptor (`struct TransformerLayout`) governing Project Axiom's neural model state across CPU host memory, CUDA training/inference buffers, PagedAttention block tables, CUDA Graph execution state, Sparse MoE routing, and the native memory-mapped (`XIOM`) stacked inference pipeline.
- **What it does:** Declares all configuration state, host/GPU parameter ownership handles, training orchestration (`train`, `flush_accumulated_gradients`, `read_loss`, `read_telemetry`, `evaluate_validation`), binary weight persistence (`save_weights`, `load_weights`, `verify_weight_checksum`), transformer block execution, KV-cached autoregressive decoding (`step_trained_transformer`, `forward_transformer_step`, `generate`), PagedAttention sequence management, CUDA Graph capture/launch, and MoE routing verification.
- **How it works:** Combines value-initialized hyperparameter fields (anchored to `axiom::*` and `config::*`), `std::vector<float>` host mirrors, C-ABI GPU descriptor structs (`GpuWeights`, `GpuActivations`, `GpuPortion`, `GpuEmbeddings`, `GpuPagedCache`, `GpuGraphExecution`), and raw device pointers (`void*`) that shield CPU C++23 code from CUDA device headers (`__nv_bfloat16`, `cudaStream_t`) while keeping deterministic ownership in `AI::~AI()`.
- **Why it exists:** Provides a unified C++23 interface consumed by the CLI (`main.cpp`), C ABI (`axiom_c_api.cpp`), and test runners while decoupling host compilation (`g++ -std=c++23`) from NVCC-compiled CUDA kernels (`cuda_transfer.dll`).

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<atomic>` | Atomic support (transitively paired with concurrent pipeline state) | [ai.hpp#L17](../../../core/include/ai.hpp#L17) |
| `<cstddef>` | Defines `size_t` | [ai.hpp#L18](../../../core/include/ai.hpp#L18) |
| `<cstdint>` | Defines `uint32_t`, `uint64_t` | [ai.hpp#L19](../../../core/include/ai.hpp#L19) |
| `<functional>` | `std::function<void(const std::string&)>` streaming token callbacks in `generate()` | [ai.hpp#L20](../../../core/include/ai.hpp#L20) |
| `<memory>` | `std::unique_ptr<PagedBlockManager>` | [ai.hpp#L21](../../../core/include/ai.hpp#L21) |
| `<mutex>` | `mutable std::mutex inference_mutex_` | [ai.hpp#L22](../../../core/include/ai.hpp#L22) |
| `<stdfloat>` | C++23 `std::bfloat16_t` vectors for inference and transformer APIs | [ai.hpp#L23](../../../core/include/ai.hpp#L23) |
| `<string>` | File paths, prompts, and vocabulary strings | [ai.hpp#L24](../../../core/include/ai.hpp#L24) |
| `<unordered_map>` | `axiom_vocab_` and `axiom_reverse_vocab_` token maps | [ai.hpp#L25](../../../core/include/ai.hpp#L25) |
| `<vector>` | Host buffers, per-layer GPU arrays, token IDs, and KV-cache pointer lists | [ai.hpp#L26](../../../core/include/ai.hpp#L26) |

### Project Headers & Forward Declarations

| Item | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI API header exposing `GpuWeights`, `GpuActivations`, `GpuPortion`, `GpuEmbeddings`, `GpuPagedCache`, `GpuGraphExecution`, and kernel/memory entry points | [ai.hpp#L28](../../../core/include/ai.hpp#L28) |
| `"config.hpp"` | Defaults (`config::*`), `Elements`, `TrainStatus`, `TrainingTelemetry`, `SamplingConfig`, `AxiomModelConfig`, `TransformerLayerWeights` | [ai.hpp#L29](../../../core/include/ai.hpp#L29) |
| `"optimizer.hpp"` | `Portion` and `Optimizer` streaming/prefetch types | [ai.hpp#L30](../../../core/include/ai.hpp#L30) |
| `"paged_cache.hpp"` | `SequenceContext` and `PagedBlockManager` | [ai.hpp#L31](../../../core/include/ai.hpp#L31) |
| `class Parser;` | Forward declaration for tokenization in `generate()` | [ai.hpp#L33](../../../core/include/ai.hpp#L33) |
| `struct Input;` | Forward declaration for CLI/input state in `generate()` | [ai.hpp#L34](../../../core/include/ai.hpp#L34) |

### Include Guard

- `#ifndef INCLUDE_AI_HPP` / `#define INCLUDE_AI_HPP` ([ai.hpp#L14-L15](../../../core/include/ai.hpp#L14-L15), closed at [ai.hpp#L307](../../../core/include/ai.hpp#L307)).

---

## 3. Constants, Macros, Types & Data Structures

### `struct TransformerLayout` (lines 36–42)

Canonical transformer dimension tuple returned by `AI::resolve_transformer_layout()`:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `model_dimension` | `size_t` | `0` | Model hidden dimension (`D`) |
| `head_count` | `size_t` | `0` | Attention head count |
| `feedforward_dimension` | `size_t` | `0` | SwiGLU feedforward hidden dimension |
| `layer_count` | `size_t` | `0` | Active transformer layer count |

### `class AI` — Member Data Layout (lines 44–290)

#### Private State (lines 47–57)

| Member | Type | Default | Role |
| :--- | :--- | :--- | :--- |
| `input_elements_x_total` | `size_t` | `0` | Flattened input element count (`X`) |
| `target_elements_y_total` | `size_t` | `0` | Flattened target element count (`Y`) |
| `weight_min` | `float` | `0` | Lower bound of uniform weight initialization range |
| `weight_max` | `float` | `0` | Upper bound of uniform weight initialization range |
| `pending_steps` | `size_t` | `0` | Training steps executed since last `read_loss()` / `read_telemetry()` |
| `pending_optimizer_steps` | `size_t` | `0` | Accumulated micro-steps pending optimizer update |

#### Public Model & Training Configuration (lines 66–80)

| Member | Type | Default | Role |
| :--- | :--- | :--- | :--- |
| `vocab_size` | `size_t` | `config::default_vocab_size` (`32768`) | Allocated embedding table vocabulary capacity |
| `embedding_dim` | `size_t` | `axiom::TOKEN_DIM` (`2048`) | Token embedding width |
| `active_vocab_size` | `size_t` | `0` | Active vocabulary bound used for tied logits/softmax |
| `vocabulary_checksum` | `uint64_t` | `0` | 64-bit vocabulary checksum bound to `AXIOM_V2` persistence |
| `random_seed` | `uint32_t` | `config::random_seed` (`1337U`) | PRNG seed for baseline initialization |
| `gradient_accumulation_steps` | `size_t` | `1` | Micro-steps per optimizer step |
| `accumulation_micro_step` | `size_t` | `0` | Current micro-step counter within accumulation window |
| `last_predicted_token_id` | `uint32_t` | `0` | Latest GPU argmax discrete token prediction (Milestone 3) |
| `enable_transformer` | `bool` | `false` | Toggles Phase 3 multi-layer transformer readout/training path |
| `num_heads` | `size_t` | `axiom::NUM_HEADS` (`32`) | Query attention head count |
| `ffn_dimension` | `size_t` | `axiom::FFN_DIM` (`6144`) | SwiGLU FFN dimension |

#### CPU Host Buffers & Multi-Layer Training State (lines 83–95)

| Member | Type | Default | Role |
| :--- | :--- | :--- | :--- |
| `host_weights` | `std::vector<float>` | empty | Host FP32 legacy flat weight buffer |
| `host_bias` | `std::vector<float>` | empty | Host FP32 legacy bias buffer |
| `host_embeddings` | `std::vector<float>` | empty | Host FP32 embedding matrix mirror |
| `training_layers` | `size_t` | `config::default_training_layers` (`4`) | Configured multi-layer transformer training depth |
| `layer_weights` | `std::vector<GpuWeights>` | empty | Per-layer GPU weight descriptors for multi-layer transformer training |
| `layer_activations` | `std::vector<GpuActivations>` | empty | Per-layer GPU activation descriptors for multi-layer transformer training |

#### Primary GPU Memory State (lines 100–106)

| Member | Type | Role |
| :--- | :--- | :--- |
| `gpu_weights` | `GpuWeights` | Primary GPU weight, FP32 master, AdamW moment, and gradient buffers |
| `gpu_activations` | `GpuActivations` | Primary GPU output, loss/telemetry, softmax, and transformer intermediate buffers |
| `gpu_portion` | `GpuPortion` | Reusable double-buffered PCIe input/target staging (`[2]` streams & events) |
| `gpu_embeddings` | `GpuEmbeddings` | GPU embedding table, FP32 master, AdamW moments, and readout RMSNorm scale |
| `gpu_paged_cache` | `GpuPagedCache` | Physical KV-cache block pool (`d_key_blocks`, `d_value_blocks`, `d_block_table`) |
| `block_manager` | `std::unique_ptr<PagedBlockManager>` | Host-side physical block reference-counting / COW allocator |
| `gpu_graph_execution` | `GpuGraphExecution` | Captured CUDA Graph / `cudaGraphExec_t` training execution handle |

#### Trained `AXIOM_V1` Transformer KV Cache State (lines 144–149)

| Member | Type | Default | Role |
| :--- | :--- | :--- | :--- |
| `cached_attention_keys` | `std::vector<void*>` | empty | Per-layer device K-cache buffers for trained transformer decoding |
| `cached_attention_values` | `std::vector<void*>` | empty | Per-layer device V-cache buffers for trained transformer decoding |
| `trained_cache_capacity` | `size_t` | `0` | Cached sequence length capacity |
| `trained_cache_dim` | `size_t` | `0` | Cached hidden dimension |
| `trained_logits_buffer` | `void*` | `nullptr` | Reusable device logits buffer for `step_trained_transformer()` |
| `trained_logits_capacity` | `size_t` | `0` | Capacity of `trained_logits_buffer` |

#### Axiom Native Stacked Pipeline (`XIOM` mmap Inference, lines 257–290)

| Member | Type | Default | Role |
| :--- | :--- | :--- | :--- |
| `config_` | `AxiomModelConfig` | default-constructed | Model geometry and RoPE/RMSNorm metadata loaded from `XIOM` file |
| `layers_` | `std::vector<TransformerLayerWeights>` | empty | Per-layer device weight pointer slices into `d_weights_arena_` |
| `d_weights_arena_` | `void*` | `nullptr` | Contiguous device weights arena for the mmap inference model |
| `d_embed_tokens_` | `const void*` | `nullptr` | Device pointer to token embedding matrix |
| `d_final_norm_weight_` | `const void*` | `nullptr` | Device pointer to final RMSNorm weight |
| `d_lm_head_weight_` | `const void*` | `nullptr` | Device pointer to output LM head projection weight |
| `d_curr_token_` | `void*` | `nullptr` | Device scalar holding current token ID |
| `d_curr_pos_` | `void*` | `nullptr` | Device scalar holding current sequence position |
| `d_residual_stream_` | `void*` | `nullptr` | Device residual activation buffer |
| `d_normed_x_` | `void*` | `nullptr` | Device normalized hidden-state buffer |
| `d_q_`, `d_k_`, `d_v_` | `void*` | `nullptr` | Device Q/K/V projection scratch buffers |
| `d_attn_out_` | `void*` | `nullptr` | Device attention output buffer |
| `d_proj_tmp_` | `void*` | `nullptr` | Device projection temporary buffer |
| `d_gate_buf_`, `d_up_buf_`, `d_act_buf_` | `void*` | `nullptr` | Device SwiGLU FFN gate, up, and activation scratch buffers |
| `d_block_table_` | `void*` | `nullptr` | Device PagedAttention block table |
| `d_pred_id_` | `void*` | `nullptr` | Device scalar for predicted token ID |
| `d_logits_` | `void*` | `nullptr` | Device logits buffer |
| `h_pred_id_` | `uint32_t` | `0` | Host staging variable for predicted token ID |
| `d_k_cache_`, `d_v_cache_` | `std::vector<void*>` | empty | Per-layer device KV caches for native stacked inference |
| `compute_stream_` | `void*` | `nullptr` | Dedicated CUDA stream handle (`cudaStream_t` via `create_cuda_stream()`) |
| `axiom_vocab_` | `std::unordered_map<std::string, uint32_t>` | empty | Token string to ID vocabulary map |
| `axiom_reverse_vocab_` | `std::unordered_map<uint32_t, std::string>` | empty | Token ID to string reverse vocabulary map |
| `cached_tokens_` | `std::vector<uint32_t>` | empty | Cached prompt/context token prefix |
| `inference_mutex_` | `mutable std::mutex` | default-constructed | Synchronization mutex protecting inference state |

---

## 4. Functions, Methods & Kernels Reference

> Note: Aside from the deleted copy operations and inline `has_transformer_model()`, `core/include/ai.hpp` declares `AI` methods whose definitions live out-of-line across `core/src/ai.cpp`, `core/src/training.cpp`, `core/src/interface.cpp`, `core/src/paged_cache.cpp`, and `core/src/cuda_graph.cpp`. No CUDA `__global__` or `__device__` kernels are defined in `ai.hpp`.

### Private Helper

#### `bool AI::read_prediction(std::vector<float>& output_prediction)` ([ai.hpp#L59](../../../core/include/ai.hpp#L59))
- **Parameters:** `std::vector<float>& output_prediction` — destination buffer receiving forward-pass probabilities/output.
- **Return Value:** `bool` — `true` on successful copy of forward output and GPU argmax token to host.
- **Definition Location:** Out-of-line in [interface.cpp#L169](../../../core/src/interface.cpp#L169).

### Constructors, Destructor & Copy Control

#### `AI::AI(const AI&) = delete` ([ai.hpp#L62](../../../core/include/ai.hpp#L62))
- **Behavior:** Deleted copy constructor; prevents shallow duplication of owning GPU device pointers, CUDA streams, and `PagedBlockManager`.

#### `AI& AI::operator=(const AI&) = delete` ([ai.hpp#L64](../../../core/include/ai.hpp#L64))
- **Behavior:** Deleted copy assignment operator.

#### `AI::AI()` ([ai.hpp#L109](../../../core/include/ai.hpp#L109))
- **Parameters:** None (default constructor for standalone inference/serving).
- **Behavior (observed in [ai.cpp#L45-L56](../../../core/src/ai.cpp#L45-L56)):** Initializes `input_elements_x_total` (`axiom::FAN_IN_DIM`), `target_elements_y_total` (`axiom::TOKEN_DIM`), `weight_min`/`weight_max` (`config::weight_min`/`weight_max`), sets `vocab_size = config::default_vocab_size`, `embedding_dim = axiom::TOKEN_DIM`, `num_heads = axiom::NUM_HEADS`, `ffn_dimension = axiom::FFN_DIM`, and allocates `compute_stream_ = create_cuda_stream()`.

#### `AI::AI(size_t input_elements_x_total, size_t target_elements_y_total, float weight_min, float weight_max, Elements& elements, bool allocate_legacy_flat = true, bool allocate_embeddings = true)` ([ai.hpp#L113-L119](../../../core/include/ai.hpp#L113-L119))
- **Parameters:**
  - `input_elements_x_total` — flattened input dimension (`X`).
  - `target_elements_y_total` — flattened output/embedding dimension (`Y`).
  - `weight_min`, `weight_max` — uniform weight initialization interval bounds.
  - `elements` — in/out `Elements` receiving legacy `weight_elements` and `bias_elements` counts.
  - `allocate_legacy_flat` — allocates `host_weights`/`host_bias` when `true`, or sets `elements` counts to `0` when `false`.
  - `allocate_embeddings` — invokes `ensure_training_embeddings()` when `true`.
- **Behavior (observed in [ai.cpp#L58-L99](../../../core/src/ai.cpp#L58-L99)):** Populates `elements`, sizes host vectors if `allocate_legacy_flat`, sets `embedding_dim` (falling back to `axiom::TOKEN_DIM` if `target_elements_y_total == 0`), calls `reset_weights(elements)`, conditionally calls `ensure_training_embeddings()`, and creates `compute_stream_`.

#### `AI::~AI()` ([ai.hpp#L121](../../../core/include/ai.hpp#L121))
- **Behavior (observed in [ai.cpp#L301-L318](../../../core/src/ai.cpp#L301-L318)):** Deterministically releases all GPU and host resources in order: `free_training_graph_resources()`, `free_paged_cache_memory()`, `release_trained_cache()`, `free_gpu(&gpu_portion)`, `free_gpu_weights(&gpu_weights)`, `free_gpu_activations(&gpu_activations)`, `free_gpu_embeddings(&gpu_embeddings)`, `free_training_layers()`, `release_inference_model()`, and destroys `compute_stream_` if non-null.

### Weight & Memory Lifecycle Management

#### `bool AI::upload_weights()` ([ai.hpp#L124](../../../core/include/ai.hpp#L124))
- **Return Value:** `bool` (`true` on upload success). Declared in `ai.hpp`; defined in [ai.cpp#L320](../../../core/src/ai.cpp#L320).

#### `bool AI::download_weights()` ([ai.hpp#L127](../../../core/include/ai.hpp#L127))
- **Return Value:** `bool` (`true` on download success into `host_weights`/`host_bias`). Declared in `ai.hpp`; defined in [ai.cpp#L347](../../../core/src/ai.cpp#L347).

#### `void AI::release_legacy_weights()` ([ai.hpp#L130](../../../core/include/ai.hpp#L130))
- **Behavior:** Releases unused legacy flat input-to-output weights when using the transformer readout. Defined in [ai.cpp#L367](../../../core/src/ai.cpp#L367).

#### `bool AI::ensure_training_embeddings(bool populate_host = true)` ([ai.hpp#L133](../../../core/include/ai.hpp#L133))
- **Parameters:** `populate_host` — whether to populate `host_embeddings` during initialization.
- **Return Value:** `bool`. Defined in [ai.cpp#L374](../../../core/src/ai.cpp#L374).

#### `bool AI::resize_vocabulary(size_t new_vocab_size)` ([ai.hpp#L134](../../../core/include/ai.hpp#L134))
- **Parameters:** `new_vocab_size` — target vocabulary capacity.
- **Return Value:** `bool`. Defined in [ai.cpp#L418](../../../core/src/ai.cpp#L418).

#### `void AI::release_training_embeddings()` ([ai.hpp#L135](../../../core/include/ai.hpp#L135))
- **Behavior:** Frees training embedding allocations on demand. Defined in [ai.cpp#L509](../../../core/src/ai.cpp#L509).

#### `TransformerLayout AI::resolve_transformer_layout() const noexcept` ([ai.hpp#L138](../../../core/include/ai.hpp#L138))
- **Return Value:** `TransformerLayout` — canonical dimensions shared across training, validation, and inference.
- **Qualifiers:** `const noexcept`. Defined in [ai.cpp#L228](../../../core/src/ai.cpp#L228).

#### `void AI::release_inference_model()` ([ai.hpp#L141](../../../core/include/ai.hpp#L141))
- **Behavior:** Frees mmap GQA inference arena, activation buffers, and KV cache. Defined in [ai.cpp#L658](../../../core/src/ai.cpp#L658).

#### `void AI::reset_weights(Elements& elements)` ([ai.hpp#L157](../../../core/include/ai.hpp#L157))
- **Parameters:** `elements` — parameter count descriptor.
- **Behavior (observed in [ai.cpp#L101-L104](../../../core/src/ai.cpp#L101-L104)):** Forwards to `reset_weights(elements, false)`.

#### `void AI::reset_weights(Elements& elements, bool verbose)` ([ai.hpp#L158](../../../core/include/ai.hpp#L158))
- **Parameters:** `elements` — parameter count descriptor; `verbose` — enables diagnostic logging.
- **Behavior:** Re-initializes network parameters to the chaotic uniform distribution `[weight_min, weight_max]`. Defined in [ai.cpp#L106](../../../core/src/ai.cpp#L106).

#### `void AI::free_training_layers()` ([ai.hpp#L161](../../../core/include/ai.hpp#L161))
- **Behavior:** Frees multi-layer transformer training weights and activations (`layer_weights`, `layer_activations`). Defined in [ai.cpp#L213](../../../core/src/ai.cpp#L213).

### Trained `AXIOM_V1` Transformer KV-Cached Decoding

#### `bool AI::ensure_trained_cache(size_t max_seq_len)` ([ai.hpp#L150](../../../core/include/ai.hpp#L150))
- **Parameters:** `max_seq_len` — maximum cached sequence length.
- **Return Value:** `bool`. Defined in [ai.cpp#L516](../../../core/src/ai.cpp#L516).

#### `void AI::release_trained_cache()` ([ai.hpp#L151](../../../core/include/ai.hpp#L151))
- **Behavior:** Releases `cached_attention_keys`, `cached_attention_values`, and `trained_logits_buffer`. Defined in [ai.cpp#L577](../../../core/src/ai.cpp#L577).

#### `bool AI::step_trained_transformer(uint32_t token_id, size_t token_pos, std::vector<float>* out_logits = nullptr)` ([ai.hpp#L152-L154](../../../core/include/ai.hpp#L152-L154))
- **Parameters:**
  - `token_id` — discrete token ID to decode.
  - `token_pos` — zero-based position in the KV cache.
  - `out_logits` — optional host vector pointer receiving step logits when non-null.
- **Return Value:** `bool`. Defined in [ai.cpp#L602](../../../core/src/ai.cpp#L602).

### Training, Telemetry & Validation

#### `TrainStatus AI::train(Optimizer& optimizer, Portion& portion)` ([ai.hpp#L164](../../../core/include/ai.hpp#L164))
- **Parameters:** `optimizer` — data streamer/prefetcher; `portion` — pinned staging context window and token buffers.
- **Return Value:** `TrainStatus` (`Trained`, `NoData`, or `Failed`). Defined in [training.cpp#L25](../../../core/src/training.cpp#L25).

#### `bool AI::flush_accumulated_gradients(float learning_rate)` ([ai.hpp#L165](../../../core/include/ai.hpp#L165))
- **Parameters:** `learning_rate` — optimizer step size applied when flushing accumulated micro-step gradients.
- **Return Value:** `bool`. Defined in [training.cpp#L264](../../../core/src/training.cpp#L264).

#### `bool AI::read_loss(double& mean_loss, size_t& steps)` ([ai.hpp#L170](../../../core/include/ai.hpp#L170))
- **Parameters:** `mean_loss` — receives mean loss since last call; `steps` — receives number of steps averaged.
- **Return Value:** `bool`. Synchronizes/waits for GPU telemetry; intended once per reporting interval. Defined in [training.cpp#L546](../../../core/src/training.cpp#L546).

#### `bool AI::read_telemetry(TrainingTelemetry& telemetry)` ([ai.hpp#L172](../../../core/include/ai.hpp#L172))
- **Parameters:** `telemetry` — receives loss, gradient norm, activation magnitude, dead fraction, nonfinite count, and step count.
- **Return Value:** `bool`. Defined in [training.cpp#L556](../../../core/src/training.cpp#L556).

#### `bool AI::evaluate_validation(const std::vector<uint32_t>& validation_tokens, size_t window_size, double& validation_loss)` ([ai.hpp#L174-L176](../../../core/include/ai.hpp#L174-L176))
- **Parameters:** `validation_tokens` — held-out token sequence; `window_size` — evaluation window length; `validation_loss` — output mean validation loss.
- **Return Value:** `bool`. Defined in [training.cpp#L594](../../../core/src/training.cpp#L594).

### Weight Persistence & Checksum Verification

#### `bool AI::save_weights(const std::string& path = config::weights_file, uint64_t checkpoint_checksum = 0)` ([ai.hpp#L179-L180](../../../core/include/ai.hpp#L179-L180))
- **Parameters:** `path` — destination checkpoint file path; `checkpoint_checksum` — 64-bit vocabulary checksum embedded in the `AXIOM_V2` header.
- **Return Value:** `bool`. Defined in [training.cpp#L284](../../../core/src/training.cpp#L284).

#### `bool AI::load_weights(const std::string& path = config::weights_file, uint64_t expected_vocabulary_checksum = 0)` ([ai.hpp#L182-L183](../../../core/include/ai.hpp#L182-L183))
- **Parameters:** `path` — source checkpoint file path; `expected_vocabulary_checksum` — expected 64-bit vocabulary checksum when validating `AXIOM_V2` checkpoints (`0` when unchecked).
- **Return Value:** `bool`. Defined in [ai.cpp#L756](../../../core/src/ai.cpp#L756).

#### `static bool AI::verify_weight_checksum(const std::string& path, uint64_t expected_vocabulary_checksum, uint64_t* file_vocabulary_checksum = nullptr)` ([ai.hpp#L185-L187](../../../core/include/ai.hpp#L185-L187))
- **Parameters:** `path` — checkpoint file path; `expected_vocabulary_checksum` — checksum to verify; `file_vocabulary_checksum` — optional output pointer receiving the file's stored checksum.
- **Return Value:** `bool`. Static inspection utility callable without instantiating `AI`. Defined in [ai.cpp#L691](../../../core/src/ai.cpp#L691).

### Forward Inference & Text Generation

#### `bool AI::predict(const std::vector<std::bfloat16_t>& context_window, std::vector<float>& output_prediction)` ([ai.hpp#L190-L191](../../../core/include/ai.hpp#L190-L191))
- **Parameters:** `context_window` — pre-embedded `std::bfloat16_t` context tensor; `output_prediction` — output prediction vector (no gradient updates).
- **Return Value:** `bool`. Defined in [interface.cpp#L24](../../../core/src/interface.cpp#L24).

#### `bool AI::predict_tokens(const std::vector<uint32_t>& context_ids, std::vector<float>& output_prediction)` ([ai.hpp#L195-L196](../../../core/include/ai.hpp#L195-L196))
- **Parameters:** `context_ids` — right-aligned token ID sequence (`PAD = 0`) gathered from GPU embeddings; `output_prediction` — output prediction vector.
- **Return Value:** `bool`. Defined in [interface.cpp#L66](../../../core/src/interface.cpp#L66).

#### `bool AI::generate(const std::string& prompt, Parser& parser, Input& input, size_t max_new_tokens = config::default_max_new_tokens, const SamplingConfig& config = {}, std::function<void(const std::string&)> token_callback = nullptr)` ([ai.hpp#L199-L204](../../../core/include/ai.hpp#L199-L204))
- **Parameters:** `prompt` — input prompt string; `parser` — tokenizer/detokenizer; `input` — input stream/parser context; `max_new_tokens` — generation budget; `config` — `SamplingConfig`; `token_callback` — optional streaming token callback.
- **Return Value:** `bool`. Defined in [interface.cpp#L192](../../../core/src/interface.cpp#L192).

### Phase 3: Transformer Block Construction & Execution

#### `bool AI::build_transformer_block(size_t hidden_dim, size_t heads = axiom::NUM_HEADS, size_t feedforward_network_dimension = axiom::FFN_DIM, size_t transformer_layer_count = config::default_training_layers, uint32_t transformer_randomizer_seed = config::default_transformer_randomizer_seed)` ([ai.hpp#L207-L212](../../../core/include/ai.hpp#L207-L212))
- **Parameters:** `hidden_dim`, `heads`, `feedforward_network_dimension`, `transformer_layer_count`, `transformer_randomizer_seed`.
- **Return Value:** `bool`. Defined in [ai.cpp#L1203](../../../core/src/ai.cpp#L1203).

#### `bool AI::forward_transformer(std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length)` ([ai.hpp#L214](../../../core/include/ai.hpp#L214))
- **Parameters:** `hidden_states` — in/out `std::bfloat16_t` sequence activations; `sequence_length` — active sequence length.
- **Return Value:** `bool`. Defined in [ai.cpp#L1241](../../../core/src/ai.cpp#L1241).

#### `bool AI::backward_transformer(const std::vector<float>& grad_output, std::vector<float>& grad_input, const std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length, float learning_rate)` ([ai.hpp#L216-L220](../../../core/include/ai.hpp#L216-L220))
- **Parameters:** `grad_output` — upstream FP32 gradients; `grad_input` — output input gradients; `hidden_states` — forward activations; `sequence_length`; `learning_rate`.
- **Return Value:** `bool`. Defined in [ai.cpp#L1284](../../../core/src/ai.cpp#L1284).

### Phase 4: PagedAttention KV-Cache & Block Management

#### `bool AI::build_paged_cache(size_t total_blocks = config::paged_total_blocks, size_t block_size = config::paged_block_size)` ([ai.hpp#L223-L224](../../../core/include/ai.hpp#L223-L224))
- **Parameters:** `total_blocks` — physical block pool size; `block_size` — tokens per block.
- **Return Value:** `bool`. Defined in [paged_cache.cpp#L27](../../../core/src/paged_cache.cpp#L27).

#### `void AI::free_paged_cache_memory()` ([ai.hpp#L225](../../../core/include/ai.hpp#L225))
- **Behavior:** Releases GPU paged KV blocks and resets `block_manager`. Defined in [paged_cache.cpp#L43](../../../core/src/paged_cache.cpp#L43).

#### `bool AI::fork_sequence_context(const SequenceContext& parent, SequenceContext& child)` ([ai.hpp#L226](../../../core/include/ai.hpp#L226))
- **Parameters:** `parent` — source sequence context; `child` — forked sequence sharing physical KV blocks via reference counting.
- **Return Value:** `bool`. Defined in [paged_cache.cpp#L48](../../../core/src/paged_cache.cpp#L48).

#### `bool AI::append_sequence_token(SequenceContext& sequence, const std::vector<std::bfloat16_t>& key, const std::vector<std::bfloat16_t>& value)` ([ai.hpp#L227-L229](../../../core/include/ai.hpp#L227-L229))
- **Parameters:** `sequence` — target sequence context; `key`, `value` — token K/V vectors to append (handling Copy-On-Write / block allocation).
- **Return Value:** `bool`. Defined in [paged_cache.cpp#L60](../../../core/src/paged_cache.cpp#L60).

#### `void AI::release_sequence_context(SequenceContext& sequence)` ([ai.hpp#L230](../../../core/include/ai.hpp#L230))
- **Parameters:** `sequence` — sequence context whose block table references are decremented/freed. Defined in [paged_cache.cpp#L112](../../../core/src/paged_cache.cpp#L112).

#### `bool AI::forward_paged_attention(const SequenceContext& sequence, const std::vector<std::bfloat16_t>& query, std::vector<std::bfloat16_t>& output, size_t query_length)` ([ai.hpp#L231-L234](../../../core/include/ai.hpp#L231-L234))
- **Parameters:** `sequence` — sequence block table; `query` — query activations; `output` — attention output; `query_length`.
- **Return Value:** `bool`. Defined in [paged_cache.cpp#L122](../../../core/src/paged_cache.cpp#L122).

### Phase 5: CUDA Graphs Execution

#### `bool AI::build_training_graph(Optimizer& optimizer, Portion& portion)` ([ai.hpp#L237](../../../core/include/ai.hpp#L237))
- **Parameters:** `optimizer`, `portion`.
- **Return Value:** `bool`. Captures training execution into `gpu_graph_execution`. Defined in [cuda_graph.cpp#L20](../../../core/src/cuda_graph.cpp#L20).

#### `bool AI::launch_training_graph_step()` ([ai.hpp#L238](../../../core/include/ai.hpp#L238))
- **Return Value:** `bool`. Replays instantiated CUDA graph step. Defined in [cuda_graph.cpp#L71](../../../core/src/cuda_graph.cpp#L71).

#### `void AI::free_training_graph_resources()` ([ai.hpp#L239](../../../core/include/ai.hpp#L239))
- **Behavior:** Releases CUDA graph resources in `gpu_graph_execution`. Defined in [cuda_graph.cpp#L84](../../../core/src/cuda_graph.cpp#L84).

#### `float AI::benchmark_graph_launch_latency(int iterations = config::default_graph_benchmark_iterations)` ([ai.hpp#L240-L241](../../../core/include/ai.hpp#L240-L241))
- **Parameters:** `iterations` — launch repetitions to measure.
- **Return Value:** `float` — measured launch latency in milliseconds. Defined in [cuda_graph.cpp#L88](../../../core/src/cuda_graph.cpp#L88).

### Phase 6: Sparse Mixture of Experts (MoE) Routing

#### `bool AI::build_expert_layers(size_t hidden_dim, size_t feedforward_network_dimension, size_t num_experts = config::default_num_experts)` ([ai.hpp#L244-L246](../../../core/include/ai.hpp#L244-L246))
- **Parameters:** `hidden_dim`, `feedforward_network_dimension`, `num_experts`.
- **Return Value:** `bool`. Defined in [ai.cpp#L1337](../../../core/src/ai.cpp#L1337).

#### `bool AI::forward_mixture_experts(std::vector<std::bfloat16_t>& hidden_states, size_t sequence_length, std::vector<int>& routing_histogram)` ([ai.hpp#L248-L250](../../../core/include/ai.hpp#L248-L250))
- **Parameters:** `hidden_states`, `sequence_length`, `routing_histogram` — per-expert token assignment histogram.
- **Return Value:** `bool`. Defined in [ai.cpp#L1348](../../../core/src/ai.cpp#L1348).

#### `bool AI::verify_routing_balance(const std::vector<int>& routing_histogram, size_t total_tokens, size_t num_experts = config::default_num_experts)` ([ai.hpp#L252-L254](../../../core/include/ai.hpp#L252-L254))
- **Parameters:** `routing_histogram`, `total_tokens`, `num_experts`.
- **Return Value:** `bool`. Defined in [ai.cpp#L1376](../../../core/src/ai.cpp#L1376).

### Axiom Native Stacked Pipeline (`XIOM` mmap Inference)

#### `bool AI::load_vocabulary(const std::string& vocab_path)` ([ai.hpp#L292](../../../core/include/ai.hpp#L292))
- **Parameters:** `vocab_path` — path to vocabulary file populating `axiom_vocab_` and `axiom_reverse_vocab_`.
- **Return Value:** `bool`. Defined in [ai.cpp#L1411](../../../core/src/ai.cpp#L1411).

#### `bool AI::load_axiom_model_mmap(const char* filepath)` ([ai.hpp#L293](../../../core/include/ai.hpp#L293))
- **Parameters:** `filepath` — path to memory-mapped native `XIOM` model binary.
- **Return Value:** `bool`. Defined in [ai.cpp#L1451](../../../core/src/ai.cpp#L1451).

#### `bool AI::has_transformer_model() const noexcept` ([ai.hpp#L294-L297](../../../core/include/ai.hpp#L294-L297))
- **Parameters:** None.
- **Return Value:** `bool` — returns `d_weights_arena_ != nullptr` inline.
- **Qualifiers:** `const noexcept`.

#### `void AI::forward_transformer_step(int token_id, int token_pos, float* d_out_logits, void* stream)` ([ai.hpp#L298](../../../core/include/ai.hpp#L298))
- **Parameters:** `token_id`, `token_pos`, `d_out_logits` (device logits pointer), `stream` (CUDA stream handle).
- **Return Value:** `void`. Defined in [ai.cpp#L1723](../../../core/src/ai.cpp#L1723).

#### `bool AI::generate(const std::string& prompt, size_t max_new_tokens, float temperature, int top_k, float top_p, std::function<void(const std::string&)> token_callback)` ([ai.hpp#L299-L304](../../../core/include/ai.hpp#L299-L304))
- **Parameters:** `prompt`, `max_new_tokens`, `temperature`, `top_k`, `top_p`, `token_callback` — native stacked pipeline generation overload (distinct from the `Parser&`/`Input&`/`SamplingConfig` overload at lines 199–204).
- **Return Value:** `bool`. Defined in [ai.cpp#L1819](../../../core/src/ai.cpp#L1819).

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & RAII:**
  - `AI` owns host vectors (`host_weights`, `host_bias`, `host_embeddings`, `layer_weights`, `layer_activations`, `cached_attention_keys`, `cached_attention_values`, `layers_`, `d_k_cache_`, `d_v_cache_`, `cached_tokens_`), `std::unique_ptr<PagedBlockManager> block_manager`, CUDA stream `compute_stream_`, and all device buffers inside `gpu_*` and `d_*_` pointers.
  - Copy construction and copy assignment are explicitly deleted (`= delete`) to enforce unique ownership and prevent double-free of CUDA allocations.
  - `AI::~AI()` invokes explicit teardown across CUDA graphs, paged cache, trained cache, `gpu_portion`, `gpu_weights`, `gpu_activations`, `gpu_embeddings`, `layer_*`, `d_weights_arena_`/mmap inference buffers, and `compute_stream_`.
- **VRAM & PCIe Staging Architecture:**
  - `gpu_portion` uses double-buffered device arrays (`[2]`) with per-buffer CUDA streams and `compute_done` / `loss_ready_event` synchronization handles (defined in [gpu_types.cuh#L31-L66](../../../core/src/CUDA/util/gpu_types.cuh#L31-L66)).
  - `d_weights_arena_` holds a single contiguous device weight arena for native `XIOM` mmap models, while `TransformerLayerWeights` entries in `layers_` and `d_embed_tokens_` / `d_final_norm_weight_` / `d_lm_head_weight_` act as non-owning `const void*` views into it.
- **Concurrency:**
  - `mutable std::mutex inference_mutex_` guards concurrent native stacked inference entry points without restricting `const` query semantics.
  - `Portion` synchronization flags (`buffer_in_use`, `context_in_use`) live in [optimizer.hpp](../../../core/include/optimizer.hpp) and coordinate host prefetching against `AI::train()`.

---

## 6. Cross-References

- **Source File:** [ai.hpp](../../../core/include/ai.hpp)
- **Header Dependencies & Docs:**
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](./config_documentation.md)
  - [shared_params.h](../../../core/include/shared_params.h) — [shared_params_documentation.md](./shared_params_documentation.md)
  - [transfer.hpp](../../../core/include/transfer.hpp) — [transfer_documentation.md](./transfer_documentation.md)
  - [optimizer.hpp](../../../core/include/optimizer.hpp)
  - [paged_cache.hpp](../../../core/include/paged_cache.hpp)
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh) & [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
- **Implementation Translation Units:**
  - [ai.cpp](../../../core/src/ai.cpp)
  - [training.cpp](../../../core/src/training.cpp)
  - [interface.cpp](../../../core/src/interface.cpp)
  - [paged_cache.cpp](../../../core/src/paged_cache.cpp)
  - [cuda_graph.cpp](../../../core/src/cuda_graph.cpp)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
