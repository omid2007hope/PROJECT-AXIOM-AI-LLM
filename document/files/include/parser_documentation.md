<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/parser.hpp`

> **Updated as of 2nd December 2026.**

| Property | Value |
| :--- | :--- |
| **Source File** | `core/include/parser.hpp` ([View Source](../../../core/include/parser.hpp)) |
| **Line Count** | 536 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`; uses `<stdfloat>` / `std::bfloat16_t`) |
| **Subsystem** | Multimodal Tokenization, Byte-Level BPE, Vocabulary Persistence & Token Ocean Ingestion |

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 header defining Project Axiom's tokenization state containers (`Test`, `BytePairMerge`, `Input`), vocabulary hashing and sizing utilities, and the `Parser` class.
- **What it does:** Manages discrete token IDs across disjoint modality blocks within `[0, 151935]`, trains and runs lossless Byte-Level Byte-Pair Encoding (BPE), tokenizes multimodal files/directories (either in memory or streamed out-of-core to disk in bounded 1 MiB buffers), constructs training/validation Token Oceans, builds right-aligned context windows and `bfloat16_t` embeddings, decodes continuous predictions back to tokens/strings, and persists vocabularies in binary `AXVK` format.
- **How it works:** Combines header-inline hot-path helpers (`pack_token_pair`, `rebuild_merge_ranks`, `compute_vocabulary_checksum`, `compute_active_vocabulary`, `format_file_size`, `Parser::emit_token`, `Parser::flush_ocean_buffer`, `Parser::add_assign_increase<T>`, `Parser::save_data<T>`, and `Parser::tokenize_from_disk`) with out-of-line BPE/ocean/serialization methods implemented in [parser.cpp](../../../core/util/parser.cpp).
- **Why it exists:** Completely isolates deterministic host-side text/media parsing, vocabulary management, and disk streaming from GPU/AI model execution (`AI`), ensuring reproducible `uint32_t` token IDs and vocabulary checksum parity (`AXIOM_V2`) across training and inference.

---

## 2. Dependencies & Includes

### Include Guard

