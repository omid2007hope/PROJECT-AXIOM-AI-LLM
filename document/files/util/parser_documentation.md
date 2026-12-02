<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/util/parser.cpp`

> Updated as of 2nd December 2026.

| Property | Value |
| :--- | :--- |
| **Source File** | `core/util/parser.cpp` ([View Source](../../../core/util/parser.cpp)) |
| **Line Count** | 2282 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`; consumes `<stdfloat>` / `std::bfloat16_t` through `parser.hpp`) |
| **Subsystem** | Multimodal Tokenization, Byte-Level BPE, Embedding Synthesis & Decoding, Token Ocean Ingestion & `AXVK` Persistence |

---

## 1. Purpose & Architectural Role

- **What it is:** The C++23 implementation file for `class Parser` (declared in [`core/include/parser.hpp`](../../../core/include/parser.hpp)) along with 14 file-local (`static`) normalization, pre-tokenization, BPE training, progress reporting, modality classification, and stream-copy helpers.
- **What it does:** Executes legacy discrete multimodal tokenization, deterministic `std::bfloat16_t` embedding synthesis and cosine-similarity decoding, lossless UTF-8/byte-level BPE training/encoding/decoding, two-pass multimodal corpus ingestion (`bulk_tokenize_directory`), stratified validation splitting and block-shuffled Token Ocean construction (`prepare_training_ocean`), binary `AXVK`/`BPE1` vocabulary serialization, x86_64/chat-token vocabulary seeding, and exact case-preserving code tokenization (`tokenize_exact_code`).
- **How it works:** Streams large token sequences and embeddings to disk in bounded chunks (`config::chunk_tokens`), avoids re-reading PDF/DOCX files via a capped Pass 1 extraction cache (`128 MiB`), trains BPE merges with an inverted pair-to-word index and lazy-deletion `std::priority_queue`, and persists vocabularies atomically via `.tmp` staging files and rename/copy fallback.
- **Why it exists:** Isolates host-side data ingestion, vocabulary construction, and deterministic serialization completely from the CUDA/neural network engine (`AI`), keeping host DDR5 memory bounded while guaranteeing bit-reproducible token IDs and embeddings across training and inference.

---

## 2. Dependencies & Includes

### Primary & Project Headers

| Header | Purpose in `parser.cpp` |
| :--- | :--- |
| [`"../include/parser.hpp"`](../../../core/include/parser.hpp) | Declares `Parser`, `Input`, `Test`, `BytePairMerge`, inline helpers (`pack_token_pair`, `rebuild_merge_ranks`, `format_file_size`), `Parser` private streaming primitives (`emit_token`, `flush_ocean_buffer`, `active_token_count`, `add_assign_increase`, `tokenize_from_disk`), and pulls in [`config.hpp`](../../../core/include/config.hpp) (`Config`, `config::*`, `vocab::*`, `FormatGuard`). |
| [`"../include/decompressor/decompress_audio.hpp"`](../../../core/include/decompressor/decompress_audio.hpp) | Included for audio decompressor interface visibility (`DecompressAudio`). |
| [`"../include/decompressor/decompress_document.hpp"`](../../../core/include/decompressor/decompress_document.hpp) | Provides `DecompressDocument::extract_text(const std::filesystem::path&)` used in both Pass 1 and Pass 2 of `Parser::bulk_tokenize_directory`. |
| [`"../include/decompressor/decompress_image.hpp"`](../../../core/include/decompressor/decompress_image.hpp) | Included for image decompressor interface visibility (`DecompressImage`). |
| [`"../include/decompressor/decompress_video.hpp"`](../../../core/include/decompressor/decompress_video.hpp) | Included for video decompressor interface visibility (`DecompressVideo`). |
| [`"../include/Identifier.hpp"`](../../../core/include/Identifier.hpp) | Provides `Identifier::identify`, `IdentifiedFile`, and `ModalityCategory` used by `Parser::bulk_tokenize_directory` and `classify_bulk_modality`. |

### System Headers

| Header | Symbols / Usage in `parser.cpp` |
| :--- | :--- |
| `<algorithm>` | `std::min`, `std::max`, `std::sort`, `std::shuffle`, `std::copy`, `std::unique`. |
| `<array>` | `std::array<uint32_t, 256>` for single-byte base token tables. |
| `<cctype>` | `std::ispunct`, `std::tolower`, `std::isalpha`, `std::isdigit`. |
| `<cmath>` | `std::sqrt`, `std::isfinite`. |
| `<cstring>` | `std::memcmp` for `"BPE1"` trailer verification in `load_vocabulary`. |
| `<fstream>` | `std::ifstream`, `std::ofstream` for binary embedding, Token Ocean, asset, and `AXVK` I/O. |
| `<iomanip>` | `std::setprecision` for progress percentage formatting. |
| `<iostream>` | `std::cout`, `std::cerr`, `std::flush`. |
| `<limits>` | `std::numeric_limits<uint32_t>::max()`. |
| `<numeric>` | Included alongside algorithm/container utilities. |
| `<queue>` | `std::priority_queue` for max-frequency BPE merge selection in `train_from_counts`. |
| `<random>` | `std::mt19937` for deterministic file and ocean-block shuffling. |
| `<sstream>` | `std::istringstream` for whitespace splitting in prompt and fallback word tokenization. |
| `<string>` | `std::string`, `std::string_view`, `std::to_string`. |
| `<unordered_map>` | `std::unordered_map` for piece counts, inverted pair indices, and encoding caches. |
| `<vector>` | `std::vector` for token streams, scratch chunks, blocks, and embeddings. |

### Third-Party Headers & Macros

- None directly included or defined in `core/util/parser.cpp` (third-party format decoders such as zlib/MuPDF are encapsulated behind `DecompressDocument` and sibling decompressor translation units).

---

## 3. Constants, Macros, Types & Data Structures

### File-Local `enum` Types

#### `enum class BulkModality` ([parser.cpp:1159](../../../core/util/parser.cpp#L1159))

Internal dispatch classification produced by `classify_bulk_modality` inside `Parser::bulk_tokenize_directory`:

| Enumerator | Meaning |
| :--- | :--- |
| `Document` | Text, source code, config, PDF, or DOCX files extracted via `DecompressDocument::extract_text` and tokenized via BPE (or word-dictionary fallback). |
| `Image` | Image files streamed as raw bytes into `Input::image_dictionary` (`vocab::VISUAL_START_ID` block). |
| `Video` | Video files streamed as raw bytes into `Input::video_dictionary` (`vocab::VIDEO_START_ID` block). |
| `Audio` | Audio files streamed as raw bytes into `Input::voice_dictionary` (`vocab::ACOUSTIC_START_ID` block). |
| `Binary` | Non-media binary files whose raw bytes are skipped during `bulk_tokenize_directory`. |

### Function-Local `struct` Types

