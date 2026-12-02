<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `compress_image.cpp` — Visual Token & RGB-to-BMP Codec Implementation

- **Source File:** `core/util/compressor/compress_image.cpp` ([View Source](../../../../core/util/compressor/compress_image.cpp))
- **Line Count:** `136` lines
- **Language / Standard:** C++23 (`g++ -std=c++23 -Iinclude` per [Makefile](../../../../core/Makefile))
- **Subsystem:** Multimodal Output Codecs — Visual Compressor (`CompressImage`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The C++ implementation translation unit for the stateless `CompressImage` utility class declared in [compress_image.hpp](../../../../core/include/compressor/compress_image.hpp).
- **What it does:** Translates bidirectionally between interleaved RGB pixel bytes (`[0..255]`) and discrete visual token IDs (`[vocab::VISUAL_START_ID..vocab::VISUAL_END_ID]`), and writes 24-bit uncompressed Windows BMP (`.bmp`) image files from either raw RGB pixel arrays or visual token streams.
- **How it works:** Maps pixel bytes to visual token IDs by offsetting by `vocab::VISUAL_START_ID` (`4`) and decodes in-range tokens (`4..259`) back to `uint8_t` bytes (emitting `0` for out-of-range tokens). For BMP serialization, validates dimensions and pixel buffer length, writes a 14-byte `'B''M'` file header and 40-byte `BITMAPINFOHEADER` using little-endian `std::memcpy` helpers, and writes rows bottom-up (`y = height - 1` down to `0`) while swizzling RGB triplets to BGR and zero-padding each scanline to a 4-byte multiple.
- **Why it exists:** Enables deterministic, library-free reconstruction of 24-bit `.bmp` images from Axiom's discrete visual vocabulary (`4..259` in [config.hpp](../../../../core/include/config.hpp)), tested for 100% bit-accurate round-trip fidelity (`Gate 6`) in [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp).

---

## 2. Dependencies & Includes

### Project Headers

| Include | Line | Purpose |
| :--- | :--- | :--- |
| `"../../include/compressor/compress_image.hpp"` | `14` | Class declaration for `CompressImage`; transitively brings in `<cstdint>`, `<filesystem>`, and `<vector>`. |
| `"../../include/parser.hpp"` | `21` | Transitively includes [config.hpp](../../../../core/include/config.hpp), bringing `vocab::VISUAL_START_ID` and `vocab::VISUAL_END_ID` into scope. |

### Standard Library & Third-Party Headers

| Header | Line | Purpose in File |
| :--- | :--- | :--- |
| `<cmath>` | `16` | Included; no `<cmath>` functions are directly invoked in this file. |
| `<cstring>` | `17` | Provides `std::memcpy` used by the anonymous-namespace little-endian writer helpers. |
| `<fstream>` | `18` | Provides `std::ofstream` and `std::ios::binary` for binary BMP output. |
| `<iostream>` | `19` | Included; no stream I/O (`std::cout`/`std::cerr`) is performed in this file. |

- **Third-Party Headers / Macros:** None. No CUDA headers, external image libraries, or preprocessor macros are defined or used in `compress_image.cpp`.

---

## 3. Constants, Macros, Types & Data Structures

This file defines no macros, enums, structs, classes, templates, or `static_assert` declarations. It contains an anonymous `namespace` of serialization helpers (lines `23–33`) and consumes external `constexpr` vocabulary bounds from `namespace vocab` ([config.hpp](../../../../core/include/config.hpp), included via [parser.hpp](../../../../core/include/parser.hpp)):

| Symbol | Source | Value | Role in `compress_image.cpp` |
| :--- | :--- | :--- | :--- |
| `vocab::VISUAL_START_ID` | `config.hpp` | `4` | Lower bound of the 256-slot discrete visual codebook (`0x00` maps to `4`). |
| `vocab::VISUAL_END_ID` | `config.hpp` | `259` | Inclusive upper bound of the 256-slot discrete visual codebook (`0xFF` maps to `259`). |

### BMP Container Constants (Inline in `CompressImage::pixels_to_bmp`, lines `80–103`)

| Field / Offset | Value / Formula | Width | Role |
| :--- | :--- | :--- | :--- |
| `row_stride` | `((static_cast<size_t>(width) * 24 + 31) / 32) * 4` | `size_t` | 24-bit scanline byte stride rounded up to a 4-byte boundary. |
| `pad_bytes` | `row_stride - (static_cast<size_t>(width) * 3)` | `size_t` | Zero-fill padding bytes appended per scanline (`0..3` bytes). |
| `pixel_offset` | `54` | `uint32_t` | Byte offset from start of file to pixel data (`14`-byte file header + `40`-byte DIB header). |
| File signature | `'B'`, `'M'` | `2` bytes | `file_header[0..1]` BMP magic bytes. |
| DIB header size | `40` | `uint32_t` | `BITMAPINFOHEADER` size at `info_header[0]`. |
| Color planes | `1` | `uint16_t` | `info_header[12]`. |
| Bits per pixel | `24` | `uint16_t` | `info_header[14]` (24-bit RGB). |
| Compression | `0` | `uint32_t` | `info_header[16]` (`BI_RGB` uncompressed). |
| Print resolution | `2835` | `int32_t` | `info_header[24]` and `info_header[28]` (`72` DPI in pixels per meter). |

---

## 4. Functions, Methods & Kernels Reference

All functions below are implemented in `compress_image.cpp`: three internal-linkage helpers in the anonymous namespace (`lines 23–33`) and four `public` `static` methods on `CompressImage` (`lines 35–135`). No CUDA `__global__` or `__device__` kernels exist in this file.

### `(anonymous namespace)::write_little_u16`

- **Signature (line `24`):**
  ```cpp
  void write_little_u16(uint8_t* destination, uint16_t value)
  ```
- **Parameters:** `destination` — target byte pointer (at least 2 writable bytes); `value` — 16-bit unsigned integer.
- **Return Value:** `void`.
- **Behavior:** Copies `sizeof(uint16_t)` bytes from `&value` into `destination` via `std::memcpy`, avoiding unaligned pointer-cast UB on a little-endian host.

### `(anonymous namespace)::write_little_u32`

- **Signature (line `27`):**
  ```cpp
  void write_little_u32(uint8_t* destination, uint32_t value)
  ```
- **Parameters:** `destination` — target byte pointer (at least 4 writable bytes); `value` — 32-bit unsigned integer.
- **Return Value:** `void`.
- **Behavior:** Copies `sizeof(uint32_t)` bytes from `&value` into `destination` via `std::memcpy`.

### `(anonymous namespace)::write_little_i32`

- **Signature (line `30`):**
  ```cpp
  void write_little_i32(uint8_t* destination, int32_t value)
  ```
- **Parameters:** `destination` — target byte pointer (at least 4 writable bytes); `value` — 32-bit signed integer.
- **Return Value:** `void`.
- **Behavior:** Copies `sizeof(int32_t)` bytes from `&value` into `destination` via `std::memcpy`.

### `CompressImage::tokens_to_pixels`

- **Signature (line `35`):**
  ```cpp
  std::vector<uint8_t> CompressImage::tokens_to_pixels(const std::vector<uint32_t>& tokens)
  ```
- **Parameters:**
  - `tokens`: Input sequence of discrete token IDs.
- **Return Value:** `std::vector<uint8_t>` — decoded byte buffer of length `tokens.size()`.
- **Control Flow & Edge-Case Guards (lines `36–47`):**
  1. Reserves `pixels.reserve(tokens.size())`.
  2. For each `uint32_t tok_id` in `tokens`:
     - If `tok_id >= vocab::VISUAL_START_ID && tok_id <= vocab::VISUAL_END_ID`, appends `static_cast<uint8_t>(tok_id - vocab::VISUAL_START_ID)`.
     - Otherwise appends `0` to prevent underflow or invalid byte conversion for non-visual tokens.

### `CompressImage::pixels_to_tokens`

- **Signature (line `50`):**
  ```cpp
  std::vector<uint32_t> CompressImage::pixels_to_tokens(const std::vector<uint8_t>& pixels)
  ```
- **Parameters:**
  - `pixels`: Raw interleaved RGB pixel bytes (`[0..255]`).
- **Return Value:** `std::vector<uint32_t>` — discrete visual token IDs of length `pixels.size()`.
- **Control Flow (lines `51–58`):**
  1. Reserves `tokens.reserve(pixels.size())`.
  2. Maps each `uint8_t b` to `vocab::VISUAL_START_ID + static_cast<uint32_t>(b)` (`[4..259]`).

### `CompressImage::pixels_to_bmp`

- **Signature (lines `61–64`):**
  ```cpp
  bool CompressImage::pixels_to_bmp(const std::vector<uint8_t>& pixels,
                                    int width,
                                    int height,
                                    const std::filesystem::path& file_path)
  ```
- **Parameters:**
  - `pixels`: Top-down interleaved RGB buffer (`R, G, B` byte order, `3` bytes per pixel).
  - `width`: Image width in pixels (`> 0`).
  - `height`: Image height in pixels (`> 0`).
  - `file_path`: Destination path for the generated `.bmp` file.
- **Return Value:** `bool` — `true` if `out.good()` after writing headers and all scanlines; `false` on validation failure or file I/O failure.
- **Control Flow & Edge-Case Guards (lines `65–126`):**
  1. **Dimension & buffer guard (lines `65–67`):** Returns `false` if `width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width * height * 3)`.
  2. **Parent directory creation (lines `69–72`):** When `!file_path.parent_path().empty()`, calls `std::filesystem::create_directories(file_path.parent_path(), error_code)` using a non-throwing `std::error_code`.
  3. **Stream open (lines `74–77`):** Opens `std::ofstream out(file_path, std::ios::binary)`; returns `false` if `!out`.
  4. **Header encoding (lines `80–103`):**
     - Computes `row_stride`, `pad_bytes`, `image_size = static_cast<uint32_t>(row_stride * height)`, `pixel_offset = 54`, and `file_size = pixel_offset + image_size`.
     - Zero-initializes `file_header[14]` with `'B', 'M'`, writes `file_size` at byte `2` and `pixel_offset` at byte `10`, and writes 14 bytes to `out`.
     - Zero-initializes `info_header[40]`, writes `40`, `width`, `height` (positive = bottom-up), `1` plane, `24` bpp, `0` compression, `image_size`, and `2835` X/Y pixels-per-meter, and writes 40 bytes to `out`.
  5. **Bottom-up BGR scanline serialization (lines `106–124`):**
     - Allocates `std::vector<uint8_t> row_buffer(row_stride, 0)`.
     - Iterates `y` from `height - 1` down to `0`, reading `in_row_start = static_cast<size_t>(y) * width * 3`.
     - Copies each pixel `(r, g, b)` from `pixels` into `row_buffer` in BGR order (`b` at `+0`, `g` at `+1`, `r` at `+2`).
     - Zero-fills `row_buffer[width * 3 + p]` for `p` in `[0, pad_bytes)` and writes `row_stride` bytes to `out`.
  6. Returns `out.good()` (line `126`).

### `CompressImage::tokens_to_bmp`

- **Signature (lines `129–132`):**
  ```cpp
  bool CompressImage::tokens_to_bmp(const std::vector<uint32_t>& tokens,
                                    int width,
                                    int height,
                                    const std::filesystem::path& file_path)
  ```
- **Parameters:**
  - `tokens`: Discrete visual token ID sequence.
  - `width`, `height`, `file_path`: Forwarded unchanged to `pixels_to_bmp`.
- **Return Value:** `bool` — return value of `pixels_to_bmp(pixels, width, height, file_path)`.
- **Control Flow (lines `133–134`):**
  1. Decodes `tokens` via `tokens_to_pixels(tokens)`.
  2. Forwards the resulting pixel buffer and image geometry to `pixels_to_bmp(...)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Memory Ownership & Allocations:** All buffers are host-side `std::vector` objects managed by RAII (`tokens_to_pixels` and `pixels_to_tokens` reserve exact output length upfront; `pixels_to_bmp` allocates a single scanline buffer `row_buffer` of `row_stride` bytes; `tokens_to_bmp` creates one intermediate `std::vector<uint8_t>`). No raw pointers own heap allocations, and no pinned DMA memory, BFC arena memory, VRAM, or CUDA streams/events are used.
- **Thread Safety:** `CompressImage` holds no mutable global or static state. `tokens_to_pixels` and `pixels_to_tokens` are pure and reentrant; `pixels_to_bmp` and `tokens_to_bmp` are thread-safe when writing to distinct `file_path` destinations.
- **Invariants & Assumptions:**
  - `vocab::VISUAL_END_ID - vocab::VISUAL_START_ID + 1 == 256` (enforced via `static_assert` in [config.hpp](../../../../core/include/config.hpp)) guarantees a lossless 1:1 bijection over `[0..255]`.
  - **Little-endian host representation:** `write_little_u16`, `write_little_u32`, and `write_little_i32` copy host integer bytes directly via `std::memcpy`, assuming a little-endian host CPU as expected by the BMP format.
  - **Signed arithmetic & 32-bit size bounds:** On line `65`, `width * height * 3` is multiplied in signed `int` before conversion to `size_t`, and `file_size` (`54 + image_size`) is stored in `uint32_t`, assuming valid image dimensions where `width * height * 3` does not overflow `int` and total BMP size fits within `uint32_t`.
  - **Input pixel layout:** `pixels_to_bmp` assumes top-down, tightly packed 3-channel RGB input (`3 * width * height` bytes) and outputs bottom-up 24-bit BGR scanlines padded to 4-byte multiples.

---

## 6. Cross-References

- **Source File:** [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)
- **Paired Header & Doc:** [compress_image.hpp](../../../../core/include/compressor/compress_image.hpp) | [compress_image_documentation.md](../../include/compressor/compress_image_documentation.md)
- **Symmetrical Decompressor Source & Header Doc:** [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp) | [decompress_image.hpp](../../../../core/include/decompressor/decompress_image.hpp) | [decompress_image_documentation.md](../../include/decompressor/decompress_image_documentation.md)
- **Vocabulary & Parser Dependencies:** [parser.hpp](../../../../core/include/parser.hpp) ([parser_documentation.md](../../include/parser_documentation.md)) | [config.hpp](../../../../core/include/config.hpp) ([config_documentation.md](../../include/config_documentation.md))
- **Verification Suite:** [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