- `#ifndef include_parser` / `#define include_parser` / `#endif` ([parser.hpp:14-15, 536](../../../core/include/parser.hpp#L14-L15))

### System Headers

| Header | Purpose in `parser.hpp` |
| :--- | :--- |
| `<algorithm>` | `std::sort` in `compute_vocabulary_checksum` (also relied upon transitively by downstream `optimizer.hpp` for `std::max`). |
| `<cstddef>` | `size_t` across buffers, alignment calculations, and counts. |
| `<cstdint>` | `uint8_t`, `uint32_t`, `uint64_t`, `uintmax_t`. |
| `<filesystem>` | `std::filesystem::path`, `exists`, `is_directory`, `directory_iterator`, `file_size`, `create_directories`. |
| `<fstream>` | `std::ifstream` and `std::ofstream` for binary token ocean streaming, file reading, and `save_data`. |
| `<iomanip>` | `std::setprecision` in `format_file_size` and progress display in `tokenize_from_disk`. |
| `<ios>` | `std::fixed`, `std::streamsize`, `std::ios::binary`, `std::ios::trunc`. |
| `<iostream>` | `std::cout`, `std::cerr`, `std::flush`. |
| `<limits>` | `std::numeric_limits<uint32_t>::max()` sentinel for `Input::last_token`. |
| `<sstream>` | `std::ostringstream` in `format_file_size`. |
| `<stdfloat>` | C++23 `std::bfloat16_t` for embedded token vectors and embedding tables. |
| `<string>` | Token strings, prompts, paths, and formatting helpers. |
| `<type_traits>` | `std::is_same_v` for compile-time dispatch inside `Parser::add_assign_increase<T>`. |
| `<unordered_map>` | Vocabulary dictionaries, reverse maps, embedding lookup table, and `merge_rank_table`. |
| `<utility>` | `std::pair`, `std::move`. |
| `<vector>` | Token streams, embeddings, merge rules, paths, and streaming buffers. |

### Project Headers

| Header | Symbols Consumed from Header |
| :--- | :--- |
| [`"config.hpp"`](../../../core/include/config.hpp) | `FormatGuard`, `config::chunk_tokens` (`65536`), `config::io_buffer_bytes` (`65536`), `config::progress_min_file_bytes` (`5 MiB`), `config::progress_step_bytes` (`2 MiB`), `config::progress_bar_width` (`24`), `config::random_seed` (`1337U`), `config::default_token_budget` (`16384`), `config::context_window_size` (`1024`), and `vocab::*` (`VOCAB_SIZE`, `UNK`, `VISUAL_START_ID`, `VISUAL_END_ID`, `VIDEO_START_ID`, `VIDEO_END_ID`, `ACOUSTIC_START_ID`, `ACOUSTIC_END_ID`, `TEXT_START_ID`, `TEXT_MAX_ID`). |

### Third-Party Headers & Macros

- None directly included or defined in `parser.hpp` (aside from the include guard `include_parser`).

---

## 3. Constants, Macros, Types & Data Structures

### Macros & Local Constants

| Symbol | Kind | Value | Location |
| :--- | :--- | :--- | :--- |
| `include_parser` | Preprocessor include guard | Defined | [parser.hpp:14-15](../../../core/include/parser.hpp#L14-L15) |
| `hash_prime` | `constexpr uint64_t` | `1099511628211ULL` (FNV-1a 64-bit prime) | [compute_vocabulary_checksum](../../../core/include/parser.hpp#L113) |
| `version_tag[8]` | `const char[8]` | `{'A','X','V','O','C','A','B','2'}` | [compute_vocabulary_checksum](../../../core/include/parser.hpp#L125) |
| `bar_w` | `constexpr int` | `config::progress_bar_width` (`24`) | [tokenize_from_disk](../../../core/include/parser.hpp#L386) |

### `struct Test` ([parser.hpp:39-45](../../../core/include/parser.hpp#L39-L45))

Container holding developer/test inputs when `Parser::developer_mode == true`:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `test_input` | `std::vector<std::string>` | `{}` | Raw text test samples. |
| `data_image` | `std::vector<std::string>` | `{}` | Test image file/directory paths. |
| `data_video` | `std::vector<std::string>` | `{}` | Test video file/directory paths. |
| `data_voice` | `std::vector<std::string>` | `{}` | Test audio/voice file/directory paths. |

### `struct BytePairMerge` ([parser.hpp:47-51](../../../core/include/parser.hpp#L47-L51))

Represents a single ordered Byte-Level BPE merge rule:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `left_token` | `uint32_t` | `0` | Left token ID in the adjacent pair to merge. |
| `right_token` | `uint32_t` | `0` | Right token ID in the adjacent pair to merge. |
| `merged_token` | `uint32_t` | `0` | Resulting merged token ID assigned to the pair. |

### `struct Input` ([parser.hpp:53-91](../../../core/include/parser.hpp#L53-L91))

Primary mutable vocabulary, tokenization, and embedding state passed through `Parser`:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `tokenized_data` | `std::vector<uint32_t>` | `{}` | Discrete token stream produced during in-memory tokenization. |
| `embedded_data` | `std::vector<std::bfloat16_t>` | `{}` | Flattened `bfloat16_t` embedding vectors corresponding to tokens. |
| `decode_ids` | `mutable std::vector<uint32_t>` | `{}` | Scratch/cached token ID list used during `const` decoding paths. |
| `decode_vectors` | `mutable std::vector<float>` | `{}` | Scratch/cached FP32 vectors used during `const` nearest-neighbor decoding. |
| `embedding_table` | `std::unordered_map<uint32_t, std::vector<std::bfloat16_t>>` | `{}` | Per-token ID embedding vector lookup map. |
| `last_token` | `uint32_t` | `std::numeric_limits<uint32_t>::max()` | Last token sentinel (`UINT32_MAX` when unset). |
| `main_dictionary` | `std::unordered_map<std::string, uint32_t>` | `{}` | Forward text/subword/symbol vocabulary mapping string -> token ID. |
| `reverse_main_dictionary` | `std::unordered_map<uint32_t, std::string>` | `{}` | Inverse vocabulary mapping token ID -> string. |
| `byte_pair_enabled` | `bool` | `false` | Enables native byte-level BPE encoding/decoding when `true`. |
| `byte_pair_merges` | `std::vector<BytePairMerge>` | `{}` | Ordered BPE merge rules (index equals merge rank). |
| `merge_rank_table` | `std::unordered_map<uint64_t, uint32_t>` | `{}` | Fast lookup mapping `pack_token_pair(left, right)` -> merge rank. |
| `image_dictionary` | `std::unordered_map<uint8_t, uint32_t>` | `{}` | Discrete visual byte (`0x00..0xFF`) -> token ID (`[4..259]`) map. |
| `video_dictionary` | `std::unordered_map<uint8_t, uint32_t>` | `{}` | Discrete video byte (`0x00..0xFF`) -> token ID (`[260..515]`) map. |
| `voice_dictionary` | `std::unordered_map<uint8_t, uint32_t>` | `{}` | Discrete acoustic byte (`0x00..0xFF`) -> token ID (`[516..771]`) map. |
| `user_input` | `std::vector<std::string>` | `{}` | Production text inputs (used when `developer_mode == false`). |
| `user_image_paths` | `std::vector<std::string>` | `{}` | Production image asset paths. |
| `user_video_paths` | `std::vector<std::string>` | `{}` | Production video asset paths. |
| `user_voice_paths` | `std::vector<std::string>` | `{}` | Production audio/voice asset paths. |
| `next_text_id` | `uint32_t` | `vocab::TEXT_START_ID` (`772`) | Next available text/BPE token ID inside `[772..151039]`. |
| `next_image_id` | `uint32_t` | `vocab::VISUAL_START_ID` (`4`) | Visual modality base counter (`4`). |
| `next_video_id` | `uint32_t` | `vocab::VIDEO_START_ID` (`260`) | Video modality base counter (`260`). |
| `next_voice_id` | `uint32_t` | `vocab::ACOUSTIC_START_ID` (`516`) | Acoustic modality base counter (`516`). |

### `class Parser` ([parser.hpp:217-534](../../../core/include/parser.hpp#L217-L534))

Stateful tokenizer, disk-streaming orchestrator, and vocabulary serializer:

| Member | Access | Type | Default / Init | Description |
| :--- | :--- | :--- | :--- | :--- |
| `embedded_path` | `private` | `std::filesystem::path` | Caller-supplied | Target binary path for `embedding()` output. |
| `asset_dirs` | `private` | `std::vector<std::filesystem::path>` | Caller-supplied | Search directories for resolving relative media file names. |
| `last_bulk_files` | `private` | `std::vector<std::filesystem::path>` | `{}` | Files processed during the most recent `bulk_tokenize_directory` call. |
| `active_ocean_stream_` | `private` | `std::ofstream` | Default | Binary output stream active during out-of-core disk streaming. |
| `active_ocean_buffer_` | `private` | `std::vector<uint32_t>` | `{}` | Staging RAM buffer for streamed token IDs (flushed at `config::chunk_tokens * 4` tokens = 1 MiB). |
| `active_ocean_count_` | `private` | `size_t` | `0` | Total token IDs emitted while `streaming_to_disk_ == true`. |
| `streaming_to_disk_` | `private` | `bool` | `false` | Routes `emit_token` to `active_ocean_buffer_` instead of `Input::tokenized_data`. |
| `stream_write_failed_` | `private` | `bool` | `false` | Sticky error latch preventing further writes after an `ofstream` failure. |
| `developer_mode` | `public` | `bool` | Caller-supplied | `true`: read from `Test` samples; `false`: read from `Input::user_*` fields. |

---

## 4. Functions, Methods & Kernels Reference

> Note: Inline and template methods have complete implementations in `parser.hpp`. Declared-only public methods of `Parser` are implemented out-of-line in [parser.cpp](../../../core/util/parser.cpp).

### Free `inline` Utility Functions

1. **`inline uint64_t pack_token_pair(uint32_t left_token, uint32_t right_token)`** ([parser.hpp:93-95](../../../core/include/parser.hpp#L93-L95))
   - **Parameters:** `left_token`, `right_token` — 32-bit BPE pair IDs.
   - **Returns:** `uint64_t` key packing `left_token` into bits `[63:32]` and `right_token` into bits `[31:0]`.
   - **Control Flow:** `(static_cast<uint64_t>(left_token) << 32) | static_cast<uint64_t>(right_token)`.

2. **`inline void rebuild_merge_ranks(Input& input)`** ([parser.hpp:97-105](../../../core/include/parser.hpp#L97-L105))
   - **Parameters:** `input` — `Input` instance whose `byte_pair_merges` are indexed into `merge_rank_table`.
   - **Returns:** `void`.
   - **Control Flow:** Clears `input.merge_rank_table`, calls `reserve(input.byte_pair_merges.size())`, and assigns `input.merge_rank_table[pack_token_pair(merge.left_token, merge.right_token)] = static_cast<uint32_t>(rank)` for every `rank` in `0 .. byte_pair_merges.size() - 1`.

3. **`inline uint64_t compute_vocabulary_checksum(const Input& input)`** ([parser.hpp:108-158](../../../core/include/parser.hpp#L108-L158))
   - **Parameters:** `input` — `Input` vocabulary state to hash.
   - **Returns:** Deterministic 64-bit FNV-1a checksum (`0ULL` if `main_dictionary` is empty; guaranteed non-zero `1ULL` fallback if non-empty state hashes to `0ULL`).
   - **Control Flow & Guards:**
     1. Early return `0ULL` if `input.main_dictionary.empty()`.
     2. Initializes FNV-1a state `14695981039346656037ULL` (`hash_prime = 1099511628211ULL`).
     3. Mixes 8-byte domain tag `"AXVOCAB2"` and 1-byte flag `input.byte_pair_enabled`.
     4. Copies `main_dictionary` entries as `(token_id, const std::string*)` pairs and sorts deterministically by ascending `token_id`, then lexicographically by `*left.second < *right.second`.
     5. Mixes entry count (`uint64_t`), then for each sorted entry mixes `token_id` (`uint32_t`), string length (`uint64_t`), and raw string bytes if non-empty.
     6. Mixes `byte_pair_merges.size()` (`uint64_t`) and each merge's `left_token`, `right_token`, `merged_token`.
     7. Maps final zero state to `1ULL` so `0ULL` unambiguously signifies an empty/unhashed vocabulary.

4. **`inline size_t compute_active_vocabulary(const Input& input, size_t max_vocabulary)`** ([parser.hpp:161-196](../../../core/include/parser.hpp#L161-L196))
   - **Parameters:** `input` — loaded vocabulary state; `max_vocabulary` — hard upper cap (pass `0` for uncapped).
   - **Returns:** Tensor Core 8-aligned active vocabulary size (`size_t`), or `0` if no tokens/codebooks are active.
   - **Control Flow & Guards:**
     1. Seeds `highest_token` from `input.next_text_id` when `input.next_text_id > vocab::TEXT_START_ID`.
     2. Scans `input.main_dictionary`, updating `highest_token` to `max(highest_token, entry.second + 1)`.
     3. If `image_dictionary`, `video_dictionary`, or `voice_dictionary` is non-empty, raises `highest_token` to at least `vocab::VISUAL_END_ID + 1` (`260`), `vocab::VIDEO_END_ID + 1` (`516`), or `vocab::ACOUSTIC_END_ID + 1` (`772`), respectively.
     4. Returns `0` if `highest_token == 0`.
     5. Rounds up to the next multiple of 8 via `(highest_token + 7ULL) & ~7ULL` and clamps to `max_vocabulary` when `max_vocabulary > 0 && aligned_vocabulary > max_vocabulary`.

5. **`inline std::string format_file_size(uintmax_t bytes)`** ([parser.hpp:201-215](../../../core/include/parser.hpp#L201-L215))
   - **Parameters:** `bytes` — byte count.
   - **Returns:** Human-readable string formatted in `B` (`< 1024`), `KB` (`< 1 MiB`, 1 decimal), `MB` (`< 1 GiB`, 1 decimal), or `GB` (`>= 1 GiB`, 2 decimals).

### `Parser` Private Methods (Header-Defined)

6. **`void Parser::emit_token(Input& input, uint32_t token_id)`** ([parser.hpp:235-245](../../../core/include/parser.hpp#L235-L245))
   - **Parameters:** `input` — target `Input`; `token_id` — discrete token ID to emit.
   - **Returns:** `void`.
   - **Control Flow:** When `streaming_to_disk_` is `true`, appends `token_id` to `active_ocean_buffer_`, increments `active_ocean_count_`, and triggers `flush_ocean_buffer()` whenever `active_ocean_buffer_.size() >= (config::chunk_tokens * 4)` (`262,144` `uint32_t`s = `1 MiB`). When `false`, appends to `input.tokenized_data`.

7. **`void Parser::flush_ocean_buffer()`** ([parser.hpp:247-258](../../../core/include/parser.hpp#L247-L258))
   - **Parameters:** None.
   - **Returns:** `void`.
   - **Control Flow & Guards:** Early-returns if `!streaming_to_disk_ || active_ocean_buffer_.empty() || stream_write_failed_`. Writes `active_ocean_buffer_.size() * sizeof(uint32_t)` bytes to `active_ocean_stream_`, latches `stream_write_failed_ = true` if the stream enters a bad state, and clears `active_ocean_buffer_`.

8. **`size_t Parser::active_token_count(const Input& input) const`** ([parser.hpp:260-262](../../../core/include/parser.hpp#L260-L262))
   - **Parameters:** `input` — `Input` state.
   - **Returns:** `active_ocean_count_` when `streaming_to_disk_` is `true`, otherwise `input.tokenized_data.size()`.

9. **`template <typename T> void Parser::add_assign_increase(const T& data, std::unordered_map<T, uint32_t>& dictionary, uint32_t& next_id, Input& input)`** ([parser.hpp:267-306](../../../core/include/parser.hpp#L267-L306))
   - **Parameters:** `data` — key to look up/insert; `dictionary` — forward token map; `next_id` — modality counter reference; `input` — parent `Input` for token emission and reverse mapping.
   - **Returns:** `void`.
   - **Control Flow & Guards:**
     - Looks up `data` in `dictionary`. If present, emits `existing->second` and returns.
     - If unseen, dispatches at compile time via `if constexpr`:
       - `std::is_same_v<T, std::string>`: if `next_id > vocab::TEXT_MAX_ID` (`151039`), emits `vocab::UNK` (`1`) and returns; otherwise records `dictionary[data] = next_id`, updates `input.reverse_main_dictionary[next_id] = data`, emits `next_id`, and increments `next_id += 1`.
       - `std::is_same_v<T, uint8_t>`: computes deterministic byte slot relative to `next_id` (`>= vocab::ACOUSTIC_START_ID` -> `ACOUSTIC_START_ID + data`; `>= vocab::VIDEO_START_ID` -> `VIDEO_START_ID + data`; else -> `VISUAL_START_ID + data`), records `dictionary[data] = byte_id`, and emits `byte_id` without incrementing `next_id`.
       - Generic `T` fallback: if `next_id < vocab::VOCAB_SIZE`, assigns `id = next_id++`, records `dictionary[data] = id`, and emits `id`; otherwise emits `vocab::UNK`.

10. **`template <typename T> void Parser::save_data(const std::vector<T>& data, const std::filesystem::path& full_path)`** ([parser.hpp:311-330](../../../core/include/parser.hpp#L311-L330))
    - **Parameters:** `data` — contiguous vector to serialize; `full_path` — destination file path.
    - **Returns:** `void`.
    - **Control Flow & Guards:** Creates missing parent directories via `std::filesystem::create_directories(full_path.parent_path(), ec)` when `parent_path()` is non-empty, opens `std::ofstream(full_path, std::ios::binary | std::ios::trunc)`, logs warning to `std::cerr` and returns early on failure, writes `data.size() * sizeof(T)` raw bytes, closes the stream, and prints `"Saved <N> items to <path>"`.

11. **`void Parser::tokenize_from_disk(const std::string& fileName, std::unordered_map<uint8_t, uint32_t>& dictionary, uint32_t& next_id, Input& input)`** ([parser.hpp:335-440](../../../core/include/parser.hpp#L335-L440))
    - **Parameters:** `fileName` — path or quoted path to a media file or directory; `dictionary` — modality byte map; `next_id` — modality base ID counter; `input` — target `Input`.
    - **Returns:** `void`.
    - **Control Flow & Guards:**
      1. Strips surrounding `"` characters if present.
      2. For relative paths, probes each `dir` in `asset_dirs` and uses the first existing `dir / cleaned_name`.
      3. Defines `tokenize_single_file(path)`: queries `file_size`, opens binary stream, reads into a `65536`-byte stack buffer (`config::io_buffer_bytes`), calls `add_assign_increase` per byte, renders a 24-character progress bar (`FormatGuard fmt(std::cout)`) for files `>= config::progress_min_file_bytes` (`5 MiB`) at `2 MiB` increments, and logs `[OK] Ingested <name> (<size>) -> <added> tokens mapped`.
      4. If target is a directory, iterates `directory_iterator` and processes all regular files (logging error if none succeeded); if target does not exist, logs an error and returns; otherwise processes the single file.

### `Parser` Public Constructor & Inline Accessor

12. **`Parser::Parser(bool developer_mode, std::filesystem::path embedded_path, std::vector<std::filesystem::path> asset_dirs)`** ([parser.hpp:447-451](../../../core/include/parser.hpp#L447-L451))
    - **Parameters:** `developer_mode` — selects `Test` vs. `Input::user_*` sources; `embedded_path` — destination path for `embedding()`; `asset_dirs` — ordered search paths for relative media paths.
    - **Returns:** Constructor (initializes members via `std::move`).

13. **`const std::vector<std::filesystem::path>& Parser::get_last_bulk_files() const`** ([parser.hpp:480-482](../../../core/include/parser.hpp#L480-L482))
    - **Parameters:** None.
    - **Returns:** Const reference to `last_bulk_files`.

### `Parser` Public Declared Methods (Implemented in [parser.cpp](../../../core/util/parser.cpp))

14. **`std::vector<uint32_t> Parser::tokenization(Input& input, Test& test)`** ([parser.hpp:454](../../../core/include/parser.hpp#L454))
    - **Parameters:** `input` — vocabulary and token output state; `test` — developer test inputs.
    - **Returns:** `std::vector<uint32_t>` tokenized sequence.
    - **Declared Contract:** Tokenizes either `Test` fields (`developer_mode == true`) or `Input::user_*` fields (`developer_mode == false`).

15. **`size_t Parser::bulk_tokenize_directory(const std::filesystem::path& dir_path, Input& input, size_t max_files = 0, uint32_t min_frequency = 1, const std::filesystem::path& ocean_path = {}, bool shuffle_files = false, uint32_t shuffle_seed = config::random_seed, size_t* total_tokens = nullptr, bool preserve_vocabulary = false)`** ([parser.hpp:458-464](../../../core/include/parser.hpp#L458-L464))
    - **Parameters:** `dir_path` — corpus root directory; `input` — mutable vocabulary/token state; `max_files` — optional file cap (`0` = unlimited); `min_frequency` — minimum merge/token frequency threshold; `ocean_path` — optional disk streaming file (enables bounded 1 MiB chunk streaming when non-empty); `shuffle_files` — shuffle file order; `shuffle_seed` — deterministic PRNG seed (`1337U`); `total_tokens` — optional output total token count pointer; `preserve_vocabulary` — retain existing vocabulary instead of resetting.
    - **Returns:** `size_t` count of processed files/tokens (see [parser.cpp](../../../core/util/parser.cpp)).

16. **`bool Parser::prepare_training_ocean(const std::filesystem::path& staging_path, const std::filesystem::path& ocean_path, size_t context_window, size_t pool_capacity, uint32_t shuffle_seed, std::vector<uint32_t>& validation_tokens, size_t& train_tokens_out) const`** ([parser.hpp:467-473](../../../core/include/parser.hpp#L467-L473))
    - **Parameters:** `staging_path` — streamed staging token file; `ocean_path` — final shuffled training ocean output path; `context_window` — context length; `pool_capacity` — RAM pool token capacity; `shuffle_seed` — deterministic block shuffle seed; `validation_tokens` — output held-out validation token vector; `train_tokens_out` — output count of written training tokens.
    - **Returns:** `true` on success, `false` on I/O or validation failure.

17. **`bool Parser::save_token_ocean(const std::filesystem::path& target_path, const std::vector<uint32_t>& token_stream) const`** ([parser.hpp:476-477](../../../core/include/parser.hpp#L476-L477))
    - **Parameters:** `target_path` — destination binary ocean file; `token_stream` — flat `uint32_t` token ID vector.
    - **Returns:** `true` if successfully written in bounded chunks, `false` otherwise.

18. **`std::vector<std::bfloat16_t> Parser::embedding(Input& input, Test& test)`** ([parser.hpp:485](../../../core/include/parser.hpp#L485))
    - **Parameters:** `input` — tokenized data and embedding table; `test` — test inputs.
    - **Returns:** Flattened `std::vector<std::bfloat16_t>` embeddings (also persisted to `embedded_path`).

19. **`uint32_t Parser::decode_token(const Input& input, const std::vector<float>& embedding_vector)`** ([parser.hpp:488](../../../core/include/parser.hpp#L488))
    - **Parameters:** `input` — vocabulary/embedding reference; `embedding_vector` — continuous prediction vector.
    - **Returns:** Nearest token ID (`uint32_t`).

20. **`std::string Parser::token_to_string(const Input& input, uint32_t token_id)`** ([parser.hpp:491](../../../core/include/parser.hpp#L491))
    - **Parameters:** `input` — vocabulary reference; `token_id` — discrete token ID.
    - **Returns:** Human-readable string representation of `token_id`.

21. **`std::string Parser::decode_prediction(const Input& input, const std::vector<float>& embedding_vector)`** ([parser.hpp:494](../../../core/include/parser.hpp#L494))
    - **Parameters:** `input` — vocabulary/embedding reference; `embedding_vector` — continuous prediction vector.
    - **Returns:** Decoded human-readable prediction string.

22. **`void Parser::build_embedding_table(Input& input)`** ([parser.hpp:497](../../../core/include/parser.hpp#L497))
    - **Parameters:** `input` — `Input` whose `embedding_table` is populated for all known tokens.
    - **Returns:** `void`.

23. **`std::vector<uint32_t> Parser::tokenize_prompt(Input& input, const std::string& prompt)`** ([parser.hpp:500](../../../core/include/parser.hpp#L500))
    - **Parameters:** `input` — mutable vocabulary (registers unseen words in legacy mode); `prompt` — input string.
    - **Returns:** `std::vector<uint32_t>` token sequence.

24. **`std::vector<uint32_t> Parser::tokenize_for_inference(const Input& input, const std::string& prompt)`** ([parser.hpp:503](../../../core/include/parser.hpp#L503))
    - **Parameters:** `input` — read-only vocabulary state; `prompt` — inference prompt string.
    - **Returns:** `std::vector<uint32_t>` token sequence (zero `<UNK>` in byte-level BPE mode; maps unseen words to `vocab::UNK` in legacy word mode).

25. **`void Parser::train_byte_tokenizer(Input& input, const std::vector<std::string>& corpus_texts, uint32_t min_frequency = 2, size_t max_vocabulary = config::default_token_budget, bool preserve_vocabulary = false)`** ([parser.hpp:506-509](../../../core/include/parser.hpp#L506-L509))
    - **Parameters:** `input` — target BPE vocabulary; `corpus_texts` — training strings; `min_frequency` — minimum pair merge count (default `2`); `max_vocabulary` — target token budget (default `config::default_token_budget` = `16384`); `preserve_vocabulary` — retain prior vocabulary entries when `true`.
    - **Returns:** `void`.

26. **`std::vector<uint32_t> Parser::encode_byte_tokens(const Input& input, const std::string& text) const`** ([parser.hpp:510](../../../core/include/parser.hpp#L510))
    - **Parameters:** `input` — trained BPE state; `text` — raw UTF-8/byte string.
    - **Returns:** Lossless `std::vector<uint32_t>` BPE token IDs.

27. **`std::string Parser::decode_byte_tokens(const Input& input, const std::vector<uint32_t>& tokens) const`** ([parser.hpp:511](../../../core/include/parser.hpp#L511))
    - **Parameters:** `input` — BPE reverse dictionary; `tokens` — discrete token ID sequence.
    - **Returns:** Losslessly reconstructed byte string.

28. **`void Parser::init_reserved_vocabulary(Input& input)`** ([parser.hpp:514](../../../core/include/parser.hpp#L514))
    - **Parameters:** `input` — target vocabulary.
    - **Returns:** `void`. Pre-seeds `x86_64` primitives and control tokens.

29. **`std::vector<uint32_t> Parser::tokenize_exact_code(const Input& input, const std::string& raw_prompt) const`** ([parser.hpp:517-518](../../../core/include/parser.hpp#L517-L518))
    - **Parameters:** `input` — vocabulary state; `raw_prompt` — exact code/text input.
    - **Returns:** `std::vector<uint32_t>` using case-preserving longest-match tokenization.

30. **`static std::vector<uint32_t> Parser::tokenize_exact_code(const std::string& raw_prompt, const std::unordered_map<std::string, uint32_t>& vocab)`** ([parser.hpp:519-520](../../../core/include/parser.hpp#L519-L520))
    - **Parameters:** `raw_prompt` — raw code string; `vocab` — explicit string-to-token-ID map.
    - **Returns:** `std::vector<uint32_t>` using case-preserving longest-match tokenization without needing an `Input` instance.

31. **`std::vector<uint32_t> Parser::build_context_ids(const std::vector<uint32_t>& tokens, size_t context_tokens)`** ([parser.hpp:523-524](../../../core/include/parser.hpp#L523-L524))
    - **Parameters:** `tokens` — input token sequence; `context_tokens` — fixed window width.
    - **Returns:** Right-aligned `std::vector<uint32_t>` of length `context_tokens` (newest token in the final slot, leading unused slots filled with `vocab::PAD` = `0`).

32. **`std::vector<std::bfloat16_t> Parser::build_context_window(const Input& input, const std::vector<uint32_t>& tokens, size_t context_tokens = config::context_window_size)`** ([parser.hpp:527-529](../../../core/include/parser.hpp#L527-L529))
    - **Parameters:** `input` — embedding lookup state; `tokens` — token sequence; `context_tokens` — window width (defaults to `config::context_window_size` = `1024`).
    - **Returns:** Flattened `std::vector<std::bfloat16_t>` of size `context_tokens * token_dim`.

33. **`bool Parser::save_vocabulary(const std::filesystem::path& filepath, const Input& input)`** ([parser.hpp:532](../../../core/include/parser.hpp#L532))
    - **Parameters:** `filepath` — target `AXVK` binary vocabulary path; `input` — vocabulary state to serialize.
    - **Returns:** `true` on write success, `false` on error.

34. **`bool Parser::load_vocabulary(const std::filesystem::path& filepath, Input& input)`** ([parser.hpp:533](../../../core/include/parser.hpp#L533))
    - **Parameters:** `filepath` — source `AXVK` binary vocabulary path; `input` — destination `Input` state.
    - **Returns:** `true` on valid read and load, `false` on missing/corrupt file.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Bounded Out-of-Core Streaming:** When `streaming_to_disk_ == true`, `Parser::emit_token` buffers at most `config::chunk_tokens * 4` (`65536 * 4 = 262,144`) `uint32_t` token IDs (`1 MiB` RAM ceiling) before calling `flush_ocean_buffer()`. Once `active_ocean_stream_` fails, `stream_write_failed_` prevents further I/O attempts until streaming state is reset.
- **Stack Buffer Footprint:** `tokenize_from_disk` allocates a fixed `char buf[config::io_buffer_bytes]` (`64 KiB`) stack buffer per file read loop, keeping heap churn flat regardless of file size.
- **Vocabulary ID Partitioning Invariant:** `Input` maintains non-overlapping modality blocks inside `[0, vocab::VOCAB_SIZE - 1]` (`151936`):
  - Special IDs: `[0..3]` (`PAD`, `UNK`, `BOS`, `EOS`)
  - Image bytes: `[4..259]` (`VISUAL_START_ID..VISUAL_END_ID`)
  - Video bytes: `[260..515]` (`VIDEO_START_ID..VIDEO_END_ID`)
  - Acoustic bytes: `[516..771]` (`ACOUSTIC_START_ID..ACOUSTIC_END_ID`)
  - Text/BPE tokens: `[772..151039]` (`TEXT_START_ID..TEXT_MAX_ID`)
- **8-Aligned Vocabulary Bound & Checksum Determinism:** `compute_active_vocabulary` rounds the active upper token bound up to a multiple of 8 (`(highest_token + 7ULL) & ~7ULL`) for Tensor Core alignment, while `compute_vocabulary_checksum` sorts `main_dictionary` entries prior to hashing so unordered hash-bucket iteration order never changes the 64-bit FNV-1a checksum.
- **Thread Safety:** `Parser` and `Input` are non-thread-safe mutable state objects (even `const` decoding methods mutate `Input::decode_ids` and `Input::decode_vectors`); inference callers should use separate `Input` scratch buffers or synchronize externally when sharing an `Input` instance.

---

## 6. Cross-References

- **Source Header:** [`core/include/parser.hpp`](../../../core/include/parser.hpp)
- **Paired Implementation:** [`core/util/parser.cpp`](../../../core/util/parser.cpp)
- **Included / Related Headers:**
  - [`core/include/config.hpp`](../../../core/include/config.hpp)
  - [`core/include/shared_params.h`](../../../core/include/shared_params.h)
  - [`core/include/optimizer.hpp`](../../../core/include/optimizer.hpp) ([optimizer_documentation.md](./optimizer_documentation.md))
- **Direct Consumers on Disk:**
  - [`core/src/ai.cpp`](../../../core/src/ai.cpp)
  - [`core/src/axiom_c_api.cpp`](../../../core/src/axiom_c_api.cpp)
  - [`core/src/interface.cpp`](../../../core/src/interface.cpp)
  - [`core/util/compressor/compress_audio.cpp`](../../../core/util/compressor/compress_audio.cpp)
  - [`core/util/compressor/compress_image.cpp`](../../../core/util/compressor/compress_image.cpp)
  - [`core/test/test_tokenization.cpp`](../../../core/test/test_tokenization.cpp)
  - [`core/test/test_embeddings.cpp`](../../../core/test/test_embeddings.cpp)
  - [`core/test/test_inference.cpp`](../../../core/test/test_inference.cpp)
  - [`core/test/test_header.hpp`](../../../core/test/test_header.hpp)
- **Related Architecture Chapters:**
  - [System Architecture & Pipeline](../../02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)
  - [Weight Persistence Specification](../../06_WEIGHT_PERSISTENCE_SPECIFICATION.md)
  - [Multimodal Tokenizer & Inference](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
  - [Training Data & Stream Pipeline](../../training_structure.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
