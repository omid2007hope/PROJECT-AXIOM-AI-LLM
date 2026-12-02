<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/axiom_c_api.cpp` — Exported `extern "C"` DLL ABI & Ingestion/Inference Facade

- **Source File:** `core/src/axiom_c_api.cpp` ([View Source](../../../core/src/axiom_c_api.cpp))
- **Line Count:** `340` lines
- **Language / Standard:** C++23 (`-std=c++23`, compiled exclusively into `build/axiom_core.dll` / `../build/axiom_core.dll` via `DLL_SRCS` in [Makefile](../../../core/Makefile))
- **Subsystem:** Foreign-Function C ABI (`axiom_core.dll`), Session Lifecycle, Document/Audio Extraction & Text Generation
- **Paired Header:** None (all exported functions are declared and exported directly inside `extern "C"` with `__declspec(dllexport)`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The Windows DLL C-ABI facade (`axiom_core.dll`) exposing Project Axiom's multimodal file extraction (`axiom_required_size`, `axiom_extract_document`) and dual-mode neural inference (`axiom_create_engine`, `axiom_destroy_engine`, `axiom_load_engine`, `axiom_generate_engine`, plus legacy singleton entry points `axiom_load_model`, `axiom_generate_text`, `axiom_free_model`).
- **What it does:** Wraps C++23 classes (`AI`, `Parser`, `Input`, `Elements`, `Identifier`, `DecompressDocument`, `DecompressAudio`) behind plain C-compatible types (`const char*`, `char*`, `void*`, `int`, `float`, `bool`) and enforces UTF-8-safe output truncation, binary checkpoint format auto-detection, vocabulary checksum binding, and mutex-serialized inference.
- **How it works:** Probing the first `8` bytes of `model_path` determines whether a checkpoint is a trained dense/transformer file (`"AXIOM_V1"` or `"AXIOM_V2"`) or a native memory-mapped inference model (`load_axiom_model_mmap`), routing loading and `generate()` calls accordingly inside an opaque `EngineSession` struct. For document/audio extraction, it dispatches through `Identifier::identify()` to `DecompressDocument::extract_text()` or `DecompressAudio::decode_audio()`, returning formatted forensic metadata for audio files.
- **Why it exists:** Enables external runtimes (such as Python `ctypes`/FFI clients or external Windows hosts) to invoke Project Axiom's C++23/CUDA inference and ingestion stack without C++ name mangling, STL ABI coupling, or direct CUDA linkage. Note that [Makefile](../../../core/Makefile) explicitly filters `src/axiom_c_api.cpp` out of `CORE_SRCS` so it is omitted from `app.exe` and `test.exe` and compiled only into `axiom_core.dll`.

---

## 2. Dependencies & Includes

### Project Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | Provides `class AI`, `SamplingConfig`, `Elements`, `config::*` (`context_window_size`, `token_dim`, `weight_min`, `weight_max`, `default_top_k`, `default_top_p`) | [axiom_c_api.cpp#L14](../../../core/src/axiom_c_api.cpp#L14) |
| `"../include/Identifier.hpp"` | Provides `Identifier::identify()`, `is_document()`, `is_audio()`, `format_to_string()`, and `IdentifiedFile` | [axiom_c_api.cpp#L15](../../../core/src/axiom_c_api.cpp#L15) |
| `"../include/parser.hpp"` | Provides `Parser`, `Input`, and `compute_vocabulary_checksum()` | [axiom_c_api.cpp#L16](../../../core/src/axiom_c_api.cpp#L16) |
| `"../include/decompressor/decompress_document.hpp"` | Provides `DecompressDocument::extract_text()` | [axiom_c_api.cpp#L17](../../../core/src/axiom_c_api.cpp#L17) |
| `"../include/decompressor/decompress_audio.hpp"` | Provides `DecompressAudio::decode_audio()` and `DecodedAudio` | [axiom_c_api.cpp#L18](../../../core/src/axiom_c_api.cpp#L18) |

### System & C++ Standard Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<algorithm>` | Standard algorithms header | [axiom_c_api.cpp#L19](../../../core/src/axiom_c_api.cpp#L19) |
| `<cstring>` | `std::strlen`, `std::memcmp`, `std::memcpy` | [axiom_c_api.cpp#L20](../../../core/src/axiom_c_api.cpp#L20) |
| `<fstream>` | `std::ifstream` used for `8`-byte checkpoint header probing | [axiom_c_api.cpp#L21](../../../core/src/axiom_c_api.cpp#L21) |
| `<limits>` | `std::numeric_limits<int>::max()` overflow guard in `axiom_required_size` | [axiom_c_api.cpp#L22](../../../core/src/axiom_c_api.cpp#L22) |
| `<memory>` | `std::unique_ptr`, `std::make_unique` for `AI` and `default_session` | [axiom_c_api.cpp#L23](../../../core/src/axiom_c_api.cpp#L23) |
| `<mutex>` | `std::mutex`, `std::lock_guard` for session and singleton thread safety | [axiom_c_api.cpp#L24](../../../core/src/axiom_c_api.cpp#L24) |
| `<sstream>` | `std::ostringstream` for audio forensic report formatting | [axiom_c_api.cpp#L25](../../../core/src/axiom_c_api.cpp#L25) |
| `<string>` | `std::string` buffers for extracted content and generated text | [axiom_c_api.cpp#L26](../../../core/src/axiom_c_api.cpp#L26) |

### Compiler / ABI Specifiers

- `__declspec(dllexport)` inside `extern "C"` ([axiom_c_api.cpp#L225-L340](../../../core/src/axiom_c_api.cpp#L225-L340)) — exports unmangled Windows DLL symbols for `axiom_core.dll`.

---

## 3. Constants, Macros, Types & Data Structures

### Anonymous Namespace State ([axiom_c_api.cpp#L28-L40](../../../core/src/axiom_c_api.cpp#L28-L40))

#### `struct EngineSession` ([axiom_c_api.cpp#L30-L37](../../../core/src/axiom_c_api.cpp#L30-L37))

Opaque session container created by `axiom_create_engine()` and wrapped inside `default_session` for legacy singleton calls.

| Field | Type | Default Initializer | Description |
| :--- | :--- | :--- | :--- |
| `model` | `std::unique_ptr<AI>` | `nullptr` | Owned `AI` instance backing this session |
| `parser` | `Parser` | `{true, "database/embedded_data.bin", {}}` | Tokenizer instance initialized with developer flag `true`, embedded sink path `"database/embedded_data.bin"`, and empty asset directories `{}` |
| `vocabulary_state` | `Input` | `{}` | Loaded vocabulary state (`main_dictionary`, `reverse_main_dictionary`, BPE merge tables) for trained checkpoints |
| `weight_elements` | `Elements` | `{}` | Legacy weight/bias element counts passed to `AI` constructor during trained checkpoint creation |
| `trained_checkpoint` | `bool` | `false` | `true` when loaded from `"AXIOM_V1"`/`"AXIOM_V2"` checkpoint; `false` when using `load_axiom_model_mmap()` |
| `session_mutex` | `std::mutex` | default-constructed | Per-session mutex serializing checkpoint loading and text generation |

#### File-Scope Globals ([axiom_c_api.cpp#L39-L40](../../../core/src/axiom_c_api.cpp#L39-L40))

| Symbol | Type | Purpose |
| :--- | :--- | :--- |
| `engine_mutex` | `std::mutex` | Guards initialization, access, and destruction of `default_session` |
| `default_session` | `std::unique_ptr<EngineSession>` | Lazily allocated singleton session for `axiom_load_model`, `axiom_generate_text`, and `axiom_free_model` |

#### Checkpoint Magic Constants Observed ([axiom_c_api.cpp#L113-L116](../../../core/src/axiom_c_api.cpp#L113-L116))

- `header_bytes[8]` is compared against `"AXIOM_V1"` (`8` bytes) and `"AXIOM_V2"` (`8` bytes) via `std::memcmp` to classify trained checkpoints vs. native mmap models.

---

## 4. Functions, Methods & Kernels Reference

### Internal Helpers (Anonymous Namespace)

#### `size_t clamp_utf8_boundary(const std::string& text, size_t max_bytes)` ([axiom_c_api.cpp#L42-L65](../../../core/src/axiom_c_api.cpp#L42-L65))
- **Parameters:**
  - `text` (`const std::string&`) — source UTF-8 byte sequence.
  - `max_bytes` (`size_t`) — maximum writable byte budget (excluding the trailing `'\0'`).
- **Return Value:** `size_t` — largest byte count `<= max_bytes` that ends on a complete UTF-8 codepoint boundary.
- **Control Flow & Edge Cases:**
  1. If `text.size() <= max_bytes`, returns `text.size()`.
  2. Sets `cut = max_bytes` and decrements `cut` while `cut > 0` and `(static_cast<unsigned char>(text[cut]) & 0xC0u) == 0x80u` (backing off UTF-8 continuation bytes `10xxxxxx`).
  3. If `cut < max_bytes`, inspects lead byte `lead = static_cast<unsigned char>(text[cut])` to determine `sequence_length` (`2` for `0xE0u == 0xC0u`, `3` for `0xF0u == 0xE0u`, `4` for `0xF8u == 0xF0u`, otherwise `1`). If `cut + sequence_length <= max_bytes`, advances `cut += sequence_length` so a complete character starting at `cut` is retained; otherwise drops the partial trailing multi-byte sequence.
  4. Returns `cut`.

#### `int extract_document_content(const char* filepath, std::string& output)` ([axiom_c_api.cpp#L67-L105](../../../core/src/axiom_c_api.cpp#L67-L105))
- **Parameters:**
  - `filepath` (`const char*`) — null-terminated path to target file.
  - `output` (`std::string&`) — destination string receiving extracted text or audio forensic summary.
- **Return Value:** `int` — `0` on valid document/audio identification; `-1` if `filepath == nullptr`; `-2` if file is invalid or not a document/audio modality.
- **Control Flow & Edge Cases:**
  1. Returns `-1` immediately if `!filepath`.
  2. Calls `IdentifiedFile info = Identifier::identify(filepath)`. Returns `-2` if `!info.is_valid` or `(!Identifier::is_document(info.format) && !Identifier::is_audio(info.format))`.
  3. If `Identifier::is_document(info.format)`, assigns `output = DecompressDocument::extract_text(filepath)`.
  4. Else if `Identifier::is_audio(info.format)`, calls `DecodedAudio audio = DecompressAudio::decode_audio(filepath)`. If `audio.is_valid`:
     - Uses `audio.duration_seconds`, or if `duration_seconds <= 0.0 && !audio.compressed_bitstream`, computes duration from `pcm_bytes.size() / (sample_rate * sample_bytes)` where `sample_bytes = (bits_per_sample > 0 ? bits_per_sample / 8 : 2) * (channels > 0 ? channels : 1)` (guarded by `audio.sample_rate > 0 && sample_bytes > 0`).
     - Formats `"[AXIOM AUDIO FORENSICS] Format: <fmt> | Sample Rate: <rate> Hz | Channels: <ch> | Bit Depth: <bits>-bit | <Bitstream|PCM> Payload: <bytes> bytes | Duration: <dur>s"` into `output`.
     - Note: if `!audio.is_valid`, `output` is untouched and `0` is still returned.

#### `bool load_session_checkpoint(EngineSession& session, const char* model_path, const char* vocab_path)` ([axiom_c_api.cpp#L107-L161](../../../core/src/axiom_c_api.cpp#L107-L161))
- **Parameters:**
  - `session` (`EngineSession&`) — target session state.
  - `model_path` (`const char*`) — optional checkpoint or mmap model path.
  - `vocab_path` (`const char*`) — optional vocabulary file path.
- **Return Value:** `bool` — `true` if model (and requested vocabulary) loaded cleanly; `false` on I/O, header-probe, vocabulary, checksum, or weight-loading failure.
- **Control Flow & Edge Cases:**
  1. Acquires `std::lock_guard<std::mutex> lock(session.session_mutex)`.
  2. If `model_path && std::strlen(model_path) > 0`, opens `std::ifstream probe(model_path, std::ios::binary)` and reads `8` bytes into `header_bytes`. If reading `8` bytes fails, returns `false`. Sets `is_trained_format = true` if `header_bytes` matches `"AXIOM_V1"` or `"AXIOM_V2"`.
  3. **Trained Checkpoint Branch (`is_trained_format == true`):**
     - Computes `input_dimension = config::context_window_size * config::token_dim` and `output_dimension = config::token_dim`.
     - Resets `session.weight_elements = Elements {}` and constructs `session.model = std::make_unique<AI>(input_dimension, output_dimension, config::weight_min, config::weight_max, session.weight_elements, false, false)`.
     - Resets `session.vocabulary_state = Input {}`.
     - If `vocab_path && std::strlen(vocab_path) > 0`, loads vocabulary via `session.parser.load_vocabulary(vocab_path, session.vocabulary_state)` (returns `false` on error).
     - Computes `expected_checksum = compute_vocabulary_checksum(session.vocabulary_state)` and calls `session.model->load_weights(model_path, expected_checksum)` (returns `false` on error).
     - Marks `session.trained_checkpoint = true` and returns `true`.
  4. **Native Stacked Mmap / Standalone Branch (`is_trained_format == false`):**
     - If `!session.model || session.trained_checkpoint`, constructs default `session.model = std::make_unique<AI>()`.
     - Sets `session.trained_checkpoint = false`.
     - If `vocab_path && std::strlen(vocab_path) > 0`, calls `session.model->load_vocabulary(vocab_path)` (returns `false` on error).
     - If `model_path && std::strlen(model_path) > 0`, returns `session.model->load_axiom_model_mmap(model_path)`.
     - Otherwise returns `true`.

#### `int generate_session_text(EngineSession& session, const char* prompt, char* out_buffer, int max_buffer_len, int max_new_tokens, float temperature)` ([axiom_c_api.cpp#L163-L221](../../../core/src/axiom_c_api.cpp#L163-L221))
- **Parameters:**
  - `session` (`EngineSession&`) — session holding loaded model and vocabulary.
  - `prompt` (`const char*`) — null-terminated prompt string.
  - `out_buffer` (`char*`) — caller-owned destination buffer.
  - `max_buffer_len` (`int`) — byte capacity of `out_buffer` including trailing `'\0'`.
  - `max_new_tokens` (`int`) — maximum tokens to generate.
  - `temperature` (`float`) — sampling temperature forwarded to `AI::generate`.
- **Return Value:** `int` — number of UTF-8 bytes copied into `out_buffer` (excluding `'\0'`), or `0` on invalid input, missing model, or generation failure.
- **Control Flow & Edge Cases:**
  1. Returns `0` immediately if `!prompt || !out_buffer || max_buffer_len <= 0`.
  2. If `max_new_tokens <= 0`, writes `out_buffer[0] = '\0'` and returns `0`.
  3. Acquires `session.session_mutex`. If `!session.model`, writes `out_buffer[0] = '\0'` and returns `0`.
  4. If `session.trained_checkpoint`, builds `SamplingConfig sampling {temperature, config::default_top_k, config::default_top_p, 0ULL}` and calls `session.model->generate(prompt, session.parser, session.vocabulary_state, static_cast<size_t>(max_new_tokens), sampling, callback)`. When `!session.vocabulary_state.byte_pair_enabled`, inserts `' '` between successive token pieces; otherwise concatenates pieces directly.
  5. Otherwise calls `session.model->generate(prompt, static_cast<size_t>(max_new_tokens), temperature, config::default_top_k, config::default_top_p, callback)`, appending `token_text` directly.
  6. If generation returns `false`, writes `out_buffer[0] = '\0'` and returns `0`.
  7. Clamps `result` at a valid UTF-8 boundary within `max_buffer_len - 1` via `clamp_utf8_boundary`, copies bytes with `std::memcpy`, writes `out_buffer[copy_bytes] = '\0'`, and returns `static_cast<int>(copy_bytes)`.

---

### Exported `extern "C"` DLL Functions ([axiom_c_api.cpp#L225-L340](../../../core/src/axiom_c_api.cpp#L225-L340))

#### `__declspec(dllexport) int axiom_required_size(const char* filepath)` ([axiom_c_api.cpp#L227-L237](../../../core/src/axiom_c_api.cpp#L227-L237))
- **Parameters:** `filepath` (`const char*`) — path to document or audio file.
- **Return Value:** `int` — byte count of extracted UTF-8 content (excluding `'\0'`), clamped to `std::numeric_limits<int>::max() - 1`; `-1` on null `filepath`; `-2` on unrecognized/unsupported file.
- **Control Flow:** Calls `extract_document_content(filepath, extracted)` and returns `status` if `< 0`, otherwise saturates `extracted.size()` to `INT_MAX - 1`.

#### `__declspec(dllexport) int axiom_extract_document(const char* filepath, char* out_buffer, int out_buffer_capacity)` ([axiom_c_api.cpp#L239-L269](../../../core/src/axiom_c_api.cpp#L239-L269))
- **Parameters:**
  - `filepath` (`const char*`) — source file path.
  - `out_buffer` (`char*`) — output buffer (or `nullptr` with `out_buffer_capacity == 0` for size probing).
  - `out_buffer_capacity` (`int`) — capacity of `out_buffer` in bytes.
- **Return Value:** `int` — required byte length in probe mode; written byte count (excluding `'\0'`) in extraction mode; `-1` if `filepath == nullptr` or `(!out_buffer || out_buffer_capacity <= 1)` (outside probe mode); `-2` if `Identifier` rejects the file.
- **Control Flow:**
  1. Returns `-1` if `!filepath`.
  2. If `!out_buffer && out_buffer_capacity == 0`, returns `axiom_required_size(filepath)`.
  3. Returns `-1` if `!out_buffer || out_buffer_capacity <= 1`.
  4. Calls `extract_document_content(filepath, extracted)`; propagates negative errors.
  5. If `extracted.empty()`, writes `out_buffer[0] = '\0'` and returns `0`.
  6. Clamps `extracted` via `clamp_utf8_boundary(..., out_buffer_capacity - 1)`, copies bytes, appends `'\0'`, and returns `static_cast<int>(copy_bytes)`.

#### `__declspec(dllexport) void* axiom_create_engine()` ([axiom_c_api.cpp#L271-L273](../../../core/src/axiom_c_api.cpp#L271-L273))
- **Parameters:** None.
- **Return Value:** `void*` — newly heap-allocated `EngineSession*` opaque handle.

#### `__declspec(dllexport) void axiom_destroy_engine(void* engine_handle)` ([axiom_c_api.cpp#L275-L277](../../../core/src/axiom_c_api.cpp#L275-L277))
- **Parameters:** `engine_handle` (`void*`) — handle previously returned by `axiom_create_engine()` (may be `nullptr`).
- **Return Value:** `void`.
- **Control Flow:** Executes `delete static_cast<EngineSession*>(engine_handle)`.

#### `__declspec(dllexport) bool axiom_load_engine(void* engine_handle, const char* model_path, const char* vocab_path)` ([axiom_c_api.cpp#L279-L288](../../../core/src/axiom_c_api.cpp#L279-L288))
- **Parameters:** `engine_handle` (`void*`), `model_path` (`const char*`), `vocab_path` (`const char*`).
- **Return Value:** `bool` — `false` if `engine_handle == nullptr`; otherwise result of `load_session_checkpoint`.

#### `__declspec(dllexport) int axiom_generate_engine(void* engine_handle, const char* prompt, char* out_buffer, int max_buffer_len, int max_new_tokens, float temperature)` ([axiom_c_api.cpp#L290-L307](../../../core/src/axiom_c_api.cpp#L290-L307))
- **Parameters:** `engine_handle` (`void*`), `prompt` (`const char*`), `out_buffer` (`char*`), `max_buffer_len` (`int`), `max_new_tokens` (`int`), `temperature` (`float`).
- **Return Value:** `int` — bytes written (excluding `'\0'`), or `0` if `engine_handle == nullptr` or generation fails/inputs are invalid. (Note: when `engine_handle == nullptr`, `out_buffer` is not modified.)

#### `__declspec(dllexport) bool axiom_load_model(const char* model_path, const char* vocab_path)` ([axiom_c_api.cpp#L309-L315](../../../core/src/axiom_c_api.cpp#L309-L315))
- **Parameters:** `model_path` (`const char*`), `vocab_path` (`const char*`).
- **Return Value:** `bool` — result of `load_session_checkpoint(*default_session, model_path, vocab_path)`.
- **Control Flow:** Locks `engine_mutex`, lazily allocates `default_session` with `std::make_unique<EngineSession>()` if null, and loads checkpoint/vocabulary.

#### `__declspec(dllexport) int axiom_generate_text(const char* prompt, char* out_buffer, int max_buffer_len, int max_new_tokens, float temperature)` ([axiom_c_api.cpp#L317-L333](../../../core/src/axiom_c_api.cpp#L317-L333))
- **Parameters:** `prompt` (`const char*`), `out_buffer` (`char*`), `max_buffer_len` (`int`), `max_new_tokens` (`int`), `temperature` (`float`).
- **Return Value:** `int` — bytes written (excluding `'\0'`), or `0` if `default_session` is uninitialized or generation fails.
- **Control Flow:** Locks `engine_mutex`; if `!default_session`, null-terminates `out_buffer[0] = '\0'` when `out_buffer && max_buffer_len > 0` and returns `0`; otherwise calls `generate_session_text(*default_session, ...)`.

#### `__declspec(dllexport) void axiom_free_model()` ([axiom_c_api.cpp#L335-L338](../../../core/src/axiom_c_api.cpp#L335-L338))
- **Parameters:** None.
- **Return Value:** `void`.
- **Control Flow:** Locks `engine_mutex` and calls `default_session.reset()`, freeing `AI` and associated host/GPU resources.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Session Ownership:**
  - Multi-instance API (`axiom_create_engine` / `axiom_destroy_engine`) transfers raw `EngineSession*` ownership to the caller; destroying the handle frees `EngineSession::model` (`std::unique_ptr<AI>`) and triggers `AI::~AI()`.
  - Legacy singleton API (`axiom_load_model` / `axiom_free_model`) owns `default_session` via `std::unique_ptr<EngineSession>` in process-global storage.
- **Buffer Contracts:**
  - Callers own `out_buffer` and pass `max_buffer_len` / `out_buffer_capacity` in bytes. All successful or empty writes guarantee NUL termination (`'\0'`) when `out_buffer` and capacity checks pass, and `clamp_utf8_boundary()` prevents splitting multi-byte UTF-8 sequences at buffer boundaries.
  - Note: `axiom_extract_document` performs full file extraction twice if a caller probes size with `axiom_extract_document(path, nullptr, 0)` (or `axiom_required_size`) before calling `axiom_extract_document(path, buf, cap)`.
- **Thread Safety:**
  - `EngineSession::session_mutex` serializes `load_session_checkpoint()` and `generate_session_text()` on the same session handle. Callers using explicit `void*` handles must ensure `axiom_destroy_engine()` is not invoked concurrently with `axiom_load_engine()` or `axiom_generate_engine()` on that same handle.
  - `engine_mutex` protects `default_session` across `axiom_load_model()`, `axiom_generate_text()`, and `axiom_free_model()`, serializing all operations on the singleton session.
  - `axiom_required_size()` and `axiom_extract_document()` operate purely on stack-local `std::string` and `IdentifiedFile` / `DecodedAudio` objects without mutating shared globals.
- **Checkpoint Format Invariant:**
  - Trained checkpoints (`"AXIOM_V1"` / `"AXIOM_V2"`) require `AI` constructed with `(context_window_size * token_dim, token_dim, weight_min, weight_max, weight_elements, false, false)` and verify `compute_vocabulary_checksum(session.vocabulary_state)` against the checkpoint header via `AI::load_weights()`.
  - Unmatched headers fall through to `AI::load_axiom_model_mmap()` using a default-constructed `AI()`.

---

## 6. Cross-References

- **Source File:** [axiom_c_api.cpp](../../../core/src/axiom_c_api.cpp)
- **Build Target:** [Makefile](../../../core/Makefile) (`DLL_SRCS` -> `build/axiom_core.dll`)
- **Related Header Documentation:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [Identifier.hpp](../../../core/include/Identifier.hpp) — [Identifier_documentation.md](../include/Identifier_documentation.md)
  - [parser.hpp](../../../core/include/parser.hpp) — [parser_documentation.md](../include/parser_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
  - [decompress_document.hpp](../../../core/include/decompressor/decompress_document.hpp) — [decompress_document_documentation.md](../include/decompressor/decompress_document_documentation.md)
  - [decompress_audio.hpp](../../../core/include/decompressor/decompress_audio.hpp) — [decompress_audio_documentation.md](../include/decompressor/decompress_audio_documentation.md)
- **Architecture Guides:**
  - [06_WEIGHT_PERSISTENCE_SPECIFICATION.md](../../06_WEIGHT_PERSISTENCE_SPECIFICATION.md)
  - [07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
  - [08_CLI_MANUAL_AND_OPERATIONS.md](../../08_CLI_MANUAL_AND_OPERATIONS.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