| Type | Scope & Line | Fields / Behavior |
| :--- | :--- | :--- |
| `struct WordState` | `train_from_counts` ([parser.cpp:767-770](../../../core/util/parser.cpp#L767-L770)) | `std::vector<uint32_t> tokens` (active BPE token sequence for a unique pre-token piece); `uint64_t frequency = 0` (corpus frequency weight). |
| `struct HeapEntry` | `train_from_counts` ([parser.cpp:804-807](../../../core/util/parser.cpp#L804-L807)) | `uint64_t count = 0` (corpus-weighted adjacent pair frequency); `uint64_t pair_key = 0` (packed 64-bit `(left_token << 32) \| right_token` key). |
| `struct HeapCompare` | `train_from_counts` ([parser.cpp:808-815](../../../core/util/parser.cpp#L808-L815)) | Max-heap comparator `operator()(const HeapEntry& left, const HeapEntry& right) const`: orders higher `count` first (`left.count < right.count`), breaking ties deterministically toward smaller `pair_key` (`left.pair_key > right.pair_key`). |
| `struct StreamSinkGuard` | `Parser::bulk_tokenize_directory` ([parser.cpp:1349-1362](../../../core/util/parser.cpp#L1349-L1362)) | RAII guard storing `Parser& parser` and `bool active = false`. When `active` is `true`, `~StreamSinkGuard()` calls `parser.flush_ocean_buffer()`, closes `parser.active_ocean_stream_` if open, clears `parser.active_ocean_buffer_`, and sets `parser.streaming_to_disk_ = false`. |
| `struct OceanBlock` | `Parser::prepare_training_ocean` ([parser.cpp:1808-1812](../../../core/util/parser.cpp#L1808-L1812)) | `uint64_t offset_tokens = 0` (offset in unshuffled source file); `size_t length_tokens = 0` (block token count); `uint32_t original_index = 0` (sequential block index used to detect non-adjacent shuffled boundaries for `<EOS>` insertion). |

### Local Constants, Literals & Static Tables

| Symbol / Constant | Location | Value / Specification |
| :--- | :--- | :--- |
| Hash mixing constants | `embedding`, `build_embedding_table` ([parser.cpp:255-260, 346-352](../../../core/util/parser.cpp#L255-L260)) | `0x45d9f3b`, `0x119de1f3`, `0xFFFFFFFFU`; uniform range `[-bound, +bound]` where `bound = 1.0f / std::sqrt(static_cast<float>(config::token_dim))`. |
| Pre-tokenization piece caps | `split_pre_tokens` ([parser.cpp:530-533](../../../core/util/parser.cpp#L530-L533)) | `max_word_bytes = 128`, `max_digit_bytes = 3`, `max_space_bytes = 16`, `max_symbol_bytes = 4`. |
| Encoding cache caps | `encode_byte_tokens` ([parser.cpp:985-1003](../../../core/util/parser.cpp#L985-L1003)) | Activated when `pieces.size() > 64`; reserved up to `65536`; insertion capped at `131072` entries. |
| Pass 1 text & Pass 2 cache caps | `bulk_tokenize_directory` ([parser.cpp:1292, 1481](../../../core/util/parser.cpp#L1292)) | `max_cached_text_bytes = 128ULL * 1024ULL * 1024ULL` (128 MiB); `encode_cache` reserved to `65536` and capped at `262144` entries. |
| Bulk progress bar constants | `bulk_tokenize_directory` ([parser.cpp:1407, 1423-1424](../../../core/util/parser.cpp#L1407)) | `bar_w = 24`; filename truncated to `17` chars + `"..."` when `fname.size() > 20`. |
| `AXVK` / `BPE1` binary format & limits | `save_vocabulary`, `load_vocabulary` ([parser.cpp:1983-2148](../../../core/util/parser.cpp#L1983-L2148)) | Header magic `{'A','X','V','K'}`; optional trailer magic `{'B','P','E','1'}`; validation limits `vocab_size <= 2000000ULL`, `word_len <= 10485760U` (10 MiB), `merge_count <= 2000000ULL`. |
| `kX86Primitives[]` | `Parser::init_reserved_vocabulary` ([parser.cpp:2170-2181](../../../core/util/parser.cpp#L2170-L2181)) | Static 66-entry `const char*` array containing `x86_64` registers (`rax`..`r15`, `xmm0`..`xmm7`, `ymm0`..`ymm3`, `zmm0`..`zmm3`), instructions/SIMD ops (`mov`, `lea`, `add`, `sub`, `imul`, `idiv`, `xor`, `and`, `or`, `shl`, `shr`, `cmp`, `test`, `je`, `jne`, `jg`, `jl`, `jmp`, `call`, `ret`, `push`, `pop`, `vmovups`, `vmovaps`, `vfmadd231ps`, `vbroadcastss`, `vxorps`, `vaddps`), assembler directives (`section`, `.text`, `.data`, `global`), and semantic markers (`[intent]`, `[var]`). |
| Greedy match limit | `Parser::tokenize_exact_code` ([parser.cpp:2210, 2236](../../../core/util/parser.cpp#L2210)) | `32` bytes maximum candidate token length. |

---

## 4. Functions, Methods & Kernels Reference

### Internal (`static`) Helper Functions

1. **`static std::string normalize_ligatures(const std::string& text)`** ([parser.cpp:52-94](../../../core/util/parser.cpp#L52-L94))
   - **Parameters:** `text` — raw UTF-8 or Windows-1252 text token.
   - **Returns:** `std::string` with typographic ligatures and smart punctuation expanded into canonical ASCII.
   - **Control Flow & Guards:** Reserves `text.size()`, scans bytes with explicit bounds checks (`i + 2 < text.size()`, `i + 1 < text.size()`), and expands:
     - `0xEF 0xAC 0x80..0x86` -> `"ff"`, `"fi"`, `"fl"`, `"ffi"`, `"ffl"`, `"ft"`, `"st"`.
     - `0xE2 0x80 0x98..0x9B` -> `'\''`; `0x9C..0x9F` -> `'"'`; `0x90..0x95` -> `'-'`; `0x80..0x8B` -> `' '`; `0xA6` -> `"..."`.
     - `0xC2 0xA0` -> `' '` (UTF-8 NBSP).
     - Single-byte Windows-1252 fallbacks: `0x91`/`0x92` -> `'\''`; `0x93`/`0x94` -> `'"'`; `0x96`/`0x97`/`0xAD` -> `'-'`; `0xA0` -> `' '`; `0x85` -> `"..."`.
     - All other bytes pass through unchanged.

2. **`static std::string sanitize_word(const std::string& raw)`** ([parser.cpp:97-119](../../../core/util/parser.cpp#L97-L119))
   - **Parameters:** `raw` — whitespace-delimited raw token string.
   - **Returns:** Lowercased, punctuation-trimmed ASCII-normalized string, or `""` if empty/punctuation-only.
   - **Control Flow & Guards:** Returns `""` on empty input. Preserves bracketed special tokens verbatim when `raw.size() >= 3 && raw.front() == '<' && raw.back() == '>'`. Otherwise invokes `normalize_ligatures(raw)`, trims leading and trailing `std::ispunct` characters (casting to `unsigned char`), returns `""` if `start >= end`, and lowercases the remaining slice via `std::tolower`.

3. **`static bool is_letter_byte(unsigned char byte)`** ([parser.cpp:511-513](../../../core/util/parser.cpp#L511-L513))
   - **Parameters:** `byte` — unsigned byte value.
   - **Returns:** `true` if `std::isalpha(byte) != 0 || byte >= 0x80U` (ASCII letters or UTF-8 multi-byte sequences).

4. **`static bool is_digit_byte(unsigned char byte)`** ([parser.cpp:515-517](../../../core/util/parser.cpp#L515-L517))
   - **Parameters:** `byte` — unsigned byte value.
   - **Returns:** `true` if `std::isdigit(byte) != 0`.

5. **`static bool is_newline_byte(unsigned char byte)`** ([parser.cpp:519-521](../../../core/util/parser.cpp#L519-L521))
   - **Parameters:** `byte` — unsigned byte value.
   - **Returns:** `true` if `byte == '\n' || byte == '\r'`.

6. **`static bool is_space_byte(unsigned char byte)`** ([parser.cpp:523-525](../../../core/util/parser.cpp#L523-L525))
   - **Parameters:** `byte` — unsigned byte value.
   - **Returns:** `true` if `byte == ' ' || byte == '\t' || byte == '\v' || byte == '\f'`.

7. **`static void split_pre_tokens(const std::string& text, std::vector<std::string>& pieces)`** ([parser.cpp:528-613](../../../core/util/parser.cpp#L528-L613))
   - **Parameters:** `text` — raw UTF-8/byte corpus string; `pieces` — output vector cleared and populated with lossless substrings.
   - **Returns:** `void` (invariant: concatenating `pieces` equals `text`).
   - **Control Flow & Guards:** Enforces segment caps `max_word_bytes = 128`, `max_digit_bytes = 3`, `max_space_bytes = 16`, `max_symbol_bytes = 4`. Scans left-to-right:
     1. Space-prefixed letter run (`' '` + `is_letter_byte`) up to 128 bytes, or space-prefixed digit run (`' '` + up to 3 digits).
     2. Standalone letter run up to 128 bytes.
     3. Standalone digit run up to 3 digits.
     4. Newlines: `"\r\n"` kept as one 2-byte piece; standalone `'\r'` or `'\n'` as 1 byte.
     5. Non-newline whitespace runs up to 16 bytes; if length `> 1`, the final byte is `' '`, and the following byte is a letter or digit, backs off `end` by 1 so the trailing single space merges into the next word/digit piece.
     6. Remaining punctuation/symbol bytes up to 4 bytes, halting before any letter, digit, newline, or space byte.

8. **`static bool resolve_byte_tokens(const Input& input, std::array<uint32_t, 256>& byte_tokens)`** ([parser.cpp:615-642](../../../core/util/parser.cpp#L615-L642))
   - **Parameters:** `input` — vocabulary state; `byte_tokens` — output 256-entry byte-to-token-ID lookup table.
   - **Returns:** `true` if all 256 single-byte tokens exist within `[0, vocab::TEXT_MAX_ID]`, `false` otherwise.
   - **Control Flow & Guards:** First attempts a fast canonical check verifying `input.reverse_main_dictionary` maps `vocab::TEXT_START_ID + byte_value` to the matching 1-byte string for all `0..255`. If any entry differs, falls back to looking up each 1-byte string in `input.main_dictionary` and rejecting IDs `> vocab::TEXT_MAX_ID`.

9. **`static bool register_base_bytes(Input& input, bool preserve_vocabulary, std::array<uint32_t, 256>& byte_tokens)`** ([parser.cpp:644-699](../../../core/util/parser.cpp#L644-L699))
   - **Parameters:** `input` — mutable vocabulary state; `preserve_vocabulary` — if `false`, resets all text dictionaries, embeddings, decode caches, and BPE merge tables; `byte_tokens` — output 256-entry byte ID array.
   - **Returns:** `true` if all 256 base bytes were successfully registered, `false` if the text ID space was exhausted.
   - **Control Flow & Guards:**
     - When `!preserve_vocabulary`, clears `main_dictionary`, `reverse_main_dictionary`, `embedding_table`, `decode_ids`, `decode_vectors`, `byte_pair_merges`, `merge_rank_table`, resets `last_token = UINT32_MAX` and `next_text_id = vocab::TEXT_START_ID`. When preserving, clamps `next_text_id >= vocab::TEXT_START_ID`.
     - If `main_dictionary` is empty and `next_text_id == vocab::TEXT_START_ID`, fast-populates all 256 canonical single-byte entries at `[TEXT_START_ID .. TEXT_START_ID + 255]`, sets `next_text_id = TEXT_START_ID + 256U`, enables `byte_pair_enabled = true`, and returns `true`.
     - Otherwise preserves existing single-byte entries (`<= vocab::TEXT_MAX_ID`) and allocates missing bytes from `next_text_id` while `<= vocab::TEXT_MAX_ID`, substituting `vocab::UNK` and clearing `all_registered` on overflow. Sets `byte_pair_enabled = true` only when `all_registered` is `true`.

10. **`static void encode_single_piece(const Input& input, const std::array<uint32_t, 256>& byte_tokens, const std::string& piece, std::vector<uint32_t>& tokens)`** ([parser.cpp:701-743](../../../core/util/parser.cpp#L701-L743))
    - **Parameters:** `input` — trained BPE merge state; `byte_tokens` — 256 base byte IDs; `piece` — pre-tokenized substring; `tokens` — output vector cleared and filled with merged IDs.
    - **Returns:** `void`.
    - **Control Flow & Guards:** Initializes `tokens` with one base byte ID per byte in `piece`. Returns immediately if `tokens.size() < 2 || input.merge_rank_table.empty()`. Iteratively scans adjacent pairs using `pack_token_pair(tokens[i], tokens[i + 1])` to find the lowest `best_rank` in `merge_rank_table`. Terminates when no adjacent pair is mergeable or `best_rank >= input.byte_pair_merges.size()`. Rewrites all non-overlapping left-to-right occurrences of `(merge.left_token, merge.right_token)` into `merge.merged_token`.

11. **`static size_t train_from_counts(Input& input, const std::unordered_map<std::string, uint64_t>& piece_counts, uint32_t min_frequency, size_t max_vocabulary, bool preserve_vocabulary)`** ([parser.cpp:745-950](../../../core/util/parser.cpp#L745-L950))
    - **Parameters:** `input` — mutable BPE vocabulary state; `piece_counts` — pre-token frequency map; `min_frequency` — minimum pair frequency threshold; `max_vocabulary` — text token budget within the text partition; `preserve_vocabulary` — retain existing vocabulary entries when `true`.
    - **Returns:** `size_t` count of new BPE merge rules added (`merges_added`).
    - **Control Flow & Guards:**
      1. Calls `register_base_bytes` and `rebuild_merge_ranks`; returns `0` if base-byte registration fails.
      2. Computes `partition_capacity = TEXT_MAX_ID - TEXT_START_ID + 1`, `effective_budget = min(max(max_vocabulary, 256), partition_capacity)`, and `max_allowed_id = TEXT_START_ID + effective_budget - 1`. Early-returns `0` if `piece_counts.empty()` or `next_text_id > max_allowed_id`.
      3. Encodes every piece (`piece.size() >= 2 && frequency > 0`) via `encode_single_piece`, keeping pieces with `>= 2` tokens in `words` (`std::vector<WordState>`).
      4. Populates `pair_counts`, inverted posting lists `pair_words`, and max-heap `pair_heap` with pairs meeting `merge_threshold = std::max<uint64_t>(2ULL, min_frequency)`.
      5. Loops while `!pair_heap.empty() && input.next_text_id <= max_allowed_id`: pops top entry, discards stale/below-threshold heap entries, verifies `left_token` and `right_token` exist in `reverse_main_dictionary`, constructs `merged_text`, reuses an existing `main_dictionary` ID if `<= TEXT_MAX_ID` and distinct from both halves or allocates `input.next_text_id++`, appends `BytePairMerge` and records its rank in `merge_rank_table`.
      6. Uses monotonic `visit_stamps` per `merge_step` to update each affected word once: decrements old pair counts, collapses matching adjacent pairs left-to-right into `merged_id`, increments new pair counts, updates `pair_words`, and re-pushes deduplicated `dirty_pairs` meeting `merge_threshold` onto `pair_heap`.

12. **`static void print_progress_bar(const std::string& filename, const std::string& action, uintmax_t current_bytes, uintmax_t total_bytes)`** ([parser.cpp:1126-1157](../../../core/util/parser.cpp#L1126-L1157))
    - **Parameters:** `filename` — display filename; `action` — action verb label; `current_bytes` — bytes processed; `total_bytes` — total file bytes.
    - **Returns:** `void`.
    - **Control Flow & Guards:** Guards against `total_bytes == 0` (defaults to `100.0%`) and clamps `pct` to `100.0`. Formats a `config::progress_bar_width` (`24`)-character bar and prints `\r\033[K` status line under `FormatGuard fmt(std::cout)` with `format_file_size` outputs.

13. **`static BulkModality classify_bulk_modality(const std::filesystem::path& file_path, const IdentifiedFile& id_file, std::string& lowercase_ext)`** ([parser.cpp:1161-1204](../../../core/util/parser.cpp#L1161-L1204))
    - **Parameters:** `file_path` — asset file path; `id_file` — result from `Identifier::identify`; `lowercase_ext` — output lowercased file extension string.
    - **Returns:** `BulkModality` (`Document`, `Image`, `Video`, `Audio`, or `Binary`).
    - **Control Flow & Guards:** Lowercases `file_path.extension().string()` byte-wise into `lowercase_ext`. Matches `ModalityCategory` and extension whitelists in order:
      - `Document`: `ModalityCategory::DOCUMENT`, 31 plain-text/code/markup extensions (`.txt`, `.text`, `.md`, `.markdown`, `.json`, `.csv`, `.log`, `.c`, `.cpp`, `.h`, `.hpp`, `.cu`, `.cuh`, `.py`, `.html`, `.htm`, `.xml`, `.yaml`, `.yml`, `.ini`, `.cfg`, `.conf`, `.sql`, `.rs`, `.go`, `.java`, `.ts`, `.js`, `.sh`, `.bat`, `.ps1`), `.pdf`, or `.docx`.
      - `Image`: `ModalityCategory::IMAGE` or `.jpg`, `.jpeg`, `.png`, `.bmp`, `.webp`, `.gif`, `.tiff`, `.tif`.
      - `Video`: `ModalityCategory::VIDEO` or `.mp4`, `.mkv`, `.avi`, `.mov`, `.webm`, `.wmv`.
      - `Audio`: `ModalityCategory::AUDIO` or `.ogg`, `.wav`, `.mp3`, `.flac`, `.aac`, `.m4a`, `.wma`, `.opus`.
      - Default: `BulkModality::Binary`.

14. **`static bool copy_token_range(std::ifstream& in_file, size_t count, std::vector<uint32_t>& scratch, std::ofstream* out_file, std::vector<uint32_t>* out_vec)`** ([parser.cpp:1206-1232](../../../core/util/parser.cpp#L1206-L1232))
    - **Parameters:** `in_file` — open binary `uint32_t` stream; `count` — number of tokens to copy; `scratch` — bounded scratch buffer; `out_file` — optional output file stream; `out_vec` — optional output vector.
    - **Returns:** `true` if all `count` tokens were read and written without error, `false` on short read or write failure.
    - **Control Flow & Guards:** Reads in chunks of `std::min<size_t>(scratch.size(), remaining)` tokens, validates exact byte count via `in_file.gcount() == batch * sizeof(uint32_t)`, writes to `out_file` (if non-null) and checks stream state, and appends to `out_vec` (if non-null).

---

### `Parser` Public & Member Methods

15. **`std::vector<uint32_t> Parser::tokenization(Input& input, Test& test)`** ([parser.cpp:122-190](../../../core/util/parser.cpp#L122-L190))
    - **Parameters:** `input` — vocabulary and tokenized output state; `test` — developer test vectors.
    - **Returns:** `std::vector<uint32_t>` (`input.tokenized_data`).
    - **Control Flow & Guards:** When `developer_mode == true`, tokenizes `test.test_input` (via `sanitize_word` + `add_assign_increase` into `input.main_dictionary`/`input.next_text_id`), followed by `test.data_image`, `test.data_video`, and `test.data_voice` via `tokenize_from_disk`. When `developer_mode == false`, runs the identical pipeline against `input.user_input`, `input.user_image_paths`, `input.user_video_paths`, and `input.user_voice_paths`. Empty sanitized words are skipped.

16. **`std::vector<std::bfloat16_t> Parser::embedding(Input& input, Test& test)`** ([parser.cpp:199-330](../../../core/util/parser.cpp#L199-L330))
    - **Parameters:** `input` — populated token stream and embedding cache; `test` — unused parameter kept for signature parity with `tokenization`.
    - **Returns:** `std::vector<std::bfloat16_t>` (`input.embedded_data` when within RAM budget, otherwise empty after streaming directly to disk).
    - **Control Flow & Guards:**
      1. Initializes counters from `Config::chunk_position`, `Config::tokens_written`, `Config::last_percentage` and calls `build_embedding_table(input)`.
      2. Creates `embedded_path.parent_path()` if non-empty and opens `embedded_path` (`std::ios::binary | std::ios::trunc`); logs fatal error to `std::cerr` and returns `{}` if open fails.
      3. Computes `total_embed_bytes = input.tokenized_data.size() * config::token_dim * sizeof(std::bfloat16_t)`. Sets `keep_in_ram = (tokenized_data.size() <= config::ram_buffer_size) && (total_embed_bytes <= config::mmap_chunk_bytes)`. Allocates `input.embedded_data` if `keep_in_ram`, else clears and `shrink_to_fit()`s it.
      4. Streams `input.tokenized_data` through a `chunk` buffer of `config::chunk_tokens * config::token_dim` `bfloat16_t` elements, caching `current_vec` whenever `id == input.last_token`. On cache miss, looks up `input.embedding_table` or synthesizes a deterministic hash vector in `[-bound, +bound]` (`bound = 1.0f / std::sqrt(token_dim)`).
      5. Flushes completed chunks (and any trailing partial chunk), displays progress bar when `tokenized_data.size() >= config::minimum_limit`, closes `out`, and logs summary bytes via `format_file_size`.

17. **`void Parser::build_embedding_table(Input& input)`** ([parser.cpp:332-366](../../../core/util/parser.cpp#L332-L366))
    - **Parameters:** `input` — vocabulary state whose `embedding_table` will be populated for all dictionary entries.
    - **Returns:** `void`.
    - **Control Flow & Guards:** Reserves `input.embedding_table` for the sum of `main_dictionary`, `image_dictionary`, `video_dictionary`, and `voice_dictionary` sizes when non-zero. Uses local lambda `ensure_embedding(uint32_t id)` to lazily synthesize missing `config::token_dim`-dimensional `std::bfloat16_t` vectors via deterministic integer mixing (`id * 0x45d9f3b + (d + 1) * 0x119de1f3`, two `((h >> 16) ^ h)` steps) scaled to `[-1/sqrt(token_dim), +1/sqrt(token_dim)]`, iterating across all four modality dictionaries.

18. **`uint32_t Parser::decode_token(const Input& input, const std::vector<float>& embedding_vector)`** ([parser.cpp:368-432](../../../core/util/parser.cpp#L368-L432))
    - **Parameters:** `input` — vocabulary and `mutable` contiguous decode cache; `embedding_vector` — continuous query vector.
    - **Returns:** Best-matching `uint32_t` token ID by cosine similarity (skipping `vocab::PAD`), or `0` if vocabulary is empty or input contains non-finite values.
    - **Control Flow & Guards:**
      1. Returns `0` immediately if `input.embedding_table.empty()`.
      2. Rebuilds contiguous `input.decode_ids` and FP32 `input.decode_vectors` whenever `input.decode_ids.size() != input.embedding_table.size()`, zero-padding short vectors.
      3. Sets `compared_dims = std::min(config::token_dim, embedding_vector.size())` and returns `0` if any element in `[0, compared_dims)` fails `std::isfinite`.
      4. Computes `y_inv_norm = 1.0f / (std::sqrt(y_norm_sq) + 1e-8f)` and scans every cached token row (`id == vocab::PAD` skipped) using `cosine_sim = dot * y_inv_norm / (std::sqrt(e_norm_sq) + 1e-8f)`.
      5. Falls back to `input.decode_ids[0]` if `best_id == 0 && !input.decode_ids.empty()`.

19. **`std::string Parser::token_to_string(const Input& input, uint32_t token_id)`** ([parser.cpp:434-501](../../../core/util/parser.cpp#L434-L501))
    - **Parameters:** `input` — vocabulary lookup state; `token_id` — discrete token ID.
    - **Returns:** Human-readable token text, control tag, modality byte tag, or fallback slot label.
    - **Control Flow & Guards:**
      1. Matches special/chat control tokens: `PAD` (`"<PAD>"`), `UNK` (`"<UNK>"`), `BOS` (`"<BOS>"`), `EOS` (`"<EOS>"`), `ENDOFTEXT_TOKEN_ID` (`"<|endoftext|>"`), `IM_START_TOKEN_ID` (`"<|im_start|>"`), `IM_END_TOKEN_ID` (`"<|im_end|>"`).
      2. Checks `input.reverse_main_dictionary` first, then falls back to scanning `input.main_dictionary`.
      3. Maps byte modality ranges: `[VISUAL_START_ID .. VISUAL_END_ID]` -> `"[Image byte: N]"`, `[VIDEO_START_ID .. VIDEO_END_ID]` -> `"[Video byte: N]"`, `[ACOUSTIC_START_ID .. ACOUSTIC_END_ID]` -> `"[Voice byte: N]"`.
      4. Maps remaining ID ranges: `[TEXT_START_ID .. TEXT_MAX_ID]` -> `"[Token #ID]"`, `[EXPANSION_START_ID .. EXPANSION_MAX_ID]` -> `"[Expansion #ID]"`, `< vocab::VOCAB_SIZE` -> `"[Token #ID]"`, else `"[Unknown #ID]"`.

20. **`std::string Parser::decode_prediction(const Input& input, const std::vector<float>& embedding_vector)`** ([parser.cpp:503-509](../../../core/util/parser.cpp#L503-L509))
    - **Parameters:** `input` — vocabulary state; `embedding_vector` — continuous model prediction vector.
    - **Returns:** Decoded string, or `"[Empty Vocabulary]"` if `decode_token` returns `0`.
    - **Control Flow:** Calls `decode_token(input, embedding_vector)`, checks for `0`, and delegates to `token_to_string(input, token_id)`.

21. **`void Parser::train_byte_tokenizer(Input& input, const std::vector<std::string>& corpus_texts, uint32_t min_frequency, size_t max_vocabulary, bool preserve_vocabulary)`** ([parser.cpp:952-967](../../../core/util/parser.cpp#L952-L967))
    - **Parameters:** `input` — target vocabulary state; `corpus_texts` — training text strings; `min_frequency` — minimum merge frequency (default `2` in declaration); `max_vocabulary` — text budget (default `config::default_token_budget` = `16384`); `preserve_vocabulary` — retain existing mappings if `true`.
    - **Returns:** `void`.
    - **Control Flow:** Accumulates pre-token frequencies across `corpus_texts` via `split_pre_tokens`, runs `train_from_counts`, and updates `input.embedding_table` via `build_embedding_table(input)`.

22. **`std::vector<uint32_t> Parser::encode_byte_tokens(const Input& input, const std::string& text) const`** ([parser.cpp:969-1008](../../../core/util/parser.cpp#L969-L1008))
    - **Parameters:** `input` — BPE-enabled `Input` state; `text` — raw UTF-8/byte string.
    - **Returns:** `std::vector<uint32_t>` lossless BPE token sequence, or `{}` if `text` is empty or `resolve_byte_tokens` fails.
    - **Control Flow & Guards:** Calls `split_pre_tokens(text, pieces)`. Enables a local `piece_cache` when `pieces.size() > 64` (reserving `min(pieces.size(), 65536)` and capping growth at `131072` entries). Encodes each piece with `encode_single_piece` and appends to `result`.

23. **`std::string Parser::decode_byte_tokens(const Input& input, const std::vector<uint32_t>& tokens) const`** ([parser.cpp:1010-1024](../../../core/util/parser.cpp#L1010-L1024))
    - **Parameters:** `input` — vocabulary with populated `reverse_main_dictionary`; `tokens` — discrete token sequence.
    - **Returns:** Reconstructed byte string.
    - **Control Flow & Guards:** Reserves `tokens.size() * 2` bytes, skips `vocab::PAD`, `vocab::BOS`, and `vocab::EOS`, and appends `it->second` for every token found in `input.reverse_main_dictionary` (silently ignoring unmapped IDs).

24. **`std::vector<uint32_t> Parser::tokenize_prompt(Input& input, const std::string& prompt)`** ([parser.cpp:1026-1066](../../../core/util/parser.cpp#L1026-L1066))
    - **Parameters:** `input` — mutable vocabulary state; `prompt` — user/text prompt.
    - **Returns:** `std::vector<uint32_t>` token sequence.
    - **Control Flow & Guards:** Dispatches to `encode_byte_tokens(input, prompt)` when `input.byte_pair_enabled == true`. In legacy word mode, splits on whitespace via `std::istringstream`, applies `sanitize_word`, looks up `clean` then raw `word` in `input.main_dictionary`, registers unseen words into `main_dictionary` and `reverse_main_dictionary` if `input.next_text_id <= vocab::TEXT_MAX_ID` (else emits `vocab::UNK`), and calls `build_embedding_table(input)`.

25. **`std::vector<uint32_t> Parser::tokenize_for_inference(const Input& input, const std::string& prompt)`** ([parser.cpp:1068-1090](../../../core/util/parser.cpp#L1068-L1090))
    - **Parameters:** `input` — read-only vocabulary state; `prompt` — inference prompt string.
    - **Returns:** `std::vector<uint32_t>` token sequence without mutating `input`.
    - **Control Flow & Guards:** Dispatches to `encode_byte_tokens(input, prompt)` when `input.byte_pair_enabled == true`. In legacy word mode, splits via `std::istringstream`, sanitizes with `sanitize_word`, checks `clean` then raw `word`, and pushes `vocab::UNK` on dictionary misses.

26. **`std::vector<uint32_t> Parser::build_context_ids(const std::vector<uint32_t>& tokens, size_t context_tokens)`** ([parser.cpp:1092-1098](../../../core/util/parser.cpp#L1092-L1098))
    - **Parameters:** `tokens` — source token ID sequence; `context_tokens` — target context length.
    - **Returns:** Right-aligned `std::vector<uint32_t>` of size `context_tokens` padded on the left with `vocab::PAD` (`0`).
    - **Control Flow:** Copies the trailing `std::min(tokens.size(), context_tokens)` tokens into the tail of `context_ids`.

27. **`std::vector<std::bfloat16_t> Parser::build_context_window(const Input& input, const std::vector<uint32_t>& tokens, size_t context_tokens)`** ([parser.cpp:1100-1124](../../../core/util/parser.cpp#L1100-L1124))
    - **Parameters:** `input` — vocabulary embedding lookup table; `tokens` — input token sequence; `context_tokens` — window width (`config::context_window_size` default in header).
    - **Returns:** Zero-initialized, right-aligned flat `std::vector<std::bfloat16_t>` of size `context_tokens * config::token_dim`.
    - **Control Flow & Guards:** Early-returns zero-filled vector if `tokens.empty()`. Otherwise copies the trailing `count = std::min(tokens.size(), context_tokens)` token embeddings into slots `[context_tokens - count .. context_tokens - 1]`, zero-filling missing IDs or short dimensions (`d >= it->second.size()`).

28. **`size_t Parser::bulk_tokenize_directory(const std::filesystem::path& dir_path, Input& input, size_t max_files, uint32_t min_frequency, const std::filesystem::path& ocean_path, bool shuffle_files, uint32_t shuffle_seed, size_t* total_tokens, bool preserve_vocabulary)`** ([parser.cpp:1234-1608](../../../core/util/parser.cpp#L1234-L1608))
    - **Parameters:** `dir_path` — root directory; `input` — mutable vocabulary/token target; `max_files` — optional cap (`0` = all); `min_frequency` — BPE merge threshold; `ocean_path` — optional out-of-core streaming output path; `shuffle_files` — shuffle discovered file list; `shuffle_seed` — `std::mt19937` seed; `total_tokens` — optional output total token counter; `preserve_vocabulary` — preserve prior vocabulary across runs.
    - **Returns:** `size_t` number of processed files (`0` on missing/empty directory or fatal disk stream failure).
    - **Control Flow & Guards:**
      1. Clears `last_bulk_files`, initializes `*total_tokens = 0`, validates `dir_path` exists and is a directory.
      2. Recursively collects regular files while excluding any path containing an `"archive"` component and any filename starting with `'.'`. Sorts paths and optionally shuffles with `shuffle_seed`.
      3. **Pass 1 (BPE Training):** Iterates up to `max_files`, identifies each file with `Identifier::identify` and `classify_bulk_modality`, extracts text for `BulkModality::Document` via `DecompressDocument::extract_text`, counts `split_pre_tokens` pieces, caches extracted text up to `128 MiB` (`max_cached_text_bytes`), and trains BPE with `train_from_counts(..., config::default_token_budget, preserve_vocabulary)` if any documents exist.
      4. **Streaming Sink Initialization:** Resets streaming state; if `!ocean_path.empty()`, creates parent dirs, opens `active_ocean_stream_`, reserves `config::chunk_tokens * 4` (`262,144` `uint32_t`s = `1 MiB`) in `active_ocean_buffer_`, sets `streaming_to_disk_ = true`, and arms `StreamSinkGuard`.
      5. **Pass 2 (Asset Tokenization):** Loops over files (stopping early if `max_files` reached or `stream_write_failed_`). Documents consume cached Pass 1 text (erasing from cache upon use) or re-extract, then encode via `encode_single_piece` + `encode_cache` (capped at `262144` entries) or fall back to sanitized word lookup (`vocab::UNK` on misses). `Image`/`Video`/`Audio` files stream raw bytes in `config::io_buffer_bytes` (`64 KiB`) stack buffers via `add_assign_increase` with progress bars for files `>= config::progress_min_file_bytes` (`5 MiB`) at `2 MiB` steps. `Binary` files are logged as skipped (`0` tokens). Any file emitting `> 0` tokens is terminated with `vocab::EOS`.
      6. Flushes and closes `active_ocean_stream_`. If `stream_write_failed_`, removes partial `ocean_path` and returns `0`. Otherwise updates `*total_tokens`, prints summary when `!developer_mode && files_processed > 0`, and returns `files_processed`.

29. **`bool Parser::prepare_training_ocean(const std::filesystem::path& staging_path, const std::filesystem::path& ocean_path, size_t context_window, size_t pool_capacity, uint32_t shuffle_seed, std::vector<uint32_t>& validation_tokens, size_t& train_tokens_out) const`** ([parser.cpp:1610-1899](../../../core/util/parser.cpp#L1610-L1899))
    - **Parameters:** `staging_path` — raw binary token ocean produced by ingestion; `ocean_path` — destination training ocean path; `context_window` — model training sequence length; `pool_capacity` — single-pool RAM token limit; `shuffle_seed` — deterministic block shuffle seed; `validation_tokens` — output held-out validation stream; `train_tokens_out` — output total training token count.
    - **Returns:** `true` on success, `false` on missing/empty staging file or I/O failure.
    - **Control Flow & Guards:**
      1. Verifies `staging_path` exists and `staging_bytes >= sizeof(uint32_t)`.
      2. **Tiny-Corpus Repeat (`total_tokens < context_window + 1`):** Reads all staging tokens and repeats them (inserting `vocab::EOS` between repeats if absent) to `context_window * 8` tokens, writes via `save_token_ocean(ocean_path, expanded)`, removes `staging_path`, and returns `true`.
      3. **Stratified Validation Split (`total_tokens >= context_window * 4`):** Computes `min_val_tokens = context_window + 1` and `val_budget = max(min_val_tokens, min(total_tokens / 10, pool_capacity))`. When `total_tokens > val_budget + min_val_tokens`, partitions into `num_blocks` in `[1, 10]`, excises centered slices into `validation_tokens` (delimited by `vocab::EOS`), writes surrounding training slices into `ocean_path.string() + ".raw.tmp"` with a `seam_eos = vocab::EOS` between prefix and suffix, and deletes `staging_path`.
      4. **Single-Pool Path (`train_count <= pool_capacity`):** Moves `source_train_path` to `ocean_path` via `rename` with `copy_file(overwrite_existing) + remove` fallback.
      5. **Multi-Pool Block-Shuffled Path (`train_count > pool_capacity`):** Aligns `block_tokens` down to a multiple of `unit_align = max(1, context_window)` from `clamp(unit_align, config::chunk_tokens, train_count / 8)`, builds `OceanBlock` list (including trailing partial block), shuffles with `std::mt19937(shuffle_seed)`, seeks/reads each block, inserts `vocab::EOS` whenever `blk.original_index != prev_original_index + 1 && prev_last_token != vocab::EOS`, and deletes temp/staging files (cleaning up partial `ocean_path` and `.raw.tmp` on any failure).

30. **`bool Parser::save_token_ocean(const std::filesystem::path& target_path, const std::vector<uint32_t>& token_stream) const`** ([parser.cpp:1901-1955](../../../core/util/parser.cpp#L1901-L1955))
    - **Parameters:** `target_path` — output binary file path; `token_stream` — flat `uint32_t` token ID vector.
    - **Returns:** `true` on full write/flush success, `false` if `token_stream` is empty or any stream error occurs.
    - **Control Flow & Guards:** Rejects empty `token_stream`. Creates parent directories if non-empty. Writes `token_stream` in batches of at most `config::chunk_tokens` (`65536`) tokens; on write or `close()` failure, deletes partial `target_path` and returns `false`.

31. **`bool Parser::save_vocabulary(const std::filesystem::path& filepath, const Input& input)`** ([parser.cpp:1957-2041](../../../core/util/parser.cpp#L1957-L2041))
    - **Parameters:** `filepath` — target `AXVK` binary vocabulary path; `input` — vocabulary and optional BPE merge state.
    - **Returns:** `true` on success (including intentional no-op when `main_dictionary` is empty), `false` on I/O failure.
    - **Control Flow & Guards:**
      1. If `input.main_dictionary.empty()`, preserves any existing file at `filepath` and returns `true`.
      2. Writes to `filepath.string() + ".tmp"` (creating parent dirs): 4-byte `"AXVK"` magic, `uint64_t vocab_size`, and `vocab_size` records of `[uint32_t word_len][word bytes][uint32_t id]`.
      3. When `input.byte_pair_enabled == true`, appends 4-byte `"BPE1"` trailer magic, `uint64_t merge_count`, and `merge_count` triples `[uint32_t left_token][uint32_t right_token][uint32_t merged_token]`.
      4. Closes stream, verifies `!out` (removing `.tmp` on error), and atomically renames `.tmp -> filepath` with `copy_file(overwrite_existing) + remove` fallback.

32. **`bool Parser::load_vocabulary(const std::filesystem::path& filepath, Input& input)`** ([parser.cpp:2043-2167](../../../core/util/parser.cpp#L2043-L2167))
    - **Parameters:** `filepath` — source `AXVK` binary path; `input` — destination `Input` state.
    - **Returns:** `true` on valid load (or valid 0-token file), `false` on missing, truncated, or malformed file.
    - **Control Flow & Guards:**
      1. Opens `filepath` in binary mode and validates 4-byte `"AXVK"` magic.
      2. Reads `uint64_t vocab_size`, rejecting `vocab_size > 2000000ULL` or stream errors. If `vocab_size == 0`, preserves initialized `input` and returns `true`.
      3. Reads entries into staged locals (`loaded_main`, `loaded_reverse`) so partial/corrupt files leave `input` untouched; enforces `word_len <= 10485760U` (10 MiB) and checks stream state after each field; tracks `loaded_next_id` starting at `vocab::TEXT_START_ID` and advancing past loaded IDs `<= vocab::TEXT_MAX_ID`.
      4. Probes for optional `"BPE1"` trailer (`trailer_bytes == 0` loads as legacy `AXVK` v1 with `byte_pair_enabled = false`). If present, validates `"BPE1"` header, enforces `merge_count <= 2000000ULL`, reads each `BytePairMerge`, and verifies `merge.merged_token` exists in `loaded_reverse`.
      5. Moves staged dictionaries and merges into `input`, clears `embedding_table`, `decode_ids`, and `decode_vectors`, resets `last_token = UINT32_MAX`, and calls `rebuild_merge_ranks(input)` and `build_embedding_table(input)`.

33. **`void Parser::init_reserved_vocabulary(Input& input)`** ([parser.cpp:2169-2200](../../../core/util/parser.cpp#L2169-L2200))
    - **Parameters:** `input` — vocabulary state to pre-seed.
    - **Returns:** `void`.
    - **Control Flow:** Registers all 66 `kX86Primitives` tokens sequentially starting at `vocab::TEXT_START_ID` (`772`) in both `main_dictionary` and `reverse_main_dictionary`, advances `input.next_text_id` if lower than `next_id`, and registers `"<|endoftext|>"` (`vocab::ENDOFTEXT_TOKEN_ID`), `"<|im_start|>"` (`vocab::IM_START_TOKEN_ID`), and `"<|im_end|>"` (`vocab::IM_END_TOKEN_ID`) at their canonical IDs.

34. **`std::vector<uint32_t> Parser::tokenize_exact_code(const Input& input, const std::string& raw_prompt) const`** ([parser.cpp:2202-2227](../../../core/util/parser.cpp#L2202-L2227))
    - **Parameters:** `input` — vocabulary state; `raw_prompt` — exact case-sensitive source/code string.
    - **Returns:** `std::vector<uint32_t>` greedy longest-match token IDs.
    - **Control Flow & Guards:** Scans from `pos = 0` to `n = raw_prompt.size()`, probing descending candidate lengths from `min<size_t>(32, n - pos)` down to `1` against `input.main_dictionary`; emits ID `1` (`<UNK>`) and advances by `1` byte when no substring matches.

35. **`std::vector<uint32_t> Parser::tokenize_exact_code(const std::string& raw_prompt, const std::unordered_map<std::string, uint32_t>& vocab)`** ([parser.cpp:2229-2282](../../../core/util/parser.cpp#L2229-L2282))
    - **Parameters:** `raw_prompt` — raw text/chat/code string; `vocab` — explicit string-to-token-ID map.
    - **Returns:** `std::vector<uint32_t>` greedy longest-match token IDs with chat-control boundary protection.
    - **Control Flow & Guards:** Uses the same descending `[min(32, n - pos) .. 1]` lookup against `vocab` (defaulting unmatched bytes to `1`), while enforcing structural guards on chat control tokens:
      - `vocab::ENDOFTEXT_TOKEN_ID`: unconditionally skipped (`continue`) so raw text containing `"<|endoftext|>"` falls back to shorter tokens.
      - `vocab::IM_START_TOKEN_ID`: accepted only when `pos == 0 || raw_prompt[pos - 1] == '\n'` AND immediately followed at `pos + 12` by `"system\n"`, `"user\n"`, or `"assistant\n"`.
      - `vocab::IM_END_TOKEN_ID`: accepted only when followed by `'\n'` at `pos + 10` AND either at exact end of string (`pos + 11 == n`) or immediately followed at `pos + 11` by `"<|im_start|>"`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Out-of-Core Host RAM Bounds:**
  - `Parser::embedding` keeps `input.embedded_data` in RAM only when both `tokenized_data.size() <= config::ram_buffer_size` (`4,194,304` tokens) and `total_embed_bytes <= config::mmap_chunk_bytes` (`128 MiB`); otherwise it releases `input.embedded_data` via `clear() + shrink_to_fit()` and streams solely to `embedded_path` via a `config::chunk_tokens * config::token_dim` chunk buffer (`128M` `bfloat16_t`s = `256 MiB` when `chunk_tokens = 65536` and `token_dim = 2048`).
  - `Parser::bulk_tokenize_directory` caps Pass 1 extracted text caching at `max_cached_text_bytes` (`128 MiB`), erases cached entries immediately when consumed in Pass 2, caps per-piece BPE `encode_cache` at `262,144` entries (`131,072` in `encode_byte_tokens`), reads media files with a `64 KiB` stack buffer (`config::io_buffer_bytes`), and streams tokens via `active_ocean_buffer_` flushed every `config::chunk_tokens * 4` (`262,144` `uint32_t`s = `1 MiB`). `StreamSinkGuard` guarantees buffer flush, stream closure, and flag reset on every exit path.
- **Atomic File & Cleanup Guarantees:**
  - `save_vocabulary` writes completely to `.tmp` before renaming over the destination (falling back to `copy_file` + `remove`), removing `.tmp` on stream failure.
  - `load_vocabulary` parses into local maps/vectors before moving into `input`, preventing partial corruption of an active vocabulary on truncated files.
  - `save_token_ocean` and `prepare_training_ocean` delete partial output/temporary `.raw.tmp` files on any read/write failure, while preserving input integrity until staging completes.
- **Deterministic Embeddings & BPE Invariants:**
  - Both `build_embedding_table` and the `embedding()` fallback compute identical deterministic hashes per `(token_id, dimension)` in `[-1/sqrt(token_dim), +1/sqrt(token_dim)]`, guaranteeing identical initialization for a given token ID regardless of order of discovery.
  - `split_pre_tokens` preserves exact lossless round-trip concatenation (`concat(pieces) == text`), and `register_base_bytes` registers all 256 byte values inside `[vocab::TEXT_START_ID, vocab::TEXT_MAX_ID]` (`[772, 151039]`) so BPE inference incurs zero `<UNK>` tokens.
  - `prepare_training_ocean` injects `vocab::EOS` across validation excision seams, document boundaries, and non-adjacent shuffled `OceanBlock` transitions so autoregressive context windows never stitch unrelated text together.
- **Thread Safety:** None of the `Parser` methods are internally synchronized. `Parser` owns mutable streaming members (`active_ocean_stream_`, `active_ocean_buffer_`, `streaming_to_disk_`, `stream_write_failed_`, `last_bulk_files`), and even `const` decoding (`decode_token`, `decode_prediction`) mutates `Input::decode_ids` and `Input::decode_vectors`. Callers must synchronize externally or isolate `Parser`/`Input` instances per thread.

---

## 6. Cross-References

- **Source File:** [`core/util/parser.cpp`](../../../core/util/parser.cpp)
- **Paired Header & Doc:** [`core/include/parser.hpp`](../../../core/include/parser.hpp) | [parser_documentation.md](../include/parser_documentation.md)
- **Included Headers & Existing Docs:**
  - [`core/include/config.hpp`](../../../core/include/config.hpp) | [config_documentation.md](../include/config_documentation.md)
  - [`core/include/shared_params.h`](../../../core/include/shared_params.h) | [shared_params_documentation.md](../include/shared_params_documentation.md)
  - [`core/include/Identifier.hpp`](../../../core/include/Identifier.hpp) | [Identifier_documentation.md](../include/Identifier_documentation.md)
  - [`core/include/decompressor/decompress_document.hpp`](../../../core/include/decompressor/decompress_document.hpp) | [decompress_document_documentation.md](../include/decompressor/decompress_document_documentation.md)
  - [`core/include/decompressor/decompress_image.hpp`](../../../core/include/decompressor/decompress_image.hpp) | [decompress_image_documentation.md](../include/decompressor/decompress_image_documentation.md)
  - [`core/include/decompressor/decompress_video.hpp`](../../../core/include/decompressor/decompress_video.hpp) | [decompress_video_documentation.md](../include/decompressor/decompress_video_documentation.md)
  - [`core/include/decompressor/decompress_audio.hpp`](../../../core/include/decompressor/decompress_audio.hpp) | [decompress_audio_documentation.md](../include/decompressor/decompress_audio_documentation.md)
- **Consumers on Disk:**
  - [`core/src/ai.cpp`](../../../core/src/ai.cpp)
  - [`core/src/axiom_c_api.cpp`](../../../core/src/axiom_c_api.cpp)
  - [`core/src/interface.cpp`](../../../core/src/interface.cpp)
  - [`core/src/main.cpp`](../../../core/src/main.cpp)
  - [`core/util/compressor/compress_audio.cpp`](../../../core/util/compressor/compress_audio.cpp)
  - [`core/util/compressor/compress_image.cpp`](../../../core/util/compressor/compress_image.cpp)
  - [`core/test/test_ai.cpp`](../../../core/test/test_ai.cpp)
  - [`core/test/test_decompressor.cpp`](../../../core/test/test_decompressor.cpp)
  - [`core/test/test_embeddings.cpp`](../../../core/test/test_embeddings.cpp)
  - [`core/test/test_header.hpp`](../../../core/test/test_header.hpp)
  - [`core/test/test_inference.cpp`](../../../core/test/test_inference.cpp)
  - [`core/test/test_optimizer.cpp`](../../../core/test/test_optimizer.cpp)
  - [`core/test/test_tokenization.cpp`](../../../core/test/test_tokenization.cpp)
- **Related Architecture Chapters:**
  - [System Architecture & Pipeline](../../02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)
  - [Weight Persistence Specification](../../06_WEIGHT_PERSISTENCE_SPECIFICATION.md)
  - [Multimodal Tokenizer & Inference](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
  - [Training Data & Stream Pipeline](../../training_structure.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
