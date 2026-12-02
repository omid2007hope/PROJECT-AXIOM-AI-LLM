<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `compress_audio.hpp` — Acoustic Token & PCM-to-WAV Codec Interface

- **Source File:** `core/include/compressor/compress_audio.hpp` ([View Source](../../../../core/include/compressor/compress_audio.hpp))
- **Line Count:** `45` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<cstdint>`, `<vector>`)
- **Subsystem:** Multimodal Output Codecs — Acoustic Compressor (`CompressAudio`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A declaration-only C++ header defining the stateless utility class `CompressAudio`, which exposes four `static` conversion and container-serialization methods for Axiom's discrete acoustic modality.
- **What it does:** Declares bidirectional byte-level token translation between raw `uint8_t` linear PCM sample bytes (`[0..255]`) and discrete vocabulary token IDs (`[vocab::ACOUSTIC_START_ID..vocab::ACOUSTIC_END_ID]`), as well as RIFF/WAVE file serialization from either raw PCM bytes or acoustic token sequences.
- **How it works:** Keeps the public header minimal (`<cstdint>`, `<filesystem>`, `<vector>`) while delegating implementation to [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp). In that paired translation unit, `pcm_to_tokens` and `tokens_to_pcm` offset byte values by `vocab::ACOUSTIC_START_ID` (`516` in [config.hpp](../../../../core/include/config.hpp)), and `pcm_to_wav` / `tokens_to_wav` write a standard 44-byte RIFF/WAVE header (`audio_format = 1` uncompressed PCM) followed by raw PCM payload bytes.
- **Why it exists:** Enables bit-accurate round-trip audio reconstruction between the model's discrete token vocabulary (`vocab::ACOUSTIC_START_ID..vocab::ACOUSTIC_END_ID`, slots `516..771`) and playable `.wav` containers on disk without external audio-encoding libraries.

---

## 2. Dependencies & Includes

### Standard Library Headers (`compress_audio.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<cstdint>` | `17` | Fixed-width unsigned integer types `uint8_t` and `uint32_t` |
| `<filesystem>` | `18` | `std::filesystem::path` for target `.wav` output file paths |
| `<vector>` | `19` | `std::vector<uint8_t>` and `std::vector<uint32_t>` byte/token buffers |

### Project & Third-Party Headers

- **In `compress_audio.hpp`:** No project headers or third-party headers are included directly.
- **In paired [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp):** Includes `<cstring>`, `<fstream>`, `<iostream>`, and `../../include/parser.hpp` (transitively bringing in `vocab::ACOUSTIC_START_ID` and `vocab::ACOUSTIC_END_ID` from [config.hpp](../../../../core/include/config.hpp)).

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_compress_audio` | `14–15`, `44` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros & Constants

- `include_compress_audio` (lines `14–15`, `44`): Header guard macro.
- **Comment-Referenced Vocabulary Bounds** (defined externally in `namespace vocab` inside [config.hpp](../../../../core/include/config.hpp)):
  - `vocab::ACOUSTIC_START_ID` (`516`): Lower bound of the 256-slot discrete acoustic byte codebook.
  - `vocab::ACOUSTIC_END_ID` (`771`): Upper bound of the 256-slot discrete acoustic byte codebook (`ACOUSTIC_END_ID - ACOUSTIC_START_ID + 1 == 256`).

### Types & Classes

| Symbol | Kind | Lines | Description |
| :--- | :--- | :--- | :--- |
| `CompressAudio` | `class` | `21–42` | Stateless utility class containing only `public` `static` codec methods. Declares no member variables, no custom constructors/destructors, and no templates or `static_assert` statements. |

---

## 4. Functions, Methods & Kernels Reference

All four methods are `public` `static` member functions of `CompressAudio`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `CompressAudio::pcm_to_wav`

- **Signature (lines `24–28`):**
  ```cpp
  static bool pcm_to_wav(const std::vector<uint8_t>& pcm_bytes,
                         int sample_rate,
                         int channels,
                         int bits_per_sample,
                         const std::filesystem::path& file_path);
  ```
- **Parameters:**
  - `pcm_bytes`: Raw linear PCM sample byte buffer.
  - `sample_rate`: Audio sampling frequency in Hz (e.g., `44100`).
  - `channels`: Number of audio channels (e.g., `1` mono, `2` stereo).
  - `bits_per_sample`: Bit depth per sample (e.g., `8`, `16`, `24`, `32`).
  - `file_path`: Destination path for the output RIFF/WAVE file.
