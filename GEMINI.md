# Project Axiom — Repository Engineering Rules

## Identifier Naming & Unification Standard

### 1. Naming Contract (Non-Negotiable)
- **Zero bare generic nouns:** Never use unqualified `layer_count`, `dim`, `size`, `len`, `count`, `num`, `data`, `ptr`, `buf`, `val`, `tmp`, `ctx`, `cfg`, `f`, `t`, or `x`. Always qualify the exact domain (e.g., `transformer_layer_count` vs. `training_layer_count`).
- **Hard 3-word maximum:** Every identifier must be at most 3 words (`word_word_word`).
- **Zero cryptic abbreviations:** Ban `xform`, `num`, `bench`, `chk`, `cnt`, `idx`, `sz`, `len`, `buf`, `ctx`, `cfg`, `u64`, `i32`, `f32`, `param`, `grad`, `attn`, `ffn`, `seq`, `pos`, `emb`, `tok`, `hid`, `src`, `dst`, `res`, `ret`.
  - **Approved whitelist only:** `kv`, `gpu`, `cpu`, `vram`, `cuda`, `bpe`, `rope`, `swiglu`, `gemm`, `rms`, `fp16`, `bf16`, `fp32`, `int8`, `id`, `io`, `ms`, `us`, `mb`, `gb`.
- **Never merge distinct values:** Keep architecture spec constants (e.g., `config::transformer_layer_count = 24`) strictly separate from runtime/training defaults (e.g., `config::training_layer_count = 4`).
- **Exact casing by symbol kind:**
  - Macros (`#define`): `AXIOM_ALL_CAPS_SNAKE` (never use `ALL_CAPS` for variables or parameters).
  - Root `axiom::` constants: `ALL_CAPS_SNAKE`.
  - `config::` constants, parameters, local variables: `snake_case`.
  - Types (`class`, `struct`, `enum class`, `using`): `PascalCase`.
  - Functions & CUDA kernels: verb-first `snake_case` (`get_*`/`count_*` O(1) read; `compute_*`/`build_*`/`encode_*`/`decode_*`/`allocate_*` heavy/alloc; `try_*`/`find_*`/`load_*` fallible; `is_*`/`has_*`/`can_*` read-only `const bool` predicate). Ban vague verbs (`process_*`, `handle_*`, `do_*`, `run_*`, `manage_*`). Every CUDA `__global__` kernel must end with `_kernel`.
  - Class members: consistent private/protected `snake_case_` trailing underscore; public POD `struct` fields have **no** trailing underscore.
  - Booleans: positive predicates only (`is_initialized`, `has_kv_cache`, `should_capture_graph`).
  - Units: encode units on raw duration/memory/stride values (`timeout_ms`, `buffer_bytes`, `row_stride_elements`).
  - Reserved identifiers: never start with `_` + uppercase, contain `__`, or start with `_` at global scope.
- **Header/source parity:** Parameter names in `.h`/`.hpp`/`.cuh` declarations must match `.cpp`/`.cu` definitions 100% verbatim.

### 2. Canonical Symbol Table (Single Source of Truth)

