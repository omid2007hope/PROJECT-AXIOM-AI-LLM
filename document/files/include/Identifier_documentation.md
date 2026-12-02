<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/Identifier.hpp`

> **Updated as of 2nd December 2026.**

| Property | Value |
| :--- | :--- |
| **Source File** | `core/include/Identifier.hpp` ([View Source](../../../core/include/Identifier.hpp)) |
| **Line Count** | 121 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`) |
| **Subsystem** | Multimodal Asset Identification & Format Routing (`core/include/` + `core/util/`) |

---

## 1. Purpose & Architectural Role

- **What it is:** The C++ header declaring Project Axiom's file-format taxonomy (`FileFormat`), modality routing categories (`ModalityCategory`), inspection metadata record (`IdentifiedFile`), and stateless file-identification utility (`Identifier`).
- **What it does:** Declares static methods to inspect single files or directories (recursively or flat), distinguish formats using magic byte headers with file-extension fallback, map concrete `FileFormat` values to high-level `ModalityCategory` buckets, convert enums to string names, and answer modality predicates (`is_document`, `is_image`, `is_audio`, `is_video`).
- **How it works:** Combines public classification entry points (`identify`, `identify_directory`, `get_modality`, `format_to_string`, `modality_to_string`, and modality predicate helpers) with private two-stage detection helpers (`detect_magic_bytes`, `detect_by_extension`, and `to_lower`), keeping all implementations out-of-line in [identifier.cpp](../../../core/util/identifier.cpp).
- **Why it exists:** Provides a single deterministic front-end contract between raw filesystem assets and Project Axiom's modality-specific decompressor and ingestion layers (`DecompressDocument`, `DecompressImage`, `DecompressVideo`, `DecompressAudio`), decoupling format probing from tokenization in [parser.hpp](../../../core/include/parser.hpp) and [parser.cpp](../../../core/util/parser.cpp).

---

## 2. Dependencies & Includes

### Include Guard

