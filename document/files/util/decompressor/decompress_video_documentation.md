<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_video.cpp` — MP4 & MKV/WebM Video Container Parser Implementation

- **Source File:** `core/util/decompressor/decompress_video.cpp` ([View Source](../../../../core/util/decompressor/decompress_video.cpp))
- **Line Count:** `162` lines
- **Language / Standard:** C++23 (`g++ -std=c++23 -Iinclude` per [Makefile](../../../../core/Makefile))
- **Subsystem:** Multimodal Ingestion — Video Decompressor (`DecompressVideo`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++ implementation translation unit for the stateless `DecompressVideo` utility class declared in [decompress_video.hpp](../../../../core/include/decompressor/decompress_video.hpp).
- **What it does:** Inspects and extracts container metadata and compressed bitstream payloads from ISO Base Media File Format (`.mp4`) and EBML/Matroska (`.mkv`, `.webm`) files into `DecodedVideo`.
- **How it works:** `decode_video` calls `Identifier::identify` and switches on `FileFormat` to dispatch `MP4` to `decompress_mp4` and `MKV`/`WEBM` to `decompress_mkv`. `decompress_mp4` parses top-level MP4 atoms/boxes, traverses `"moov"` → `"trak"` → `"tkhd"` to extract 16.16 fixed-point video width and height (skipping zero-dimension audio tracks), and concatenates `"mdat"` box payloads into `raw_frames`. `decompress_mkv` validates the 4-byte EBML header signature (`0x1A 0x45 0xDF 0xA3`), sets default 1080p/30fps metadata, and moves the full container buffer into `raw_frames`.
- **Why it exists:** Provides a self-contained, library-free host container parser for video assets without linking external demuxers or decoders such as FFmpeg, validated in [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp).

---

## 2. Dependencies & Includes

### Project Headers

| Include | Line | Purpose |
| :--- | :--- | :--- |
| `"decompressor/decompress_video.hpp"` | `14` | `DecodedVideo` struct and `DecompressVideo` class declaration; transitively provides `<cstdint>`, `<filesystem>`, and `<vector>`. |
| `"Identifier.hpp"` | `15` | `Identifier::identify`, `IdentifiedFile`, and `FileFormat` enum (`MKV`, `WEBM`, `MP4`) used by `decode_video`. |

### Standard Library & Third-Party Headers

| Header | Line | Purpose in File |
| :--- | :--- | :--- |
| `<cstring>` | `17` | Provides `std::memcpy` and `std::memcmp` for MP4 FourCC box comparisons. |
| `<fstream>` | `18` | Provides `std::ifstream`, `std::ios::binary`, and `std::istreambuf_iterator<char>`. |
| `<iostream>` | `19` | Included; no stream output (`std::cout`/`std::cerr`) is performed in this file. |

- **Note on `<algorithm>`:** `std::min<uint64_t>` is invoked on line `52` without an explicit `#include <algorithm>` in `decompress_video.cpp` (relying on transitive inclusion from standard headers).
- **Third-Party Headers / Macros:** None. No external video codec/demuxer headers or preprocessor macros are used.

---

## 3. Constants, Macros, Types & Data Structures

This translation unit defines no local macros, enums, structs, classes, templates, or `static_assert` declarations. It populates `DecodedVideo` (declared in [decompress_video.hpp](../../../../core/include/decompressor/decompress_video.hpp)) and dispatches on `FileFormat` (declared in [Identifier.hpp](../../../../core/include/Identifier.hpp)).

### Container Magic, Offsets & Fallback Constants

