<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_audio.hpp` — Audio Container Decoder & `DecodedAudio` Payload Interface

- **Source File:** `core/include/decompressor/decompress_audio.hpp` ([View Source](../../../../core/include/decompressor/decompress_audio.hpp))
- **Line Count:** `42` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<cstdint>`, `<vector>`)
- **Subsystem:** Multimodal Ingestion — Audio Decompressor (`DecompressAudio`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A C++ header declaring the `DecodedAudio` value struct and the stateless `DecompressAudio` utility class for ingesting audio files on disk.
- **What it does:** Exposes a format-dispatching master entry point (`decode_audio`) alongside dedicated container parsers (`decompress_wav`, `decompress_ogg`, `decompress_mp3`), returning stream geometry, duration, bitstream-vs-PCM flag, validity status, and payload bytes inside `DecodedAudio`.
- **How it works:** Keeps the header free of parser dependencies (`Identifier.hpp` and binary I/O live solely in [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)). `decode_audio` delegates format detection to `Identifier::identify(file_path)` and dispatches `WAV`, `MP3`, or `OGG` files to the matching parser. Uncompressed RIFF/WAVE streams extract raw PCM samples (`compressed_bitstream = false`), whereas Ogg Vorbis/Opus and MPEG-1/2 Layer III extract container metadata plus raw compressed bitstream payloads (`compressed_bitstream = true`).
- **Why it exists:** Provides a uniform, library-free host interface for audio ingestion across the ingestion/tokenizer pipeline ([parser.cpp](../../../../core/util/parser.cpp)), the C ABI forensics extractor (`extract_document_content` in [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp)), and round-trip codec verification ([test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)).

---

## 2. Dependencies & Includes

### Standard Library Headers (`decompress_audio.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<cstdint>` | `17` | `uint8_t` element type for `DecodedAudio::pcm_bytes` |
| `<filesystem>` | `18` | `std::filesystem::path` input file path parameter |
| `<vector>` | `19` | `std::vector<uint8_t>` byte buffer in `DecodedAudio` |

### Project & Third-Party Headers

- **In `decompress_audio.hpp`:** No project headers or third-party headers are included directly.
- **In paired [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp):** Includes `Identifier.hpp` (`Identifier::identify`, `FileFormat`), `<algorithm>`, `<cstring>`, `<fstream>`, and `<iostream>`. No third-party codec libraries are linked.

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_decompress_audio` | `14–15`, `41` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros

- `include_decompress_audio` (lines `14–15`, `41`): Header guard macro.

### `struct DecodedAudio` (lines `21–29`)

Plain aggregate-like result structure holding extracted audio metadata and payload bytes:

| Field | Type & Default | Line | Description |
| :--- | :--- | :--- | :--- |
| `sample_rate` | `int = 0` | `22` | Sampling rate in Hz parsed from container headers (`WAV` `fmt `, Vorbis/Opus ID header, or MP3 sync frame; defaults to `44100` in OGG/MP3 when unparsed). |
| `channels` | `int = 0` | `23` | Channel count (`1..32` validated for WAV; defaults to `2` in OGG/MP3 when unparsed). |
| `bits_per_sample` | `int = 16` | `24` | Bit depth per sample; defaults to `16`, overwritten by WAV `fmt ` (`8`, `16`, `24`, or `32`). |
| `duration_seconds` | `double = 0.0` | `25` | Computed playback duration in seconds (`pcm_bytes.size() / (sample_rate * bytes_per_frame)` for WAV; `max_granule / granule_rate` for OGG; `(pcm_bytes.size() * 8.0) / (bitrate_kbps * 1000.0)` for MP3). |
| `compressed_bitstream` | `bool = false` | `26` | `false` when `pcm_bytes` holds uncompressed linear PCM samples (`WAV`); `true` when `pcm_bytes` holds raw compressed bitstream frames (`OGG`/`MP3`). |
| `pcm_bytes` | `std::vector<uint8_t> {}` | `27` | Raw PCM samples (`WAV`) or compressed audio payload (`OGG`/`MP3`). |
| `is_valid` | `bool = false` | `28` | `true` only when container validation succeeds and `pcm_bytes` is non-empty. |

### `class DecompressAudio` (lines `31–40`)

Stateless utility class containing four `public` `static` decoding methods; no fields, templates, or `static_assert` declarations.

---

## 4. Functions, Methods & Kernels Reference

All methods are `public` `static` member functions of `DecompressAudio`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `DecompressAudio::decode_audio`

- **Signature (line `34`):**
  ```cpp
  static DecodedAudio decode_audio(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to an audio file on disk.
- **Return Value:** `DecodedAudio` — populated decode output, or default-constructed `DecodedAudio{}` (`is_valid = false`) on unsupported/invalid inputs.
- **Behavior & Guards (implemented in [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)):**
  - Invokes `Identifier::identify(file_path)` and switches on `info.format`:
    - `FileFormat::WAV` → `decompress_wav(file_path)`
    - `FileFormat::MP3` → `decompress_mp3(file_path)`
    - `FileFormat::OGG` → `decompress_ogg(file_path)`
    - `default` (including `FLAC`, `AAC`, or non-audio files) → returns `DecodedAudio{}` (`is_valid = false`).

### `DecompressAudio::decompress_wav`

- **Signature (line `37`):**
  ```cpp
  static DecodedAudio decompress_wav(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a RIFF/WAVE file.
- **Return Value:** `DecodedAudio` with `compressed_bitstream = false`.
- **Behavior & Guards (implemented in [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)):**
  1. Verifies file open and 12-byte `"RIFF"` / `"WAVE"` header.
  2. Walks RIFF subchunks, honoring RIFF even-byte alignment (`chunk_size & 1u`).
  3. Parses `"fmt "` (`chunk_size >= 16`), enforcing `num_channels` in `[1..32]`, `sample_rate` in `[1..1,000,000]`, and `bits_per_sample` in `{8, 16, 24, 32}`; invalid geometries immediately return `DecodedAudio{}`.
  4. Requires `"fmt "` before `"data"`, caps `data` allocation to `256 * 1024 * 1024` bytes (`256 MiB`), reads PCM payload, computes `duration_seconds`, and sets `is_valid = (found_fmt && found_data && !audio.pcm_bytes.empty())`.

### `DecompressAudio::decompress_ogg`

- **Signature (line `38`):**
  ```cpp
  static DecodedAudio decompress_ogg(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to an Ogg container file (Vorbis or Opus).
- **Return Value:** `DecodedAudio` with `compressed_bitstream = true`.
- **Behavior & Guards (implemented in [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)):**
  1. Reads the file and verifies `buffer.size() >= 28` and `"OggS"` magic bytes.
  2. Iterates Ogg pages, checking segment tables against buffer bounds and tracking `max_granule` (ignoring `UINT64_MAX`).
  3. Extracts `channels` and `sample_rate` from `"\x01vorbis"` or `"OpusHead"` (`48000` Hz for Opus), strips codec header pages (`\x01vorbis`, `\x03vorbis`, `\x05vorbis`, `OpusHead`, `OpusTags`), appends audio packet bytes to `pcm_bytes`, and computes `duration_seconds` from `max_granule`.

### `DecompressAudio::decompress_mp3`

- **Signature (line `39`):**
  ```cpp
  static DecodedAudio decompress_mp3(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to an MP3 audio file.
- **Return Value:** `DecodedAudio` with `compressed_bitstream = true`.
- **Behavior & Guards (implemented in [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)):**
  1. Requires at least `10` bytes; skips any leading `"ID3"` (ID3v2) tag using its synchsafe 28-bit size field and aborts if `start_pos >= buffer.size()`.
  2. Scans for the first valid MPEG-1/2 Layer III sync header (`0xFF` + `0xE0`, `version_id != 1`, `layer_id != 0`, `bitrate_idx` in `1..14`, `rate_idx < 3`) to derive `sample_rate`, `channels` (`1` for mono mode `3`, else `2`), and `bitrate_kbps` (defaulting to `44100` Hz, `2` channels, `128` kbps when no sync header matches).
  3. Copies bitstream bytes from `start_pos` to EOF into `pcm_bytes`, estimates `duration_seconds`, and sets `is_valid = !audio.pcm_bytes.empty()`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** Pure CPU/host value semantics (`DecodedAudio` owns `std::vector<uint8_t> pcm_bytes`). No raw pointers, manual heap frees, pinned host buffers, BFC arenas, VRAM allocations, or CUDA streams are used.
- **Allocation Bounds:** `decompress_wav` caps `"data"` allocations at `256 MiB`; `decompress_ogg` and `decompress_mp3` read the entire file into a temporary `std::vector<uint8_t>` before trimming/copying payload bytes.
- **Thread Safety:** `DecompressAudio` is stateless and thread-safe for concurrent read-only decoding of files on disk.
- **Invariants:**
  - Callers MUST inspect `audio.is_valid` before consuming metadata or `pcm_bytes`, and inspect `audio.compressed_bitstream` before passing `pcm_bytes` to linear-PCM consumers such as `CompressAudio::pcm_to_tokens` (as explicitly checked in [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp)).

---

## 6. Cross-References

- **Source Header:** [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp)
- **Paired Implementation:** [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)
- **Symmetrical Compressor Header & Doc:** [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp) | [compress_audio_documentation.md](../compressor/compress_audio_documentation.md)
- **Dispatch & Call Sites:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [parser.cpp](../../../../core/util/parser.cpp) | [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