- `#ifndef include_identifier` / `#define include_identifier` / `#endif // include_identifier` ([Identifier.hpp:14-15, 121](../../../core/include/Identifier.hpp#L14-L15))

### System Headers

| Header | Purpose in `Identifier.hpp` |
| :--- | :--- |
| `<cstdint>` | Fixed-width `uint8_t` pointer parameter in `detect_magic_bytes` and `uintmax_t` in `IdentifiedFile::size_bytes`. |
| `<filesystem>` | `std::filesystem::path` parameters and members (`IdentifiedFile::path`, `identify`, `identify_directory`). |
| `<string>` | `std::string` fields, extension arguments, and enum-to-string return values. |
| `<vector>` | `std::vector<IdentifiedFile>` return type for `identify_directory`. |

### Project Headers

| Header | Purpose in `Identifier.hpp` |
| :--- | :--- |
| [`"config.hpp"`](../../../core/include/config.hpp) | Included at line 22; brings project configuration, namespace constants, and `shared_params.h` definitions into downstream translation units. |

### Third-Party Headers & Macros

- None directly included or defined in `Identifier.hpp` (aside from the header guard `include_identifier`).

---

## 3. Constants, Macros, Types & Data Structures

### Macros & Constants

| Symbol | Kind | Value / Definition | Notes |
| :--- | :--- | :--- | :--- |
| `include_identifier` | Preprocessor include guard | Defined at line 15 | Prevents multiple inclusion of `Identifier.hpp`. |

### `enum class FileFormat` ([Identifier.hpp:25-72](../../../core/include/Identifier.hpp#L25-L72))

Scoped enumeration representing 33 distinct file classifications grouped by media/document domain:

| Group | Enumerators | Notes in Source |
| :--- | :--- | :--- |
| **Text & Document (8)** | `TXT`, `MD`, `JSON`, `CSV`, `LOG`, `CODE`, `PDF`, `DOCX` | `CODE` covers `.cpp`, `.hpp`, `.c`, `.h`, `.cu`, `.cuh`, `.py`, `.js`, `.ts`, etc. |
| **Images (6)** | `JPEG`, `PNG`, `BMP`, `WEBP`, `GIF`, `TIFF` | Raster image formats. |
| **Audio (5)** | `WAV`, `OGG`, `MP3`, `FLAC`, `AAC` | Waveform and encoded audio formats. |
| **Video (5)** | `MP4`, `MKV`, `AVI`, `MOV`, `WEBM` | Container video formats. |
| **3D Models (4)** | `OBJ`, `STL`, `GLTF`, `GLB` | Mesh and 3D scene formats. |
| **Archives & Containers (3)** | `ZIP`, `TAR`, `GZ` | Archive/compressed container formats. |
| **Fallback (2)** | `UNKNOWN_BINARY`, `UNKNOWN` | Unrecognized binary files vs. unidentified/invalid inputs. |

### `enum class ModalityCategory` ([Identifier.hpp:74-82](../../../core/include/Identifier.hpp#L74-L82))

Scoped enumeration mapping `FileFormat` values to Project Axiom's ingestion pipelines (7 enumerators):

| Enumerator | Documented Pipeline Role |
| :--- | :--- |
| `DOCUMENT` | Pure text, code, PDF, DOCX — handled by `DecompressDocument`. |
| `IMAGE` | Discrete visual pixels — handled by `DecompressImage`. |
| `VIDEO` | Sequential video frames — handled by `DecompressVideo`. |
| `AUDIO` | Linear PCM waveforms — handled by `DecompressAudio`. |
| `THREE_D` | 3D coordinates & meshes. |
| `ARCHIVE` | Container archives. |
| `UNKNOWN` | Unmapped or invalid modality. |

### `struct IdentifiedFile` ([Identifier.hpp:84-92](../../../core/include/Identifier.hpp#L84-L92))

Value record returned by `Identifier::identify` and collected by `Identifier::identify_directory`:

| Field | Type | Default Initializer | Description |
| :--- | :--- | :--- | :--- |
| `path` | `std::filesystem::path` | `{}` | Filesystem path to the inspected file. |
| `filename` | `std::string` | `{}` | Extracted file name component. |
| `extension` | `std::string` | `{}` | Extracted file extension string. |
| `format` | `FileFormat` | `FileFormat::UNKNOWN` | Detected concrete file format. |
| `modality` | `ModalityCategory` | `ModalityCategory::UNKNOWN` | Mapped high-level modality category. |
| `size_bytes` | `uintmax_t` | `0` | File size in bytes. |
| `is_valid` | `bool` | `false` | Validity indicator (`true` when the target path resolves to a valid identifiable file). |

### `class Identifier` ([Identifier.hpp:94-119](../../../core/include/Identifier.hpp#L94-L119))

Stateless utility class containing no data members and only `static` member functions (9 `public`, 3 `private`). All member functions are declared in `Identifier.hpp` and defined out-of-line in [identifier.cpp](../../../core/util/identifier.cpp).

---

## 4. Functions, Methods & Kernels Reference

> Note: `Identifier.hpp` declares all 12 static methods without inline bodies; their definitions live in [identifier.cpp](../../../core/util/identifier.cpp). No CUDA kernels or free functions are declared in this header.

### Public Static Methods

1. **`static IdentifiedFile Identifier::identify(const std::filesystem::path& filepath)`** ([Identifier.hpp:97](../../../core/include/Identifier.hpp#L97))
   - **Parameters:** `filepath` — filesystem path to inspect.
   - **Returns:** `IdentifiedFile` populated with path metadata, byte size, detected `FileFormat`, `ModalityCategory`, and `is_valid` flag.
   - **Declared Contract:** Single-file identification entry point combining path validation, magic-byte inspection (`detect_magic_bytes`), extension fallback (`detect_by_extension`), and modality classification (`get_modality`). Implementation resides in [identifier.cpp](../../../core/util/identifier.cpp).

2. **`static std::vector<IdentifiedFile> Identifier::identify_directory(const std::filesystem::path& directory_path, bool recursive = true)`** ([Identifier.hpp:100-101](../../../core/include/Identifier.hpp#L100-L101))
   - **Parameters:** `directory_path` — root directory to scan (e.g., `asset_sample/`); `recursive` — whether to descend into subdirectories (defaults to `true`).
   - **Returns:** `std::vector<IdentifiedFile>` containing identification records for files discovered under `directory_path`.
   - **Declared Contract:** Directory scanning front end used prior to bulk tokenization/decompression. Implementation resides in [identifier.cpp](../../../core/util/identifier.cpp).

3. **`static ModalityCategory Identifier::get_modality(FileFormat format)`** ([Identifier.hpp:104](../../../core/include/Identifier.hpp#L104))
   - **Parameters:** `format` — detected `FileFormat` enumerator.
   - **Returns:** Corresponding `ModalityCategory` enumerator (`DOCUMENT`, `IMAGE`, `VIDEO`, `AUDIO`, `THREE_D`, `ARCHIVE`, or `UNKNOWN`).
   - **Declared Contract:** Pure mapping from concrete file format to pipeline routing category. Implementation resides in [identifier.cpp](../../../core/util/identifier.cpp).

4. **`static std::string Identifier::format_to_string(FileFormat format)`** ([Identifier.hpp:105](../../../core/include/Identifier.hpp#L105))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** Human-readable `std::string` representation of `format`.
   - **Declared Contract:** Formatting helper for logging, CLI diagnostics, and telemetry. Implementation resides in [identifier.cpp](../../../core/util/identifier.cpp).

5. **`static std::string Identifier::modality_to_string(ModalityCategory modality)`** ([Identifier.hpp:106](../../../core/include/Identifier.hpp#L106))
   - **Parameters:** `modality` — `ModalityCategory` enumerator.
   - **Returns:** Human-readable `std::string` representation of `modality`.
   - **Declared Contract:** Formatting helper for modality reporting. Implementation resides in [identifier.cpp](../../../core/util/identifier.cpp).

6. **`static bool Identifier::is_document(FileFormat format)`** ([Identifier.hpp:108](../../../core/include/Identifier.hpp#L108))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `true` if `format` belongs to the `DOCUMENT` modality, `false` otherwise.

7. **`static bool Identifier::is_image(FileFormat format)`** ([Identifier.hpp:109](../../../core/include/Identifier.hpp#L109))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `true` if `format` belongs to the `IMAGE` modality, `false` otherwise.

8. **`static bool Identifier::is_audio(FileFormat format)`** ([Identifier.hpp:110](../../../core/include/Identifier.hpp#L110))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `true` if `format` belongs to the `AUDIO` modality, `false` otherwise.

9. **`static bool Identifier::is_video(FileFormat format)`** ([Identifier.hpp:111](../../../core/include/Identifier.hpp#L111))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `true` if `format` belongs to the `VIDEO` modality, `false` otherwise.

### Private Static Methods

10. **`static FileFormat Identifier::detect_magic_bytes(const uint8_t* header, size_t length, const std::string& extension)`** ([Identifier.hpp:114-116](../../../core/include/Identifier.hpp#L114-L116))
    - **Parameters:** `header` — pointer to leading file bytes; `length` — byte count available in `header`; `extension` — disambiguating file extension (e.g., container formats like `ZIP` vs. `DOCX` or RIFF containers).
    - **Returns:** `FileFormat` inferred from header byte signatures (with extension tie-breaking).

11. **`static FileFormat Identifier::detect_by_extension(const std::string& extension)`** ([Identifier.hpp:117](../../../core/include/Identifier.hpp#L117))
    - **Parameters:** `extension` — normalized extension string.
    - **Returns:** `FileFormat` matched by file extension when magic-byte matching is inconclusive or absent (e.g., plain text/code).

12. **`static std::string Identifier::to_lower(std::string str)`** ([Identifier.hpp:118](../../../core/include/Identifier.hpp#L118))
    - **Parameters:** `str` — input string passed by value.
    - **Returns:** Lowercased copy of `str` for case-insensitive extension matching.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Allocations:** `Identifier` is completely stateless (`static`-only methods, zero instance fields). All state lives in value-typed `IdentifiedFile` records (`std::filesystem::path`, `std::string`, scalar fields) returned by value or stored inside `std::vector<IdentifiedFile>`. No heap pointers, custom allocators, CUDA buffers, or file handles are held across calls in the header interface.
- **Default State Safety:** `IdentifiedFile` initializes `format = FileFormat::UNKNOWN`, `modality = ModalityCategory::UNKNOWN`, `size_bytes = 0`, and `is_valid = false`, ensuring unpopulated or failed-lookup records fail closed rather than exposing uninitialized scalars.
- **Thread Safety:** Because `Identifier` exposes no mutable global or class-static state in `Identifier.hpp`, concurrent calls across threads operate solely on caller-provided paths and per-call stack/return storage (subject to filesystem state remaining consistent externally).
- **Modality Routing Invariant:** `ModalityCategory` comments establish the dispatch contract linking `DOCUMENT` -> `DecompressDocument`, `IMAGE` -> `DecompressImage`, `VIDEO` -> `DecompressVideo`, and `AUDIO` -> `DecompressAudio`.

---

## 6. Cross-References

- **Source Header:** [`core/include/Identifier.hpp`](../../../core/include/Identifier.hpp)
- **Paired Implementation:** [`core/util/identifier.cpp`](../../../core/util/identifier.cpp)
- **Included Project Header:** [`core/include/config.hpp`](../../../core/include/config.hpp)
- **Direct Consumers on Disk:**
  - [`core/util/parser.cpp`](../../../core/util/parser.cpp) (bulk multimodal directory ingestion)
  - [`core/src/axiom_c_api.cpp`](../../../core/src/axiom_c_api.cpp)
  - [`core/util/decompressor/decompress_document.cpp`](../../../core/util/decompressor/decompress_document.cpp)
  - [`core/util/decompressor/decompress_image.cpp`](../../../core/util/decompressor/decompress_image.cpp)
  - [`core/util/decompressor/decompress_audio.cpp`](../../../core/util/decompressor/decompress_audio.cpp)
  - [`core/util/decompressor/decompress_video.cpp`](../../../core/util/decompressor/decompress_video.cpp)
  - [`core/test/test_identifier.cpp`](../../../core/test/test_identifier.cpp)
  - [`core/test/test_decompressor.cpp`](../../../core/test/test_decompressor.cpp)
- **Related Architecture Chapters:**
  - [System Architecture & Pipeline](../../02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)
  - [Multimodal Tokenizer & Inference](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
