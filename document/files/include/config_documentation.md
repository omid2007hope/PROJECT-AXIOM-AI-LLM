<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/config.hpp` — Engine Configuration, Binary Headers & Vocabulary Map

- **Source File:** `core/include/config.hpp` ([View Source](../../../core/include/config.hpp))
- **Line Count:** `364` lines
- **Language / Standard:** C++ header (`INCLUDE_CONFIG_HPP`; compiled under host `g++ -std=c++23` and `nvcc --std=c++20` per [Makefile](../../../core/Makefile))
- **Subsystem:** Runtime Configuration, Binary Persistence Headers, Multimodal Vocabulary Partition & Model Metadata
- **Paired Source:** Header-only configuration definitions (RAII `FormatGuard` implemented inline; no paired `.cpp`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The central C++ configuration header (`INCLUDE_CONFIG_HPP`) defining Axiom's packed binary checkpoint headers (`LegacyWeightHeader`, `AxiomWeightHeader`), application execution modes (`AppMode`), unified hyperparameter and filesystem defaults (`struct Config` and `namespace config`), the 151,936-slot multimodal token ID map (`namespace vocab`), telemetry/sampling/model metadata structs, and `FormatGuard`.
- **What it does:** Bridges compile-time model geometry from `shared_params.h` into host subsystems (`ai.hpp`, `optimizer.hpp`, `paged_cache.hpp`, `transfer.hpp`) and CUDA layers while enforcing binary header layout sizes (`56` bytes, `64` bytes, `<= 64` bytes) and contiguous vocabulary slot invariants via `static_assert`.
- **How it works:** Groups all scalar and path defaults as `static constexpr` members inside `struct Config`, re-exports them as free `constexpr` symbols in `namespace config` and `namespace vocab`, and defines `#pragma pack(push, 1)` binary headers for deterministic disk and `mmap` serialization.
- **Why it exists:** Decouples architectural model invariants (`shared_params.h`) from runtime policies (learning rate, gradient accumulation, streaming buffer sizes, checkpoint magic constants, folder layout, and token-ID slot reservations) in a single includeable header with zero runtime initialization order issues.

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<cstddef>` | Defines `size_t` | [config.hpp#L17](../../../core/include/config.hpp#L17) |
| `<cstdint>` | Defines fixed-width integer types (`uint32_t`, `uint64_t`) | [config.hpp#L18](../../../core/include/config.hpp#L18) |
| `<ios>` | Provides `std::ios_base::fmtflags` and `std::streamsize` for `FormatGuard` | [config.hpp#L19](../../../core/include/config.hpp#L19) |
| `<ostream>` | Provides `std::ostream` for `FormatGuard` | [config.hpp#L20](../../../core/include/config.hpp#L20) |

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"shared_params.h"` | Supplies canonical model dimensions (`axiom::*`) and `AXIOM_ROPE_THETA` | [config.hpp#L22](../../../core/include/config.hpp#L22) |

### Macros & Packing Directives

- Include guard: `INCLUDE_CONFIG_HPP` ([config.hpp#L14-L15](../../../core/include/config.hpp#L14-L15), closed at [config.hpp#L364](../../../core/include/config.hpp#L364)).
- Packing scope: `#pragma pack(push, 1)` at [config.hpp#L45](../../../core/include/config.hpp#L45) through `#pragma pack(pop)` at [config.hpp#L70](../../../core/include/config.hpp#L70), wrapping `LegacyWeightHeader` and `AxiomWeightHeader`.

---

## 3. Constants, Macros, Types & Data Structures

### `class FormatGuard` (lines 24–43)

RAII guard that captures and restores an `std::ostream`'s formatting flags and floating-point precision.

| Member | Visibility | Type | Purpose | Source Line |
| :--- | :--- | :--- | :--- | :--- |
| `stream_` | `private` | `std::ostream&` | Referenced output stream whose formatting state is preserved | [config.hpp#L40](../../../core/include/config.hpp#L40) |
| `flags_` | `private` | `std::ios_base::fmtflags` | Saved `stream.flags()` captured at construction | [config.hpp#L41](../../../core/include/config.hpp#L41) |
| `precision_` | `private` | `std::streamsize` | Saved `stream.precision()` captured at construction | [config.hpp#L42](../../../core/include/config.hpp#L42) |

### Packed Binary Weight Headers (`#pragma pack(push, 1)`, lines 45–73)

#### `struct LegacyWeightHeader` (lines 47–56)

`static_assert(sizeof(LegacyWeightHeader) == 56, "LegacyWeightHeader must be exactly 56 bytes")` ([config.hpp#L72](../../../core/include/config.hpp#L72)).

| Field | Type | Default Value | Description |
| :--- | :--- | :--- | :--- |
| `magic[8]` | `char[8]` | `{'A','X','I','O','M','_','V','1'}` | 8-byte ASCII format signature (`AXIOM_V1`) |
| `input_elements_x_total` | `uint64_t` | `0` | Total input vector elements (`X`) |
| `target_elements_y_total` | `uint64_t` | `0` | Total target vector elements (`Y`) |
| `weight_count` | `uint64_t` | `0` | Legacy flat weight element count |
| `bias_count` | `uint64_t` | `0` | Legacy flat bias element count |
| `vocab_size` | `uint64_t` | `0` | Saved vocabulary capacity |
| `embedding_dim` | `uint64_t` | `0` | Saved embedding dimension |

#### `struct AxiomWeightHeader` (lines 58–68)

`static_assert(sizeof(AxiomWeightHeader) == 64, "AxiomWeightHeader must be exactly 64 bytes")` ([config.hpp#L73](../../../core/include/config.hpp#L73)).

| Field | Type | Default Value | Description |
| :--- | :--- | :--- | :--- |
| `magic[8]` | `char[8]` | `{'A','X','I','O','M','_','V','2'}` | 8-byte ASCII format signature (`AXIOM_V2`) |
| `input_elements_x_total` | `uint64_t` | `0` | Total input vector elements (`X`) |
| `target_elements_y_total` | `uint64_t` | `0` | Total target vector elements (`Y`) |
| `weight_count` | `uint64_t` | `0` | Legacy flat weight element count |
| `bias_count` | `uint64_t` | `0` | Legacy flat bias element count |
| `vocab_size` | `uint64_t` | `0` | Saved vocabulary capacity |
| `embedding_dim` | `uint64_t` | `0` | Saved embedding dimension |
| `vocabulary_checksum` | `uint64_t` | `0` | 64-bit vocabulary checksum validated on load |

### `enum class AppMode` (lines 75–84)

Enumerates top-level application execution modes:
- `Chat` ([config.hpp#L77](../../../core/include/config.hpp#L77))
- `Use` ([config.hpp#L78](../../../core/include/config.hpp#L78))
- `BulkTrain` ([config.hpp#L79](../../../core/include/config.hpp#L79))
- `Test` ([config.hpp#L80](../../../core/include/config.hpp#L80))
- `Benchmark` ([config.hpp#L81](../../../core/include/config.hpp#L81))
- `Server` ([config.hpp#L82](../../../core/include/config.hpp#L82))
- `Exit` ([config.hpp#L83](../../../core/include/config.hpp#L83))

### `struct Config` (lines 86–166)

All members of `struct Config` are `static constexpr`:

#### Host RAM, Core Dimensions & Initialization (lines 89–98)

| Member | Type | Value | Meaning |
| :--- | :--- | :--- | :--- |
| `ram_buffer_size` | `size_t` | `4194304` | Host streaming RAM buffer token capacity (`4M` tokens, ~16 MB for `16 GB DDR5` safety) |
| `token_dim` | `size_t` | `axiom::TOKEN_DIM` | Hidden representation dimension (`2048`) |
| `context_window_size` | `size_t` | `axiom::CONTEXT_WINDOW` | Training context window length (`1024`) |
| `learning_rate` | `float` | `0.0003f` | Cosine peak learning rate for ~1.5B scale |
| `loss_report_interval` | `size_t` | `1000` | Training steps between telemetry/loss reports |
| `weight_min` | `float` | `-0.0011960399f` | Lower uniform bound (`-sqrt(3/K)` for `K = 1024 * 2048 = 2,097,152`) |
| `weight_max` | `float` | `0.0011960399f` | Upper uniform bound (`+sqrt(3/K)` for `K = 2,097,152`) |
| `random_seed` | `uint32_t` | `1337U` | Host PRNG seed for baseline initialization and shuffling |

#### Training & CLI Defaults (lines 101–104)

| Member | Type | Value | Meaning |
| :--- | :--- | :--- | :--- |
| `default_training_epochs` | `size_t` | `4` | Default training epoch count |
| `default_min_frequency` | `uint32_t` | `3` | Default minimum token frequency threshold |
| `default_token_budget` | `size_t` | `16384` | Default token budget |
| `default_target_stop_loss` | `double` | `2.2` | Default target loss for early stopping |

#### Streaming, Test Counters & Progress Display (lines 107–117)

| Member | Type | Value | Meaning |
| :--- | :--- | :--- | :--- |
| `CHUNK_TOKENS` | `size_t` | `65536` | Streaming chunk token count |
| `chunk_position` | `size_t` | `0` | Initial chunk offset constant |
| `tokens_written` | `size_t` | `0` | Initial written-token counter constant |
| `last_percentage` | `size_t` | `0` | Initial progress percentage constant |
| `minimum_limit` | `size_t` | `500000` | Minimum threshold limit |
| `io_buffer_bytes` | `size_t` | `65536` | File I/O buffer size in bytes (`64 KiB`) |
| `progress_min_file_bytes` | `uint64_t` | `5ULL * 1024ULL * 1024ULL` | Minimum file size (`5 MiB`) before displaying progress bar |
| `progress_step_bytes` | `uint64_t` | `2ULL * 1024ULL * 1024ULL` | Progress update byte granularity (`2 MiB`) |
| `progress_bar_width` | `int` | `24` | Console progress bar width in characters |

#### Transformer, MoE, PagedAttention & Generation Defaults (lines 122–152)

| Member | Type | Value | Meaning |
| :--- | :--- | :--- | :--- |
| `default_training_layers` | `size_t` | `4` | Active training layers fitting FP32 AdamW (~9.5 GB VRAM on 12 GB RTX 4080 Laptop) |
| `axiom_model_magic` | `uint32_t` | `0x4D4F4958U` | Native mmap model magic (`"XIOM"` little-endian) |
| `axiom_model_version` | `uint32_t` | `2U` | Native mmap model format version |
| `axiom_model_header_bytes` | `size_t` | `64` | Reserved header footprint in bytes |
| `xform_magic` | `uint64_t` | `0x5458464DU` | Transformer block magic v1 (`"TXFM"`) |
| `xform_v2_magic` | `uint64_t` | `0x54584632U` | Transformer block magic v2 (`"TXF2"`) |
| `xform_v3_magic` | `uint64_t` | `0x54584633U` | Transformer block magic v3 (`"TXF3"`) |
| `num_layers` | `uint32_t` | `static_cast<uint32_t>(axiom::TRANSFORMER_LAYER_COUNT)` | Canonical total layer count (`24`) |
| `rms_norm_eps` | `float` | `axiom::NORM_EPSILON` | RMSNorm epsilon (`1e-6f`) |
| `rope_theta` | `float` | `AXIOM_ROPE_THETA` | RoPE base frequency (`1000000.0f`) |
| `max_seq_len_cap` | `uint32_t` | `static_cast<uint32_t>(axiom::PAGED_TOTAL_BLOCKS * axiom::PAGED_BLOCK_SIZE)` | Maximum KV-cached sequence length (`32768U`) |
| `mmap_chunk_bytes` | `size_t` | `128ULL * 1024ULL * 1024ULL` | Mmap staging chunk limit (`128 MiB`) for 16 GB DDR5 safety |
| `paged_total_blocks` | `size_t` | `axiom::PAGED_TOTAL_BLOCKS` | Total physical PagedAttention blocks (`2048`) |
| `paged_block_size` | `size_t` | `axiom::PAGED_BLOCK_SIZE` | Tokens per PagedAttention block (`16`) |
| `default_max_new_tokens` | `size_t` | `512` | Default autoregressive generation token limit |
| `default_temperature` | `float` | `0.7f` | Default softmax sampling temperature |
| `default_top_k` | `int` | `40` | Default top-K sampling cutoff |
| `default_top_p` | `float` | `0.9f` | Default nucleus (top-P) probability mass cutoff |
| `default_vocab_size` | `size_t` | `32768` | Initial default `AI::vocab_size` prior to resizing/loading |
| `default_grad_accum` | `size_t` | `16` | Default gradient accumulation micro-steps |
| `max_gradient_norm` | `float` | `1.0f` | Global gradient L2 clipping threshold |
| `adamw_beta2` | `float` | `0.95f` | AdamW second-moment exponential decay rate (`beta2`) |
| `default_num_experts` | `size_t` | `8` | Default Sparse MoE expert count |
| `default_graph_benchmark_iterations` | `int` | `100` | Default iterations for `AI::benchmark_graph_launch_latency` |
| `transformer_randomizer_seed` | `uint32_t` | `axiom::TRANSFORMER_RANDOMIZER_SEED` | Transformer weight randomizer seed (`42U`) |
| `transformer_weight_layers` | `size_t` | `axiom::TRANSFORMER_LAYER_COUNT` | Layer count for transformer weights (`24`) |

#### Folder Layout & Filenames (lines 155–165)

| Member | Type | Literal Value |
| :--- | :--- | :--- |
| `database_folder` | `const char*` | `"database"` |
| `models_folder` | `const char*` | `"models"` |
| `training_folder` | `const char*` | `"training"` |
| `archive_folder` | `const char*` | `"archive"` |
| `embedded_file` | `const char*` | `"embedded_data.bin"` |
| `asset_folder` | `const char*` | `"asset_sample"` |
| `weights_file` | `const char*` | `"weights.axiom"` |
| `vocab_file` | `const char*` | `"vocab.axiom"` |
| `llm_weights_file` | `const char*` | `"axiom.axiom"` |
| `llm_weights_3b_file` | `const char*` | `"axiom3b.axiom"` |
| `llm_vocab_file` | `const char*` | `"axiom_vocab.axiom"` |

### `namespace config` (lines 168–247)

Re-exports `Config::*` constants as free `constexpr` symbols in `namespace config`:
- Hyperparameters: `ram_buffer_size`, `token_dim`, `context_window_size`, plus `static_assert(ram_buffer_size % context_window_size == 0, "ram_buffer_size must be an exact multiple of context_window_size")` ([config.hpp#L176-L177](../../../core/include/config.hpp#L176-L177)).
- Optimizer & Initialization: `learning_rate`, `loss_report_interval`, `weight_min`, `weight_max`, `random_seed`.
- Training & CLI Defaults: `default_training_layers`, `default_training_epochs`, `default_min_frequency`, `default_token_budget`, `default_target_stop_loss`.
- Streaming, Buffering & Display: `chunk_tokens` (`Config::CHUNK_TOKENS`), `minimum_limit`, `io_buffer_bytes`, `progress_min_file_bytes`, `progress_step_bytes`, `progress_bar_width`. *(Note: `Config::chunk_position`, `Config::tokens_written`, and `Config::last_percentage` are not re-exported into `namespace config`.)*
- Transformer, MoE, PagedAttention & Generation: `axiom_model_magic`, `axiom_model_version`, `axiom_model_header_bytes`, `xform_magic`, `xform_v2_magic`, `xform_v3_magic`, `num_layers`, `rms_norm_eps`, `rope_theta`, `max_seq_len_cap`, `mmap_chunk_bytes`, `paged_total_blocks`, `paged_block_size`, `default_max_new_tokens`, `default_temperature`, `default_top_k`, `default_top_p`, `default_vocab_size`, `default_grad_accum`, `max_gradient_norm`, `adamw_beta2`, `default_num_experts`, `default_graph_benchmark_iterations`.
- Weight Randomization Aliases: `default_transformer_randomizer_seed = axiom::TRANSFORMER_RANDOMIZER_SEED` ([config.hpp#L230](../../../core/include/config.hpp#L230)), `default_transformer_layer_count = axiom::TRANSFORMER_LAYER_COUNT` ([config.hpp#L232](../../../core/include/config.hpp#L232)).
- Folder Layout: `database_folder`, `models_folder`, `training_folder`, `archive_folder`, `embedded_file`, `asset_folder`, `weights_file`, `vocab_file`, `llm_weights_file`, `llm_weights_3b_file`, `llm_vocab_file`.

### `namespace vocab` (lines 249–295)

Defines the deterministic `VOCAB_SIZE = axiom::VOCAB_SIZE` (`151,936`) token ID partitioning:

| Constant | Value (`uint32_t`) | Slot Range / Span | Purpose |
| :--- | :--- | :--- | :--- |
| `VOCAB_SIZE` | `axiom::VOCAB_SIZE` (`151936`) | `[0 .. 151935]` | Total vocabulary capacity |
| `PAD` | `0` | Special `[0 .. 3]` | Padding token ID |
| `UNK` | `1` | Special `[0 .. 3]` | Unknown token ID |
| `BOS` | `2` | Special `[0 .. 3]` | Beginning-of-sequence token ID |
| `EOS` | `3` | Special `[0 .. 3]` | End-of-sequence token ID |
| `VISUAL_START_ID` / `VISUAL_END_ID` | `4` / `259` | `256` slots | Discrete image bytes (`0x00..0xFF`) |
| `VIDEO_START_ID` / `VIDEO_END_ID` | `260` / `515` | `256` slots | Discrete video bytes (`0x00..0xFF`) |
| `ACOUSTIC_START_ID` / `ACOUSTIC_END_ID` | `516` / `771` | `256` slots | Discrete acoustic bytes (`0x00..0xFF`) |
| `TEXT_START_ID` / `TEXT_MAX_ID` | `772` / `151039` | `150,268` slots | Text words, subwords, code tokens, numbers, and math symbols |
| `EXPANSION_START_ID` / `EXPANSION_MAX_ID` | `151040` / `151551` | `512` slots | Reserved expansion slots for future modality codebooks |
| `ENDOFTEXT_TOKEN_ID` | `151643` | Chat template | External BPE end-of-text token ID (Qwen3-compatible) |
| `IM_START_TOKEN_ID` | `151644` | Chat template | External BPE `<\|im_start\|>` role marker ID |
| `IM_END_TOKEN_ID` | `151645` | Chat template | External BPE `<\|im_end\|>` turn-end marker ID |

**Compile-Time Partition Invariants (`static_assert`, lines 284–294):**
- `EOS + 1 == VISUAL_START_ID`
- `VISUAL_END_ID - VISUAL_START_ID + 1 == 256`
- `VISUAL_END_ID + 1 == VIDEO_START_ID`
- `VIDEO_END_ID - VIDEO_START_ID + 1 == 256`
- `VIDEO_END_ID + 1 == ACOUSTIC_START_ID`
- `ACOUSTIC_END_ID - ACOUSTIC_START_ID + 1 == 256`
- `ACOUSTIC_END_ID + 1 == TEXT_START_ID`
- `TEXT_MAX_ID + 1 == EXPANSION_START_ID`
- `EXPANSION_MAX_ID - EXPANSION_START_ID + 1 == 512`
- `EXPANSION_MAX_ID < ENDOFTEXT_TOKEN_ID`
- `IM_END_TOKEN_ID < VOCAB_SIZE`

### Data & Configuration Structs / Enums (lines 297–362)

#### `struct Elements` (lines 297–301)

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `weight_elements` | `size_t` | `0` | Total legacy flat weight scalar count |
| `bias_elements` | `size_t` | `0` | Total legacy flat bias scalar count |

#### `enum class TrainStatus` (lines 304–309)

Return status for `AI::train()`:
- `Trained` — one full forward + backward step ran
- `NoData` — RAM buffer is exhausted; caller must refill it
- `Failed` — a CUDA step failed (already reported on `stderr`)

#### `struct TrainingTelemetry` (lines 311–319)

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `mean_loss` | `double` | `0.0` | Mean training loss across reported steps |
| `gradient_norm` | `double` | `0.0` | Pre-clipping gradient norm summary |
| `activation_magnitude` | `double` | `0.0` | Output activation magnitude summary |
| `dead_fraction` | `double` | `0.0` | Fraction of near-zero ("dead") output activations |
| `nonfinite_count` | `size_t` | `0` | Count of `NaN`/`Inf` detections |
| `steps` | `size_t` | `0` | Number of accumulated training steps covered |

#### `struct SamplingConfig` (lines 321–327)

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `temperature` | `float` | `Config::default_temperature` (`0.7f`) | Logit scaling temperature |
| `top_k` | `int` | `Config::default_top_k` (`40`) | Top-K candidate cutoff |
| `top_p` | `float` | `Config::default_top_p` (`0.9f`) | Top-P nucleus probability threshold |
| `seed` | `uint64_t` | `0` | Sampling RNG seed |

#### `struct AxiomModelConfig` (lines 329–346)

Validated by `static_assert(sizeof(AxiomModelConfig) <= Config::axiom_model_header_bytes, "AxiomModelConfig must fit inside axiom_model_header_bytes (64)")` ([config.hpp#L345-L346](../../../core/include/config.hpp#L345-L346)).

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `magic` | `uint32_t` | `Config::axiom_model_magic` (`0x4D4F4958U`) | Model file magic (`"XIOM"`) |
| `version` | `uint32_t` | `Config::axiom_model_version` (`2U`) | Binary container format version |
| `num_layers` | `uint32_t` | `Config::num_layers` (`24`) | Transformer layer count |
| `hidden_dim` | `uint32_t` | `static_cast<uint32_t>(axiom::TOKEN_DIM)` (`2048`) | Model hidden dimension |
| `num_q_heads` | `uint32_t` | `static_cast<uint32_t>(axiom::NUM_HEADS)` (`32`) | Query attention head count |
| `num_kv_heads` | `uint32_t` | `static_cast<uint32_t>(axiom::NUM_KV_HEADS)` (`8`) | Key/value attention head count |
| `head_dim` | `uint32_t` | `static_cast<uint32_t>(axiom::HEAD_DIM)` (`64`) | Per-head dimension |
| `feedforward_network_dimension` | `uint32_t` | `static_cast<uint32_t>(axiom::FFN_DIM)` (`6144`) | SwiGLU FFN dimension |
| `vocab_size` | `uint32_t` | `axiom::VOCAB_SIZE` (`151936`) | Model vocabulary size |
| `max_seq_len` | `uint32_t` | `Config::max_seq_len_cap` (`32768`) | Maximum sequence length capacity |
| `rms_norm_eps` | `float` | `Config::rms_norm_eps` (`1e-6f`) | RMSNorm epsilon |
| `rope_theta` | `float` | `Config::rope_theta` (`1000000.0f`) | RoPE base frequency |

#### `struct TransformerLayerWeights` (lines 348–362)

Device-memory pointer bundle for one `XIOM` v2 GQA Transformer layer (all fields initialized to `nullptr`, type `const void*`):
- `d_input_layernorm` — pre-attention RMSNorm weight
- `d_q_proj_weight`, `d_q_proj_bias` — query projection weight and optional bias
- `d_k_proj_weight`, `d_k_proj_bias` — key projection weight and optional bias
- `d_v_proj_weight`, `d_v_proj_bias` — value projection weight and optional bias
- `d_o_proj_weight` — attention output projection weight
- `d_post_attn_layernorm` — post-attention / pre-FFN RMSNorm weight
- `d_gate_proj_weight`, `d_up_proj_weight`, `d_down_proj_weight` — SwiGLU FFN projection weights

---

## 4. Functions, Methods & Kernels Reference

Only `FormatGuard` defines member functions in `core/include/config.hpp`; no free functions or CUDA kernels are declared or defined.

### `FormatGuard::FormatGuard(std::ostream& stream)` ([config.hpp#L27-L30](../../../core/include/config.hpp#L27-L30))
- **Parameters:** `std::ostream& stream` — target stream whose state is guarded.
- **Return Value:** Constructor.
- **Behavior:** Stores reference `stream_` and snapshots `stream.flags()` into `flags_` and `stream.precision()` into `precision_` via member initializer list.
- **Edge-Case Guards:** Holds a non-owning reference (`std::ostream&`); caller must keep `stream` alive past `FormatGuard` destruction.

### `FormatGuard::~FormatGuard()` ([config.hpp#L31-L35](../../../core/include/config.hpp#L31-L35))
- **Parameters:** None.
- **Return Value:** Destructor.
- **Behavior:** Restores `stream_.flags(flags_)` and `stream_.precision(precision_)` on scope exit, preventing stream manipulator leakage across formatted prints.

### `FormatGuard::FormatGuard(const FormatGuard&) = delete` ([config.hpp#L36](../../../core/include/config.hpp#L36))
- **Behavior:** Deleted copy constructor; prevents duplicate restoration of stream flags.

### `FormatGuard& FormatGuard::operator=(const FormatGuard&) = delete` ([config.hpp#L37](../../../core/include/config.hpp#L37))
- **Behavior:** Deleted copy assignment operator; enforces strict scoped ownership of the reference-bound guard.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Lifetime:**
  - `Config`, `namespace config`, `namespace vocab`, and `enum` definitions hold only `constexpr` compile-time constants and string literals with static storage duration.
  - `TransformerLayerWeights` holds non-owning `const void*` device pointers pointing into an arena managed externally (e.g., `AI::d_weights_arena_`).
  - `FormatGuard` holds a non-owning `std::ostream&` and restores flags deterministically at scope exit (RAII).
- **Binary Layout & ABI Invariants:**
  - `#pragma pack(push, 1)` guarantees byte-exact serialization without compiler padding (`LegacyWeightHeader == 56` bytes, `AxiomWeightHeader == 64` bytes).
  - `AxiomModelConfig` is checked against the `64`-byte `Config::axiom_model_header_bytes` budget.
- **Algorithmic & Memory Invariants:**
  - `config::ram_buffer_size % config::context_window_size == 0` ensures sliding host streaming buffers align cleanly on context-window boundaries (`4,194,304 % 1024 == 0`).
  - `namespace vocab` guarantees zero overlaps and contiguous codebooks across special tokens `[0..3]`, visual bytes `[4..259]`, video bytes `[260..515]`, acoustic bytes `[516..771]`, text tokens `[772..151039]`, expansion slots `[151040..151551]`, and chat template tokens `[151643..151645]` within `VOCAB_SIZE` (`151,936`).
- **Concurrency:** All constants are immutable; `FormatGuard` mutates only its caller-supplied `std::ostream` and should be scoped per thread holding exclusive access to that stream.

---

## 6. Cross-References

- **Source File:** [config.hpp](../../../core/include/config.hpp)
- **Dependency & Related Headers:**
  - [shared_params.h](../../../core/include/shared_params.h) — [shared_params_documentation.md](./shared_params_documentation.md)
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](./ai_documentation.md)
  - [transfer.hpp](../../../core/include/transfer.hpp) — [transfer_documentation.md](./transfer_documentation.md)
  - [optimizer.hpp](../../../core/include/optimizer.hpp)
  - [paged_cache.hpp](../../../core/include/paged_cache.hpp)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
