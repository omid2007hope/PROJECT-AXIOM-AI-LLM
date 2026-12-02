<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/interface.cpp` — Forward Inference, Token Prediction & Autoregressive Generation

- **Source File:** `core/src/interface.cpp` ([View Source](../../../core/src/interface.cpp))
- **Line Count:** `532` lines
- **Language / Standard:** C++23 (compiled with `g++ -std=c++23` per [Makefile](../../../core/Makefile); uses `<stdfloat>` / `std::bfloat16_t`)
- **Subsystem:** Core Neural Engine Inference Facade, Token-ID Prediction, Host Sampling (`Top-K` / `Top-P` / Repetition Penalty) & KV-Cached Autoregressive Generation (`AI` Class)
- **Header Declaration:** [ai.hpp](../../../core/include/ai.hpp) ([ai_documentation.md](../include/ai_documentation.md))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** Out-of-line implementation of the `AI` class's inference, prediction readback, and `Parser`/`Input`-integrated autoregressive text generation entry points.
- **What it does:** Implements `AI::predict()`, `AI::predict_tokens()`, the private helper `AI::read_prediction()`, and the `SamplingConfig` overload of `AI::generate()`.
- **How it works:** Validates input dimensions against `input_elements_x_total` and `embedding_dim`, stages BF16 context vectors or discrete `uint32_t` token IDs onto CUDA stream `0` of `gpu_portion`, executes either the multi-layer transformer stack (`launch_gather_embeddings_batched` + `transformer_forward_block` + readout) or the single-layer embedding forward pass, downloads activations and GPU argmax token predictions, and runs autoregressive decoding with a strict allowed-vocabulary mask, repetition penalty, temperature scaling, Top-K sorting, Top-P nucleus filtering, and either KV-cached step decoding or sliding-window `predict_tokens()` fallback.
- **Why it exists:** Separates runtime inference and host-side stochastic/greedy sampling logic from model initialization/mmap `XIOM` serving ([ai.cpp](../../../core/src/ai.cpp)) and training/checkpoint persistence ([training.cpp](../../../core/src/training.cpp)).

---

## 2. Dependencies & Includes

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | Declares `class AI`, `struct TransformerLayout`, and GPU/KV-cache member handles | [interface.cpp#L14](../../../core/src/interface.cpp#L14) |
| `"../include/parser.hpp"` | Declares `class Parser`, `struct Input`, `compute_active_vocabulary()`, `tokenize_for_inference()`, `token_to_string()`, `build_context_ids()`, and `decode_token()` | [interface.cpp#L15](../../../core/src/interface.cpp#L15) |
| `"../src/CUDA/transfer.cuh"` | Umbrella CUDA C-ABI header exposing `upload_to_gpu`, `upload_tokens_to_gpu`, `synchronize_stream`, `allocate_vram`, `free_vram`, `forward_pass_with_embeddings`, `transformer_forward_block`, `launch_gather_embeddings_batched`, `download_output`, `download_pred_token`, and `download_probabilities` | [interface.cpp#L16](../../../core/src/interface.cpp#L16) |

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<algorithm>` | `std::min`, `std::max`, `std::partial_sort`, `std::sort`, and `std::rotate` for Top-K candidate selection and sliding-window rotation | [interface.cpp#L18](../../../core/src/interface.cpp#L18) |
| `<cmath>` | `std::isfinite` and `std::exp` for score validation and numerically stabilized softmax normalization | [interface.cpp#L19](../../../core/src/interface.cpp#L19) |
| `<iostream>` | Error logging to `std::cerr` on dimension mismatches, missing GPU tables, and CUDA transfer/forward failures | [interface.cpp#L20](../../../core/src/interface.cpp#L20) |
| `<random>` | `std::mt19937_64`, `std::random_device`, and `std::uniform_real_distribution<float>` for autoregressive sampling | [interface.cpp#L21](../../../core/src/interface.cpp#L21) |
| `<unordered_set>` | `std::unordered_set<uint32_t>` tracking recent tokens within the 64-token repetition-penalty lookback window | [interface.cpp#L22](../../../core/src/interface.cpp#L22) |

### Third-Party Headers & Macros

- **Third-Party Headers:** None included.
- **Macros:** None defined or consumed in `core/src/interface.cpp`.

---

## 3. Constants, Macros, Types & Data Structures

No top-level types, macros, or global constants are exported from `core/src/interface.cpp`. Inside `AI::generate()`, the implementation defines one local RAII guard struct, one compile-time constant, sampling thresholds, and two local lambdas:

### Local Struct, Constant & Lambdas in `AI::generate()`

| Item | Location | Description |
| :--- | :--- | :--- |
| `struct TemperatureGuard` | [interface.cpp#L198-L202](../../../core/src/interface.cpp#L198-L202) | Local RAII guard holding `float& target` and `float saved`; destructor restores `target = saved` so `gpu_embeddings.temperature` is always reset on return. |
| `repetition_penalty` (`1.35f`) | [interface.cpp#L267](../../../core/src/interface.cpp#L267) | `constexpr float` applied over `recent_tokens` (up to `64` trailing non-`PAD` tokens). Divides positive logits or probabilities by `1.35f`, and multiplies negative logits by `1.35f`. |
| Greedy threshold `1e-4f` | [interface.cpp#L203](../../../core/src/interface.cpp#L203), [interface.cpp#L274](../../../core/src/interface.cpp#L274), [interface.cpp#L277](../../../core/src/interface.cpp#L277) | Temperatures `<= 1e-4f` select deterministic greedy argmax (while setting `gpu_embeddings.temperature = 1.0f` during forward passes). |
| Score / exp floors (`-1e30f`, `-80.0f`) | [interface.cpp#L278](../../../core/src/interface.cpp#L278), [interface.cpp#L308](../../../core/src/interface.cpp#L308), [interface.cpp#L347](../../../core/src/interface.cpp#L347) | Initial maximum sentinel `-1e30f` for argmax/max-logit scans and exponent clamp `std::max(-80.0f, c.first - max_scaled)` to prevent underflow/NaN. |
| Minimum EOS step (`step >= 4`) | [interface.cpp#L275](../../../core/src/interface.cpp#L275), [interface.cpp#L474](../../../core/src/interface.cpp#L474), [interface.cpp#L519](../../../core/src/interface.cpp#L519) | Blocks `vocab::EOS` emission for the first 4 generated tokens (`step_index < 4`). |
| Lookback window `64` | [interface.cpp#L466](../../../core/src/interface.cpp#L466), [interface.cpp#L505](../../../core/src/interface.cpp#L505) | Maximum trailing token span scanned to populate `recent_tokens`. |
| `allow_id` lambda | [interface.cpp#L228-L234](../../../core/src/interface.cpp#L228-L234) | `[&](uint32_t id)` marks `allowed_token[id] = 1U` and increments `allowed_count` when `id < vocab_sz` and `id` is not `PAD`, `UNK`, or `BOS`. |
| `sample_from_scores` lambda | [interface.cpp#L269-L435](../../../core/src/interface.cpp#L269-L435) | `[&](const std::vector<float>& scores, bool is_logits, size_t step_index, const std::unordered_set<uint32_t>& recent_tokens) -> uint32_t` implementing greedy argmax, repetition penalty, temperature scaling, Top-K truncation, probability renormalization, and Top-P nucleus sampling. |

### Key Referenced External Types & Constants

| Symbol | Source | Role in `interface.cpp` |
| :--- | :--- | :--- |
| `SamplingConfig` | [config.hpp#L321-L327](../../../core/include/config.hpp#L321-L327) | Supplies `temperature`, `top_k`, `top_p`, and `seed` to `AI::generate()`. |
| `config::max_seq_len_cap` (`32768U`) | [config.hpp#L213](../../../core/include/config.hpp#L213) | Upper bound on KV-cache length allocated via `ensure_trained_cache()`. |
| `vocab::PAD` (`0`), `UNK` (`1`), `BOS` (`2`), `EOS` (`3`) | [config.hpp#L254-L257](../../../core/include/config.hpp#L254-L257) | Filtered from emission (`PAD`/`UNK`/`BOS` always masked; `EOS` masked until `step >= 4`). |
| `TransformerLayout` | [ai.hpp#L36-L42](../../../core/include/ai.hpp#L36-L42) | Provides `model_dimension`, `head_count`, and `feedforward_dimension` in `predict_tokens()`. |
| `Input` & `Parser` | [parser.hpp#L53-L91](../../../core/include/parser.hpp#L53-L91), [parser.hpp#L217-L534](../../../core/include/parser.hpp#L217-L534) | Supplies active vocabularies (`main_dictionary`, `reverse_main_dictionary`, `image_dictionary`, `video_dictionary`, `voice_dictionary`), `embedding_table`, tokenization, and detokenization. |

---

## 4. Functions, Methods & Kernels Reference

> Note: `core/src/interface.cpp` defines 4 `AI` member functions (`predict`, `predict_tokens`, `read_prediction`, and `generate`) and no CUDA `__global__` or `__device__` kernels.

### 1. `bool AI::predict(const std::vector<std::bfloat16_t>& context_window, std::vector<float>& output_prediction)` ([interface.cpp#L24-L64](../../../core/src/interface.cpp#L24-L64))

- **Parameters:**
  - `context_window` (`const std::vector<std::bfloat16_t>&`) — Pre-embedded BF16 input vector whose size must equal `input_elements_x_total`.
  - `output_prediction` (`std::vector<float>&`) — Destination vector resized and populated with FP32 output activations.
- **Return Value:** `bool` — `true` on successful upload, forward pass, and readback; `false` on dimension mismatch or CUDA failure.
- **Internal Control Flow & Edge-Case Guards:**
  1. Rejects mismatched `context_window.size() != input_elements_x_total` with an error on `std::cerr`.
  2. Synchronizes stream `0` (`synchronize_stream(&gpu_portion, 0)`).
  3. Allocates `dummy_target(target_elements_y_total, static_cast<std::bfloat16_t>(0.0f))` and uploads `context_window` + `dummy_target` to stream `0` via `upload_to_gpu(..., &gpu_portion, 0)`.
  4. Sets `gpu_embeddings.active_vocab_size = active_vocab_size`, selects `embeddings_pointer = (gpu_embeddings.d_table != nullptr) ? &gpu_embeddings : nullptr`, and executes `forward_pass_with_embeddings(&gpu_portion, embeddings_pointer, &gpu_weights, &gpu_activations, input_elements_x_total, target_elements_y_total, 0)`.
  5. Synchronizes stream `0` and delegates to `read_prediction(output_prediction)`.

---

### 2. `bool AI::predict_tokens(const std::vector<uint32_t>& context_ids, std::vector<float>& output_prediction)` ([interface.cpp#L66-L167](../../../core/src/interface.cpp#L66-L167))

- **Parameters:**
  - `context_ids` (`const std::vector<uint32_t>&`) — Right-aligned sequence of token IDs (`PAD = 0`) of length `input_elements_x_total / embedding_dim`.
  - `output_prediction` (`std::vector<float>&`) — Destination vector receiving FP32 output activations.
- **Return Value:** `bool` — `true` on success; `false` on token-count mismatch, unallocated GPU embedding table, dimension mismatch in transformer layers, VRAM allocation failure, or CUDA kernel failure.
- **Internal Control Flow & Edge-Case Guards:**
  1. Computes `context_token_count = input_elements_x_total / embedding_dim`; verifies `context_ids.size() == context_token_count` and `gpu_embeddings.d_table != nullptr`.
  2. Synchronizes stream `0`, creates `dummy_target(target_elements_y_total, 0.0f)`, and uploads `context_ids` via `upload_tokens_to_gpu(..., &gpu_portion, 0)`.
  3. Sets `gpu_embeddings.active_vocab_size = active_vocab_size`.
  4. **Transformer Path (`enable_transformer && !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr`, lines 96–152):**
     - Ensures `gpu_portion.d_context_window[0]` is allocated to `input_elements_x_total * sizeof(std::bfloat16_t)` via `free_vram` / `allocate_vram` if null or if `gpu_portion.context_elements != input_elements_x_total`.
     - Resolves `TransformerLayout` (`model_dim`, `heads`, `feedforward_network_dimension`) and checks that every layer in `layer_weights` has non-null `d_query_weights` and matching `transformer_dim` and `transformer_ffn`.
     - Launches `launch_gather_embeddings_batched(...)` on stream `0` into `gpu_portion.d_context_window[0]`.
     - Runs `transformer_forward_block(...)` sequentially for `l = 0 .. layer_weights.size() - 1` on stream `0`.
     - Temporarily sets `gpu_portion.token_ids_active[0] = false`, calls `forward_pass_with_embeddings(&gpu_portion, &gpu_embeddings, &layer_weights[0], &gpu_activations, input_elements_x_total, target_elements_y_total, 0)`, and restores `gpu_portion.token_ids_active[0] = true`. Returns `false` if `fwd_ok` is `false`.
  5. **Non-Transformer Path (`else if`, lines 153–162):** Calls `forward_pass_with_embeddings(&gpu_portion, &gpu_embeddings, &gpu_weights, &gpu_activations, input_elements_x_total, target_elements_y_total, 0)`.
  6. Synchronizes stream `0` and returns `read_prediction(output_prediction)`.

---

### 3. `bool AI::read_prediction(std::vector<float>& output_prediction)` ([interface.cpp#L169-L190](../../../core/src/interface.cpp#L169-L190))

- **Parameters:** `output_prediction` (`std::vector<float>&`) — Destination FP32 vector resized to `target_elements_y_total`.
- **Return Value:** `bool` — `true` if `download_output()` succeeded; `false` otherwise.
- **Visibility:** `private` member helper declared in [ai.hpp#L59](../../../core/include/ai.hpp#L59).
- **Internal Control Flow:**
  1. Allocates `std::vector<std::bfloat16_t> output_activations(target_elements_y_total)` and calls `download_output(&gpu_activations, output_activations.data(), target_elements_y_total)`. Returns `false` on failure.
  2. Calls `download_pred_token(&gpu_activations, &gpu_token)` to populate `last_predicted_token_id` (falling back to `0` if download fails).
  3. Resizes `output_prediction` to `target_elements_y_total` and converts each `std::bfloat16_t` element via `static_cast<float>(output_activations[i])`.

---

### 4. `bool AI::generate(const std::string& prompt, Parser& parser, Input& input, size_t max_new_tokens, const SamplingConfig& config, std::function<void(const std::string&)> token_callback)` ([interface.cpp#L192-L532](../../../core/src/interface.cpp#L192-L532))

- **Parameters:**
  - `prompt` (`const std::string&`) — Input text prompt to tokenize and continue.
  - `parser` (`Parser&`) — Tokenizer/detokenizer instance used for prompt encoding, context window assembly, embedding decoding fallback, and token string formatting.
  - `input` (`Input&`) — Vocabulary dictionaries and embedding lookup state.
  - `max_new_tokens` (`size_t`) — Maximum number of generated tokens (default `config::default_max_new_tokens`).
  - `config` (`const SamplingConfig&`) — Temperature, `top_k`, `top_p`, and PRNG `seed` (default `{}`).
  - `token_callback` (`std::function<void(const std::string&)>`) — Optional per-token streaming callback (default `nullptr`).
- **Return Value:** `bool` — `true` if generation ran to completion or stop token (`0` or gated `EOS`); `false` if prompt/budget is empty, tokenization fails, vocabulary bound `<= 1`, KV-cache allocation fails, or any GPU step fails.
- **Internal Control Flow & Edge-Case Guards:**
  1. **Temperature Guard & Validation (lines 198–223):**
     - Installs `TemperatureGuard` to preserve and restore `gpu_embeddings.temperature`; sets active `gpu_embeddings.temperature = (config.temperature > 1e-4f) ? config.temperature : 1.0f`.
     - Returns `false` if `prompt.empty() || max_new_tokens == 0`.
     - Tokenizes `prompt` via `parser.tokenize_for_inference(input, prompt)`; returns `false` if empty.
     - Refreshes `active_vocab_size` from `compute_active_vocabulary(input, vocab_size)` if `> 0`, computes `vocab_sz` clamped to `vocab_size`, and returns `false` if `vocab_sz <= 1`.
  2. **Allowed-Token Mask & PRNG Setup (lines 225–267):**
     - Builds `std::vector<uint8_t> allowed_token(vocab_sz, 0U)` across `reverse_main_dictionary`, `main_dictionary`, `image_dictionary`, `video_dictionary`, and `voice_dictionary`, excluding `PAD`, `UNK`, and `BOS`. If `allowed_count == 0`, falls back to allowing all IDs in `[2 .. vocab_sz - 1]` except `BOS`. Sets `allow_eos = (vocab::EOS < vocab_sz)`.
     - Seeds `std::mt19937_64 rng` once outside the generation loop using `config.seed` or `std::random_device{}()`.
  3. **Sampling Logic (`sample_from_scores`, lines 269–435):**
     - Computes `inv_temp` and `eos_allowed_now = (allow_eos && step_index >= 4)`.
     - **Greedy Mode (`config.temperature <= 1e-4f`):** Scans `id = 1 .. vocab_sz - 1`, filters invalid/non-finite entries, applies `repetition_penalty = 1.35f` for IDs in `recent_tokens` (dividing positive logits/probs, multiplying negative logits), and returns argmax `best_id`.
     - **Stochastic Mode (`config.temperature > 1e-4f`):**
       - When `is_logits == true`: filters valid/finite scores, applies `repetition_penalty`, scales by `inv_temp`, tracks `max_scaled`, sorts/partially-sorts descending (`std::partial_sort` for `0 < top_k < candidates.size()`, else `std::sort`), computes `std::exp(std::max(-80.0f, c.first - max_scaled))`, and renormalizes Top-K probabilities before Top-P.
       - When `is_logits == false` (probabilities): filters valid finite `p > 0.0f`, applies `p /= repetition_penalty`, sorts/partially-sorts Top-K, and renormalizes before Top-P.
       - Applies Top-P nucleus cutoff (`0.0f < config.top_p < 1.0f`, retaining at least 1 token), sums remaining mass, and draws a sample via `std::uniform_real_distribution<float>(0.0f, sum_prob)`.
  4. **Path A — Trained Transformer KV-Cache Decoding (`use_trained_kv_cache`, lines 437–492):**
     - Selected when `enable_transformer && !layer_weights.empty() && layer_weights[0].d_query_weights != nullptr && gpu_embeddings.d_table != nullptr`.
     - Computes `max_cache_len = std::min<size_t>(config::max_seq_len_cap, tokens.size() + max_new_tokens + 1U)` and ensures cache capacity via `ensure_trained_cache(max_cache_len)`.
     - Copies `tokens` into `history`, trimming leading tokens if `history.size() >= max_cache_len` so at least 1 slot remains for decoding (`max_cache_len - 1U`).
     - Prefills KV cache by calling `step_trained_transformer(history[pos], pos, target_logits)` over `pos = 0 .. history.size() - 1`, capturing `logits` only on the last prompt token.
     - Decodes up to `max_new_tokens` steps: builds `recent_tokens` from up to `64` trailing non-`PAD` tokens of `history`, samples `token_id = sample_from_scores(logits, true, step, recent_tokens)`, stops on `token_id == 0 || (token_id == vocab::EOS && step >= 4)`, records `last_predicted_token_id`, emits `parser.token_to_string(input, token_id)` via `token_callback`, appends to `history`, and advances `step_trained_transformer(token_id, current_pos, &logits)` when further steps remain and `current_pos < max_cache_len`.
  5. **Path B — Sliding-Window Inference Fallback (lines 494–531):**
     - Computes `context_token_count = input_elements_x_total / embedding_dim` and right-aligns initial `context_ids = parser.build_context_ids(tokens, context_token_count)`.
     - Per step (`0 .. max_new_tokens - 1`): invokes `predict_tokens(context_ids, prediction)`, collects `recent_tokens` over up to `64` trailing non-`PAD` entries, downloads `probabilities` via `download_probabilities(&gpu_activations, probabilities.data(), vocab_sz)` and samples with `is_logits = false`, falls back to `parser.decode_token(input, prediction)` if `token_id == 0 && !input.embedding_table.empty()`, stops on `0` or gated `EOS`, invokes `token_callback`, and shifts the window via `std::rotate(context_ids.begin(), context_ids.begin() + 1, context_ids.end())` followed by `context_ids.back() = token_id`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Stream & Staging Ownership:**
  - `predict()` and `predict_tokens()` exclusively target stream `0` (`buffer_index = 0`) of `gpu_portion`, calling `synchronize_stream(&gpu_portion, 0)` before overwriting staging buffers and again before downloading outputs.
  - In `predict_tokens()`, `gpu_portion.d_context_window[0]` is managed via `allocate_vram` / `free_vram` and resized whenever null or `gpu_portion.context_elements != input_elements_x_total`.
  - `gpu_portion.token_ids_active[0]` is temporarily cleared (`false`) around the readout `forward_pass_with_embeddings` call in `predict_tokens()` and restored (`true`) immediately afterward.
- **State Restoration & Determinism:**
  - `TemperatureGuard` guarantees `gpu_embeddings.temperature` is restored to its pre-call value even on early returns or failure exits in `AI::generate()`.
  - `std::mt19937_64` is initialized once per `generate()` call outside the token loop, making sampling deterministic for any non-zero `SamplingConfig::seed` (subject to GPU floating-point determinism).
- **Concurrency & Preconditions:**
  - Unlike the native stacked pipeline in [ai.cpp](../../../core/src/ai.cpp) (which locks `inference_mutex_`), the `predict()`, `predict_tokens()`, `read_prediction()`, and `generate()` methods in `interface.cpp` do not acquire `inference_mutex_` and share `gpu_portion` stream `0` and `gpu_activations` directly; callers must serialize concurrent invocations on the same `AI` instance.
  - `predict_tokens()` and the sliding-window branch of `generate()` compute `input_elements_x_total / embedding_dim`, relying on `embedding_dim > 0` (enforced during `AI` construction in [ai.cpp](../../../core/src/ai.cpp)).

---

## 6. Cross-References

- **Source File:** [interface.cpp](../../../core/src/interface.cpp)
- **Paired Declaration & Related Sources:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [parser.hpp](../../../core/include/parser.hpp) — [parser_documentation.md](../include/parser_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
  - [ai.cpp](../../../core/src/ai.cpp) (KV cache allocation `ensure_trained_cache`, `step_trained_transformer`, and stacked mmap `generate`)
  - [training.cpp](../../../core/src/training.cpp) — [training_documentation.md](./training_documentation.md)
  - [transfer.cuh](../../../core/src/CUDA/transfer.cuh)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
