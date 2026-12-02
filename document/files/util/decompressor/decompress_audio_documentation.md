<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_audio.cpp` — WAV, OGG & MP3 Audio Container Decoder Implementation

- **Source File:** `core/util/decompressor/decompress_audio.cpp` ([View Source](../../../../core/util/decompressor/decompress_audio.cpp))
- **Line Count:** `302` lines
- **Language / Standard:** C++23 (`g++ -std=c++23 -Iinclude` per [Makefile](../../../../core/Makefile))
- **Subsystem:** Multimodal Ingestion — Audio Decompressor (`DecompressAudio`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++ implementation translation unit for the `DecompressAudio` utility class declared in [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp).
- **What it does:** Parses RIFF/WAVE (`.wav`), Ogg Vorbis/Opus (`.ogg`), and MPEG-1/2 Layer III (`.mp3`) audio files on disk and populates `DecodedAudio` with stream parameters (`sample_rate`, `channels`, `bits_per_sample`, `duration_seconds`), payload bytes (`pcm_bytes`), bitstream classification (`compressed_bitstream`), and validity (`is_valid`).
- **How it works:** `decode_audio` delegates format detection to `Identifier::identify` and routes `FileFormat::WAV`, `FileFormat::MP3`, and `FileFormat::OGG` to specialized container parsers (`decompress_wav`, `decompress_mp3`, `decompress_ogg`). `decompress_wav` streams RIFF subchunks directly from disk with strict format validation and a `256 MiB` allocation cap, producing raw PCM (`compressed_bitstream = false`). `decompress_ogg` and `decompress_mp3` load the file into memory, parse container headers/granule positions or ID3v2 tags + MPEG sync headers, extract raw compressed audio payloads (`compressed_bitstream = true`), and compute playback duration.
- **Why it exists:** Enables library-free audio ingestion and metadata forensics across Axiom's C ABI forensics endpoint ([axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp)) and container/codec verification tests ([test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)).

---

## 2. Dependencies & Includes

### Project Headers

| Include | Line | Purpose |
| :--- | :--- | :--- |
| `"decompressor/decompress_audio.hpp"` | `14` | `DecodedAudio` struct and `DecompressAudio` class declaration; transitively provides `<cstdint>`, `<filesystem>`, and `<vector>`. |
| `"Identifier.hpp"` | `15` | `Identifier::identify`, `IdentifiedFile`, and `FileFormat` enum (`WAV`, `MP3`, `OGG`) used by `decode_audio`. |

### Standard Library & Third-Party Headers

| Header | Line | Purpose in File |
| :--- | :--- | :--- |
| `<algorithm>` | `17` | Provides `std::min<size_t>` for bounding WAV `"data"` allocations. |
| `<cstring>` | `18` | Provides `std::memcpy` and `std::memcmp` for header/chunk parsing. |
| `<fstream>` | `19` | Provides `std::ifstream`, `std::ios::binary`, `std::ios::cur`, and `std::istreambuf_iterator<char>`. |
| `<iostream>` | `20` | Included; no stream output (`std::cout`/`std::cerr`) is performed in this file. |

- **Third-Party Headers / Macros:** None. No external audio decoding libraries (e.g., libvorbis, libopus, mpg123) or preprocessor macros are used.

---

## 3. Constants, Macros, Types & Data Structures

This file defines no macros, classes, structs, enums, templates, or `static_assert` declarations (it implements `DecompressAudio` and populates `DecodedAudio` from [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp), and switches on `FileFormat` from [Identifier.hpp](../../../../core/include/Identifier.hpp)). It declares two anonymous-namespace helpers (`lines 22–33`) and local `static constexpr` / `const` parser constants:

### Local Constants & Lookup Tables

| Symbol | Scope / Line | Type & Value | Role |
| :--- | :--- | :--- | :--- |
| `max_pcm_alloc` | `decompress_wav` (`99`) | `const size_t = 256 * 1024 * 1024` (`256 MiB`) | Upper bound on `"data"` chunk allocation in `decompress_wav`. |
| `mpeg1_layer3_kbps` | `decompress_mp3` (`242–243`) | `static constexpr int[16]` = `{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0}` | MPEG-1 Layer III bitrate table (kbps) indexed by 4-bit header `bitrate_idx`. |
| `mpeg2_layer3_kbps` | `decompress_mp3` (`244–245`) | `static constexpr int[16]` = `{0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}` | MPEG-2/2.5 Layer III bitrate table (kbps) indexed by `bitrate_idx`. |
| `mpeg1_rates` | `decompress_mp3` (`246`) | `static constexpr int[4]` = `{44100, 48000, 32000, 0}` | Base MPEG-1 sampling frequencies (Hz) indexed by 2-bit `rate_idx`. |

---

## 4. Functions, Methods & Kernels Reference

Two internal-linkage helpers (`lines 23–32`) and four `public` `static` methods on `DecompressAudio` (`lines 35–302`) are defined. No CUDA `__global__` or `__device__` kernels exist in this file.

### `(anonymous namespace)::read_audio_u32`

- **Signature (line `23`):**
  ```cpp
  uint32_t read_audio_u32(const uint8_t* bytes)
  ```
- **Parameters:** `bytes` — pointer to at least 4 readable bytes.
- **Return Value:** `uint32_t` decoded via `std::memcpy(&value, bytes, sizeof(uint32_t))` (little-endian host byte order).

### `(anonymous namespace)::read_audio_u64`

- **Signature (line `28`):**
  ```cpp
  uint64_t read_audio_u64(const uint8_t* bytes)
  ```
- **Parameters:** `bytes` — pointer to at least 8 readable bytes.
- **Return Value:** `uint64_t` decoded via `std::memcpy(&value, bytes, sizeof(uint64_t))` (little-endian host byte order).

### `DecompressAudio::decompress_wav`

- **Signature (line `35`):**
  ```cpp
  DecodedAudio DecompressAudio::decompress_wav(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to a RIFF/WAVE file.
- **Return Value:** `DecodedAudio` with `compressed_bitstream = false`. Returns default-constructed `DecodedAudio{}` (`is_valid = false`) on I/O, header, or validation failure.
- **Control Flow & Edge-Case Guards (lines `36–122`):**
  1. Opens `file_path` with `std::ifstream in(file_path, std::ios::binary)`; returns default `audio` if `!in`.
  2. Reads 12 bytes into `riff_header`; guards `in.gcount() < 12`, `"RIFF"` at offset `0`, and `"WAVE"` at offset `8`.
  3. Initializes `found_fmt = false` and `found_data = false` and loops `while (in)`:
     - Reads 4-byte `chunk_id` and 4-byte `chunk_size`; breaks if `in.gcount() < 4`.
     - **`"fmt "` subchunk (`chunk_size >= 16`, lines `61–93`):** Reads `audio_format` (`u16`), `num_channels` (`u16`), `sample_rate` (`u32`), `byte_rate` (`u32`), `block_align` (`u16`), and `bits_per_sample` (`u16`).
       - **Format guard:** Requires `bits_per_sample` in `{8, 16, 24, 32}`, `num_channels` in `[1..32]`, and `sample_rate` in `[1..1,000,000]`. Invalid values return `DecodedAudio{}` immediately.
       - Records `channels`, `sample_rate`, `bits_per_sample`, sets `found_fmt = true`, and skips `(chunk_size - 16) + (chunk_size & 1u)` trailing/padding bytes via `in.seekg(..., std::ios::cur)`.
     - **`"data"` subchunk (lines `94–105`):**
       - **Ordering guard:** If `!found_fmt`, returns `DecodedAudio{}` immediately.
       - **Allocation cap:** Clamps `chunk_size` to `max_pcm_alloc` (`256 MiB`), resizes `audio.pcm_bytes` to `safe_size`, reads from `in`, shrinks `audio.pcm_bytes` to `static_cast<size_t>(in.gcount())`, sets `found_data = true`, and exits the chunk loop.
     - **Unrecognized chunks (lines `106–109`):** Skips `static_cast<std::streamoff>(chunk_size) + (chunk_size & 1u)` bytes, honoring RIFF even-byte chunk padding.
  4. Sets `audio.compressed_bitstream = false` and `audio.is_valid = (found_fmt && found_data && !audio.pcm_bytes.empty())`.
  5. When valid, computes `bytes_per_frame = audio.channels * (audio.bits_per_sample / 8)` and sets `audio.duration_seconds = static_cast<double>(audio.pcm_bytes.size()) / static_cast<double>(audio.sample_rate * bytes_per_frame)` if both factors are `> 0`.

### `DecompressAudio::decompress_ogg`

- **Signature (line `125`):**
  ```cpp
  DecodedAudio DecompressAudio::decompress_ogg(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to an Ogg Vorbis or Ogg Opus container.
- **Return Value:** `DecodedAudio` with `compressed_bitstream = true`.
- **Control Flow & Edge-Case Guards (lines `126–210`):**
  1. Opens `file_path` in binary mode; returns default `audio` if `!in`.
  2. Reads the full file into `std::vector<uint8_t> buffer` via `std::istreambuf_iterator<char>`.
  3. **Header guard (lines `134–136`):** Requires `buffer.size() >= 28` and `"OggS"` magic bytes at offset `0`.
  4. Iterates Ogg pages while `pos + 27 < len`:
     - If `buffer + pos` is not `"OggS"`, increments `pos` by `1` to resynchronize.
     - Reads 64-bit `granule` at `pos + 6`; updates `max_granule` when `granule != UINT64_MAX && granule > max_granule`.
     - Reads `n_segments = buffer[pos + 26]`; breaks if `pos + 27 + n_segments > len`.
     - Sums all `n_segments` segment-table lengths (`buffer[pos + 27 + s]`) into `page_data_size`.
     - Computes `data_offset = pos + 27 + n_segments`; breaks if `data_offset + page_data_size > len`.
     - Inspects codec identification/comment/setup packets (`is_header_packet`):
       - `"\x01vorbis"` (`page_data_size >= 16`): sets `channels = buffer[data_offset + 11]`, `sample_rate = read_audio_u32(data_offset + 12)`, `bits_per_sample = 16`, `is_header_packet = true`.
       - `"\x03vorbis"` or `"\x05vorbis"` (`page_data_size >= 7`): marks `is_header_packet = true`.
       - `"OpusHead"` (`page_data_size >= 19`): sets `channels = buffer[data_offset + 9]`, `sample_rate = 48000`, `bits_per_sample = 16`, `is_opus = true`, `is_header_packet = true`.
       - `"OpusTags"` (`page_data_size >= 8`): marks `is_header_packet = true`.
     - When `!is_header_packet && page_data_size > 0`, appends `[data_offset, data_offset + page_data_size)` to `audio.pcm_bytes`.
     - Advances `pos = data_offset + page_data_size`.
  5. Applies fallback defaults (`sample_rate = 44100` if `<= 0`, `channels = 2` if `<= 0`), sets `compressed_bitstream = true`, computes `duration_seconds = max_granule / (is_opus ? 48000.0 : sample_rate)` when `max_granule > 0` and `granule_rate > 0.0`, and sets `is_valid = !audio.pcm_bytes.empty()`.

### `DecompressAudio::decompress_mp3`

- **Signature (line `213`):**
  ```cpp
  DecodedAudio DecompressAudio::decompress_mp3(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to an MP3 bitstream file.
- **Return Value:** `DecodedAudio` with `compressed_bitstream = true`.
- **Control Flow & Edge-Case Guards (lines `214–287`):**
  1. Opens `file_path` in binary mode and loads the file into `std::vector<uint8_t> buffer`; returns default `audio` if `!in` or `buffer.size() < 10`.
  2. **ID3v2 tag skip (lines `229–239`):** If `"ID3"` matches at offset `0`, decodes the 28-bit synchsafe tag size from `buffer[6..9]` (`0x7F` masked per byte) and sets `start_pos = 10 + tag_size`. Returns default `audio` if `start_pos >= buffer.size()`.
  3. **MPEG-1/2 Layer III sync frame scan (lines `248–271`):** Initializes `bitrate_kbps = 128` and `found_sync = false`, then scans `i` from `start_pos` while `i + 4 <= buffer.size()`:
     - Checks sync bits `buffer[i] == 0xFF && (buffer[i + 1] & 0xE0) == 0xE0`.
     - Extracts `version_id` (`(b1 >> 3) & 0x03`), `layer_id` (`(b1 >> 1) & 0x03`), `bitrate_idx` (`(b2 >> 4) & 0x0F`), `rate_idx` (`(b2 >> 2) & 0x03`), and `chan_mode` (`(b3 >> 6) & 0x03`).
     - Validates `version_id != 1 && layer_id != 0 && bitrate_idx > 0 && bitrate_idx < 15 && rate_idx < 3`.
     - Computes `base_rate = mpeg1_rates[rate_idx]`, dividing by `2` for MPEG-2 (`version_id == 2`) or `4` for MPEG-2.5 (`version_id == 0`).
     - Sets `audio.sample_rate = base_rate`, `audio.channels = (chan_mode == 3) ? 1 : 2`, `bitrate_kbps` from `mpeg1_layer3_kbps` (`version_id == 3`) or `mpeg2_layer3_kbps`, `start_pos = i`, `found_sync = true`, and stops scanning.
  4. **Fallback & payload assignment (lines `273–287`):** If `!found_sync`, defaults `sample_rate = 44100` and `channels = 2`. Sets `bits_per_sample = 16`, `compressed_bitstream = true`, copies `buffer[start_pos .. end)` into `audio.pcm_bytes`, estimates `duration_seconds = (pcm_bytes.size() * 8.0) / (bitrate_kbps * 1000.0)` when non-empty and `bitrate_kbps > 0`, and sets `is_valid = !audio.pcm_bytes.empty()`.

### `DecompressAudio::decode_audio`

- **Signature (line `290`):**
  ```cpp
  DecodedAudio DecompressAudio::decode_audio(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to any candidate audio file.
- **Return Value:** `DecodedAudio` returned by the matched container decoder, or default-constructed `DecodedAudio{}` (`is_valid = false`).
- **Control Flow (lines `291–301`):**
  1. Calls `Identifier::identify(file_path)`.
  2. Dispatches on `info.format`:
     - `FileFormat::WAV` → `decompress_wav(file_path)`
     - `FileFormat::MP3` → `decompress_mp3(file_path)`
     - `FileFormat::OGG` → `decompress_ogg(file_path)`
     - `default` → returns `DecodedAudio{}`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Memory Ownership & Allocations:** All outputs are returned by value inside `DecodedAudio` (`std::vector<uint8_t> pcm_bytes`). `decompress_wav` reads directly from `std::ifstream` into `audio.pcm_bytes` (capped at `256 MiB`). `decompress_ogg` and `decompress_mp3` buffer the entire file into a temporary `std::vector<uint8_t>` before copying payload slices into `audio.pcm_bytes`. No raw pointers own allocations, and no pinned host memory, BFC arenas, VRAM, or CUDA streams/events are used.
- **Thread Safety:** `DecompressAudio` contains no mutable static or instance state; all methods are thread-safe for concurrent read-only decoding of files on disk.
- **Invariants & Assumptions:**
  - **PCM vs. compressed bitstream:** Consumers MUST check both `audio.is_valid` and `audio.compressed_bitstream` before treating `pcm_bytes` as raw linear PCM samples (e.g., as guarded in [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp)); `WAV` produces linear PCM (`compressed_bitstream = false`), whereas `OGG` and `MP3` return stripped/framed compressed payloads (`compressed_bitstream = true`).
  - **Little-endian host assumption:** `decompress_wav` (`in.read` into `uint16_t`/`uint32_t`) and `read_audio_u32` / `read_audio_u64` assume a little-endian host CPU matching RIFF and Ogg container endianness.
  - **Duration calculation assumptions:** `decompress_mp3` estimates duration under a constant-bitrate assumption using the first matched frame's `bitrate_kbps`; `decompress_ogg` relies on the largest non-`UINT64_MAX` Ogg page granule position.
  - **WAV chunk ordering & bounds:** `decompress_wav` rejects `"data"` appearing before `"fmt "`, enforces even-byte RIFF chunk alignment (`chunk_size & 1u`), and truncates `"data"` reads above `256 MiB`.

---

## 6. Cross-References

- **Source File:** [decompress_audio.cpp](../../../../core/util/decompressor/decompress_audio.cpp)
- **Paired Header & Doc:** [decompress_audio.hpp](../../../../core/include/decompressor/decompress_audio.hpp) | [decompress_audio_documentation.md](../../include/decompressor/decompress_audio_documentation.md)
- **Format Identifier & Doc:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [Identifier_documentation.md](../../include/Identifier_documentation.md)
- **Symmetrical Compressor Implementation & Docs:** [compress_audio.cpp](../../../../core/util/compressor/compress_audio.cpp) | [compress_audio_documentation.md](../compressor/compress_audio_documentation.md) | [compress_audio.hpp](../../../../core/include/compressor/compress_audio.hpp) | [compress_audio_documentation.md (Header)](../../include/compressor/compress_audio_documentation.md)
- **Call Sites & Verification:** [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
