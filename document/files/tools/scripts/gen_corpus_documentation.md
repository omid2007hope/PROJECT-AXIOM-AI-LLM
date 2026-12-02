<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/tools/scripts/gen_corpus.c` — Unified Layout-Aware Multimodal Corpus & Vision Extractor

- **Source File:** `core/tools/scripts/gen_corpus.c` ([View Source](../../../../core/tools/scripts/gen_corpus.c))
- **Line Count:** `8086` lines
- **Language / Standard:** C11 (`-std=c11` on POSIX GCC/Clang; `/std:c11 /utf-8` on Windows MSVC x64)
- **Subsystem:** Corpus Ingestion, Layout-Aware Document Parsing, Vision Filtering & Deduplication Tooling (standalone CLI binary)
- **Companion Script:** `core/tools/scripts/gen_corpus.py` ([View Source](../../../../core/tools/scripts/gen_corpus.py))

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A standalone, single-translation-unit C11 CLI tool (`gen_corpus`) that ingests heterogeneous directories of PDFs, DOCX archives, plain text/Markdown documents, and standalone raster images, producing clean Markdown (`.md`) documents and filtered PNG (`.png`) figure assets.
- **What it does:** Walks an input directory tree, normalizes text to Unicode NFC (on Windows) with ligature/CID/noise stripping and line-break dehyphenation, reconstructs multi-column PDF reading order, detects line-bordered PDF tables and DOCX `<w:tbl>` grids as Markdown tables, extracts raster images and rasterizes clustered vector diagrams, filters images by geometry/entropy/stddev/dHash, scores text quality against Gopher-style and n-gram repetition gates, and removes exact/MinHash near-duplicate documents and cross-document boilerplate paragraphs.
- **How it works:** Links directly against MuPDF (`mupdf/fitz.h`, `mupdf/pdf.h`) for PDF structured text (`fz_stext_page`), custom `fz_device` path/image interception (`PageCollectDevice`), `fz_archive` ZIP reading and XML parsing for DOCX, and PNG encoding (`fz_save_pixmap_as_png`), supplemented on Windows by Win32 Unicode/Normalization APIs and Windows Imaging Component (`WIC`) fallback decoding. All state is held in custom open-addressed hash tables and dynamic arrays inside a single-threaded batch loop in `main`.
- **Why it exists:** Replaces slow or dependency-heavy Python ingestion pipelines with a native C11 binary matching the heuristics of `gen_corpus.py` (`MIN_IMAGE_*`, MinHash LSH `16 x 4` over 5-word shingles, vector clustering, line-based table reconstruction, and quality/dedup gates) to prepare clean `.md` and `.png` corpora for Project Axiom's tokenizer and multimodal training stream.

---

## 2. Dependencies & Includes

### Conditional Platform Macros & System Headers

#### Windows (`#ifdef _WIN32`, lines 27–35)