- **Return Value:** `bool` — `true` if validation, file creation, and stream writes succeed (`out.good()`); `false` on invalid arguments or I/O failure.
- **Behavior & Guards (implemented in [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)):**
  1. Rejects invalid audio geometry or empty input early (`sample_rate <= 0 || channels <= 0 || bits_per_sample <= 0 || pcm_bytes.empty()`), returning `false`.
  2. Creates missing parent directories via `std::filesystem::create_directories(file_path.parent_path(), error_code)` when `file_path.parent_path()` is non-empty.
  3. Opens `file_path` in `std::ios::binary` mode; returns `false` if the stream fails to open.
  4. Writes the 12-byte RIFF descriptor (`"RIFF"`, `36 + pcm_data_size`, `"WAVE"`), 24-byte `"fmt "` subchunk (`fmt_subchunk_size = 16`, `audio_format = 1` uncompressed PCM, `num_channels`, `samples_per_sec`, `bytes_per_sec`, `block_align`, `bits_per_samp`), and 8-byte `"data"` subchunk header (`"data"`, `pcm_data_size`) followed by `pcm_bytes.data()`.

### `CompressAudio::tokens_to_wav`

- **Signature (lines `31–35`):**
  ```cpp
  static bool tokens_to_wav(const std::vector<uint32_t>& tokens,
                            int sample_rate,
                            int channels,
                            int bits_per_sample,
                            const std::filesystem::path& file_path);
  ```
- **Parameters:**
  - `tokens`: Sequence of discrete token IDs expected in `[vocab::ACOUSTIC_START_ID..vocab::ACOUSTIC_END_ID]`.
  - `sample_rate`, `channels`, `bits_per_sample`, `file_path`: Forwarded verbatim to `pcm_to_wav`.
- **Return Value:** `bool` — result of the underlying `pcm_to_wav` write.
- **Behavior & Guards (implemented in [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)):**
  - Converts `tokens` via `tokens_to_pcm(tokens)` and delegates serialization and validation directly to `pcm_to_wav(pcm_bytes, sample_rate, channels, bits_per_sample, file_path)`.

### `CompressAudio::tokens_to_pcm`

- **Signature (line `38`):**
  ```cpp
  static std::vector<uint8_t> tokens_to_pcm(const std::vector<uint32_t>& tokens);
  ```
- **Parameters:**
  - `tokens`: Input token sequence.
- **Return Value:** `std::vector<uint8_t>` — decoded raw PCM byte vector of length `tokens.size()`.
- **Behavior & Guards (implemented in [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)):**
  - Pre-allocates `pcm_bytes.reserve(tokens.size())`.
  - For each `tok_id` in `[vocab::ACOUSTIC_START_ID, vocab::ACOUSTIC_END_ID]`, emits `static_cast<uint8_t>(tok_id - vocab::ACOUSTIC_START_ID)`.
  - **Edge-case guard:** Any out-of-range token ID outside `[vocab::ACOUSTIC_START_ID, vocab::ACOUSTIC_END_ID]` is clamped/emitted as `0` rather than causing underflow or out-of-range byte truncation.

### `CompressAudio::pcm_to_tokens`

- **Signature (line `41`):**
  ```cpp
  static std::vector<uint32_t> pcm_to_tokens(const std::vector<uint8_t>& pcm_bytes);
  ```
- **Parameters:**
  - `pcm_bytes`: Input raw PCM byte sequence (`[0..255]`).
- **Return Value:** `std::vector<uint32_t>` — discrete acoustic token IDs of length `pcm_bytes.size()`.
- **Behavior & Guards (implemented in [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)):**
  - Pre-allocates `tokens.reserve(pcm_bytes.size())` and maps each byte `b` bijectively to `vocab::ACOUSTIC_START_ID + static_cast<uint32_t>(b)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** All methods operate exclusively on CPU/host memory using value-returned `std::vector` containers and `const`-referenced inputs. No raw pointers, manual `new`/`delete`, pinned host buffers, BFC arenas, VRAM allocations, or CUDA streams are used.
- **Thread Safety:** `CompressAudio` holds no mutable static or instance state; `tokens_to_pcm` and `pcm_to_tokens` are pure and reentrant across threads. Concurrent calls to `pcm_to_wav` / `tokens_to_wav` targeting distinct `file_path` targets are safe, whereas writing the same `file_path` simultaneously is unsynchronized.
- **Invariants & Assumptions:**
  - `vocab::ACOUSTIC_END_ID - vocab::ACOUSTIC_START_ID + 1 == 256` (enforced via `static_assert` in [config.hpp](../../../../core/include/config.hpp)) guarantees a lossless 1:1 mapping for every `uint8_t` value in `[0..255]`.
  - RIFF chunk size fields in `pcm_to_wav` use `uint32_t` (`36 + pcm_data_size`), bounding serialized WAV payloads to standard 32-bit RIFF limits (`< 4 GiB`), and multi-byte header integers rely on little-endian host representation (`std::ofstream::write` directly from host integers).

---

## 6. Cross-References

- **Source Header:** [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp)
- **Paired Implementation:** [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp)
- **Symmetrical Decompressor Header & Doc:** [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp) | [decompress_audio_documentation.md](../decompressor/decompress_audio_documentation.md)
- **Vocabulary Configuration & Test Suite:** [config.hpp](../../../../core/include/config.hpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
