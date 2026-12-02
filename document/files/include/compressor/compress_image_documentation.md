<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `compress_image.hpp` — Visual Token & RGB-to-BMP Codec Interface

- **Source File:** `core/include/compressor/compress_image.hpp` ([View Source](../../../../core/include/compressor/compress_image.hpp))
- **Line Count:** `43` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<cstdint>`, `<vector>`)
- **Subsystem:** Multimodal Output Codecs — Visual Compressor (`CompressImage`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A declaration-only C++ header defining the stateless utility class `CompressImage`, which declares four `static` conversion and BMP serialization methods for Axiom's discrete visual modality.
- **What it does:** Declares lossless byte-level mapping between interleaved RGB pixel bytes (`[0..255]`) and discrete visual token IDs (`[vocab::VISUAL_START_ID..vocab::VISUAL_END_ID]`), along with 24-bit uncompressed Windows BMP file serialization from raw pixels or visual token sequences.
- **How it works:** Exposes a narrow public interface depending only on `<cstdint>`, `<filesystem>`, and `<vector>`, while [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp) implements the token offset arithmetic (`vocab::VISUAL_START_ID = 4`, `vocab::VISUAL_END_ID = 259` from [config.hpp](../../../../core/include/config.hpp)) and emits a 14-byte `'B''M'` file header, a 40-byte `BITMAPINFOHEADER`, and bottom-up BGR scanlines padded to 4-byte row boundaries.
- **Why it exists:** Provides deterministic, dependency-free round-trip conversion between Axiom's visual vocabulary slots (`4..259`) and standard 24-bit uncompressed `.bmp` image files for synthesis, inspection, and verification (`Gate 6` in [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)).

---

## 2. Dependencies & Includes

### Standard Library Headers (`compress_image.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<cstdint>` | `17` | Fixed-width integer types `uint8_t` and `uint32_t` |
| `<filesystem>` | `18` | `std::filesystem::path` for target `.bmp` file paths |
| `<vector>` | `19` | `std::vector<uint8_t>` pixel arrays and `std::vector<uint32_t>` token buffers |

### Project & Third-Party Headers

- **In `compress_image.hpp`:** No project headers or third-party headers are included directly.
- **In paired [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp):** Includes `<cmath>`, `<cstring>`, `<fstream>`, `<iostream>`, and `../../include/parser.hpp` (bringing in `vocab::VISUAL_START_ID` and `vocab::VISUAL_END_ID` from [config.hpp](../../../../core/include/config.hpp)).

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_compress_image` | `14–15`, `42` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros & Constants

- `include_compress_image` (lines `14–15`, `42`): Header guard macro.
- **Comment-Referenced Vocabulary Bounds** (defined externally in `namespace vocab` inside [config.hpp](../../../../core/include/config.hpp)):
  - `vocab::VISUAL_START_ID` (`4`): Lower bound of the 256-slot discrete visual byte codebook.
  - `vocab::VISUAL_END_ID` (`259`): Upper bound of the 256-slot discrete visual byte codebook (`VISUAL_END_ID - VISUAL_START_ID + 1 == 256`).

### Types & Classes

| Symbol | Kind | Lines | Description |
| :--- | :--- | :--- | :--- |
| `CompressImage` | `class` | `21–40` | Stateless utility class containing only `public` `static` codec methods. Declares no fields, no explicit constructors/destructors, and no templates or `static_assert` statements. |

---

## 4. Functions, Methods & Kernels Reference

All four methods are `public` `static` member functions of `CompressImage`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `CompressImage::pixels_to_bmp`

- **Signature (lines `24–27`):**
  ```cpp
  static bool pixels_to_bmp(const std::vector<uint8_t>& pixels,
                            int width,
                            int height,
                            const std::filesystem::path& file_path);
  ```
- **Parameters:**
  - `pixels`: Top-down interleaved RGB byte array (`3` bytes per pixel: `R, G, B`).
  - `width`: Image width in pixels (must be `> 0`).
  - `height`: Image height in pixels (must be `> 0`).
  - `file_path`: Destination path for the generated 24-bit uncompressed BMP file.