| Item | Kind | Purpose | Source Line |
| :--- | :--- | :--- | :--- |
| `_CRT_SECURE_NO_WARNINGS` | Macro | Suppresses MSVC CRT deprecation warnings for standard C functions (`fopen`, `snprintf`) | [gen_corpus.c#L28](../../../../core/tools/scripts/gen_corpus.c#L28) |
| `WIN32_LEAN_AND_MEAN` | Macro | Excludes infrequently used Win32 APIs from `<windows.h>` | [gen_corpus.c#L29](../../../../core/tools/scripts/gen_corpus.c#L29) |
| `COBJMACROS` | Macro | Enables C-style COM interface macros (`IWICImagingFactory_*`, `IWICStream_*`, etc.) for WIC decoding | [gen_corpus.c#L30](../../../../core/tools/scripts/gen_corpus.c#L30) |
| `<windows.h>` | System header | Win32 file attributes, directory creation, full paths, `FindFirstFileW`/`FindNextFileW`, `NormalizeString`, `LCMapStringEx`, `GetStringTypeW`, `MultiByteToWideChar`/`WideCharToMultiByte`, `SetConsoleOutputCP` | [gen_corpus.c#L31](../../../../core/tools/scripts/gen_corpus.c#L31) |
| `<shellapi.h>` | System header | `CommandLineToArgvW` for UTF-8 CLI argument decoding | [gen_corpus.c#L32](../../../../core/tools/scripts/gen_corpus.c#L32) |
| `<wincodec.h>` | System header | Windows Imaging Component (`CLSID_WICImagingFactory`, `IWICBitmapDecoder`, `GUID_WICPixelFormat32bppPRGBA`) fallback raster decoder | [gen_corpus.c#L33](../../../../core/tools/scripts/gen_corpus.c#L33) |
| `<direct.h>` | System header | Windows directory helper declarations | [gen_corpus.c#L34](../../../../core/tools/scripts/gen_corpus.c#L34) |
| `<io.h>` | System header | Windows low-level I/O declarations | [gen_corpus.c#L35](../../../../core/tools/scripts/gen_corpus.c#L35) |

#### POSIX (`#else`, lines 36–42)

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<dirent.h>` | `DIR`, `opendir`, `readdir`, `closedir` for directory traversal | [gen_corpus.c#L37](../../../../core/tools/scripts/gen_corpus.c#L37) |
| `<errno.h>` | POSIX error code definitions | [gen_corpus.c#L38](../../../../core/tools/scripts/gen_corpus.c#L38) |
| `<limits.h>` | `PATH_MAX` buffer sizing for `realpath` | [gen_corpus.c#L39](../../../../core/tools/scripts/gen_corpus.c#L39) |
| `<sys/stat.h>` | `struct stat`, `stat`, `S_ISDIR`, `mkdir` | [gen_corpus.c#L40](../../../../core/tools/scripts/gen_corpus.c#L40) |
| `<unistd.h>` | `unlink` for file deletion | [gen_corpus.c#L41](../../../../core/tools/scripts/gen_corpus.c#L41) |

### Standard C11 Headers (lines 44–51)

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<ctype.h>` | ASCII character classifiers (`isdigit`, `isalpha`, `isalnum`, `isspace`, `tolower`) | [gen_corpus.c#L44](../../../../core/tools/scripts/gen_corpus.c#L44) |
| `<float.h>` | Floating-point limits | [gen_corpus.c#L45](../../../../core/tools/scripts/gen_corpus.c#L45) |
| `<math.h>` | `fmax`, `fmin`, `fabs`, `floor`, `ceil`, `sqrt`, `log2`, `sin`, `llround`, `rint`, `fabsf` | [gen_corpus.c#L46](../../../../core/tools/scripts/gen_corpus.c#L46) |
| `<stdbool.h>` | `bool`, `true`, `false` | [gen_corpus.c#L47](../../../../core/tools/scripts/gen_corpus.c#L47) |
| `<stdint.h>` | `uint8_t`, `uint32_t`, `uint64_t`, `int64_t`, `UINT64_MAX` | [gen_corpus.c#L48](../../../../core/tools/scripts/gen_corpus.c#L48) |
| `<stdio.h>` | `FILE`, `fopen`/`_wfopen`, `fread`, `fwrite`, `fseek`, `ftell`, `printf`, `fprintf`, `snprintf` | [gen_corpus.c#L49](../../../../core/tools/scripts/gen_corpus.c#L49) |
| `<stdlib.h>` | `malloc`, `calloc`, `realloc`, `free`, `exit`, `qsort`, `strtod` | [gen_corpus.c#L50](../../../../core/tools/scripts/gen_corpus.c#L50) |
| `<string.h>` | `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strcmp`, `strncmp`, `strchr`, `strrchr` | [gen_corpus.c#L51](../../../../core/tools/scripts/gen_corpus.c#L51) |

### Third-Party Headers (MuPDF, lines 53–54)

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"mupdf/fitz.h"` | Core MuPDF runtime (`fz_context`, `fz_try`/`fz_always`/`fz_catch`, documents, pages, `fz_stext_page`, `fz_device`, `fz_path_walker`, `fz_pixmap`, `fz_image`, `fz_archive`, `fz_xml`, `fz_sha256`, `fz_strlcpy`, `fz_strcasecmp_ascii`, `fz_strncasecmp`, `fz_isalpha`/`fz_tolower`/`fz_toupper`) | [gen_corpus.c#L53](../../../../core/tools/scripts/gen_corpus.c#L53) |
| `"mupdf/pdf.h"` | PDF-specific object/resource access (`pdf_document`, `pdf_page`, `pdf_obj`, `pdf_page_resources`, `pdf_dict_get`, `pdf_new_indirect`, `pdf_load_image`, `PDF_NAME`) | [gen_corpus.c#L54](../../../../core/tools/scripts/gen_corpus.c#L54) |

### Build Link Dependencies (per file header lines 17–25)

- **Windows MSVC x64 (against PyMuPDF's `mupdfcpp64`):** `mupdfcpp64.lib`, `normaliz.lib` (`NormalizeString`), `ole32.lib` (`CoInitializeEx`/`CoCreateInstance`/`CoUninitialize`), `shell32.lib` (`CommandLineToArgvW`), `windowscodecs.lib` (`CLSID_WICImagingFactory`/`IID_IWICImagingFactory`).
- **POSIX GCC/Clang:** `-lmupdf -lmupdfthird -lm`.

---

## 3. Constants, Macros, Types & Data Structures

### Macros (lines 60–73 and 1693–1716)

| Macro | Value / Definition | Purpose | Source Line |
| :--- | :--- | :--- | :--- |
| `MIN_IMAGE_SIZE` | `100` | Minimum image width and height in pixels (`width >= 100` and `height >= 100`) | [gen_corpus.c#L60](../../../../core/tools/scripts/gen_corpus.c#L60) |
| `MIN_IMAGE_AREA` | `25000` | Minimum pixel area (`width * height >= 25000`) | [gen_corpus.c#L61](../../../../core/tools/scripts/gen_corpus.c#L61) |
| `MAX_ASPECT_RATIO` | `8.0` | Maximum allowed aspect ratio (`max(w/h, h/w) <= 8.0`) | [gen_corpus.c#L62](../../../../core/tools/scripts/gen_corpus.c#L62) |
| `MIN_IMAGE_ENTROPY` | `1.5` | Minimum 8-bit grayscale Shannon entropy (bits) | [gen_corpus.c#L63](../../../../core/tools/scripts/gen_corpus.c#L63) |
| `MIN_IMAGE_DEVIATION` | `12.0` | Minimum grayscale pixel intensity standard deviation | [gen_corpus.c#L64](../../../../core/tools/scripts/gen_corpus.c#L64) |
| `MAX_IMAGE_EDGE` | `1536` | Maximum longest edge before Lanczos-3 downscaling | [gen_corpus.c#L65](../../../../core/tools/scripts/gen_corpus.c#L65) |
| `DOCUMENT_LOGO_PAGES` | `3` | Distinct-page threshold for treating a PDF image xref as a repeated document logo | [gen_corpus.c#L66](../../../../core/tools/scripts/gen_corpus.c#L66) |
| `CORPUS_LOGO_DOCUMENTS` | `5` | Corpus-wide document count threshold for rejecting identical pixel SHA-256 digests | [gen_corpus.c#L67](../../../../core/tools/scripts/gen_corpus.c#L67) |
| `VECTOR_DPI` | `200` | Target DPI when rasterizing clustered vector diagrams (`200.0f / 72.0f` scale) | [gen_corpus.c#L68](../../../../core/tools/scripts/gen_corpus.c#L68) |
| `MINHASH_SIZE` | `64` | Number of hash permutations per document MinHash signature | [gen_corpus.c#L69](../../../../core/tools/scripts/gen_corpus.c#L69) |
| `MINHASH_BANDS` | `16` | Number of LSH bands partitioning a 64-element signature | [gen_corpus.c#L70](../../../../core/tools/scripts/gen_corpus.c#L70) |
| `MINHASH_ROWS` | `4` | Signature elements per LSH band (`16 * 4 = 64`) | [gen_corpus.c#L71](../../../../core/tools/scripts/gen_corpus.c#L71) |
| `MINHASH_PRIME` | `((1ULL << 61) - 1ULL)` | Mersenne prime ($2^{61} - 1$) modulus for MinHash permutations | [gen_corpus.c#L72](../../../../core/tools/scripts/gen_corpus.c#L72) |
| `NEAR_DUPLICATE_THRESHOLD` | `0.80` | Minimum Jaccard fraction (`matches / 64.0`) triggering near-duplicate rejection | [gen_corpus.c#L73](../../../../core/tools/scripts/gen_corpus.c#L73) |
| `B2B_G(a, b, c, d, x, y)` | Quarter-round ARX mixer | Local macro inside `blake2b_compress` performing RFC 7693 BLAKE2b mixing with rotations `32`, `24`, `16`, `63`; `#undef`'d at line 1716 | [gen_corpus.c#L1693-L1716](../../../../core/tools/scripts/gen_corpus.c#L1693-L1716) |

### Static Constants & Global Tables

| Symbol | Type | Details | Source Line |
| :--- | :--- | :--- | :--- |
| `DEFAULT_COLOR_PARAMS` | `static const fz_color_params` | `{FZ_RI_RELATIVE_COLORIMETRIC, 1, 0, 0}` used in `fz_convert_pixmap` calls | [gen_corpus.c#L75-L77](../../../../core/tools/scripts/gen_corpus.c#L75-L77) |
| `LIGATURE_MAP` | `static const LigatureEntry[20]` | Maps Unicode ligatures (`0xFB00..0xFB06` -> `"ff"`, `"fi"`, `"fl"`, `"ffi"`, `"ffl"`, `"ft"`, `"st"`), curly quotes (`0x2018..0x201B` -> `"'"`, `0x201C..0x201F` -> `"\""`), dashes (`0x2013..0x2015` -> `"-"`), NBSP (`0x00A0` -> `" "`), and ellipsis (`0x2026` -> `"..."`) | [gen_corpus.c#L99-L105](../../../../core/tools/scripts/gen_corpus.c#L99-L105) |
| `MONOSPACE_HINTS` | `static const char *const[13]` | Font-name substrings indicating monospace fonts (`"courier"`, `"consolas"`, `"mono"`, `"inconsolata"`, `"menlo"`, `"fira"`, `"sourcecode"`, `"fixed"`, `"cmtt"`, `"lmtt"`, `"sfmono"`, `"jetbrains"`, `"hack"`) | [gen_corpus.c#L107-L111](../../../../core/tools/scripts/gen_corpus.c#L107-L111) |
| `KEEP_HYPHEN_PREFIXES` | `static const char *const[45]` | Compound prefixes whose trailing hyphen is preserved across line wraps (`"anti"` through `"zero"`) | [gen_corpus.c#L113-L120](../../../../core/tools/scripts/gen_corpus.c#L113-L120) |
| `MATH_OPERATORS` | `static const uint32_t[76]` | Strictly sorted array of 76 Unicode math operator, superscript, Greek, and arrow codepoints (`0x003C` to `0x2283`) searched via binary search in `is_math_operator_cp` | [gen_corpus.c#L123-L132](../../../../core/tools/scripts/gen_corpus.c#L123-L132) |
| `TEXT_EXTENSIONS` | `static const char *const[4]` | `{".txt", ".text", ".md", ".markdown"}` | [gen_corpus.c#L134](../../../../core/tools/scripts/gen_corpus.c#L134) |
| `IMAGE_EXTENSIONS` | `static const char *const[8]` | `{".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tif", ".tiff", ".gif"}` | [gen_corpus.c#L135-L137](../../../../core/tools/scripts/gen_corpus.c#L135-L137) |
| `MINHASH_COEFF_A` | `static uint64_t[MINHASH_SIZE]` | Universal hash multiplicative coefficients initialized once by `init_minhash_tables` | [gen_corpus.c#L139](../../../../core/tools/scripts/gen_corpus.c#L139) |
| `MINHASH_COEFF_B` | `static uint64_t[MINHASH_SIZE]` | Universal hash additive coefficients initialized once by `init_minhash_tables` | [gen_corpus.c#L140](../../../../core/tools/scripts/gen_corpus.c#L140) |
| `TABLE_PATH_WALKER` | `static const fz_path_walker` | MuPDF path callback dispatch table (`walk_moveto`, `walk_lineto`, `walk_curveto`, `walk_closepath`, `walk_quadto`, `walk_curvetov`, `walk_curvetoy`, `walk_rectto`) | [gen_corpus.c#L3824-L3827](../../../../core/tools/scripts/gen_corpus.c#L3824-L3827) |

### Enumerations

#### `BlockKind` (lines 79–86)

| Enumerator | Value | Meaning |
| :--- | :--- | :--- |
| `BLOCK_HEADING` | `0` | Markdown heading (`# `, `## `, `### `) |
| `BLOCK_PROSE` | `1` | Normal prose paragraph or list item |
| `BLOCK_CODE` | `2` | Fenced monospace code block |
| `BLOCK_MATH` | `3` | Display math block fenced with `$$` |
| `BLOCK_TABLE` | `4` | Pipe-delimited Markdown table |
| `BLOCK_IMAGE` | `5` | Markdown image link (`![alt](rel_path)`) |

#### `SavePngStatus` (lines 88–92)

| Enumerator | Value | Meaning |
| :--- | :--- | :--- |
| `PNG_SAVED` | `0` | Image passed all vision/dedup filters and was encoded to `.png` |
| `PNG_REJECTED` | `1` | Image rejected by size, area, aspect ratio, entropy, stddev, logo count, or dHash distance |
| `PNG_DECODE_ERROR` | `2` | Image bytes/pixmap failed decoding or PNG encoding failed |

#### `ProcessStatus` (lines 7603–7608)

| Enumerator | Value | Meaning |
| :--- | :--- | :--- |
| `STATUS_OK` | `0` | File processed and outputs written/committed |
| `STATUS_SKIPPED` | `1` | File skipped (unsupported, read error, image skipped, or empty after filtering/dedup) |
| `STATUS_REJECTED` | `2` | Document rejected because `quality_score < min_quality` |
| `STATUS_DEDUP` | `3` | Document skipped as exact or MinHash near duplicate |

### Data Structures (`typedef struct`)

#### `LigatureEntry` (lines 94–97)
| Field | Type | Description |
| :--- | :--- | :--- |
| `codepoint` | `uint32_t` | Unicode codepoint to normalize |
| `replacement` | `const char *` | ASCII replacement string |

#### `TextBuffer` (lines 199–203)
| Field | Type | Description |
| :--- | :--- | :--- |
| `data` | `char *` | Heap-allocated NUL-terminated dynamic byte buffer |
| `length` | `size_t` | Current byte length excluding NUL terminator |
| `capacity` | `size_t` | Allocated capacity in bytes |

#### `TextList` (lines 1116–1120)
| Field | Type | Description |
| :--- | :--- | :--- |
| `items` | `char **` | Dynamic array of heap-allocated C strings |
| `count` | `size_t` | Number of active strings |
| `capacity` | `size_t` | Allocated slot count |

#### `StringMapSlot` & `TextCounter` (lines 1159–1170)
Open-addressed linear-probing hash map mapping arbitrary NUL-terminated UTF-8 strings (`FNV-1a 64-bit`) to signed integer counts/flags.
- `StringMapSlot`: `char *key` (owned), `size_t key_len`, `int value`, `uint8_t occupied` (`0` or `1`).
- `TextCounter`: `StringMapSlot *slots`, `size_t capacity` (power-of-two, initial `64`, rehashes at `>= 70%` load), `size_t count`.

#### `Hash64Set` (lines 1255–1260)
Open-addressed 64-bit integer hash set using SplitMix64 (`mix_hash64`).
| Field | Type | Description |
| :--- | :--- | :--- |
| `keys` | `uint64_t *` | Slot key storage |
| `occupied` | `uint8_t *` | Occupancy bitmap (`0`/`1`) |
| `capacity` | `size_t` | Power-of-two table size (initial `64`, rehashes at `>= 70%` load) |
| `count` | `size_t` | Stored unique keys |

#### `IntList` (lines 1328–1332)
| Field | Type | Description |
| :--- | :--- | :--- |
| `items` | `int *` | Dynamic array of integers (document indices in LSH buckets) |
| `count` | `size_t` | Element count |
| `capacity` | `size_t` | Allocated capacity |

#### `LshSlot` & `LshBucketMap` (lines 1349–1360)
Open-addressed hash map keyed by `(int band, uint64_t rows[MINHASH_ROWS])` mapping to `IntList doc_indices`.
- `LshSlot`: `int band`, `uint64_t rows[4]`, `IntList doc_indices`, `uint8_t occupied`.
- `LshBucketMap`: `LshSlot *slots`, `size_t capacity` (initial `256`, rehashes at `>= 70%` load), `size_t count`.

#### `BoxRect` (lines 1462–1464)
| Field | Type | Description |
| :--- | :--- | :--- |
| `x0, y0, x1, y1` | `double` | Axis-aligned bounding rectangle in MuPDF page space (points) |

#### `PageItem` & `PageItemList` (lines 1466–1476)
- `PageItem`: `BoxRect bbox`, `BlockKind kind`, `char *content` (owned UTF-8 text/Markdown).
- `PageItemList`: `PageItem *items`, `size_t count`, `size_t capacity`.

#### `ContentBlock` & `BlockList` (lines 1500–1509)
- `ContentBlock`: `BlockKind kind`, `char *text` (owned UTF-8 text/Markdown).
- `BlockList`: `ContentBlock *items`, `size_t count`, `size_t capacity`.

#### `Hash64List` (lines 1538–1542)
| Field | Type | Description |
| :--- | :--- | :--- |
| `items` | `uint64_t *` | Dynamic array of 64-bit hashes (per-document image dHashes) |
| `count` | `size_t` | Element count |
| `capacity` | `size_t` | Allocated capacity |

#### `ExtractedDocument` (lines 1560–1571)
Per-document extraction container populated by PDF, DOCX, or plain-text extractors.
| Field | Type | Description |
| :--- | :--- | :--- |
| `source_type[32]` | `char[32]` | Source format label (`"pdf"`, `"docx"`, or lowercase text extension without dot) |
| `page_count` | `int` | Page count (`1` for DOCX/text; `fz_count_pages` for PDF) |
| `blocks` | `BlockList` | Ordered semantic blocks (`BLOCK_*`) |
| `image_count` | `int` | Count of saved non-rejected PNG figures |
| `scanned_pages` | `int` | PDF pages with `< 50` text characters and a raster image covering `>= 60%` of page area |
| `corrupt_characters` | `size_t` | Count of `(cid:N)`, `U+FFFD`, and Private Use Area (`U+E000..U+F8FF`) characters observed in raw text |
| `raw_characters` | `size_t` | Total codepoints (plus CID tag chars) scanned before cleaning |
| `saved_images` | `TextList` | Paths to PNG files already written to disk (deleted on rejection/dedup/empty) |
| `image_dhashes` | `Hash64List` | 64-bit dHashes of images saved during this document |
| `image_digests` | `TextCounter` | Per-document SHA-256 hex digests of raw RGB image buffers |

#### `MinHashSignature` & `CorpusState` (lines 1588–1601)
- `MinHashSignature`: `uint64_t values[MINHASH_SIZE]` (`64` 64-bit permutation minima).
- `CorpusState`: cross-document deduplication state:
  - `exact_hashes` (`TextCounter`): exact SHA-256 hashes of lowercased, whitespace-collapsed documents.
  - `lsh_buckets` (`LshBucketMap`): `16`-band LSH inverted index over committed document signatures.
  - `signatures` (`MinHashSignature *`), `signature_count` (`size_t`), `signature_capacity` (`size_t`): stored document MinHash signatures indexed by `int`.
  - `paragraph_counts` (`TextCounter`): corpus-wide SHA-256 counts for prose paragraphs with `>= 40` codepoints.
  - `image_doc_counts` (`TextCounter`): number of distinct committed documents containing each image SHA-256 pixel digest.
  - `corpus_dhashes` (`Hash64Set`): set of all image dHashes committed across the corpus.

#### Layout, Table, PDF & Analysis Structs
- `XInterval` (lines 2649–2651): `double x0, x1` — horizontal span for column-gutter detection.
- `TableRows` (lines 2795–2799): `TextList *rows`, `size_t row_count`, `size_t row_capacity`.
- `CaptionCandidate` (lines 2978–2981): `BoxRect bbox`, `char *text`.
- `PdfImageRef` (lines 3641–3644): `int xref` (PDF indirect object number), `int smask` (soft-mask xref or `0`).
- `PlacedImageInfo` (lines 3646–3649): `unsigned char digest[16]` (`fz_image_digest`), `BoxRect bbox` (transformed page placement rect).
- `TableEdge` (lines 3651–3656): `double coord`, `double start`, `double end`, `bool vertical`.
- `PageCollectDevice` (lines 3658–3673): MuPDF custom `fz_device` subclass (`fz_device super` first member) recording `fz_context *context`, `drawing_rects` (`BoxRect *` / count / capacity), `path_rects` (`BoxRect *` / count / capacity), `edges` (`TableEdge *` / count / capacity), and `placed_images` (`PlacedImageInfo *` / count / capacity).
- `PathWalkState` (lines 3705–3712): `PageCollectDevice *dev`, `fz_matrix ctm`, `fz_point current`, `fz_point subpath_start`, `bool has_current`, `bool has_subpath`.
- `GridCellSlot` (lines 3937–3941): `int gx, gy`, `int owner`, `uint8_t occupied` — open-addressed 2D spatial grid cell slot for $O(N)$ vector drawing union-find.
- `ClusterAccum` (function-local in `cluster_vector_drawings`, lines 4065–4068): `int count`, `double min_x0, min_y0, max_x1, max_y1`.
- `Point2D` (lines 4147–4149): `double x, y` (declared in Section 8; unused in the file).
- `StextCharBox` (lines 4151–4154): `BoxRect rect`, `char *utf8`.
- `Intersection` (function-local in `extract_page_tables`, lines 4438–4441): `double x, y`, `size_t v_idx, h_idx`.
- `XObjectCollector` (lines 4671–4678): `int *seen_forms`, `size_t seen_count`, `size_t seen_cap`, `PdfImageRef *refs`, `size_t ref_count`, `size_t ref_cap`.
- `LineRecord` (lines 4776–4782): `BoxRect bbox`, `char *norm_line`, `double avg_size`, `bool is_mono`, `bool is_bold`.
- `FontSizeWeight` (lines 4870–4873): `int half_pt_size`, `size_t weight`.
- `XrefPageStat` (function-local in `extract_pdf_document`, lines 4936–4940): `int xref`, `int count`, `int last_page`.
- `TightPara` (function-local in `extract_pdf_document`, lines 5450–5454): `BlockKind kind`, `char *text`, `BoxRect box`.
- `RelEntry` (function-local in `extract_docx_document`, lines 6157–6160): `char *rid`, `char *target`.
- `SavedMediaEntry` (function-local in `extract_docx_document`, lines 6162–6165): `char *media_path`, `char *png_dest`.
- `NgramCountItem` (lines 6775–6778): `char *ngram`, `int count`.

---

## 4. Functions, Methods & Kernels Reference

> Note: `gen_corpus.c` is a pure host C11 CPU program; it contains no CUDA `__global__` or `__device__` kernels. Every function in the file (205 functions total) is documented below in source order.

### Section 0: Initialization (Lines 142–150)

#### `init_minhash_tables` (lines 142–150)
- **Signature:** `static void init_minhash_tables(void)`
- **Parameters:** None.
- **Returns:** `void` (populates `MINHASH_COEFF_A` and `MINHASH_COEFF_B`).
- **Behavior:** Deterministically fills `MINHASH_SIZE` (`64`) universal-hash parameter pairs using linear congruential constants (`multiplier = index + 1`): `MINHASH_COEFF_A[index] = ((multiplier * 2654435761 + 1013904223) % (MINHASH_PRIME - 1)) + 1` (ensuring nonzero `a >= 1`) and `MINHASH_COEFF_B[index] = (multiplier * 1597334677 + 3812015801) % MINHASH_PRIME`.
- **Edge-case guards:** Ensures `MINHASH_COEFF_A[index]` is strictly in `[1, MINHASH_PRIME - 1]` and `MINHASH_COEFF_B[index]` is in `[0, MINHASH_PRIME - 1]`.

### Section 1: Safe Memory, String Buffer, UTF-8 & Unicode Helpers (Lines 156–721)

#### `allocate_memory` (lines 156–163)
- **Signature:** `static void *allocate_memory(size_t size)`
- **Parameters:** `size` — requested byte count.
- **Returns:** Non-null heap pointer (`malloc`).
- **Behavior & Guards:** Allocates `size > 0 ? size : 1` bytes; on `NULL`, prints `[!] Fatal: out of memory (%zu bytes)` to `stderr` and calls `exit(1)`.

#### `allocate_zeroed` (lines 165–172)
- **Signature:** `static void *allocate_zeroed(size_t count, size_t element_size)`
- **Parameters:** `count`, `element_size`.
- **Returns:** Non-null zero-initialized heap pointer (`calloc`).
- **Behavior & Guards:** Clamps `count` and `element_size` to at least `1`; exits with status `1` on allocation failure.

#### `reallocate_memory` (lines 174–181)
- **Signature:** `static void *reallocate_memory(void *pointer, size_t size)`
- **Parameters:** `pointer` — existing allocation or `NULL`; `size` — new size in bytes.
- **Returns:** Non-null resized heap pointer (`realloc`).
- **Behavior & Guards:** Clamps `size` to `>= 1`; exits with status `1` if `realloc` returns `NULL`.

#### `duplicate_range` (lines 183–190)
- **Signature:** `static char *duplicate_range(const char *source, size_t length)`
- **Parameters:** `source`, `length`.
- **Returns:** Newly allocated NUL-terminated string of `length` bytes.
- **Behavior & Guards:** Copies `length` bytes only when `length > 0 && source != NULL`, then sets `copy[length] = '\0'`.

#### `duplicate_string` (lines 192–197)
- **Signature:** `static char *duplicate_string(const char *source)`
- **Parameters:** `source`.
- **Returns:** Newly allocated copy of `source`, or `""` if `source == NULL`.

#### `init_buffer` (lines 205–210)
- **Signature:** `static void init_buffer(TextBuffer *buffer)`
- **Parameters:** `buffer`.
- **Returns:** `void`.
- **Behavior:** Allocates initial `64`-byte buffer, sets `length = 0`, and writes NUL terminator.

#### `free_buffer` (lines 212–217)
- **Signature:** `static void free_buffer(TextBuffer *buffer)`
- **Parameters:** `buffer`.
- **Returns:** `void`.
- **Behavior:** Frees `buffer->data` and zeroes `data`, `length`, and `capacity`.

#### `reserve_buffer` (lines 219–230)
- **Signature:** `static void reserve_buffer(TextBuffer *buffer, size_t extra)`
- **Parameters:** `buffer`, `extra` — additional payload bytes needed.
- **Returns:** `void`.
- **Behavior & Guards:** Computes `needed = buffer->length + extra + 1` and doubles `capacity` (starting at `64` if zero) until `next_capacity >= needed`, then calls `reallocate_memory`.

#### `append_bytes` (lines 232–240)
- **Signature:** `static void append_bytes(TextBuffer *buffer, const char *bytes, size_t count)`
- **Parameters:** `buffer`, `bytes`, `count`.
- **Returns:** `void`.
- **Behavior & Guards:** No-op if `!bytes || count == 0`. Reserves space, `memcpy`s bytes, increments `length`, and appends `'\0'`.

#### `append_string` (lines 242–246)
- **Signature:** `static void append_string(TextBuffer *buffer, const char *text)`
- **Parameters:** `buffer`, `text`.
- **Returns:** `void`.
- **Behavior & Guards:** Appends `text` via `append_bytes` when `text && *text`.

#### `append_char` (lines 248–252)
- **Signature:** `static void append_char(TextBuffer *buffer, char character)`
- **Parameters:** `buffer`, `character`.
- **Returns:** `void`.
- **Behavior:** Reserves 1 byte, writes `character`, and appends NUL terminator.

#### `detach_buffer` (lines 254–260)
- **Signature:** `static char *detach_buffer(TextBuffer *buffer)`
- **Parameters:** `buffer`.
- **Returns:** Ownership-transferred heap string (or empty `duplicate_string("")` if `buffer->data == NULL`).
- **Behavior:** Resets `buffer->data = NULL`, `length = 0`, `capacity = 0`.

#### `decode_utf8_point` (lines 262–312)
- **Signature:** `static int decode_utf8_point(const char *text, size_t byte_length, size_t offset, uint32_t *out_codepoint)`
- **Parameters:** `text`, `byte_length`, `offset`, `out_codepoint`.
- **Returns:** Byte stride consumed (`0` at/past `byte_length`, `1..4` otherwise).
- **Behavior & Guards:** Validates 1-, 2-, 3-, and 4-byte UTF-8 sequences including overlong checks (`>= 0x80`, `>= 0x800`, `>= 0x10000`), UTF-16 surrogate exclusion (`0xD800..0xDFFF`), max Unicode bound (`<= 0x10FFFF`), and continuation byte checks (`0x80..0xBF`). Malformed/truncated sequences yield `0xFFFD` with stride `1`.

#### `append_utf8_point` (lines 314–340)
- **Signature:** `static void append_utf8_point(TextBuffer *buffer, uint32_t codepoint)`
- **Parameters:** `buffer`, `codepoint`.
- **Returns:** `void`.
- **Behavior & Guards:** Encodes `codepoint` into 1–4 UTF-8 bytes (`< 0x80`, `< 0x800`, `< 0x10000`, `<= 0x10FFFF`), emitting UTF-8 `U+FFFD` (`0xEF 0xBF 0xBD`) if `codepoint > 0x10FFFF`.

#### `count_utf8_points` (lines 342–352)
- **Signature:** `static size_t count_utf8_points(const char *text, size_t byte_length)`
- **Parameters:** `text`, `byte_length`.
- **Returns:** Number of UTF-8 codepoints (counting invalid bytes individually as `U+FFFD`).

#### `utf8_to_wide` (`#ifdef _WIN32`, lines 355–366)
- **Signature:** `static wchar_t *utf8_to_wide(const char *text)`
- **Parameters:** `text` (UTF-8 string).
- **Returns:** Heap-allocated UTF-16 `wchar_t *`, or `NULL` if `text == NULL` or `MultiByteToWideChar` fails.

#### `wide_to_utf8` (`#ifdef _WIN32`, lines 368–379)
- **Signature:** `static char *wide_to_utf8(const wchar_t *wide)`
- **Parameters:** `wide` (UTF-16 string).
- **Returns:** Heap-allocated UTF-8 `char *`, or `NULL` if `wide == NULL` or `WideCharToMultiByte` fails.

#### `utf16_from_codepoint` (`#ifdef _WIN32`, lines 381–390)
- **Signature:** `static int utf16_from_codepoint(uint32_t codepoint, wchar_t pair[2])`
- **Parameters:** `codepoint`, `pair`.
- **Returns:** Number of `wchar_t` code units written (`1` for BMP `<= 0xFFFF`, `2` surrogate pair for astral planes).

#### `is_unicode_space` (lines 393–413)
- **Signature:** `static bool is_unicode_space(uint32_t codepoint)`
- **Parameters:** `codepoint`.
- **Returns:** `true` if whitespace.
- **Behavior:** Fast-paths ASCII whitespace (`' '`, `'\t'`, `'\n'`, `'\r'`, `'\v'`, `'\f'`), checks explicit Unicode space codepoints (`0x0085`, `0x00A0`, `0x1680`, `0x2000..0x200A`, `0x2028`, `0x2029`, `0x202F`, `0x205F`, `0x3000`), and on Windows falls back to `GetStringTypeW(CT_CTYPE1, ...)` checking `C1_SPACE | C1_BLANK`.

#### `is_unicode_alpha` (lines 415–429)
- **Signature:** `static bool is_unicode_alpha(uint32_t codepoint)`
- **Parameters:** `codepoint`.
- **Returns:** `true` if alphabetic. Fast-paths ASCII `A..Z`/`a..z`, queries `GetStringTypeW` (`C1_ALPHA`) on Windows, and uses `fz_isalpha` on POSIX.

#### `is_unicode_lower` (lines 431–444)
- **Signature:** `static bool is_unicode_lower(uint32_t codepoint)`
- **Parameters:** `codepoint`.
- **Returns:** `true` if lowercase letter. Checks ASCII `a..z`, Windows `C1_LOWER`, or POSIX `is_unicode_alpha(cp) && fz_tolower(cp) == cp`.

#### `is_unicode_upper` (lines 446–459)
- **Signature:** `static bool is_unicode_upper(uint32_t codepoint)`
- **Parameters:** `codepoint`.
- **Returns:** `true` if uppercase letter. Checks ASCII `A..Z`, Windows `C1_UPPER`, or POSIX `is_unicode_alpha(cp) && fz_toupper(cp) == cp`.

#### `normalize_nfc_utf8` (lines 461–500)
- **Signature:** `static char *normalize_nfc_utf8(const char *text)`
- **Parameters:** `text`.
- **Returns:** Newly allocated NFC-normalized UTF-8 string.
- **Behavior & Guards:** Returns `""` on `NULL`/empty. On Windows, fast-paths pure ASCII via byte scan (`< 0x80`), otherwise converts via `utf8_to_wide`, applies `NormalizeString(NormalizationC, ...)`, and converts back with `wide_to_utf8` (falling back to `duplicate_string(text)` on error). On non-Windows platforms returns `duplicate_string(text)`.

#### `to_lowercase_utf8` (lines 502–560)
- **Signature:** `static char *to_lowercase_utf8(const char *text)`
- **Parameters:** `text`.
- **Returns:** Newly allocated lowercased UTF-8 string.
- **Behavior:** Fast-paths pure ASCII on Windows; for non-ASCII Windows text uses `LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, ...)`; on POSIX decodes codepoints and maps with `fz_tolower`.

#### `equals_ignore_case` (lines 562–567)
- **Signature:** `static bool equals_ignore_case(const char *left, const char *right)`
- **Parameters:** `left`, `right`.
- **Returns:** `true` if both are `NULL` or `fz_strcasecmp_ascii(left, right) == 0`.

#### `starts_with_str` (lines 569–575)
- **Signature:** `static bool starts_with_str(const char *text, const char *prefix)`
- **Parameters:** `text`, `prefix`.
- **Returns:** `true` if `text` and `prefix` are non-null and `strncmp(text, prefix, strlen(prefix)) == 0`.

#### `ends_with_str` (lines 577–587)
- **Signature:** `static bool ends_with_str(const char *text, const char *suffix)`
- **Parameters:** `text`, `suffix`.
- **Returns:** `true` if non-null, `strlen(suffix) <= strlen(text)`, and trailing bytes match `suffix`.

#### `contains_ignore_case` (lines 589–622)
- **Signature:** `static bool contains_ignore_case(const char *haystack, const char *needle)`
- **Parameters:** `haystack`, `needle`.
- **Returns:** `true` if `needle` occurs case-insensitively (ASCII folding) in `haystack`. Empty `needle` returns `true`; `NULL` inputs return `false`.

#### `collapse_whitespace_alloc` (lines 624–651)
- **Signature:** `static char *collapse_whitespace_alloc(const char *text)`
- **Parameters:** `text`.
- **Returns:** Newly allocated string with leading/trailing Unicode whitespace trimmed and internal runs collapsed to single `' '`.

#### `trim_inplace` (lines 653–685)
- **Signature:** `static void trim_inplace(char *text)`
- **Parameters:** `text` (mutated in place).
- **Returns:** `void`.
- **Behavior:** Skips leading `is_unicode_space` codepoints, walks backward over UTF-8 continuation bytes (`0x80..0xBF`) to trim trailing `is_unicode_space` codepoints, `memmove`s content to index `0`, and writes `'\0'`.

#### `has_non_whitespace` (lines 687–702)
- **Signature:** `static bool has_non_whitespace(const char *text)`
- **Parameters:** `text`.
- **Returns:** `true` if at least one decoded codepoint is not `is_unicode_space`.

#### `format_thousands` (lines 704–721)
- **Signature:** `static void format_thousands(int64_t value, char out[32])`
- **Parameters:** `value`, `out`.
- **Returns:** `void`.
- **Behavior:** Formats `value` with ASCII comma thousands separators (preserving optional leading `'-'`).

### Section 2: Filesystem & Path Utilities (Lines 727–1110)

#### `path_exists` (lines 727–743)
- **Signature:** `static bool path_exists(const char *path)`
- **Parameters:** `path`.
- **Returns:** `true` if filesystem entry exists (`GetFileAttributesW != INVALID_FILE_ATTRIBUTES` on Windows; `stat == 0` on POSIX).

#### `path_is_directory` (lines 745–761)
- **Signature:** `static bool path_is_directory(const char *path)`
- **Parameters:** `path`.
- **Returns:** `true` if path exists and is a directory (`FILE_ATTRIBUTE_DIRECTORY` on Windows; `S_ISDIR` on POSIX).

#### `make_directory_tree` (lines 763–812)
- **Signature:** `static bool make_directory_tree(const char *path)`
- **Parameters:** `path`.
- **Returns:** `true` if directory exists at end.
- **Behavior & Guards:** Recursively creates intermediate segments on `'/'`/`'\\'`, skipping root `'/'`, Windows drive prefix `X:\` (`index == 2 && copy[1] == ':'`), and UNC prefix `\\` (`index <= 2 && copy[0] == '\\' && copy[1] == '\\'`). Uses `CreateDirectoryW` (Windows) or `mkdir(..., 0755)` (POSIX).

#### `resolve_absolute_path` (lines 814–845)
- **Signature:** `static char *resolve_absolute_path(const char *path)`
- **Parameters:** `path`.
- **Returns:** Heap-allocated canonicalized absolute path (stripping trailing slashes beyond Windows drive root `X:\` on Windows, or `realpath` on POSIX, falling back to `duplicate_string(path)`).

#### `join_path` (lines 847–861)
- **Signature:** `static char *join_path(const char *base, const char *child)`
- **Parameters:** `base`, `child`.
- **Returns:** Heap-allocated joined path using `'\\'` on Windows or `'/'` on POSIX if `base` doesn't already end with a separator.

#### `replace_extension` (lines 863–874)
- **Signature:** `static char *replace_extension(const char *path, const char *new_ext)`
- **Parameters:** `path`, `new_ext`.
- **Returns:** Path with final `.ext` in basename replaced by `new_ext` (or appended if none).

#### `path_basename_ptr` (lines 876–881)
- **Signature:** `static const char *path_basename_ptr(const char *path)`
- **Parameters:** `path`.
- **Returns:** Pointer into `path` after the last `'/'` or `'\\'`, or `path` itself.

#### `path_extension_ptr` (lines 883–887)
- **Signature:** `static const char *path_extension_ptr(const char *path)`
- **Parameters:** `path`.
- **Returns:** Pointer to last `'.'` within basename, or `""` if none.

#### `path_stem_alloc` (lines 889–896)
- **Signature:** `static char *path_stem_alloc(const char *path)`
- **Parameters:** `path`.
- **Returns:** Newly allocated filename stem without extension (keeps dotfile names where `dot == base`).

#### `normalize_path_key` (lines 898–910)
- **Signature:** `static char *normalize_path_key(const char *path)`
- **Parameters:** `path`.
- **Returns:** Lowercased forward-slash key on Windows; `duplicate_string(path)` on POSIX.

#### `paths_equal` (lines 912–919)
- **Signature:** `static bool paths_equal(const char *left, const char *right)`
- **Parameters:** `left`, `right`.
- **Returns:** `true` if `normalize_path_key(left)` equals `normalize_path_key(right)`.

#### `compute_relative_path` (lines 921–1020)
- **Signature:** `static char *compute_relative_path(const char *target_path, const char *base_dir)`
- **Parameters:** `target_path`, `base_dir`.
- **Returns:** Forward-slash relative path from `base_dir` to `target_path` (or `"."` if identical; returns forward-slash absolute `target_norm` on Windows drive mismatch).
- **Behavior & Guards:** Resolves absolute paths, normalizes `'\\'` to `'/'`, splits up to `256` segments each, finds common prefix (case-insensitive `_strnicmp` on Windows, `memcmp` on POSIX), emits `".."` for remaining `base_dir` segments, then appends remaining `target_path` segments.

#### `remove_file_utf8` (lines 1022–1035)
- **Signature:** `static void remove_file_utf8(const char *path)`
- **Parameters:** `path`.
- **Returns:** `void`. Calls `DeleteFileW` (Windows) or `unlink` (POSIX).

#### `open_file_utf8` (lines 1037–1051)
- **Signature:** `static FILE *open_file_utf8(const char *path, const char *mode)`
- **Parameters:** `path`, `mode`.
- **Returns:** Opened `FILE *` (`_wfopen` on Windows, `fopen` on POSIX) or `NULL`.

#### `read_file_bytes` (lines 1053–1080)
- **Signature:** `static bool read_file_bytes(const char *path, uint8_t **out_data, size_t *out_size)`
- **Parameters:** `path`, `out_data`, `out_size`.
- **Returns:** `true` on complete read, allocating `size + 1` bytes with trailing NUL byte (`buffer[read_len] = 0`).

#### `write_file_utf8` (lines 1082–1090)
- **Signature:** `static bool write_file_utf8(const char *path, const char *data, size_t length)`
- **Parameters:** `path`, `data`, `length`.
- **Returns:** `true` if file opened and all `length` bytes written.

#### `resolve_smart_path` (lines 1092–1110)
- **Signature:** `static char *resolve_smart_path(const char *raw_path)`
- **Parameters:** `raw_path`.
- **Returns:** Absolute path resolving `raw_path` directly, stripping a `"core/"` / `"core\\"` prefix if present and missing relative to CWD, or prepending `"core/"` when `core/<raw_path>` exists on disk.

### Section 3: Core Containers & Deduplication State (Lines 1122–1624)

#### `init_text_list` (lines 1122–1126)
- **Signature:** `static void init_text_list(TextList *list)`
- **Behavior:** Zeroes `items = NULL`, `count = 0`, `capacity = 0`.

#### `push_text_owned` (lines 1128–1134)
- **Signature:** `static void push_text_owned(TextList *list, char *owned_text)`
- **Behavior:** Transfers ownership of `owned_text` into `list`, growing capacity by 2x (initial `16`).

#### `push_text_copy` (lines 1136–1138)
- **Signature:** `static void push_text_copy(TextList *list, const char *text)`
- **Behavior:** Pushes `duplicate_string(text)` via `push_text_owned`.

#### `free_text_list` (lines 1140–1148)
- **Signature:** `static void free_text_list(TextList *list)`
- **Behavior:** Frees each item string and the array, then resets fields to zero/`NULL`.

#### `hash_string_fnv` (lines 1150–1157)
- **Signature:** `static uint64_t hash_string_fnv(const char *text, size_t length)`
- **Returns:** 64-bit FNV-1a hash (`offset = 14695981039346656037ULL`, `prime = 1099511628211ULL`).

#### `init_text_counter` (lines 1172–1176)
- **Signature:** `static void init_text_counter(TextCounter *map)`
- **Behavior:** Allocates `64` zeroed `StringMapSlot`s.

#### `free_text_counter` (lines 1178–1190)
- **Signature:** `static void free_text_counter(TextCounter *map)`
- **Behavior:** Frees owned keys for all occupied slots and the slot array, resetting fields.

#### `rehash_text_counter` (lines 1192–1209)
- **Signature:** `static void rehash_text_counter(TextCounter *map, size_t next_capacity)`
- **Behavior:** Allocates `next_capacity` slots, re-inserts occupied entries via linear probing using `hash_string_fnv & (next_capacity - 1)`, frees old array.

#### `get_text_count` (lines 1211–1226)
- **Signature:** `static int get_text_count(const TextCounter *map, const char *key)`
- **Returns:** Associated `value` if `key` exists, or `0` if absent or `NULL`.

#### `add_text_count` (lines 1228–1249)
- **Signature:** `static bool add_text_count(TextCounter *map, const char *key, int delta)`
- **Returns:** `true` if a new key was inserted, `false` if an existing key's count was incremented by `delta`.
- **Behavior & Guards:** Rehashes to `2x` capacity when `(count + 1) * 10 >= capacity * 7`.

#### `has_text_key` (lines 1251–1253)
- **Signature:** `static bool has_text_key(const TextCounter *map, const char *key)`
- **Returns:** `true` iff `get_text_count(map, key) > 0`.

#### `init_hash64_set` (lines 1262–1267)
- **Signature:** `static void init_hash64_set(Hash64Set *set)`
- **Behavior:** Allocates `64`-slot zeroed `keys` and `occupied` arrays.

#### `free_hash64_set` (lines 1269–1276)
- **Signature:** `static void free_hash64_set(Hash64Set *set)`
- **Behavior:** Frees `keys` and `occupied` arrays and zeroes state.

#### `mix_hash64` (lines 1278–1285)
- **Signature:** `static uint64_t mix_hash64(uint64_t value)`
- **Returns:** MurmurHash3 / SplitMix64 64-bit finalizer (`0xff51afd7ed558ccdULL`, `0xc4ceb9fe1a85ec53ULL`).

#### `rehash_hash64_set` (lines 1287–1308)
- **Signature:** `static void rehash_hash64_set(Hash64Set *set, size_t next_capacity)`
- **Behavior:** Re-inserts all occupied 64-bit keys into a new `next_capacity` table.

#### `insert_hash64` (lines 1310–1326)
- **Signature:** `static bool insert_hash64(Hash64Set *set, uint64_t key)`
- **Returns:** `true` if inserted, `false` if already present. Rehashes at `>= 70%` load.

#### `push_int` (lines 1334–1340)
- **Signature:** `static void push_int(IntList *list, int value)`
- **Behavior:** Appends `value` to `IntList`, growing capacity by 2x (initial `8`).

#### `free_int_list` (lines 1342–1347)
- **Signature:** `static void free_int_list(IntList *list)`
- **Behavior:** Frees `items` and zeroes `IntList`.

#### `init_lsh_map` (lines 1362–1366)
- **Signature:** `static void init_lsh_map(LshBucketMap *map)`
- **Behavior:** Allocates `256` zeroed `LshSlot`s.

#### `free_lsh_map` (lines 1368–1380)
- **Signature:** `static void free_lsh_map(LshBucketMap *map)`
- **Behavior:** Frees `doc_indices` in all occupied slots and frees the `slots` array.

#### `hash_lsh_key` (lines 1382–1389)
- **Signature:** `static uint64_t hash_lsh_key(int band, const uint64_t rows[MINHASH_ROWS])`
- **Returns:** 64-bit mixed hash over `band` and all `MINHASH_ROWS` (`4`) signature values.

#### `equal_lsh_key` (lines 1391–1401)
- **Signature:** `static bool equal_lsh_key(const LshSlot *slot, int band, const uint64_t rows[MINHASH_ROWS])`
- **Returns:** `true` if `slot->band == band` and all `MINHASH_ROWS` match element-wise.

#### `rehash_lsh_map` (lines 1403–1420)
- **Signature:** `static void rehash_lsh_map(LshBucketMap *map, size_t next_capacity)`
- **Behavior:** Re-inserts occupied `LshSlot` structs by value (moving `doc_indices` ownership) into `next_capacity` slots.

#### `find_lsh_bucket` (lines 1422–1436)
- **Signature:** `static const IntList *find_lsh_bucket(const LshBucketMap *map, int band, const uint64_t rows[MINHASH_ROWS])`
- **Returns:** Pointer to matching bucket's `IntList`, or `NULL` if unmapped/empty.

#### `insert_lsh_bucket` (lines 1438–1460)
- **Signature:** `static void insert_lsh_bucket(LshBucketMap *map, int band, const uint64_t rows[MINHASH_ROWS], int doc_index)`
- **Behavior:** Rehashes at `>= 70%` load; appends `doc_index` to existing matching bucket or initializes a new slot with `doc_index`.

#### `push_page_item` (lines 1478–1488)
- **Signature:** `static void push_page_item(PageItemList *list, BoxRect bbox, BlockKind kind, char *owned_content)`
- **Behavior:** Appends `(bbox, kind, owned_content)` into `PageItemList`, growing capacity by 2x (initial `32`).

#### `free_page_items` (lines 1490–1498)
- **Signature:** `static void free_page_items(PageItemList *list)`
- **Behavior:** Frees all `content` strings and the `items` array.

#### `init_block_list` (lines 1511–1515)
- **Signature:** `static void init_block_list(BlockList *list)`
- **Behavior:** Zeroes `BlockList` fields.

#### `push_block` (lines 1517–1526)
- **Signature:** `static void push_block(BlockList *list, BlockKind kind, char *owned_text)`
- **Behavior:** Appends `(kind, owned_text)` to `BlockList`, growing capacity by 2x (initial `32`).

#### `free_block_list` (lines 1528–1536)
- **Signature:** `static void free_block_list(BlockList *list)`
- **Behavior:** Frees each block's `text` and the `items` array.

#### `push_hash64` (lines 1544–1551)
- **Signature:** `static void push_hash64(Hash64List *list, uint64_t value)`
- **Behavior:** Appends `value` to `Hash64List`, growing capacity by 2x (initial `16`).

#### `free_hash64_list` (lines 1553–1558)
- **Signature:** `static void free_hash64_list(Hash64List *list)`
- **Behavior:** Frees `items` and zeroes `Hash64List`.

#### `init_extracted_doc` (lines 1573–1579)
- **Signature:** `static void init_extracted_doc(ExtractedDocument *doc, const char *source_type)`
- **Behavior:** Zeroes `doc`, copies `source_type` via `fz_strlcpy`, and initializes `blocks`, `saved_images`, and `image_digests`.

#### `free_extracted_doc` (lines 1581–1586)
- **Signature:** `static void free_extracted_doc(ExtractedDocument *doc)`
- **Behavior:** Frees `blocks`, `saved_images`, `image_dhashes`, and `image_digests`.

#### `init_corpus_state` (lines 1603–1612)
- **Signature:** `static void init_corpus_state(CorpusState *state)`
- **Behavior:** Initializes `exact_hashes`, `lsh_buckets`, `paragraph_counts`, `image_doc_counts`, `corpus_dhashes`, and zeroes `signatures`/`signature_count`/`signature_capacity`.

#### `free_corpus_state` (lines 1614–1624)
- **Signature:** `static void free_corpus_state(CorpusState *state)`
- **Behavior:** Releases all nested hash tables, sets, and `signatures` array inside `CorpusState`.

### Section 4: Hashing (SHA-256, RFC 7693 BLAKE2b-64, Mersenne 61 Mul) (Lines 1630–1791)

#### `compute_sha256_hex` (lines 1630–1644)
- **Signature:** `static void compute_sha256_hex(const uint8_t *data, size_t size, char hex_out[65])`
- **Parameters:** `data`, `size`, `hex_out`.
- **Returns:** `void` (writes 64 lowercase hex chars plus NUL).
- **Behavior:** Uses MuPDF's `fz_sha256_init`, `fz_sha256_update` (if `data && size > 0`), and `fz_sha256_final`.

#### `rotate_right64` (lines 1646–1648)
- **Signature:** `static uint64_t rotate_right64(uint64_t value, int bits)`
- **Returns:** 64-bit circular right rotation `(value >> bits) | (value << (64 - bits))`.

#### `load_le64` (lines 1650–1654)
- **Signature:** `static uint64_t load_le64(const uint8_t *src)`
- **Returns:** Little-endian 64-bit unsigned integer assembled byte-by-byte from `src[0..7]` without alignment assumptions.

#### `blake2b_compress` (lines 1656–1721)
- **Signature:** `static void blake2b_compress(uint64_t state[8], const uint8_t block[128], uint64_t t0, uint64_t t1, bool is_last)`
- **Parameters:** `state` (8-word chaining state), `block` (128-byte chunk), `t0`/`t1` (128-bit byte offset), `is_last` (final-block flag).
- **Returns:** `void` (updates `state` in place).
- **Behavior:** Executes 12 rounds of RFC 7693 BLAKE2b compression using `B2B_G` and the 12-row `sigma` permutation table, inverting `v[14]` when `is_last` is `true`.

#### `compute_blake2b_64` (lines 1723–1757)
- **Signature:** `static uint64_t compute_blake2b_64(const uint8_t *data, size_t size)`
- **Parameters:** `data`, `size`.
- **Returns:** 64-bit (`8`-byte) unkeyed BLAKE2b digest (`state[0]`).
- **Behavior & Guards:** Initializes `state[0] ^= 0x01010008ULL` (`digest_size=8`, `fanout=1`, `depth=1`), compresses full 128-byte blocks while `size - offset > 128`, then zero-pads and compresses the final block (`is_last = true`, handling empty `size == 0` inputs).

#### `reduce_mersenne61` (lines 1759–1765)
- **Signature:** `static uint64_t reduce_mersenne61(uint64_t value)`
- **Returns:** `value mod (2^61 - 1)` via single Mersenne folding `(value & MINHASH_PRIME) + (value >> 61)` and conditional subtraction.

#### `multiply_mod_mersenne` (lines 1767–1791)
- **Signature:** `static uint64_t multiply_mod_mersenne(uint64_t left, uint64_t right)`
- **Parameters:** `left`, `right` (each `< 2^61`).
- **Returns:** `(left * right) mod (2^61 - 1)` computed in pure 64-bit `uint64_t` arithmetic by splitting into 31-bit halves (`l_lo`, `l_hi`, `r_lo`, `r_hi`) and reducing cross-terms `hi * 2^62 ≡ 2 * hi` and `mid * 2^31` without 128-bit compiler extensions (`__int128`).
