<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `compress_audio.cpp` — Acoustic Token & PCM-to-WAV Codec Implementation

- **Source File:** `core/util/compressor/compress_audio.cpp` ([View Source](../../../../core/util/compressor/compress_audio.cpp))
- **Line Count:** `109` lines
- **Language / Standard:** C++23 (`g++ -std=c++23 -Iinclude` per [Makefile](../../../../core/Makefile))
- **Subsystem:** Multimodal Output Codecs — Acoustic Compressor (`CompressAudio`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++ implementation translation unit for the stateless `CompressAudio` utility class declared in [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp).
- **What it does:** Implements bidirectional translation between discrete acoustic vocabulary token IDs (`[vocab::ACOUSTIC_START_ID..vocab::ACOUSTIC_END_ID]`) and raw `uint8_t` linear PCM sample bytes (`[0..255]`), and serializes raw PCM byte buffers or acoustic token sequences into standards-compliant RIFF/WAVE (`.wav`) audio files on disk.
- **How it works:** Maps each raw PCM byte `b` bijectively to `vocab::ACOUSTIC_START_ID + static_cast<uint32_t>(b)` (`516 + b`) and inversely subtracts `vocab::ACOUSTIC_START_ID` while clamping out-of-range tokens to `0`. For WAV serialization, validates geometry and non-empty payloads, ensures parent directories exist, opens a binary `std::ofstream`, and emits a 44-byte uncompressed PCM (`audio_format = 1`) RIFF/WAVE header (`"RIFF"` descriptor, `"fmt "` subchunk, `"data"` subchunk header) followed by the raw PCM payload.
- **Why it exists:** Provides zero-dependency, bit-accurate host audio reconstruction from Axiom's discrete acoustic vocabulary slots (`516..771` in [config.hpp](../../../../core/include/config.hpp)) back to playable `.wav` containers, verified via round-trip tests in [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp).

---

## 2. Dependencies & Includes

### Project Headers

| Include | Line | Purpose |
| :--- | :--- | :--- |
| `"../../include/compressor/compress_audio.hpp"` | `14` | Class declaration for `CompressAudio`; transitively brings in `<cstdint>`, `<filesystem>`, and `<vector>`. |
| `"../../include/parser.hpp"` | `20` | Transitively includes [config.hpp](../../../../core/include/config.hpp), bringing `vocab::ACOUSTIC_START_ID` and `vocab::ACOUSTIC_END_ID` into scope. |

### Standard Library & Third-Party Headers

| Header | Line | Purpose in File |
| :--- | :--- | :--- |
| `<cstring>` | `16` | Included; no `<cstring>` functions are directly invoked in this translation unit. |
| `<fstream>` | `17` | Provides `std::ofstream` and `std::ios::binary` for binary WAV output. |
| `<iostream>` | `18` | Included; no stream logging (`std::cout`/`std::cerr`) is performed in this file. |

- **Third-Party Headers / Macros:** None. No CUDA headers, CUTLASS/MuPDF dependencies, or local preprocessor macros are defined or used in `compress_audio.cpp`.

---

## 3. Constants, Macros, Types & Data Structures

This translation unit defines no local macros, enums, structs, templates, or `static_assert` declarations. It implements member functions of `CompressAudio` (declared in [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp)) and consumes the following external `constexpr` vocabulary constants from `namespace vocab` (defined in [config.hpp](../../../../core/include/config.hpp), included via [parser.hpp](../../../../core/include/parser.hpp)):

| Symbol | Source | Value | Role in `compress_audio.cpp` |
| :--- | :--- | :--- | :--- |
| `vocab::ACOUSTIC_START_ID` | `config.hpp` | `516` | Base vocabulary offset for byte value `0x00`; subtracted in `tokens_to_pcm` and added in `pcm_to_tokens`. |
| `vocab::ACOUSTIC_END_ID` | `config.hpp` | `771` | Inclusive upper bound for valid acoustic byte tokens (`0xFF` maps to `771`). |

### RIFF/WAVE Header Constants (Inline in `CompressAudio::pcm_to_wav`, lines `68–95`)

| Field / Literal | Value / Formula | Width | Role |
| :--- | :--- | :--- | :--- |
| Chunk ID | `"RIFF"` | `4` bytes | RIFF container magic header. |
| `riff_chunk_size` | `36 + pcm_data_size` | `uint32_t` (`4` bytes) | Total file size minus 8 bytes (`4` for `"WAVE"` + `24` for `"fmt "` chunk + `8` for `"data"` chunk header + `pcm_data_size`). |
| Format | `"WAVE"` | `4` bytes | RIFF form type identifier. |
| Subchunk 1 ID | `"fmt "` | `4` bytes | Audio format subchunk identifier. |
| `fmt_subchunk_size` | `16` | `uint32_t` (`4` bytes) | Standard PCM `"fmt "` payload length. |
| `audio_format` | `1` | `uint16_t` (`2` bytes) | Linear, uncompressed PCM format tag (`1`). |
| `bytes_per_sec` | `samples_per_sec * num_channels * (bits_per_sample / 8)` | `uint32_t` (`4` bytes) | Average byte rate (`sample_rate * block_align`). |
| `block_align` | `static_cast<uint16_t>(num_channels * (bits_per_sample / 8))` | `uint16_t` (`2` bytes) | Bytes per multi-channel sample frame. |
| Subchunk 2 ID | `"data"` | `4` bytes | PCM sample data subchunk identifier. |

---

## 4. Functions, Methods & Kernels Reference

All four functions are `public` `static` member definitions of `CompressAudio`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `CompressAudio::tokens_to_pcm`

- **Signature (line `22`):**
  ```cpp
  std::vector<uint8_t> CompressAudio::tokens_to_pcm(const std::vector<uint32_t>& tokens)
  ```
- **Parameters:**
  - `tokens`: Input sequence of discrete token IDs (`const std::vector<uint32_t>&`).
- **Return Value:** `std::vector<uint8_t>` — decoded byte buffer with exact size `tokens.size()`.
- **Control Flow & Edge-Case Guards (lines `23–34`):**
  1. Allocates `std::vector<uint8_t> pcm_bytes` and calls `pcm_bytes.reserve(tokens.size())` to avoid reallocations.
  2. Iterates over each `uint32_t tok_id` in `tokens`.
  3. **Bounds guard:** Checks `tok_id >= vocab::ACOUSTIC_START_ID && tok_id <= vocab::ACOUSTIC_END_ID`. In-range tokens emit `static_cast<uint8_t>(tok_id - vocab::ACOUSTIC_START_ID)`.
  4. Any out-of-range token (such as special tokens `PAD`/`EOS` or text/visual tokens) emits `0` rather than underflowing or truncating arbitrary token IDs.

### `CompressAudio::pcm_to_tokens`

- **Signature (line `37`):**
  ```cpp
  std::vector<uint32_t> CompressAudio::pcm_to_tokens(const std::vector<uint8_t>& pcm_bytes)
  ```
- **Parameters:**
  - `pcm_bytes`: Raw PCM sample byte buffer (`[0..255]`).
- **Return Value:** `std::vector<uint32_t>` — discrete acoustic token sequence of size `pcm_bytes.size()`.
- **Control Flow (lines `38–45`):**
  1. Allocates `std::vector<uint32_t> tokens` and calls `tokens.reserve(pcm_bytes.size())`.
  2. For each `uint8_t b` in `pcm_bytes`, pushes `vocab::ACOUSTIC_START_ID + static_cast<uint32_t>(b)` (`[516..771]`).
  3. Returns `tokens`.

### `CompressAudio::pcm_to_wav`

- **Signature (lines `48–52`):**
  ```cpp
  bool CompressAudio::pcm_to_wav(const std::vector<uint8_t>& pcm_bytes,
                                 int sample_rate,
                                 int channels,
                                 int bits_per_sample,
                                 const std::filesystem::path& file_path)
  ```
- **Parameters:**
  - `pcm_bytes`: Raw linear PCM sample bytes to embed in the `"data"` subchunk.
  - `sample_rate`: Sampling frequency in Hz (must be `> 0`).
  - `channels`: Channel count (must be `> 0`).
  - `bits_per_sample`: Sample bit width (must be `> 0`).
  - `file_path`: Destination path for the output `.wav` file.
- **Return Value:** `bool` — `true` if `out.good()` after writing the full RIFF/WAVE header and payload; `false` on parameter guard failure or stream open/write error.
- **Control Flow & Edge-Case Guards (lines `53–98`):**
  1. **Input validation guard (lines `53–55`):** Returns `false` immediately if `sample_rate <= 0 || channels <= 0 || bits_per_sample <= 0 || pcm_bytes.empty()`.
  2. **Directory creation (lines `57–60`):** When `!file_path.parent_path().empty()`, invokes `std::filesystem::create_directories(file_path.parent_path(), error_code)` using the non-throwing `std::error_code` overload.
  3. **Binary file open (lines `62–65`):** Opens `std::ofstream out(file_path, std::ios::binary)` and returns `false` if `!out`.
  4. **Header computation & writes (lines `67–96`):**
     - Computes `pcm_data_size = static_cast<uint32_t>(pcm_bytes.size())` and `riff_chunk_size = 36 + pcm_data_size`.
     - Writes the 12-byte RIFF descriptor (`"RIFF"`, `riff_chunk_size`, `"WAVE"`).
     - Writes the 24-byte `"fmt "` subchunk (`"fmt "`, `fmt_subchunk_size = 16`, `audio_format = 1`, `num_channels`, `samples_per_sec`, `bytes_per_sec`, `block_align`, `bits_per_samp`).
     - Writes the 8-byte `"data"` subchunk header (`"data"`, `pcm_data_size`) followed by `pcm_bytes.data()` (`pcm_data_size` bytes).
  5. Returns `out.good()` (line `98`).

### `CompressAudio::tokens_to_wav`

- **Signature (lines `101–105`):**
  ```cpp
  bool CompressAudio::tokens_to_wav(const std::vector<uint32_t>& tokens,
                                    int sample_rate,
                                    int channels,
                                    int bits_per_sample,
                                    const std::filesystem::path& file_path)
  ```
- **Parameters:**
  - `tokens`: Sequence of discrete acoustic token IDs.
  - `sample_rate`, `channels`, `bits_per_sample`, `file_path`: Forwarded unchanged to `pcm_to_wav`.
- **Return Value:** `bool` — return value of `pcm_to_wav(pcm_bytes, sample_rate, channels, bits_per_sample, file_path)`.
- **Control Flow (lines `106–107`):**
  1. Converts `tokens` into `std::vector<uint8_t> pcm_bytes` via `tokens_to_pcm(tokens)`.
  2. Delegates validation, directory creation, and RIFF/WAVE serialization to `pcm_to_wav(...)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Memory Ownership & Allocations:** Pure CPU/host RAII `std::vector` allocations (`reserve` upfront to the exact output length in `tokens_to_pcm` and `pcm_to_tokens`). `tokens_to_wav` creates one temporary `std::vector<uint8_t>` (`pcm_bytes`) freed upon return. No raw `new`/`delete`, pinned DMA host buffers, BFC arena memory, VRAM allocations, or CUDA streams/events are used.
- **File I/O Lifecycle:** `std::ofstream out` closes deterministically via RAII at scope exit; `std::filesystem::create_directories` errors are captured into a local `std::error_code` rather than throwing exceptions, leaving stream creation to fail cleanly if directory creation failed.
- **Thread Safety:** `CompressAudio` maintains zero mutable static or instance state. `tokens_to_pcm` and `pcm_to_tokens` are pure and thread-safe. Concurrent `pcm_to_wav` / `tokens_to_wav` calls are safe for disjoint `file_path` targets; concurrent writes to the same `file_path` are unsynchronized.
- **Invariants & Assumptions:**
  - `vocab::ACOUSTIC_END_ID - vocab::ACOUSTIC_START_ID + 1 == 256` (asserted in [config.hpp](../../../../core/include/config.hpp)) guarantees a lossless 1:1 round-trip for every `uint8_t` value in `[0..255]`.
  - **Little-endian host representation:** `pcm_to_wav` writes multi-byte integer fields (`uint16_t`, `uint32_t`) directly from memory via `reinterpret_cast<const char*>(&...)`, assuming a little-endian host architecture as required by RIFF/WAVE.
  - **32-bit RIFF size & bit-depth assumptions:** `pcm_data_size` is cast to `uint32_t` (`36 + pcm_data_size` must not overflow 32-bit unsigned arithmetic, bounding WAV outputs under `4 GiB`), and `bits_per_sample / 8` uses integer division (requiring `bits_per_sample >= 8`, typically `8`, `16`, `24`, or `32`, for non-zero `block_align` and `bytes_per_sec`).

---

## 6. Cross-References

- **Source File:** [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)
- **Paired Header & Doc:** [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp) | [compress_audio_documentation.md](../../include/compressor/compress_audio_documentation.md)
- **Symmetrical Decompressor Implementation & Docs:** [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp) | [decompress_audio_documentation.md](../decompressor/decompress_audio_documentation.md) | [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp) | [decompress_audio_documentation.md (Header)](../../include/decompressor/decompress_audio_documentation.md)
- **Vocabulary & Parser Dependencies:** [parser.hpp](../../../../core/include/parser.hpp) ([parser_documentation.md](../../include/parser_documentation.md)) | [config.hpp](../../../../core/include/config.hpp) ([config_documentation.md](../../include/config_documentation.md))
- **Verification Suite:** [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
