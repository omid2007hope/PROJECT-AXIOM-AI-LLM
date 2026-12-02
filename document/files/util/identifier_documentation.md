<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/util/identifier.cpp`

> **Updated as of 2nd December 2026.**

| Property | Value |
| :--- | :--- |
| **Source File** | `core/util/identifier.cpp` ([View Source](../../../core/util/identifier.cpp)) |
| **Line Count** | 434 lines |
| **Language / Standard** | C++23 (`-std=c++23` via `core/Makefile`) |
| **Subsystem** | Multimodal Asset Identification & Format Routing (`core/include/` + `core/util/`) |

---

## 1. Purpose & Architectural Role

- **What it is:** The out-of-line C++23 implementation of `class Identifier`, providing all 12 static file-identification, format classification, modality mapping, string conversion, and directory traversal methods declared in [Identifier.hpp](../../../core/include/Identifier.hpp).
- **What it does:** Inspects single files by probing up to 64 leading header bytes (`identify`, `detect_magic_bytes`), falls back to lowercased extension matching (`detect_by_extension`, `to_lower`) for text/source/unprobed container types, enforces binary-vs-text safety so binary data cannot impersonate plain-text formats, scans directories recursively or non-recursively while filtering excluded directories and hidden files (`identify_directory`), and maps `FileFormat` values to `ModalityCategory` predicates and display strings (`get_modality`, `format_to_string`, `modality_to_string`, `is_document`, `is_image`, `is_audio`, `is_video`).
- **How it works:** Opens candidate files in binary mode via `std::ifstream` after non-throwing `std::filesystem` checks, runs a 15-stage signature-and-heuristic pipeline on a 64-byte stack buffer, and produces deterministic lexicographically sorted `std::vector<IdentifiedFile>` outputs for downstream corpus ingestion.
- **Why it exists:** Prevents corrupted or misnamed files from crashing modality-specific decompressors and gives `Parser`, `axiom_c_api`, and the decompressor modules a single deterministic routing source of truth.

---

## 2. Dependencies & Includes

### Project Headers

| Header | Line | Purpose in `identifier.cpp` |
| :--- | :--- | :--- |
| [`"Identifier.hpp"`](../../../core/include/Identifier.hpp) | 14 | Supplies declarations of `FileFormat`, `ModalityCategory`, `IdentifiedFile`, and `class Identifier`. |
| [`"config.hpp"`](../../../core/include/config.hpp) | 15 | Supplies `config::archive_folder` (`"archive"`) and `config::database_folder` (`"database"`) used to prune recursive directory scans. |

### System Headers

| Header | Line | Purpose in `identifier.cpp` |
| :--- | :--- | :--- |
| `<algorithm>` | 17 | `std::sort` for deterministic path ordering in `identify_directory`. |
| `<cctype>` | 18 | `std::tolower` for case-insensitive extension normalization in `to_lower`. |
| `<fstream>` | 19 | `std::ifstream` (`std::ios::binary`) for reading the 64-byte magic header probe in `identify`. |
| `<iostream>` | 20 | Included at line 20 (currently unused in `identifier.cpp`). |

### Third-Party Headers & Macros

- None. `identifier.cpp` includes no third-party headers and defines no preprocessor macros.

---

## 3. Constants, Macros, Types & Data Structures

`identifier.cpp` defines no local macros, constants, enums, structs, classes, typedefs, templates, or `static_assert` checks. It implements `Identifier` using the types declared in [Identifier.hpp](../../../core/include/Identifier.hpp) (`FileFormat`, `ModalityCategory`, `IdentifiedFile`) and namespace constants from [config.hpp](../../../core/include/config.hpp).

### Operational Constants & Probing Rules Embedded in Implementation

| Rule / Literal | Location | Value / Specification | Purpose |
| :--- | :--- | :--- | :--- |
| Header probe buffer | `identify` ([L376](../../../core/util/identifier.cpp#L376)) | `uint8_t header[64] = {0}` | Fixed 64-byte stack buffer for magic-byte and binary/text probing. |
| BMP DIB header sizes | `detect_magic_bytes` ([L65–L66](../../../core/util/identifier.cpp#L65-L66)) | `{12, 40, 52, 56, 64, 108, 124}` | Valid Windows/OS2 DIB header sizes checked alongside `"BM"` and zeroed reserved bytes `header[6..9]` to avoid false positives on text (e.g., `"BMW"`). |
| MPEG frame header masks | `detect_magic_bytes` ([L98–L100](../../../core/util/identifier.cpp#L98-L100)) | Sync `0xFF` + `(header[1] & 0xE0) == 0xE0`, version `!= 1`, layer `!= 0`, bitrate `!= 0xF`, sample rate `!= 3` | Rejects reserved MPEG fields so arbitrary `0xFF 0xEx` binary sequences do not falsely classify as `MP3`. |
| Control-byte threshold | `detect_magic_bytes` ([L141–L151](../../../core/util/identifier.cpp#L141-L151)) | NUL (`0x00`) or `control_bytes * 10 > length` | Classifies content as binary if any NUL byte appears or > 10% of probed bytes are control characters (`< 32`, excluding `\t`, `\n`, `\r`, `\f`). |
| Directory recursion exclusions | `identify_directory` ([L414](../../../core/util/identifier.cpp#L414)) | `config::archive_folder`, `config::database_folder`, `".git"` | Subdirectories pruned via `disable_recursion_pending()` during recursive scans. |

---

## 4. Functions, Methods & Kernels Reference

> All 12 `static` member functions of `class Identifier` declared in [Identifier.hpp](../../../core/include/Identifier.hpp) are defined out-of-line in `identifier.cpp`. No free functions or CUDA kernels exist in this file.

### Private Helper Methods

1. **`std::string Identifier::to_lower(std::string str)`** ([identifier.cpp:22–27](../../../core/util/identifier.cpp#L22-L27))
   - **Parameters:** `str` — string passed by value (typically a file extension).
   - **Returns:** Lowercased copy of `str`.
   - **Control Flow & Guards:** Mutates each `char& c` in place via `static_cast<char>(std::tolower(static_cast<unsigned char>(c)))`. Casting to `unsigned char` prevents undefined behavior in `std::tolower` when `char` is signed and holds high-bit values.

2. **`FileFormat Identifier::detect_magic_bytes(const uint8_t* header, size_t length, const std::string& extension)`** ([identifier.cpp:29–168](../../../core/util/identifier.cpp#L29-L168))
   - **Parameters:** `header` — pointer to leading file bytes; `length` — number of valid bytes read into `header`; `extension` — lowercased file extension (including leading `.`, e.g., `".webm"`).
   - **Returns:** Detected `FileFormat`.
   - **Control Flow & Guards:**
     - **Empty-file guard (`L30–L32`):** If `length == 0`, returns `detect_by_extension(extension)` immediately without reading `header`.
     - **Ordered Magic-Byte Signatures (`L34–L135`):**
       1. **PDF (`L35–L40`):** Scans `i` across `0 <= i` with `i + 5 <= length` for `0x25, 0x50, 0x44, 0x46, '-'` (`"%PDF-"`), allowing leading junk bytes within the probed header window.
       2. **JPEG (`L43–L45`):** Requires `length >= 3` and `header[0..2] == {0xFF, 0xD8, 0xFF}`.
       3. **PNG (`L48–L51`):** Requires `length >= 8` and `header[0..7] == {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}`.
       4. **GIF (`L54–L57`):** Requires `length >= 6` and `"GIF8"` followed by `'7'` or `'9'` and `'a'` (`GIF87a` / `GIF89a`).
       5. **BMP (`L61–L69`):** Requires `length >= 18`, `header[0..1] == {0x42, 0x4D}` (`"BM"`), zeroed reserved bytes `header[6..9] == {0, 0, 0, 0}`, and little-endian `uint32_t dib_size` assembled from `header[14..17]` matching `{12, 40, 52, 56, 64, 108, 124}`.
       6. **RIFF Containers (`L72–L82`):** Requires `length >= 12` and `header[0..3] == "RIFF"`; disambiguates `header[8..11]` as `"WEBP"` (`FileFormat::WEBP`), `"WAVE"` (`FileFormat::WAV`), or `"AVI "` (`FileFormat::AVI`).
       7. **OGG (`L85–L87`):** Requires `length >= 4` and `header[0..3] == {0x4F, 0x67, 0x67, 0x53}` (`"OggS"`).
       8. **FLAC (`L90–L92`):** Requires `length >= 4` and `header[0..3] == {0x66, 0x4C, 0x61, 0x43}` (`"fLaC"`).
       9. **MP3 (`L96–L103`):** Matches `has_id3` (`length >= 5`, `"ID3"`, `header[3] < 0xFF`, `header[4] < 0xFF`) or `has_mpeg_frame` (`length >= 3`, `header[0] == 0xFF`, `(header[1] & 0xE0) == 0xE0`, `((header[1] >> 3) & 0x3) != 1`, `((header[1] >> 1) & 0x3) != 0`, `(header[2] >> 4) != 0xF`, `((header[2] >> 2) & 0x3) != 3`).
       10. **MP4 (`L106–L108`):** Requires `length >= 8` and `header[4..7] == "ftyp"`.
       11. **MKV / WebM (`L111–L116`):** Requires `length >= 4` and EBML header `{0x1A, 0x45, 0xDF, 0xA3}`; returns `FileFormat::WEBM` when `extension == ".webm"`, otherwise `FileFormat::MKV`.
       12. **ZIP / DOCX (`L119–L124`):** Requires `length >= 4` and `{0x50, 0x4B, 0x03, 0x04}` (`PK\x03\x04`); returns `FileFormat::DOCX` when `extension == ".docx"`, otherwise `FileFormat::ZIP`.
       13. **GZIP (`L127–L129`):** Requires `length >= 2` and `{0x1F, 0x8B}`.
       14. **TIFF (`L132–L135`):** Requires `length >= 4` and `{0x49, 0x49, 0x2A, 0x00}` (`"II*\0"`) or `{0x4D, 0x4D, 0x00, 0x2A}` (`"MM\0*"`).
     - **Binary vs. Text Heuristic Fallback (`L137–L167`):**
       - Scans `header[0 .. length - 1]`: sets `is_binary_content = true` and exits loop immediately on `header[i] == 0`; otherwise increments `control_bytes` for bytes `< 32` other than `'\t'`, `'\n'`, `'\r'`, or `'\f'`.
       - Combines `is_binary_content = is_binary_content || (control_bytes * 10 > length)`.
       - If `is_binary_content` is `true`, calls `by_extension = detect_by_extension(extension)`. If `by_extension != FileFormat::UNKNOWN` and `by_extension` is not one of the plain-text formats (`TXT`, `MD`, `JSON`, `CSV`, `LOG`, `CODE`), returns `by_extension` (preserving binary formats without header rules above, e.g., `.tar`, `.mov`, `.aac`, `.glb`, `.stl`, `.obj`); otherwise returns `FileFormat::UNKNOWN_BINARY` so binary files never enter text processing.
       - If `is_binary_content` is `false`, returns `detect_by_extension(extension)`.

3. **`FileFormat Identifier::detect_by_extension(const std::string& extension)`** ([identifier.cpp:170–224](../../../core/util/identifier.cpp#L170-L224))
   - **Parameters:** `extension` — lowercased extension string (including leading dot).
   - **Returns:** Matching `FileFormat`, or `FileFormat::UNKNOWN` if unrecognized.
   - **Control Flow & Exact Extension Table:**
     - **Documents:** `.txt` / `.text` -> `TXT`; `.md` / `.markdown` -> `MD`; `.json` -> `JSON`; `.csv` -> `CSV`; `.log` -> `LOG`; `.pdf` -> `PDF`; `.docx` -> `DOCX`.
     - **Source Code & Config (`FileFormat::CODE`):** `.c`, `.cpp`, `.cc`, `.cxx`, `.h`, `.hpp`, `.cu`, `.cuh`, `.py`, `.js`, `.ts`, `.rs`, `.go`, `.java`, `.sh`, `.bat`, `.ps1`, `.sql`, `.html`, `.htm`, `.xml`, `.yaml`, `.yml`, `.ini`, `.cfg`, `.conf`.
     - **Images:** `.jpg` / `.jpeg` -> `JPEG`; `.png` -> `PNG`; `.bmp` -> `BMP`; `.webp` -> `WEBP`; `.gif` -> `GIF`; `.tif` / `.tiff` -> `TIFF`.
     - **Audio:** `.wav` -> `WAV`; `.ogg` -> `OGG`; `.mp3` -> `MP3`; `.flac` -> `FLAC`; `.aac` / `.m4a` -> `AAC`.
     - **Video:** `.mp4` / `.m4v` -> `MP4`; `.mkv` -> `MKV`; `.avi` -> `AVI`; `.mov` -> `MOV`; `.webm` -> `WEBM`.
     - **3D Models:** `.obj` -> `OBJ`; `.stl` -> `STL`; `.gltf` -> `GLTF`; `.glb` -> `GLB`.
     - **Archives:** `.zip` -> `ZIP`; `.tar` -> `TAR`; `.gz` -> `GZ`.
     - **Default:** `FileFormat::UNKNOWN`.

### Public Static Classification & Conversion Methods

4. **`ModalityCategory Identifier::get_modality(FileFormat format)`** ([identifier.cpp:226–276](../../../core/util/identifier.cpp#L226-L276))
   - **Parameters:** `format` — concrete `FileFormat` enumerator.
   - **Returns:** Corresponding `ModalityCategory`:
     - `TXT`, `MD`, `JSON`, `CSV`, `LOG`, `CODE`, `PDF`, `DOCX` -> `ModalityCategory::DOCUMENT`
     - `JPEG`, `PNG`, `BMP`, `WEBP`, `GIF`, `TIFF` -> `ModalityCategory::IMAGE`
     - `MP4`, `MKV`, `AVI`, `MOV`, `WEBM` -> `ModalityCategory::VIDEO`
     - `WAV`, `OGG`, `MP3`, `FLAC`, `AAC` -> `ModalityCategory::AUDIO`
     - `OBJ`, `STL`, `GLTF`, `GLB` -> `ModalityCategory::THREE_D`
     - `ZIP`, `TAR`, `GZ` -> `ModalityCategory::ARCHIVE`
     - `UNKNOWN_BINARY`, `UNKNOWN`, `default` -> `ModalityCategory::UNKNOWN`

5. **`std::string Identifier::format_to_string(FileFormat format)`** ([identifier.cpp:278–316](../../../core/util/identifier.cpp#L278-L316))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** Exact human-readable label:
     - Documents: `"Text"`, `"Markdown"`, `"JSON"`, `"CSV"`, `"Log"`, `"Source Code"`, `"PDF Document"`, `"DOCX Document"`
     - Images: `"JPEG Image"`, `"PNG Image"`, `"BMP Image"`, `"WebP Image"`, `"GIF Image"`, `"TIFF Image"`
     - Audio: `"WAV Audio"`, `"OGG Audio"`, `"MP3 Audio"`, `"FLAC Audio"`, `"AAC Audio"`
     - Video: `"MP4 Video"`, `"MKV Video"`, `"AVI Video"`, `"MOV Video"`, `"WebM Video"`
     - 3D: `"Wavefront OBJ (3D)"`, `"STL Mesh (3D)"`, `"glTF (3D)"`, `"Binary glTF (3D)"`
     - Archives: `"ZIP Archive"`, `"TAR Archive"`, `"GZip Archive"`
     - Fallback: `"Raw Binary"` (`UNKNOWN_BINARY`), `"Unknown"` (`UNKNOWN` / `default`)

6. **`std::string Identifier::modality_to_string(ModalityCategory modality)`** ([identifier.cpp:318–330](../../../core/util/identifier.cpp#L318-L330))
   - **Parameters:** `modality` — `ModalityCategory` enumerator.
   - **Returns:** `"Document/Text"` (`DOCUMENT`), `"Image"` (`IMAGE`), `"Video"` (`VIDEO`), `"Audio/Voice"` (`AUDIO`), `"3D Model"` (`THREE_D`), `"Archive/Container"` (`ARCHIVE`), or `"Unknown"` (`UNKNOWN` / `default`).

7. **`bool Identifier::is_document(FileFormat format)`** ([identifier.cpp:332–334](../../../core/util/identifier.cpp#L332-L334))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `get_modality(format) == ModalityCategory::DOCUMENT`.

8. **`bool Identifier::is_image(FileFormat format)`** ([identifier.cpp:336–338](../../../core/util/identifier.cpp#L336-L338))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `get_modality(format) == ModalityCategory::IMAGE`.

9. **`bool Identifier::is_audio(FileFormat format)`** ([identifier.cpp:340–342](../../../core/util/identifier.cpp#L340-L342))
   - **Parameters:** `format` — `FileFormat` enumerator.
   - **Returns:** `get_modality(format) == ModalityCategory::AUDIO`.

10. **`bool Identifier::is_video(FileFormat format)`** ([identifier.cpp:344–346](../../../core/util/identifier.cpp#L344-L346))
    - **Parameters:** `format` — `FileFormat` enumerator.
    - **Returns:** `get_modality(format) == ModalityCategory::VIDEO`.

### Public Filesystem Inspection Entry Points

11. **`IdentifiedFile Identifier::identify(const std::filesystem::path& filepath)`** ([identifier.cpp:348–385](../../../core/util/identifier.cpp#L348-L385))
    - **Parameters:** `filepath` — filesystem path to inspect.
    - **Returns:** Populated `IdentifiedFile` struct.
    - **Control Flow & Guards:**
      1. Initializes `result.path = filepath`, `result.filename = filepath.filename().string()`, and `result.extension = to_lower(filepath.extension().string())`.
      2. Queries `std::filesystem::exists(filepath, ec)` and `std::filesystem::is_regular_file(filepath, ec)` using non-throwing `std::error_code ec`. If either check fails, sets `is_valid = false`, `format = FileFormat::UNKNOWN`, `modality = ModalityCategory::UNKNOWN`, and returns `result`.
      3. Queries `result.size_bytes = std::filesystem::file_size(filepath, ec)`; resets `result.size_bytes = 0` if `ec` is set.
      4. Opens `std::ifstream file(filepath, std::ios::binary)`. If `!file` (unreadable or permission failure), sets `is_valid = false`, `format = FileFormat::UNKNOWN`, `modality = ModalityCategory::UNKNOWN`, and returns `result`.
      5. Zero-initializes `uint8_t header[64] = {0}`, reads up to 64 bytes via `file.read(...)`, and captures actual read count via `file.gcount()`.
      6. Sets `result.format = detect_magic_bytes(header, static_cast<size_t>(bytes_read), result.extension)`, `result.modality = get_modality(result.format)`, and `result.is_valid = true`, then returns `result`.

12. **`std::vector<IdentifiedFile> Identifier::identify_directory(const std::filesystem::path& directory_path, bool recursive)`** ([identifier.cpp:387–434](../../../core/util/identifier.cpp#L387-L434))
    - **Parameters:** `directory_path` — directory to scan; `recursive` — descends into subdirectories when `true` (default `true` in `Identifier.hpp`).
    - **Returns:** `std::vector<IdentifiedFile>` sorted lexicographically by `path.string()`.
    - **Control Flow & Guards:**
      1. Initializes empty `results` and checks `std::filesystem::exists(directory_path, ec)` and `std::filesystem::is_directory(directory_path, ec)` with non-throwing `ec`. Returns empty `results` on invalid/non-directory paths.
      2. Defines lambda `process_entry` (`L397–L406`): filters to `entry.is_regular_file(ec)`, extracts `filename = entry.path().filename().string()`, skips dot-prefixed hidden files (`!filename.empty() && filename[0] == '.'`), and appends `identify(entry.path())`.
      3. If `recursive` is `true` (`L408–L420`): iterates `std::filesystem::recursive_directory_iterator(directory_path, ec)`, breaking if `ec` becomes non-zero. For subdirectories whose `filename()` matches `config::archive_folder`, `config::database_folder`, or `".git"`, calls `it.disable_recursion_pending()` and `continue`s; otherwise calls `process_entry(*it)`.
      4. If `recursive` is `false` (`L421–L426`): iterates `std::filesystem::directory_iterator(directory_path, ec)`, breaking on `ec` error and calling `process_entry(*it)`.
      5. Sorts `results` alphabetically by `a.path.string() < b.path.string()` (`L429–L431`) before returning.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Resource Lifecycle:** All allocations are value-owned (`std::string`, `std::filesystem::path`, `std::vector<IdentifiedFile>`) or automatic stack arrays (`uint8_t header[64]`). `std::ifstream` handles opened in `identify` close deterministically via RAII on scope exit. No dynamic raw pointers, custom allocators, or CUDA resources are touched.
- **Exception-Safe Filesystem Traversal:** Both `identify` and `identify_directory` use `std::error_code`-overloaded `std::filesystem` calls (`exists`, `is_regular_file`, `is_directory`, `file_size`, and directory iterators), avoiding `filesystem_error` exceptions on inaccessible paths or transient directory errors.
- **Thread Safety:** `identifier.cpp` holds zero mutable static or global state. Concurrent invocations of `Identifier` methods across threads operate purely on stack-local state and caller arguments (subject to external filesystem consistency).
- **Format Classification & Safety Invariants:**
  - Magic bytes override file extensions for supported binary signatures; text/code extensions (`TXT`, `MD`, `JSON`, `CSV`, `LOG`, `CODE`) attached to binary payloads (`0x00` byte or > 10% control bytes) are downgraded to `FileFormat::UNKNOWN_BINARY` rather than passed to text tokenizers.
  - Shared-magic containers use extension tie-breaking: EBML (`0x1A 0x45 0xDF 0xA3`) + `".webm"` resolves to `WEBM` (else `MKV`), and ZIP (`PK\x03\x04`) + `".docx"` resolves to `DOCX` (else `ZIP`).
  - Directory scans exclude dot-prefixed regular files, skip recursion into `config::archive_folder`, `config::database_folder`, and `".git"`, and return results sorted deterministically by `path.string()`.

---

## 6. Cross-References

- **Source File:** [`core/util/identifier.cpp`](../../../core/util/identifier.cpp)
- **Paired Header:** [`core/include/Identifier.hpp`](../../../core/include/Identifier.hpp) ([Identifier_documentation.md](../include/Identifier_documentation.md))
- **Included Project Header:** [`core/include/config.hpp`](../../../core/include/config.hpp) ([config_documentation.md](../include/config_documentation.md))
- **Direct Consumers on Disk (via `Identifier.hpp`):**
  - [`core/util/parser.cpp`](../../../core/util/parser.cpp) ([parser_documentation.md](../include/parser_documentation.md))
  - [`core/src/axiom_c_api.cpp`](../../../core/src/axiom_c_api.cpp)
  - [`core/util/decompressor/decompress_document.cpp`](../../../core/util/decompressor/decompress_document.cpp) ([decompress_document_documentation.md](../include/decompressor/decompress_document_documentation.md))
  - [`core/util/decompressor/decompress_image.cpp`](../../../core/util/decompressor/decompress_image.cpp) ([decompress_image_documentation.md](../include/decompressor/decompress_image_documentation.md))
  - [`core/util/decompressor/decompress_audio.cpp`](../../../core/util/decompressor/decompress_audio.cpp) ([decompress_audio_documentation.md](../include/decompressor/decompress_audio_documentation.md))
  - [`core/util/decompressor/decompress_video.cpp`](../../../core/util/decompressor/decompress_video.cpp) ([decompress_video_documentation.md](../include/decompressor/decompress_video_documentation.md))
  - [`core/test/test_identifier.cpp`](../../../core/test/test_identifier.cpp)
  - [`core/test/test_decompressor.cpp`](../../../core/test/test_decompressor.cpp)
- **Related Architecture Chapters:**
  - [System Architecture & Pipeline](../../02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)
  - [Multimodal Tokenizer & Inference](../../07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