| Constant / Offset | Method / Line | Value | Role |
| :--- | :--- | :--- | :--- |
| Minimum buffer length | `decompress_mp4` (`30`), `decompress_mkv` (`135`) | `16` bytes | Minimum container size required before parsing begins. |
| `tkhd` version `0` width/height offset | `decompress_mp4` (`85`) | `84` (height at `88`) | Byte offset inside `"tkhd"` box for 16.16 fixed-point track dimensions when version byte `!= 1`. |
| `tkhd` version `1` width/height offset | `decompress_mp4` (`85`) | `96` (height at `100`) | Byte offset inside `"tkhd"` box for 16.16 fixed-point track dimensions when version byte `== 1` (64-bit timestamps). |
| EBML magic header | `decompress_mkv` (`135–136`) | `{0x1A, 0x45, 0xDF, 0xA3}` | Required 4-byte Matroska/WebM EBML container header signature. |
| Default fallback geometry & FPS | `decompress_mp4` (`116–118`), `decompress_mkv` (`140–142`) | `width = 1920`, `height = 1080`, `fps = 30.0` | Applied when MP4 `tkhd` provides no non-zero dimensions and unconditionally in MKV/WEBM. |

---

## 4. Functions, Methods & Kernels Reference

Three `public` `static` methods on `DecompressVideo` are defined in this file. No CUDA `__global__` or `__device__` kernels exist in this file.

### `DecompressVideo::decompress_mp4`

