<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_image.hpp` — Image Container Decoder & `DecodedImage` Payload Interface

- **Source File:** `core/include/decompressor/decompress_image.hpp` ([View Source](../../../../core/include/decompressor/decompress_image.hpp))
- **Line Count:** `42` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<cstdint>`, `<vector>`)
- **Subsystem:** Multimodal Ingestion — Image Decompressor (`DecompressImage`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A C++ header declaring the `DecodedImage` result struct and the stateless `DecompressImage` utility class for decoding still-image files.
- **What it does:** Provides a unified format-dispatching decoder (`decode_image`) plus format-specific parsers (`decompress_png`, `decompress_jpeg`, `decompress_bmp`, `decompress_webp`) returning image geometry, channel count, bitstream-vs-pixel status, validity, and byte payload in `DecodedImage`.
- **How it works:** Keeps `<cstdint>`, `<filesystem>`, and `<vector>` as its only header dependencies while delegating implementation to [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp). `decode_image` calls `Identifier::identify(file_path)` and routes `BMP`, `PNG`, `WEBP`, and `JPEG` files: `BMP` and standard 8-bit non-interlaced `PNG` decode into top-down 3-channel RGB pixel arrays (`compressed_bitstream = false`), whereas `JPEG`, `WEBP`, and non-RGB-decoded `PNG` variants preserve the validated compressed bitstream (`compressed_bitstream = true`).
- **Why it exists:** Bridges on-disk raster image formats with Axiom's visual ingestion and round-trip codec testing (`Gate 6` in [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)) without external imaging frameworks such as `stb_image`, `libpng`, or `libjpeg`.

---

## 2. Dependencies & Includes

### Standard Library Headers (`decompress_image.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<cstdint>` | `17` | `uint8_t` element type for `DecodedImage::pixels` |
| `<filesystem>` | `18` | `std::filesystem::path` input file path parameter |
| `<vector>` | `19` | `std::vector<uint8_t>` pixel/bitstream buffer in `DecodedImage` |

### Project & Third-Party Headers

- **In `decompress_image.hpp`:** No project headers or third-party headers are included directly.
- **In paired [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp):** Includes `Identifier.hpp` (`Identifier::identify`, `FileFormat`), `<zlib.h>` (`uncompress` for PNG `IDAT` inflation), `<algorithm>`, `<cmath>`, `<cstring>`, `<fstream>`, and `<iostream>`.

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_decompress_image` | `14–15`, `42` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros

- `include_decompress_image` (lines `14–15`, `42`): Header guard macro.

### `struct DecodedImage` (lines `21–28`)

Result aggregate carrying decoded dimensions, format flags, and pixel or bitstream bytes:

| Field | Type & Default | Line | Description |
| :--- | :--- | :--- | :--- |
| `width` | `int = 0` | `22` | Image width in pixels (`1..32768` validated for BMP and PNG; parsed from SOF/VP8 headers for JPEG/WEBP). |
| `height` | `int = 0` | `23` | Image height in pixels (`1..32768` validated for BMP and PNG; parsed from SOF/VP8 headers for JPEG/WEBP). |
| `channels` | `int = 0` | `24` | Channel count; header comment notes `3 = RGB, 1 = Grayscale, 4 = RGBA`. All four parsers in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp) normalize `channels` to `3` on valid outputs. |
| `compressed_bitstream` | `bool = false` | `25` | `false` when `pixels` contains uncompressed top-down 3-channel RGB bytes (`BMP` and decoded 8-bit non-interlaced `PNG`); `true` when `pixels` holds a compressed bitstream (`JPEG`, `WEBP`, or fallback `PNG`). |
| `pixels` | `std::vector<uint8_t> {}` | `26` | Raw RGB pixel bytes (`BMP`/`PNG`) or compressed bitstream (`JPEG`/`WEBP`). |
| `is_valid` | `bool = false` | `27` | `true` only when container signature/dimension validation succeeds. |

### `class DecompressImage` (lines `30–40`)

Stateless utility class exposing five `public` `static` decoding methods; declares no fields, templates, or `static_assert` statements.

---

## 4. Functions, Methods & Kernels Reference

All five methods are `public` `static` member functions of `DecompressImage`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `DecompressImage::decode_image`

- **Signature (line `33`):**
  ```cpp
  static DecodedImage decode_image(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to an image file on disk.
- **Return Value:** `DecodedImage` — parsed metadata and pixel/bitstream payload, or `DecodedImage{}` (`is_valid = false`) on unsupported/corrupt input.
- **Behavior & Guards (implemented in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)):**
  - Invokes `Identifier::identify(file_path)` and switches on `info.format`:
    - `FileFormat::BMP` → `decompress_bmp(file_path)`
    - `FileFormat::PNG` → `decompress_png(file_path)`
    - `FileFormat::WEBP` → `decompress_webp(file_path)`
    - `FileFormat::JPEG` → `decompress_jpeg(file_path)`
    - `default` (including `GIF`, `TIFF`, or non-image files) → returns `DecodedImage{}`.

### `DecompressImage::decompress_png`

- **Signature (line `36`):**
  ```cpp
  static DecodedImage decompress_png(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a `.png` file.
- **Return Value:** `DecodedImage` with `channels = 3`.
- **Behavior & Guards (implemented in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)):**
  1. Requires at least `33` bytes, verifies the 8-byte PNG signature (`0x89 'P' 'N' 'G' 0x0D 0x0A 0x1A 0x0A`), and checks that the first chunk is a 13-byte `IHDR` with dimensions in `[1..32768]`.
  2. Concatenates `IDAT` chunks up to `IEND`.
  3. For non-interlaced (`interlace_method == 0`) 8-bit (`bit_depth == 8`) color types `0` (grayscale), `2` (RGB), `4` (gray+alpha), and `6` (RGBA) whose expected inflated scanline size is `<= 256 MiB`, decompresses via zlib `uncompress()`, reverses PNG scanline filters (`0` None, `1` Sub, `2` Up, `3` Average, `4` Paeth via `paeth_predictor`), converts to 3-channel RGB (`compressed_bitstream = false`), and sets `is_valid = true`.
  4. If the PNG uses unsupported bit depth/interlacing/color type (e.g., indexed palette) or zlib inflation does not match expected size, stores the raw PNG buffer with `compressed_bitstream = true` and `is_valid = true`.

### `DecompressImage::decompress_jpeg`

- **Signature (line `37`):**
  ```cpp
  static DecodedImage decompress_jpeg(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a `.jpg` / `.jpeg` file.
- **Return Value:** `DecodedImage` with `compressed_bitstream = true` when valid.
- **Behavior & Guards (implemented in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)):**
  1. Validates `buffer.size() >= 4` and JPEG SOI bytes (`0xFF 0xD8`).
  2. Walks JPEG marker segments until `EOI` (`0xD9`) or `SOF0` (`0xC0`, Baseline) / `SOF2` (`0xC2`, Progressive) to read `height` and `width`.
  3. Rejects JPEGs lacking valid `width > 0 && height > 0` (`return DecodedImage{}`), otherwise moves the raw JPEG buffer into `pixels`, sets `channels = 3`, `compressed_bitstream = true`, and `is_valid = true`.

### `DecompressImage::decompress_bmp`

- **Signature (line `38`):**
  ```cpp
  static DecodedImage decompress_bmp(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a `.bmp` file.
- **Return Value:** `DecodedImage` with top-down 3-channel RGB bytes (`compressed_bitstream = false`) when valid.
- **Behavior & Guards (implemented in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)):**
  1. Validates `'B' 'M'` signature, `dib_size >= 40`, uncompressed `compression == 0` (rejects RLE/bitfields/OS2), `width` in `[1..32768]`, non-zero `height` (`!= INT32_MIN`, `abs(height) <= 32768`), and `bpp` in `{8, 24, 32}`.
  2. Guards against header-inflated allocation bombs by verifying `pixel_offset >= 54`, `pixel_offset <= file_size`, and `row_stride * height <= file_size - pixel_offset`.
  3. Reads padded BMP rows, normalizes bottom-up (`height > 0`) vs. top-down (`height < 0`) orientation, swizzles BGR/BGRA or expands 8-bit grayscale to top-down RGB (`channels = 3`), and sets `is_valid = true`.

### `DecompressImage::decompress_webp`

- **Signature (line `39`):**
  ```cpp
  static DecodedImage decompress_webp(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a `.webp` file.
- **Return Value:** `DecodedImage` with `compressed_bitstream = true` when valid.
- **Behavior & Guards (implemented in [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)):**
  1. Validates `buffer.size() >= 30` and `"RIFF"` / `"WEBP"` container signatures.
  2. Parses dimensions from `"VP8 "` (`0x9D 0x01 0x2A` sync), `"VP8L"` (`0x2F` signature), or `"VP8X"` extended chunk headers; rejects if `width <= 0 || height <= 0`.
  3. Moves raw WebP bytes into `pixels` and sets `channels = 3`, `compressed_bitstream = true`, `is_valid = true`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** All operations run on CPU/host memory with `DecodedImage` owning `std::vector<uint8_t> pixels`. No GPU/VRAM, pinned host allocations, BFC arena memory, or CUDA streams are used.
- **Allocation Bounds:** `decompress_bmp` checks `row_stride * height <= file_size - pixel_offset` prior to allocating `width * height * 3`; `decompress_png` enforces `<= 32768` per dimension and caps zlib inflation buffer size at `256 MiB`.
- **Thread Safety:** `DecompressImage` holds no mutable static or instance state; concurrent calls are thread-safe.
- **Invariants:**
  - Callers MUST inspect `is_valid` before reading `pixels`, and inspect `compressed_bitstream` to distinguish raw `width * height * 3` RGB arrays (`false`) from raw container bitstreams (`true`) before feeding `CompressImage::pixels_to_tokens` or `CompressImage::pixels_to_bmp`.

---

## 6. Cross-References

- **Source Header:** [decompress_image.hpp](../../../../core/include/decompressor/decompress_image.hpp)
- **Paired Implementation:** [decompress_image.cpp](../../../../core/util/decompressor/decompress_image.cpp)
- **Symmetrical Compressor Header & Doc:** [compress_image.hpp](../../../../core/include/compressor/compress_image.hpp) | [compress_image_documentation.md](../compressor/compress_image_documentation.md)
- **Dispatch & Call Sites:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [parser.cpp](../../../../core/util/parser.cpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