- **Return Value:** `bool` — `true` when validation, file creation, and all header/scanline writes succeed (`out.good()`); `false` otherwise.
- **Behavior & Guards (implemented in [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)):**
  1. Validates `width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width * height * 3)` and returns `false` on failure.
  2. Creates missing parent directories via `std::filesystem::create_directories` (ignoring errors through `std::error_code`) and opens `file_path` in `std::ios::binary` mode.
  3. Computes 4-byte-aligned `row_stride = ((width * 24 + 31) / 32) * 4`, writes a 14-byte BMP file header (`'B'`, `'M'`, `file_size`, `pixel_offset = 54`) and a 40-byte `BITMAPINFOHEADER` (`24` bpp, `BI_RGB = 0`, positive bottom-up `height`, `2835` px/m resolution).
  4. Iterates rows from `y = height - 1` down to `0`, swizzling each RGB triplet to BGR order (`[b, g, r]`), zero-filling `pad_bytes` at row end, and writing `row_stride` bytes per scanline.

### `CompressImage::tokens_to_bmp`

- **Signature (lines `30–33`):**
  ```cpp
  static bool tokens_to_bmp(const std::vector<uint32_t>& tokens,
                            int width,
                            int height,
                            const std::filesystem::path& file_path);
  ```
- **Parameters:**
  - `tokens`: Sequence of discrete visual token IDs expected in `[vocab::VISUAL_START_ID..vocab::VISUAL_END_ID]`.
  - `width`, `height`, `file_path`: Forwarded verbatim to `pixels_to_bmp`.
- **Return Value:** `bool` — result of `pixels_to_bmp(pixels, width, height, file_path)`.
- **Behavior & Guards (implemented in [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)):**
  - Calls `tokens_to_pixels(tokens)` and forwards the resulting byte buffer to `pixels_to_bmp`.

### `CompressImage::tokens_to_pixels`

- **Signature (line `36`):**
  ```cpp
  static std::vector<uint8_t> tokens_to_pixels(const std::vector<uint32_t>& tokens);
  ```
- **Parameters:**
  - `tokens`: Input visual token sequence.
- **Return Value:** `std::vector<uint8_t>` — decoded RGB byte sequence of length `tokens.size()`.
- **Behavior & Guards (implemented in [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)):**
  - Pre-allocates `pixels.reserve(tokens.size())`.
  - Translates tokens within `[vocab::VISUAL_START_ID, vocab::VISUAL_END_ID]` (`[4, 259]`) to `static_cast<uint8_t>(tok_id - vocab::VISUAL_START_ID)`.
  - **Edge-case guard:** Tokens outside `[vocab::VISUAL_START_ID, vocab::VISUAL_END_ID]` emit `0`.

### `CompressImage::pixels_to_tokens`

- **Signature (line `39`):**
  ```cpp
  static std::vector<uint32_t> pixels_to_tokens(const std::vector<uint8_t>& pixels);
  ```
- **Parameters:**
  - `pixels`: Raw RGB pixel bytes (`[0..255]`).
- **Return Value:** `std::vector<uint32_t>` — discrete visual token IDs of length `pixels.size()`.
- **Behavior & Guards (implemented in [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)):**
  - Pre-allocates `tokens.reserve(pixels.size())` and maps each byte `b` to `vocab::VISUAL_START_ID + static_cast<uint32_t>(b)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** Pure CPU/host value semantics (`std::vector` returned by value, `const` reference parameters). Aside from a single temporary `row_buffer` of size `row_stride` inside `pixels_to_bmp`, no extra heap buffers are retained and no GPU/VRAM, pinned DMA, or CUDA stream resources are involved.
- **Thread Safety:** Stateless and reentrant for `tokens_to_pixels` and `pixels_to_tokens`; `pixels_to_bmp` and `tokens_to_bmp` are thread-safe across distinct output paths.
- **Invariants & Assumptions:**
  - `vocab::VISUAL_END_ID - vocab::VISUAL_START_ID + 1 == 256` (asserted in [config.hpp](../../../../core/include/config.hpp)) ensures a bijective mapping across all 256 byte values (`0x00..0xFF`).
  - `pixels_to_bmp` assumes top-down 3-channel RGB input of at least `width * height * 3` bytes, little-endian host representation for `std::memcpy` header writes, and dimensions small enough that `width * height * 3` does not overflow signed `int` and `54 + row_stride * height` fits in `uint32_t`.

---

## 6. Cross-References

- **Source Header:** [compress_image.hpp](../../../../core/include/compressor/compress_image.hpp)
- **Paired Implementation:** [compress_image.cpp](../../../../core/util/compressor/compress_image.cpp)
- **Symmetrical Decompressor Header & Doc:** [decompress_image.hpp](../../../../core/include/decompressor/decompress_image.hpp) | [decompress_image_documentation.md](../decompressor/decompress_image_documentation.md)
- **Vocabulary Configuration & Test Suite:** [config.hpp](../../../../core/include/config.hpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