| Concept | Root Macro (`shared_params.h`) | `axiom::` Constant | `config::` Constant | Runtime Name (Param/Field) | Retired / Banned Aliases |
|---|---|---|---|---|---|
| Transformer Layers (spec `24`) | `AXIOM_TRANSFORMER_LAYERS` | `TRANSFORMER_LAYER_COUNT` | `transformer_layer_count` | `transformer_layer_count` | `AXIOM_Weight_LAYERS`, `num_layers`, `transformer_weight_layers`, `default_transformer_layer_count`, `layer_count`, `xform_layers`, `xform_layers_u64`, `bench_layers`, `check_layers` |
| Training Layers (default `4`) | — | — | `training_layer_count` | `training_layer_count` | `default_training_layers`, `training_layers` |
| Embedding / Hidden Dim | `AXIOM_EMBEDDING_DIMENSION` | `EMBEDDING_DIMENSION` | `embedding_dimension` | `embedding_dimension` | `AXIOM_TOKEN_DIM`, `TOKEN_DIM`, `token_dim`, `embedding_dim`, `hidden_dim`, `emb_dim`, `model_dim`, `model_dimension`, `transformer_dim`, `xform_dim` |
| Feedforward Dim | `AXIOM_FEEDFORWARD_DIMENSION` | `FEEDFORWARD_DIMENSION` | `feedforward_dimension` | `feedforward_dimension` | `AXIOM_FFN_DIM`, `FFN_DIM`, `ffn_dim`, `ffn_dimension`, `feedforward_network_dimension`, `transformer_ffn`, `xform_ffn` |
| Attention Q Heads | `AXIOM_ATTENTION_HEADS` | `ATTENTION_HEAD_COUNT` | `attention_head_count` | `attention_head_count` | `AXIOM_NUM_HEADS`, `NUM_HEADS`, `num_heads`, `num_q_heads`, `head_count`, `heads` |
| KV Heads | `AXIOM_KV_HEADS` | `KV_HEAD_COUNT` | `kv_head_count` | `kv_head_count` | `AXIOM_NUM_KV_HEADS`, `NUM_KV_HEADS`, `num_kv_heads` |
| Head Dim / Max | `AXIOM_HEAD_DIMENSION` / `AXIOM_MAX_HEAD_DIMENSION` | `HEAD_DIMENSION` / `MAX_HEAD_DIMENSION` | — | `head_dimension` / `max_head_dimension` | `AXIOM_HEAD_DIM`, `HEAD_DIM`, `head_dim`, `AXIOM_MAX_HEAD_DIM`, `MAX_HEAD_DIM` |
| Context / Sequence / Cap | `AXIOM_CONTEXT_LENGTH` | `CONTEXT_LENGTH` | `context_token_limit` / `maximum_sequence_tokens` | `sequence_token_count` / `context_token_limit` / `max_sequence_tokens` | `AXIOM_CONTEXT_WINDOW`, `CONTEXT_WINDOW`, `context_window`, `context_window_size`, `context_length`, `seq_len`, `sequence_length`, `max_seq_len`, `max_seq_len_cap`, `max_sequence_length` |
| Vocabulary Size | `AXIOM_VOCABULARY_SIZE` | `VOCABULARY_SIZE` | `default_vocabulary_size` | `vocabulary_size` / `active_vocabulary_size` | `AXIOM_VOCAB_SIZE`, `VOCAB_SIZE`, `vocab_size`, `vocab_sz`, `active_vocab_size`, `vocab_bound` |
| Batch / Prefill Tokens | — | — | — | `batch_token_count` / `prefill_token_count` | `num_tokens`, `token_count`, `total_tokens`, `batch_tokens` |
| RoPE / RMSNorm | `AXIOM_ROPE_THETA` / `AXIOM_NORMALIZATION_EPSILON` | `NORM_EPSILON` → `NORMALIZATION_EPSILON` | `rope_theta` / `rms_normalization_epsilon` | `rope_theta` / `rms_normalization_epsilon` | `AXIOM_NORM_EPSILON`, `rms_norm_eps`, `eps`, `epsilon` |
| KV Cache & Paging | `AXIOM_CACHE_BLOCK_COUNT` / `AXIOM_CACHE_BLOCK_TOKENS` | `CACHE_BLOCK_COUNT` / `CACHE_BLOCK_TOKENS` | `cache_block_count` / `cache_block_tokens` | `kv_key_caches` / `kv_value_caches` | `AXIOM_PAGED_TOTAL_BLOCKS`, `AXIOM_PAGED_BLOCK_SIZE`, `paged_total_blocks`, `paged_block_size`, `key_caches`, `value_caches`, `key_cache`, `value_cache`, `cached_attention_keys`, `cached_attention_values` |
| CUDA Stream & Graph | — | — | — | `cuda_stream` / `compute_stream_` / `graph_executor` | `s`, `stream`, `graph_engine`, `gpu_graph_execution` |
| Checkpoint Magic | — | — | `transformer_magic_v1` / `transformer_magic_v2` / `transformer_magic_v3` | `AxiomWeightHeader` / `AxiomModelConfig` | `xform_magic`, `xform_v2_magic`, `xform_v3_magic` |

*(Note: Keep `transformer_layer_count` unification already applied across `core/`; pending Phase 1 approval for remaining Batch 1–6 renames.)*

### 3. Mandatory Workflow for Adding or Renaming Any Symbol
1. **Check the table first:** Before adding any variable, parameter, constant, or function, reuse the exact canonical name from the table above across C++, CUDA, Python, and PowerShell.
2. **No duplicate aliases:** Never introduce duplicate mirrors in `config.hpp` — trace back to `shared_params.h` / `config.hpp` first.
3. **Rename playbook:** Inventory all aliases repo-wide (`git grep`), separate distinct meanings, apply edits top-down (`shared_params.h` → `config.hpp` → `.h`/`.hpp`/`.cuh` → `.cpp`/`.cu` → tests → Python/PowerShell), and verify **0 remaining matches** for retired aliases plus clean compile/parity checks before finishing.
4. **Preserve ABI & wire formats:** Never alter binary checkpoint layouts (`#pragma pack(push, 1)`), struct byte sizes/alignments, magic byte literals, CLI flags, or JSON schema keys during identifier refactors.
