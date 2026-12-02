<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `decompress_document.hpp` — Unified Text, Markdown, PDF & DOCX Extraction Interface

- **Source File:** `core/include/decompressor/decompress_document.hpp` ([View Source](../../../../core/include/decompressor/decompress_document.hpp))
- **Line Count:** `32` lines
- **Language / Standard:** C++23 (`g++ -std=c++23` per `core/Makefile`; compatible with C++17+ `<filesystem>`, `<string>`)
- **Subsystem:** Multimodal Ingestion — Document Text Extractor (`DecompressDocument`)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A minimal C++ header declaring the stateless `DecompressDocument` class, which exposes five `static` document text-extraction entry points.
- **What it does:** Provides a unified text-extraction dispatcher (`extract_text`) alongside specialized format readers (`decompress_pdf`, `decompress_docx`, `decompress_text`, `decompress_markdown`) returning UTF-8 `std::string` content.
- **How it works:** Decouples callers from ZIP/PDF parsing and zlib decompression details by including only `<filesystem>` and `<string>` in the header while implementing parsing in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp). `extract_text` identifies the file format via `Identifier::identify(file_path)` and dispatches across `PDF`, `DOCX`, `MD`, and plain-text/code formats (`TXT`, `JSON`, `CSV`, `LOG`, `CODE`).
- **Why it exists:** Serves as the primary textual ingestion bridge feeding Byte-Level BPE tokenization in [parser.cpp](../../../../core/util/parser.cpp) and document content inspection in [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp), ensuring corrupted or binary-disguised documents are filtered before reaching the vocabulary/token stream.

---

## 2. Dependencies & Includes

### Standard Library Headers (`decompress_document.hpp`)

| Header | Line | Purpose in Declaration |
| :--- | :--- | :--- |
| `<filesystem>` | `17` | `std::filesystem::path` input file path parameter |
| `<string>` | `18` | `std::string` extracted UTF-8 text return type |

### Project & Third-Party Headers

- **In `decompress_document.hpp`:** No project headers or third-party headers are included directly.
- **In paired [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp):** Includes `Identifier.hpp` (`Identifier::identify`, `FileFormat`), `<zlib.h>` (for `/FlateDecode` PDF streams and Deflate-compressed DOCX XML entries), and standard library headers (`<algorithm>`, `<cctype>`, `<cstdint>`, `<cstdlib>`, `<cstring>`, `<fstream>`, `<iostream>`, `<sstream>`, `<unordered_map>`, `<vector>`). No MuPDF or external document SDK is used.

### Preprocessor Macros

| Macro | Lines | Role |
| :--- | :--- | :--- |
| `include_decompress_document` | `14–15`, `32` | Traditional `#ifndef` / `#define` header include guard |

---

## 3. Constants, Macros, Types & Data Structures

### Macros

- `include_decompress_document` (lines `14–15`, `32`): Header guard macro.

### Types & Classes

| Symbol | Kind | Lines | Description |
| :--- | :--- | :--- | :--- |
| `DecompressDocument` | `class` | `20–30` | Stateless utility class exposing only `public` `static` document extraction functions. Declares no member fields, custom constructors/destructors, templates, or `static_assert` checks. |

---

## 4. Functions, Methods & Kernels Reference

All five methods are `public` `static` member functions of `DecompressDocument`. No CUDA `__global__` or `__device__` kernels exist in this file.

### `DecompressDocument::extract_text`

- **Signature (line `23`):**
  ```cpp
  static std::string extract_text(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to any supported text, code, markup, PDF, or DOCX file.
- **Return Value:** `std::string` — extracted UTF-8 text, or `""` when the file is unreadable, unrecognized, or rejected as non-text.
- **Behavior & Guards (implemented in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)):**
  - Calls `Identifier::identify(file_path)` and dispatches on `info.format`:
    - `FileFormat::PDF` → `decompress_pdf(file_path)`
    - `FileFormat::DOCX` → `decompress_docx(file_path)`
    - `FileFormat::MD` → `decompress_markdown(file_path)`
    - `FileFormat::TXT`, `FileFormat::JSON`, `FileFormat::CSV`, `FileFormat::LOG`, `FileFormat::CODE` → `decompress_text(file_path)`
    - `default` → returns `""`.

### `DecompressDocument::decompress_pdf`

- **Signature (line `26`):**
  ```cpp
  static std::string decompress_pdf(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a PDF file.
- **Return Value:** `std::string` — extracted text and symbols from PDF content streams, or `""` on I/O failure or empty/unparseable content.
- **Behavior & Guards (implemented in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)):**
  1. Reads the raw PDF bytes (`""` returned if open fails or file is empty).
  2. Scans for standalone `stream` / `endstream` blocks, validates direct `/Length` bounds when present, and skips embedded image stream dictionaries (`is_image_dictionary`).
  3. Inflates `/FlateDecode` streams via zlib (or extracts unfiltered streams), parses `/ToUnicode` CMaps (`beginbfchar` / `beginbfrange`) for literal/hex glyph resolution, and extracts text operators (`extract_pdf_text`) across all collected streams.