- **Signature (line `21`):**
  ```cpp
  DecodedVideo DecompressVideo::decompress_mp4(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to an ISO Base Media File Format (`.mp4`) container.
- **Return Value:** `DecodedVideo` with `compressed_bitstream = true`; `is_valid` is `true` only when `raw_frames` is non-empty (`frame_count = 1`).
- **Control Flow & Edge-Case Guards (lines `22–123`):**
  1. Opens `std::ifstream in(file_path, std::ios::binary)`; returns default-constructed `DecodedVideo` (`is_valid = false`) if `!in`.
  2. Reads the full file into `std::vector<uint8_t> buffer` and rejects `buffer.size() < 16`.
  3. Iterates top-level boxes while `pos + 8 <= len`:
     - Reads big-endian 32-bit `box_size` (`lines 39–40`) and copies 4-byte `box_type` (`lines 41–42`).
     - **Extended box size handling (lines `44–53`):**
       - `box_size == 0` assigns `box_size = static_cast<uint32_t>(len - pos)` (box spans to EOF).
       - `box_size == 1 && pos + 16 <= len` decodes a 64-bit big-endian `large_size` and clamps via `static_cast<uint32_t>(std::min<uint64_t>(large_size, len - pos))`.
     - **Bounds guards (lines `55–60`):** Breaks out of the loop if `box_size < 8`; clamps `box_size = static_cast<uint32_t>(len - pos)` if `pos + box_size > len`.
     - **`"moov"` atom traversal (lines `63–103`):**
       - Scans child boxes within `[pos + 8, pos + box_size)`, stopping on `sub_size < 8 || sub + sub_size > moov_end`.
       - Inside each `"trak"` box, scans grandchild boxes within `[sub + 8, sub + sub_size)`, stopping on `t_size < 8 || trak_sub + t_size > trak_end`.
       - When `"tkhd"` is encountered and `video.width == 0`:
         - Selects `width_offset = (buffer[trak_sub + 8] == 1) ? 96 : 84`.
         - Guards `t_size >= width_offset + 8 && trak_sub + width_offset + 8 <= len`.
         - Extracts the integer upper 16 bits of 16.16 fixed-point `width` (`width_offset + 0..1`) and `height` (`width_offset + 4..5`).
         - Assigns `video.width` and `video.height` only if `fixed_width > 0 && fixed_height > 0` (skipping `0x0` audio tracks).
     - **`"mdat"` atom extraction (lines `106–111`):** When `box_type == "mdat"` and `box_size > 8`, appends `[pos + 8, pos + 8 + (box_size - 8))` into `video.raw_frames`.
     - Advances `pos += box_size`.
  4. Post-loop defaults and validity (lines `116–123`):
     - Defaults `video.width` to `1920` and `video.height` to `1080` if still `0`.
     - Sets `video.fps = 30.0`, `video.compressed_bitstream = true`, `video.frame_count = video.raw_frames.empty() ? 0 : 1`, and `video.is_valid = !video.raw_frames.empty()`.

### `DecompressVideo::decompress_mkv`

- **Signature (line `126`):**
  ```cpp
  DecodedVideo DecompressVideo::decompress_mkv(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to a Matroska (`.mkv`) or WebM (`.webm`) container.
- **Return Value:** `DecodedVideo` with `compressed_bitstream = true`.
- **Control Flow & Edge-Case Guards (lines `127–148`):**
  1. Opens `file_path` in binary mode; returns default `DecodedVideo` if `!in`.
  2. Reads the full file into `std::vector<uint8_t> buffer`.
  3. **EBML signature guard (lines `135–138`):** Rejects files smaller than `16` bytes or lacking the 4-byte EBML header `{0x1A, 0x45, 0xDF, 0xA3}`.
  4. Assigns `width = 1920`, `height = 1080`, `fps = 30.0`, `compressed_bitstream = true`, moves `buffer` into `video.raw_frames` (`std::move`), sets `frame_count = 1`, and sets `is_valid = !video.raw_frames.empty()`.

### `DecompressVideo::decode_video`

- **Signature (line `151`):**
  ```cpp
  DecodedVideo DecompressVideo::decode_video(const std::filesystem::path& file_path)
  ```
- **Parameters:** `file_path` — filesystem path to any candidate video file.
- **Return Value:** `DecodedVideo` from the matched format parser, or default-constructed `DecodedVideo{}` (`is_valid = false`).
- **Control Flow (lines `152–161`):**
  1. Invokes `Identifier::identify(file_path)`.
  2. Switches on `info.format`:
     - `FileFormat::MKV` or `FileFormat::WEBM` → `decompress_mkv(file_path)`
     - `FileFormat::MP4` → `decompress_mp4(file_path)`
     - `default` → returns `DecodedVideo{}`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Memory Ownership & Allocations:** Both container decoders read the entire file into a host `std::vector<uint8_t> buffer` via `std::istreambuf_iterator<char>`. `decompress_mkv` transfers ownership directly via `std::move(buffer)` into `video.raw_frames` (zero payload copy); `decompress_mp4` copies all `"mdat"` payload byte ranges into `video.raw_frames`, releasing `buffer` on return. No raw heap pointers, pinned host DMA buffers, BFC arena memory, VRAM allocations, or CUDA streams/events are used.
- **Thread Safety:** `DecompressVideo` is stateless with no mutable global or static variables; concurrent decoding across multiple threads is safe for read-only disk inputs.
- **Invariants & Assumptions:**
  - **Compressed payload semantics:** Both `decompress_mp4` and `decompress_mkv` always set `compressed_bitstream = true` (`raw_frames` contains demuxed `"mdat"` bitstream bytes for MP4 or raw EBML container bytes for MKV/WEBM, not decoded RGB pixel frames). Callers MUST check `video.is_valid` and `video.compressed_bitstream`.
  - **MP4 box-size assumptions:** Top-level `box_size` is stored in `uint32_t`, assuming parsed top-level boxes (including clamped `largesize` boxes) fit within 32-bit byte sizes (`< 4 GiB`), while nested `"moov"`, `"trak"`, and `"tkhd"` child parsers handle standard 32-bit box sizes (`>= 8`).
  - **Endianness independence for MP4 parsing:** All MP4 box sizes and 16.16 fixed-point `tkhd` dimensions are decoded via explicit big-endian byte shifts rather than host-endian `memcpy`.

---

## 6. Cross-References

- **Source File:** [decompress_video.cpp](../../../../core/util/decompressor/decompress_video.cpp)
- **Paired Header & Doc:** [decompress_video.hpp](../../../../core/include/decompressor/decompress_video.hpp) | [decompress_video_documentation.md](../../include/decompressor/decompress_video_documentation.md)
- **Format Identifier & Doc:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [Identifier_documentation.md](../../include/Identifier_documentation.md)
- **Verification Suite:** [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
