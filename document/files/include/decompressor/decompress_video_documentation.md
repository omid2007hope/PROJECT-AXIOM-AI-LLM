<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_video.hpp` — Video Container Parser & `DecodedVideo` Payload Interface

- **Source File:** `core/include/decompressor/decompress_video.hpp` ([View Source](../../../../core/include/decompressor/decompress_video.hpp))
- **Line Count:** `41` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<cstdint>`, `<vector>`)
- **Subsystem:** Multimodal Ingestion — Video Decompressor (`DecompressVideo`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A C++ header declaring the `DecodedVideo` result struct and the stateless `DecompressVideo` utility class for video container ingestion.
- **What it does:** Exposes a format-routing entry point (`decode_video`) plus ISO Base Media (`decompress_mp4`) and EBML/Matroska (`decompress_mkv`) parsers that populate resolution, frame rate, frame count, compressed-bitstream indicator, validity status, and payload bytes inside `DecodedVideo`.
- **How it works:** Limits header dependencies to `<cstdint>`, `<filesystem>`, and `<vector>` while placing container parsing in [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp). `decode_video` inspects the file format via `Identifier::identify(file_path)` and dispatches `MKV` / `WEBM` to `decompress_mkv` and `MP4` to `decompress_mp4`. Both parsers extract compressed media payloads (`compressed_bitstream = true`) without third-party video decoding libraries such as FFmpeg.
- **Why it exists:** Supplies a deterministic, self-contained C++ container metadata and payload extractor for Axiom's multimodal ingestion pipeline ([parser.cpp](../../../../core/util/parser.cpp)) and container verification suite ([test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)).

---

## 2. Dependencies & Includes

### Standard Library Headers (`decompress_video.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<cstdint>` | `17` | `uint8_t` element type for `DecodedVideo::raw_frames` |
| `<filesystem>` | `18` | `std::filesystem::path` input file path parameter |
| `<vector>` | `19` | `std::vector<uint8_t>` payload buffer in `DecodedVideo` |

### Project & Third-Party Headers

- **In `decompress_video.hpp`:** No project headers or third-party headers are included directly.
- **In paired [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp):** Includes `Identifier.hpp` (`Identifier::identify`, `FileFormat`), `<cstring>`, `<fstream>`, and `<iostream>`. No external codec or demuxer libraries are linked.

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_decompress_video` | `14–15`, `41` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros

- `include_decompress_video` (lines `14–15`, `41`): Header guard macro.

### `struct DecodedVideo` (lines `21–29`)

Result structure encapsulating parsed video metadata and extracted bitstream payload:

| Field | Type & Default | Line | Description |
| :--- | :--- | :--- | :--- |
| `width` | `int = 0` | `22` | Video frame width in pixels (parsed from `tkhd` 16.16 fixed-point fields in MP4; defaults to `1920` when unresolved in MP4 or in MKV/WEBM). |
| `height` | `int = 0` | `23` | Video frame height in pixels (parsed from `tkhd` 16.16 fixed-point fields in MP4; defaults to `1080` when unresolved in MP4 or in MKV/WEBM). |
| `frame_count` | `int = 0` | `24` | Payload unit count reported by the parser (`1` when `raw_frames` is non-empty, `0` otherwise). |
| `fps` | `double = 0.0` | `25` | Frame rate in frames per second (set to `30.0` by `decompress_mp4` and `decompress_mkv`). |
| `compressed_bitstream` | `bool = false` | `26` | `true` when `raw_frames` holds compressed container/codec bitstream bytes (set to `true` by both `decompress_mp4` and `decompress_mkv`). |
| `raw_frames` | `std::vector<uint8_t> {}` | `27` | Sequential video frame payload bytes (`mdat` box payloads for MP4, or full EBML container buffer for MKV/WEBM). |
| `is_valid` | `bool = false` | `28` | `true` when the container validates and `raw_frames` is non-empty. |

### `class DecompressVideo` (lines `31–39`)

Stateless utility class declaring three `public` `static` decoding methods; contains no fields, templates, or `static_assert` declarations.

---

## 4. Functions, Methods & Kernels Reference

All three methods are `public` `static` member functions of `DecompressVideo`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `DecompressVideo::decode_video`

- **Signature (line `34`):**
  ```cpp
  static DecodedVideo decode_video(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a video file on disk.
- **Return Value:** `DecodedVideo` — parsed metadata and payload, or default-constructed `DecodedVideo{}` (`is_valid = false`) on unsupported/invalid inputs.
- **Behavior & Guards (implemented in [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp)):**
  - Invokes `Identifier::identify(file_path)` and switches on `info.format`:
    - `FileFormat::MKV` or `FileFormat::WEBM` → `decompress_mkv(file_path)`
    - `FileFormat::MP4` → `decompress_mp4(file_path)`
    - `default` (including `AVI`, `MOV`, or non-video files) → returns `DecodedVideo{}` (`is_valid = false`).

### `DecompressVideo::decompress_mp4`

- **Signature (line `37`):**
  ```cpp
  static DecodedVideo decompress_mp4(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to an ISO Base Media File Format (`.mp4`) file.
- **Return Value:** `DecodedVideo` populated from MP4 boxes (`compressed_bitstream = true`).
- **Behavior & Guards (implemented in [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp)):**
  1. Opens `file_path` in binary mode and guards `buffer.size() >= 16`.
  2. Walks top-level MP4 boxes (`box_size == 0` extends to EOF; `box_size == 1` decodes 64-bit extended size clamped to remaining length; breaks on `box_size < 8`).
  3. Inside `"moov"` → `"trak"` → `"tkhd"`, extracts the first non-zero 16.16 fixed-point `width` and `height` (byte offsets `84`/`88` for `tkhd` version `0`, or `96`/`100` for version `1`, skipping `0x0` audio tracks).
  4. Appends payload bytes from `"mdat"` boxes (`box_size > 8`) into `raw_frames`, defaults missing `width`/`height` to `1920`/`1080`, sets `fps = 30.0`, `compressed_bitstream = true`, `frame_count = raw_frames.empty() ? 0 : 1`, and `is_valid = !raw_frames.empty()`.

### `DecompressVideo::decompress_mkv`

- **Signature (line `38`):**
  ```cpp
  static DecodedVideo decompress_mkv(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a Matroska (`.mkv`) or WebM (`.webm`) file.
- **Return Value:** `DecodedVideo` containing the validated EBML bitstream (`compressed_bitstream = true`).
- **Behavior & Guards (implemented in [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp)):**
  1. Reads the file and enforces `buffer.size() >= 16` plus the 4-byte EBML header magic (`0x1A 0x45 0xDF 0xA3`).
  2. Assigns default stream metadata (`width = 1920`, `height = 1080`, `fps = 30.0`, `frame_count = 1`), sets `compressed_bitstream = true`, moves `buffer` into `raw_frames`, and sets `is_valid = !raw_frames.empty()`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** Pure CPU/host value semantics (`DecodedVideo` owns `std::vector<uint8_t> raw_frames`). Both MP4 and MKV decoders read the full source file into a host `std::vector<uint8_t>` during parsing (`decompress_mkv` moves it directly; `decompress_mp4` copies `"mdat"` slices into `raw_frames`). No GPU/VRAM, pinned host memory, BFC arena memory, or CUDA streams are used.
- **Thread Safety:** `DecompressVideo` is stateless and thread-safe across concurrent file reads.
- **Invariants:**
  - Callers MUST check `video.is_valid` before accessing `raw_frames` or geometry metadata, and inspect `video.compressed_bitstream` (`true` for all currently supported formats) rather than assuming `raw_frames` holds decoded RGB pixels.

---

## 6. Cross-References

- **Source Header:** [decompress_video.hpp](../../../../core/include/decompressor/decompress_video.hpp)
- **Paired Implementation:** [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp)
- **Dispatch & Call Sites:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [parser.cpp](../../../../core/util/parser.cpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