### `DecompressDocument::decompress_docx`

- **Signature (line `27`):**
  ```cpp
  static std::string decompress_docx(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a `.docx` OpenXML ZIP archive.
- **Return Value:** `std::string` — extracted paragraph/table-formatted text with decoded XML entities, or `""` on failure.
- **Behavior & Guards (implemented in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)):**
  1. Searches the ZIP tail for End-of-Central-Directory (`PK\x05\x06`) and Central Directory (`PK\x01\x02`) records to locate `"word/document.xml"` (supporting Deflate method `8` via zlib and Stored method `0`).
  2. Falls back to scanning local file headers (`PK\x03\x04`) for `"word/*.xml"` entries if no valid EOCD exists, and further falls back to scanning uncompressed `<w:t` XML directly when ZIP headers are absent.
  3. Walks XML runs via `extract_docx_xml`: joins consecutive `<w:t>` runs without inserting spurious mid-word spaces, decodes named (`&amp;`, `&lt;`, `&gt;`, `&quot;`, `&apos;`, `&nbsp;`) and numeric (`&#...;` / `&#x...;`) XML entities, and maps `</w:p>`, `<w:br>`, `<w:cr>`, `<w:tab>`, and `</w:tc>` to newlines/tabs/spaces.

### `DecompressDocument::decompress_text`

- **Signature (line `28`):**
  ```cpp
  static std::string decompress_text(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a plain-text, CSV, JSON, log, or source-code file.
- **Return Value:** `std::string` — normalized text content without leading UTF-8 BOM, or `""` on unreadable or binary content.
- **Behavior & Guards (implemented in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)):**
  1. Opens `file_path` in `std::ios::binary` mode and reads into `std::string`.
  2. Guards with `looks_like_text(content)`, returning `""` if binary payloads carry a `.txt` or text extension.
  3. Strips any leading 3-byte UTF-8 BOM (`0xEF 0xBB 0xBF`).

### `DecompressDocument::decompress_markdown`

- **Signature (line `29`):**
  ```cpp
  static std::string decompress_markdown(const std::filesystem::path& file_path);
  ```
- **Parameters:** `file_path` — path to a Markdown (`.md`) file.
- **Return Value:** `std::string` — extracted UTF-8 Markdown content, or `""` on failure/binary input.
- **Behavior & Guards (implemented in [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)):**
  - Delegates directly to `decompress_text(file_path)`, applying the same binary rejection and UTF-8 BOM stripping while preserving Markdown formatting.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Host Memory:** Pure CPU/host value semantics returning `std::string` by value. No raw pointers, manual heap allocations, pinned DMA buffers, BFC arenas, VRAM allocations, or CUDA streams are used.
- **Thread Safety:** `DecompressDocument` carries zero mutable global or instance state; all five functions are reentrant and thread-safe across concurrent file reads.
- **Invariants:**
  - Empty `std::string` (`""`) signals either an empty file, an I/O failure, an unsupported format, or a binary payload rejected by text/container guards.
  - Plain-text ingestion (`decompress_text` / `decompress_markdown`) guarantees that any leading UTF-8 BOM is removed and binary payloads do not leak into the BPE tokenizer ([parser.cpp](../../../../core/util/parser.cpp)).

---

## 6. Cross-References

- **Source Header:** [decompress_document.hpp](../../../../core/include/decompressor/decompress_document.hpp)
- **Paired Implementation:** [decompress_document.cpp](../../../../core/util/decompressor/decompress_document.cpp)
- **Dispatch & Call Sites:** [Identifier.hpp](../../../../core/include/Identifier.hpp) | [parser.cpp](../../../../core/util/parser.cpp) | [axiom_c_api.cpp](../../../../core/src/axiom_c_api.cpp) | [test_decompressor.cpp](../../../../core/test/test_decompressor.cpp)
- **Navigation:** [Files Index](../../README.md) | [Documentation Index](../../../00_INDEX.md)
