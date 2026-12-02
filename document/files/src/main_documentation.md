<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/src/main.cpp` — Application Entry Point & Mode Orchestrator

- **Source File:** `core/src/main.cpp` ([View Source](../../../core/src/main.cpp))
- **Line Count:** `3172` lines
- **Language / Standard:** C++23 (uses `<stdfloat>` / `std::bfloat16_t` and `std::filesystem`; includes Win32 console/process APIs under `_WIN32` with POSIX inline fallbacks)
- **Subsystem:** CLI Dispatch, Interactive Menu, Runtime Path Resolution, Hardware Benchmark, Training Session Orchestration & Chat/Inference Frontend
- **Related Headers:** [ai.hpp](../../../core/include/ai.hpp), [config.hpp](../../../core/include/config.hpp), [optimizer.hpp](../../../core/include/optimizer.hpp), [telemetry.hpp](../../../core/include/telemetry.hpp), [forward_pass.cuh](../../../core/src/CUDA/kernel/forward_pass.cuh)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** The top-level C++23 executable entry point and pipeline orchestrator for `app.exe` (and `test.exe` when compiled with `AXIOM_TEST_RUNNER`).
- **What it does:** Parses command-line options (`--chat`, `--bulk`, `--benchmark`, `--test`, `--use`, `--help`, path/hyperparameter/cleanup flags), resolves runtime workspace paths, presents the interactive console menu `[1..5]`, runs the direct GQA / legacy perceptron chat and inference frontends, drives the 3-stage hardware and CUTLASS saturation benchmark, coordinates multimodal bulk ingestion and epoch-based training with dynamic learning-rate scheduling and divergence recovery, and executes/restores state around automated test suites.
- **How it works:** Centralizes all path resolution (`locate_core_dir`, `ensure_runtime_directories`, `resolve_chat_paths`), hyperparameter setup, `Parser` / `Portion` / `Optimizer` / `AI` lifecycle ownership, and error/checkpoint policies inside `main.cpp`, passing pre-resolved configuration downward while keeping utility and CUDA layers passive. Defers legacy flat-weight (`24 GiB`) and training-embedding (`4.06 GiB`) VRAM allocations at startup until a specific mode requires them.
- **Why it exists:** Enforces Project Axiom's single-orchestrator architecture (`"main() is the orchestrator"` per [main.cpp#L17-L19](../../../core/src/main.cpp#L17-L19)), ensuring lower subsystems never independently pick paths, hyperparameters, or lifecycle policies.

---

## 2. Dependencies & Includes

### Preprocessor Definitions

| Macro | Purpose | Source Line |
| :--- | :--- | :--- |
| `NOMINMAX` | Defined before includes so `<windows.h>` does not define `min()`/`max()` preprocessor macros | [main.cpp#L26](../../../core/src/main.cpp#L26) |

### Standard C++23 & C++ Library Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<chrono>` | `steady_clock`, `system_clock`, and `duration` for TTFT, tokens/sec, ETA, validation exclusion, and archive timestamps | [main.cpp#L28](../../../core/src/main.cpp#L28) |
| `<cmath>` | `std::cos` (cosine LR annealing) and `std::isfinite` (loss/validation NaN/Inf divergence guard) | [main.cpp#L29](../../../core/src/main.cpp#L29) |
| `<cstdint>` | Fixed-width integer types (`uint32_t`, `uint64_t`, `uintmax_t`) | [main.cpp#L30](../../../core/src/main.cpp#L30) |
| `<cstdlib>` | `std::system` for spawning `<core_dir>/test.exe --test` in non-`AXIOM_TEST_RUNNER` builds | [main.cpp#L31](../../../core/src/main.cpp#L31) |
| `<cstring>` | `std::memcmp` for checking `"AXIOM_V1"` and `"AXIOM_V2"` checkpoint signatures | [main.cpp#L32](../../../core/src/main.cpp#L32) |
| `<deque>` | Included standard container header | [main.cpp#L33](../../../core/src/main.cpp#L33) |
| `<filesystem>` | Path manipulation, directory creation, disk space query, file size, rename, copy, and removal | [main.cpp#L34](../../../core/src/main.cpp#L34) |
| `<iomanip>` | Stream manipulators (`std::setfill`, `std::setw`, `std::fixed`, `std::setprecision`, `std::showpos`, `std::noshowpos`) | [main.cpp#L35](../../../core/src/main.cpp#L35) |
| `<iostream>` | Console standard I/O streams (`std::cin`, `std::cout`, `std::cerr`, `std::flush`) | [main.cpp#L36](../../../core/src/main.cpp#L36) |
| `<limits>` | `std::numeric_limits<std::streamsize>::max()` inside `safeCin()` | [main.cpp#L37](../../../core/src/main.cpp#L37) |
| `<optional>` | `std::optional<double>` (`first_loss`) for first-reported loss tracking | [main.cpp#L38](../../../core/src/main.cpp#L38) |
| `<sstream>` | `std::ostringstream` and `std::istringstream` for duration formatting and integer menu parsing | [main.cpp#L39](../../../core/src/main.cpp#L39) |
| `<stdfloat>` | C++23 `std::bfloat16_t` element size calculations and dummy benchmark context buffers | [main.cpp#L40](../../../core/src/main.cpp#L40) |
| `<string>` | `std::string`, `std::getline`, `std::stof`, `std::stod`, `std::stoul`, `std::stoull`, `std::to_string` | [main.cpp#L41](../../../core/src/main.cpp#L41) |
| `<type_traits>` | Included standard type-traits header | [main.cpp#L42](../../../core/src/main.cpp#L42) |
| `<vector>` | Candidate path lists, token/prediction vectors, and preview buffers | [main.cpp#L43](../../../core/src/main.cpp#L43) |

### Platform Headers (`_WIN32` vs `#else`)

| Header / Guard | Purpose | Source Lines |
| :--- | :--- | :--- |
| `<conio.h>` (`_WIN32`) | `_kbhit()` and `_getch()` for non-blocking training hotkeys and key-press pauses | [main.cpp#L46](../../../core/src/main.cpp#L46) |
| `<io.h>` (`_WIN32`) | `_isatty()` and `_fileno()` for TTY vs redirected pipe detection | [main.cpp#L47](../../../core/src/main.cpp#L47) |
| `<windows.h>` (`_WIN32`) | Module path (`GetModuleFileNameW`), UTF-8 console (`SetConsoleOutputCP`, `SetConsoleCP`), VT ANSI mode (`ENABLE_VIRTUAL_TERMINAL_PROCESSING`), `MEMORYSTATUSEX`, `PeekNamedPipe` | [main.cpp#L50](../../../core/src/main.cpp#L50) |
| `<psapi.h>` (`_WIN32`) | `PROCESS_MEMORY_COUNTERS` and `GetProcessMemoryInfo` (ordered strictly after `<windows.h>` inside `// clang-format off`) | [main.cpp#L51](../../../core/src/main.cpp#L51) |
| `<unistd.h>` (`#else`) | POSIX `isatty()` plus inline stubs `_kbhit()`, `_getch()`, `_isatty()`, `_fileno()` | [main.cpp#L54-L70](../../../core/src/main.cpp#L54-L70) |

### Project Headers & Third-Party Header Policy

No third-party headers (e.g., CUTLASS or MuPDF) are included directly in `main.cpp`; GPU compute and telemetry are invoked through the project headers below:

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `"../include/ai.hpp"` | `AI`, `TransformerLayout`, `Parser`, `Input`, `Elements`, `Portion`, `Optimizer`, `TrainStatus`, `TrainingTelemetry`, `SamplingConfig`, vocabulary checksum helpers | [main.cpp#L73](../../../core/src/main.cpp#L73) |
| `"../include/config.hpp"` | `AppMode`, `FormatGuard`, `config::*`, `axiom::*`, `vocab::*` compile-time defaults and path constants | [main.cpp#L74](../../../core/src/main.cpp#L74) |
| `"../include/optimizer.hpp"` | `Portion` and `Optimizer` host streaming/prefetch APIs | [main.cpp#L75](../../../core/src/main.cpp#L75) |
| `"../include/telemetry.hpp"` | `AxiomTelemetry`, `HardwareSpecs`, `get_gpu_telemetry`, `run_vram_saturation_benchmark`, `run_cutlass_saturation_benchmark` | [main.cpp#L76](../../../core/src/main.cpp#L76) |
| `"../src/CUDA/kernel/forward_pass.cuh"` | CUDA forward-pass kernel declarations | [main.cpp#L77](../../../core/src/main.cpp#L77) |

### Conditional Test Suite Forward Declarations (`#ifdef AXIOM_TEST_RUNNER`, lines 79–91)

When compiled with `AXIOM_TEST_RUNNER` defined, `main.cpp` forward-declares 11 external boolean test suite entry points:

- `test_path()`, `test_ifstream()`, `test_embeddings()`, `test_tokenization()`, `test_optimizer()`, `test_cuda_transfer()`, `test_transfer()`, `test_ai()`, `test_inference()`, `test_identifier()`, `test_decompressor()` ([main.cpp#L80-L90](../../../core/src/main.cpp#L80-L90)).

---

## 3. Constants, Macros, Types & Data Structures

### Preprocessor Macros & Compile-Time Switches

| Symbol | Scope / Location | Description |
| :--- | :--- | :--- |
| `NOMINMAX` | File-top ([main.cpp#L26](../../../core/src/main.cpp#L26)) | Suppresses Win32 `min`/`max` macro definitions |
| `_WIN32` | Conditional blocks ([main.cpp#L45](../../../core/src/main.cpp#L45), [L100](../../../core/src/main.cpp#L100), [L373](../../../core/src/main.cpp#L373), [L489](../../../core/src/main.cpp#L489), [L1560](../../../core/src/main.cpp#L1560), [L2631](../../../core/src/main.cpp#L2631)) | Selects Win32 APIs vs non-Windows POSIX stubs and skips Windows-only telemetry/code-page calls |
| `AXIOM_TEST_RUNNER` | Test runner guard ([main.cpp#L79](../../../core/src/main.cpp#L79), [L2019](../../../core/src/main.cpp#L2019)) | Compiles direct calls to the 11 `test_*()` suites instead of launching `<core_dir>/test.exe --test` via `std::system()` |

### Function-Scoped `constexpr` Constants & Key Inline Literals

| Constant / Literal | Type / Value | Scope / Line | Purpose |
| :--- | :--- | :--- | :--- |
| `bench_passes` | `constexpr int = 100` | `run_hardware_benchmark` ([L1198](../../../core/src/main.cpp#L1198)) | Timed forward/decode passes after `10` warmup iterations |
| `SAFETY_HEADROOM_BYTES` | `constexpr size_t = 2048ULL * 1024 * 1024` | `run_hardware_benchmark` ([L1304](../../../core/src/main.cpp#L1304)) | `2.0 GB` VRAM headroom preserved for OS & DWM during Stage 2 VRAM saturation |
| `sat_M`, `sat_N`, `sat_K` | `constexpr int = 2048`, `4096`, `4096` | `run_hardware_benchmark` ([L1343-L1345](../../../core/src/main.cpp#L1343-L1345)) | CUTLASS Tensor Core GEMM dimensions (`68.7 GFLOPs/sweep`) in Stage 3 |
| `sat_iters` | `constexpr int = 1000` | `run_hardware_benchmark` ([L1346](../../../core/src/main.cpp#L1346)) | Sustained sweep iteration count in Stage 3 |
| `max_divergence_retries` | `constexpr size_t = 3` | `run_training_loop` ([L1473](../../../core/src/main.cpp#L1473)) | Maximum LR-halving restart budget when training diverges |
| `math_pi` | `constexpr float = 3.14159265358979323846f` | `run_training_loop` ([L1623](../../../core/src/main.cpp#L1623)) | Pi constant used in cosine LR decay |
| `bar_width` | `constexpr int = 16` | `run_training_loop` ([L1743](../../../core/src/main.cpp#L1743)) | Character width of ASCII training progress bar |
| `preview_dims` | `constexpr size_t = 8` | `execute_training_session` ([L2243](../../../core/src/main.cpp#L2243)) | Maximum embedding coordinates printed per preview token |
| `allocate_legacy_flat` | `constexpr bool = false` | `main` ([L3035](../../../core/src/main.cpp#L3035)) | Defers `24 GiB` (`S=1024, D=2048`) legacy flat weight allocation at startup |
| `allocate_embeddings` | `constexpr bool = false` | `main` ([L3036](../../../core/src/main.cpp#L3036)) | Defers `4.06 GiB` training embedding allocation at startup |
| `0x4D4F4958U` / `0x4D4F4958` | `uint32_t` (`"XIOM"`) | `run_chat_engine` ([L558](../../../core/src/main.cpp#L558)), `run_inference_engine` ([L879](../../../core/src/main.cpp#L879)) | Little-endian magic header identifying stacked GQA transformer checkpoints |
| `"AXIOM_V1"` / `"AXIOM_V2"` | 8-byte signature | `run_chat_engine` ([L567-L568](../../../core/src/main.cpp#L567-L568)) | Magic header identifying trained perceptron / legacy transformer checkpoints |
| `12288` / `64` | byte thresholds | `run_chat_engine` ([L801-L803](../../../core/src/main.cpp#L801-L803)) | Compacts `conversation_history` when length exceeds `12288` bytes by finding next `<|im_start|>user` after offset `64` |
| `16.0` | `double` threshold | `run_training_loop` ([L1706](../../../core/src/main.cpp#L1706)), `execute_training_session` ([L2353](../../../core/src/main.cpp#L2353)) | Divergence / pre-existing diverged checkpoint validation-loss ceiling |

### `struct EmbeddedDataCleanup` ([main.cpp#L2092-L2123](../../../core/src/main.cpp#L2092-L2123))

RAII scope guard ensuring `embedded_data.bin` and its sibling staging temporary files are cleaned up on every exit path of `execute_training_session()`.

| Member | Type | Description |
| :--- | :--- | :--- |
| `optimizer` | `Optimizer&` | Reference to the streaming optimizer whose background prefetch thread and file handle must be closed before file deletion on Windows ([L2094](../../../core/src/main.cpp#L2094)) |
| `portion` | `Portion&` | Reference to host buffer descriptor whose vectors and offset are reset ([L2095](../../../core/src/main.cpp#L2095)) |
| `path` | `const std::filesystem::path&` | Path to temporary token ocean file (`embedded_data.bin`) ([L2096](../../../core/src/main.cpp#L2096)) |

---

## 4. Functions, Methods & Kernels Reference

### Platform Compatibility Inline Stubs (`#ifndef _WIN32`, lines 55–70)

#### `inline int _kbhit()` ([main.cpp#L55-L58](../../../core/src/main.cpp#L55-L58))
- **Parameters:** None.
- **Return Value:** `int` — unconditionally returns `0` (non-blocking console key check disabled outside Windows).

#### `inline int _getch()` ([main.cpp#L59-L62](../../../core/src/main.cpp#L59-L62))
- **Parameters:** None.
- **Return Value:** `int` — delegates to `getchar()`.

#### `inline int _isatty(int fd)` ([main.cpp#L63-L66](../../../core/src/main.cpp#L63-L66))
- **Parameters:** `fd` — file descriptor.
- **Return Value:** `int` — delegates to POSIX `isatty(fd)`.

#### `inline int _fileno(FILE* stream)` ([main.cpp#L67-L70](../../../core/src/main.cpp#L67-L70))
- **Parameters:** `stream` — C stdio `FILE*` stream.
- **Return Value:** `int` — delegates to POSIX `fileno(stream)`.

---

### Runtime Directory & Path Resolution

#### `std::filesystem::path locate_core_dir()` ([main.cpp#L98-L123](../../../core/src/main.cpp#L98-L123))
- **Parameters:** None.
- **Return Value:** `std::filesystem::path` — resolved path to the `core/` directory.
- **Control Flow & Guards:**
  1. On `_WIN32`, calls `GetModuleFileNameW(NULL, buf, MAX_PATH)`; if `len > 0 && len < MAX_PATH` and `exe_dir / config::asset_folder` exists, returns `exe_dir`.
  2. Checks `std::filesystem::current_path() / config::asset_folder`, returning `cur` if found.
  3. Checks `cur / "core" / config::asset_folder`, returning `cur / "core"` if found.
  4. Falls back to `std::filesystem::absolute(__FILE__).parent_path().parent_path()`, returning `cur` if `p.empty()`.

#### `void ensure_runtime_directories(const std::filesystem::path& core_dir)` ([main.cpp#L125-L131](../../../core/src/main.cpp#L125-L131))
- **Parameters:** `core_dir` — resolved `core/` root directory.
- **Return Value:** `void`.
- **Control Flow:** Calls `std::filesystem::create_directories` for `core_dir / config::training_folder` and `core_dir / config::models_folder` using a cleared `std::error_code` to suppress non-fatal errors.

#### `void resolve_chat_paths(const std::filesystem::path& core_dir, const std::filesystem::path& custom_weights, const std::filesystem::path& custom_vocab, std::filesystem::path& out_weights, std::filesystem::path& out_vocab)` ([main.cpp#L133-L193](../../../core/src/main.cpp#L133-L193))
- **Parameters:**
  - `core_dir` — resolved `core/` root path.
  - `custom_weights`, `custom_vocab` — CLI overrides (empty when unspecified).
  - `out_weights`, `out_vocab` — output paths populated with resolved checkpoint/vocab locations.
- **Return Value:** `void`.
- **Control Flow:**
  - When `custom_weights` is non-empty, assigns `out_weights = custom_weights`. Otherwise initializes `out_weights = model_dir / config::llm_weights_file` and probes 8 ordered candidate paths across `core_dir / models`, `core_dir.parent_path() / models`, `core_dir / training`, and `core_dir.parent_path() / training` (`llm_weights_file`, `llm_weights_3b_file`, `weights_file`), picking the first existing file.
  - When `custom_vocab` is non-empty, assigns `out_vocab = custom_vocab`. Otherwise initializes `out_vocab = model_dir / config::llm_vocab_file` and probes 6 ordered candidate paths across the same directories (`llm_vocab_file`, `vocab_file`).

---

### Console Formatting & User Input Helpers

#### `std::string format_duration(uint64_t total_seconds)` ([main.cpp#L200-L220](../../../core/src/main.cpp#L200-L220))
- **Parameters:** `total_seconds` — elapsed or remaining duration in seconds.
- **Return Value:** `std::string` — formatted as `"Xh YYm"` (`hours > 0`), `"Xm YYs"` (`minutes > 0`), or `"Xs"`.

#### `inline void strip_utf8_bom(std::string& s)` ([main.cpp#L223-L230](../../../core/src/main.cpp#L223-L230))
- **Parameters:** `s` — input string modified in place.
- **Return Value:** `void`.
- **Control Flow:** Checks `s.size() >= 3` and leading bytes `0xEF`, `0xBB`, `0xBF` (commonly emitted by PowerShell pipes), erasing the 3-byte prefix when matched.

#### `void safeCin()` ([main.cpp#L233-L240](../../../core/src/main.cpp#L233-L240))
- **Parameters:** None.
- **Return Value:** `void`.
- **Control Flow:** Clears `std::cin` error flags if `!std::cin` and flushes the buffer up to `'\n'` via `std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n')`. (Declared helper; not directly invoked elsewhere in `main.cpp`.)

#### `int read_choice()` ([main.cpp#L243-L264](../../../core/src/main.cpp#L243-L264))
- **Parameters:** None.
- **Return Value:** `int` — parsed menu integer on valid single-integer line; `0` on malformed input or EOF.
- **Control Flow:** Loops `std::getline(std::cin, line)`, calls `strip_utf8_bom(line)`, skips blank/whitespace-only lines (`find_first_not_of(" \t\r\n") == npos`), and extracts `(iss >> choice) && !(iss >> extra)` so trailing characters (e.g., `"1abc"`) are rejected as `0`.

#### `void pause_exit()` ([main.cpp#L267-L279](../../../core/src/main.cpp#L267-L279))
- **Parameters:** None.
- **Return Value:** `void`.
- **Control Flow:** Returns immediately if `!_isatty(_fileno(stdin))`; otherwise prints exit prompt, drains buffered `_kbhit()` characters via `_getch()`, and blocks for one final `_getch()`.

#### `void pause_menu()` ([main.cpp#L282-L300](../../../core/src/main.cpp#L282-L300))
- **Parameters:** None.
- **Return Value:** `void`.
- **Control Flow:** If stdin is not a TTY, consumes one pending line via `std::getline` when `std::cin && !std::cin.eof()` and returns; on TTY drains `_kbhit()` via `_getch()`, prompts `"Press Enter to return to main menu..."`, and waits on `std::getline(std::cin, dummy)`.

#### `std::string fetch_argument(int count, char* argument[])` ([main.cpp#L303-L306](../../../core/src/main.cpp#L303-L306))
- **Parameters:** `count` (`argc`), `argument` (`argv`).
- **Return Value:** `std::string` — `argument[1]` if `count > 1`, otherwise empty string. (Utility helper; `main()` parses the full `argv` vector directly.)

#### `AppMode collect_user_input()` ([main.cpp#L309-L362](../../../core/src/main.cpp#L309-L362))
- **Parameters:** None.
- **Return Value:** `AppMode` — `Chat` (`1`), `Test` (`2`), `Benchmark` (`3`), `BulkTrain` (`4`), or `Exit` (`5`, `8`, stream failure/EOF, or invalid choice when stdin is not a TTY).
- **Control Flow:** Loops printing the `"Welcome to AXIOM"` `[1..5]` console menu and reading `read_choice()`.

---

### Hardware Telemetry & Loss Reporting

#### `void print_hardware_telemetry(const Portion& portion, const Optimizer& optimizer)` ([main.cpp#L367-L441](../../../core/src/main.cpp#L367-L441))
- **Parameters:**
  - `portion` — host RAM buffer/token pool descriptor (`ram_buffer_size`, `ram_buffer_token_ids`, `context_window_size`, `all_elements`).
  - `optimizer` — optimizer stream controller (`is_token_mode()`, `is_prefetch_running()`).
- **Return Value:** `void`.
- **Control Flow:**
  - On `_WIN32`, queries `GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))` for process working set MB and `GlobalMemoryStatusEx(&memInfo)` for available/total physical RAM GB.
  - Queries GPU free/total VRAM via `get_gpu_telemetry(&gpu_free, &gpu_total)` and current working path disk free space via `std::filesystem::space`.
  - Under `FormatGuard`, prints fixed-precision telemetry showing pinned write-combining CPU cache bypass, RAM pool + `4x` ring size (or single-pool / BF16 stream size), process/system RAM, GPU context window KB (`uint32_t` IDs vs `std::bfloat16_t` gather), free/total VRAM MB, and disk free GB.

#### `void print_loss(AI& ai, size_t step, std::optional<double>& first_loss)` ([main.cpp#L449-L478](../../../core/src/main.cpp#L449-L478))
- **Parameters:** `ai` — neural engine, `step` — step index, `first_loss` — optional baseline loss updated on first successful read.
- **Return Value:** `void`.
- **Control Flow:** Calls `ai.read_loss(loss, steps)`; logs `[!]` error on failure; sets `first_loss = loss` if unset; formats `[Step N] loss <val>` and signed percent change vs `*first_loss` when `*first_loss > 0.0` under `FormatGuard`. (Standalone helper alongside the `ai.read_telemetry()` reporting path in `run_training_loop()`.)

---

### Interactive Chat & Inference Frontends

#### `void run_chat_engine(AI& ai, Parser& parser, Input& input, const std::filesystem::path& weights_path, const std::filesystem::path& vocab_path)` ([main.cpp#L483-L856](../../../core/src/main.cpp#L483-L856))
- **Parameters:** `ai`, `parser`, `input`, `weights_path`, `vocab_path`.
- **Return Value:** `void`.
- **Control Flow & Guards:**
  1. On `_WIN32`, enables `ENABLE_VIRTUAL_TERMINAL_PROCESSING` on `STD_OUTPUT_HANDLE` for ANSI color output.
  2. Resolves `target_weights` and `target_vocab` from `locate_core_dir()` fallback candidate lists if the passed paths do not exist on disk.
  3. Opens `target_weights` in binary mode to detect checkpoint format: `0x4D4F4958U` (`"XIOM"`) sets `is_transformer = true`; otherwise reads 8 bytes at offset `0` and compares against `"AXIOM_V1"` or `"AXIOM_V2"` to set `is_perceptron = true`.
  4. **Stacked GQA Transformer path (`is_transformer`):** If `!ai.has_transformer_model()`, loads vocabulary via `ai.load_vocabulary(target_vocab.string())` and maps weights via `ai.load_axiom_model_mmap(target_weights.string().c_str())` (returning early on load failure). Prints architecture banner (`ai.config_.num_layers`, `hidden_dim`, `feedforward_network_dimension`, `num_q_heads`, `num_kv_heads`, `head_dim`, `max_seq_len`, `vocab_size`).
  5. **Perceptron / Trained Transformer path (`is_perceptron`):** Searches `perceptron_vocab_candidates` if `target_vocab` is missing; loads vocabulary via `parser.load_vocabulary(target_vocab, input)` if present; computes `expected_vocabulary_checksum = compute_vocabulary_checksum(input)` and loads weights via `ai.load_weights(...)`; binds `ai.active_vocab_size = compute_active_vocabulary(input, ai.vocab_size)` if `> 0`; inspects `ai.enable_transformer && !ai.layer_weights.empty() && ai.layer_weights[0].d_query_weights != nullptr` and `ai.resolve_transformer_layout()` to display parameter counts and architecture banner.
  6. Returns early with error and conversion tip if neither format matches.
  7. Initializes `conversation_history` with `<|im_start|>system\nYou are Project Axiom, an expert C++23, CUDA, and systems programming AI.<|im_end|>\n` and `current_temp = 0.0f`.
  8. **Interactive REPL loop:** Reads line via `std::getline`, calls `strip_utf8_bom`, trims trailing `\r`/space/tab, handles `exit`/`quit`/`:q`, `clear`/`reset` (restores system prompt), and `temp <val>` (parses via `std::stof` inside `try/catch`).
  9. **Generation:**
     - If `ai.has_transformer_model()`, appends `<|im_start|>user\n...<|im_end|>\n<|im_start|>assistant\n`, invokes `ai.generate(conversation_history, 1024, current_temp, 40, 0.9f, callback)` capturing first-token timestamp and token count, appends `assistant_reply + "<|im_end|>\n"`, and compacts `conversation_history` when `.size() > 12288` by slicing from the first `"<|im_start|>user"` found at or after offset `64` and prepending the system turn.
     - Otherwise invokes `ai.generate(user_input, parser, input, 128, SamplingConfig{current_temp, 40, 0.9f}, callback)`, inserting spaces between non-BPE tokens (`!input.byte_pair_enabled`).
  10. Prints per-turn `TTFT` (ms), decode speed (`t/s` computed from `token_count > 1` and `gen_sec > 0.001`), generated token count, and temperature.

#### `void run_inference_engine(AI& ai, Parser& parser, Input& input, const std::filesystem::path& weights_path, const std::filesystem::path& vocab_path)` ([main.cpp#L858-L1168](../../../core/src/main.cpp#L858-L1168))
- **Parameters:** `ai`, `parser`, `input`, `weights_path`, `vocab_path`.
- **Return Value:** `void`.
- **Control Flow & Guards:**
  1. Probes `target_weights` for magic `0x4D4F4958`; if missing, scans candidate directories under `core_dir` and `core_dir.parent_path()` checking `magic == config::axiom_model_magic` for weights and finding `target_vocab`.
  2. When `is_transformer`, loads `ai.load_vocabulary` + `ai.load_axiom_model_mmap`. Otherwise loads `parser.load_vocabulary` (returning on failure if file exists), loads `ai.load_weights(target_weights.string(), expected_vocabulary_checksum)` (returning on failure if file exists, or warning and continuing with baseline weights if absent), calls `parser.build_embedding_table(input)`, and updates `ai.active_vocab_size`.
  3. Prints model architecture banner (GQA vs Multi-Layer Causal Transformer vs Single Dedicated Multimodal Perceptron).
  4. **Prompt loop:** Reads prompt, strips BOM, coalesces any multi-line paste waiting in TTY (`_isatty(_fileno(stdin)) && _kbhit()`), and exits on `exit`/`quit`/`:q`.
  5. If `ai.has_transformer_model()`, streams `256` tokens at `temp=0.2f, top_k=40, top_p=0.9f`.
  6. Otherwise runs `parser.tokenize_for_inference(input, line)`, prints token IDs, constructs `context_ids = parser.build_context_ids(tokens, config::context_window_size)`, profiles `ai.predict_tokens(context_ids, prediction)` with `AxiomTelemetry`, resolves `predicted_token_id` via `ai.last_predicted_token_id` (falling back to `parser.decode_token` if `0` and embedding table is non-empty), prints first 4 output tensor scalars and predicted token string, then runs `128`-token `ai.generate` stream (`SamplingConfig{0.7f, 40, 0.9f}`).
- *(Note: Currently defined in `main.cpp` with no active caller; see `--use` handling note in `main()` below.)*

---

### Hardware Benchmark

#### `void run_hardware_benchmark(AI& ai, Parser& parser, Input& input)` ([main.cpp#L1173-L1386](../../../core/src/main.cpp#L1173-L1386))
- **Parameters:** `ai`, `parser`, `input` (`parser` and `input` are present in signature; GPU/model operations run directly through `ai` and `AxiomTelemetry`).
- **Return Value:** `void`.
- **Control Flow & Resource Management:**
  1. Queries `AxiomTelemetry::get_specs()` and prints GPU device name, `sm_<major><minor>`, memory bus width, peak bandwidth (`GB/s`), peak dense BF16 TFLOPs, and free/total VRAM MB.
  2. **Stage 1/3 (Micro-Dispatch Latency & Decode Throughput, `bench_passes = 100`):**
     - If legacy weights are active (`!ai.host_weights.empty() && ai.gpu_weights.d_weights != nullptr`), runs `10` warmup + `100` timed `ai.predict(dummy_ctx, pred)` passes over a `0.05f` BF16 context buffer.
     - Otherwise preserves ownership flags `created_bench_layers = ai.layer_weights.empty()` and `created_bench_embeddings = (ai.gpu_embeddings.d_table == nullptr)`, builds/ensures transformer layers (`ai.build_transformer_block` if empty using `config::default_training_layers` and `config::default_transformer_randomizer_seed`), training embeddings (`populate_host = false`), and KV cache (`bench_passes + 16`), warms up `10` steps + benchmarks `100` `ai.step_trained_transformer` decode steps (`vocab::TEXT_START_ID + (i % 64)`), reports `INFERENCE DISPATCH LATENCY` telemetry, calls `ai.release_trained_cache()`, and frees `layer_weights` (resetting `enable_transformer = false`) / `gpu_embeddings` if newly created for the benchmark.
  3. **Stage 2/3 (VRAM Allocation & Memory Bus Saturation):** Calls `run_vram_saturation_benchmark(SAFETY_HEADROOM_BYTES, ...)` reserving `2.0 GB` headroom and prints allocated/remaining GB and GDDR6 copy bandwidth vs `specs.peak_bandwidth_gb_s`.
  4. **Stage 3/3 (Tensor Core Saturation Sweep):** Calls `run_cutlass_saturation_benchmark(2048, 4096, 4096, 1000, ...)` and prints `AxiomTelemetry::print_saturation_hud(...)` with best measured bandwidth, MFU%, VRAM footprint, `sm_XY` tag, and thermal/clock stability%.

---

### Training Loop, RAII Cleanup & Session Orchestration

#### `bool run_training_loop(AI& ai, Optimizer& optimizer, Portion& portion, Elements& elements, Parser& parser, const Input& input, const std::filesystem::path& weights_path, const std::filesystem::path& vocab_path, size_t max_steps = 0, double target_stop_loss = config::default_target_stop_loss, size_t epochs = config::default_training_epochs)` ([main.cpp#L1391-L1981](../../../core/src/main.cpp#L1391-L1981))
- **Parameters:** `ai`, `optimizer`, `portion`, `elements`, `parser`, `input`, `weights_path`, `vocab_path`, `max_steps` (`0` = compute from corpus & `epochs`), `target_stop_loss`, `epochs`.
- **Return Value:** `bool` — `true` if `!training_aborted && checkpoint_saved`; `false` on empty dataset, GPU failure, persistent divergence, or failed checkpoint save.
- **Internal Lambdas & Control Flow:**
  1. **Corpus & Step Budget Calculation ([L1403-L1446](../../../core/src/main.cpp#L1403-L1446)):** Computes `total_dataset_tokens` from `optimizer.data_path` file size (dividing by `sizeof(uint32_t)` in token mode or `portion.token_dim * sizeof(std::bfloat16_t)` otherwise, or from `portion.ram_buffer_token_ids.size()`), `available_span = total_dataset_tokens - context_window_size`, `window_stride = std::min<size_t>(context_window_size, 2048)` (in token/ID mode) or `1`, `steps_per_epoch = 1 + (available_span - 1 + window_stride - 1) / window_stride`, `single_pool_in_ram` predicate, and `target_steps`. Returns `false` if `target_steps == 0`.
  2. **LR Schedule Parameters ([L1456-L1461](../../../core/src/main.cpp#L1456-L1461)):** `peak_learning_rate` (falling back to `config::learning_rate` if `<= 0`), `minimum_learning_rate = 0.10f * peak_learning_rate`, `initial_learning_rate = 0.10f * peak_learning_rate`, `warmup_steps = (target_steps >= 100) ? (target_steps * 2 / 100) : (target_steps / 4)`.
  3. **Lambda `save_checkpoint(bool mark_saved)` ([L1479-L1505](../../../core/src/main.cpp#L1479-L1505)):** Flushes accumulated gradients (`ai.flush_accumulated_gradients(optimizer.learning_rate)`), computes `compute_vocabulary_checksum(input)`, calls `ai.save_weights(...)` and `parser.save_vocabulary(...)`, and sets `checkpoint_saved = true` when `mark_saved` is true.
  4. **Lambda `rewind_and_reset_brain()` ([L1507-L1534](../../../core/src/main.cpp#L1507-L1534)):** Resets weights (`ai.reset_weights(elements, true)`), uploads to VRAM, resets `portion.offset = 0` & clears `window_order` (for `single_pool_in_ram`) or calls `optimizer.reset_stream(portion, optimizer.is_prefetch_running())`, and resets step/loss/validation/telemetry/timer accumulators.
  5. **Non-Blocking Hotkey Polling ([L1539-L1607](../../../core/src/main.cpp#L1539-L1607)):** Checks `_kbhit()`/`_getch()` or redirected `std::cin.rdbuf()->in_avail()` / Win32 `PeekNamedPipe` for `[R]` (rewind & reset), `[S]` (save without terminating), and `[Q]` (save checkpoint and break).
  6. **Dynamic LR Update ([L1610-L1632](../../../core/src/main.cpp#L1610-L1632)):** Linear ramp from `initial_learning_rate` to `peak_learning_rate` during `step < warmup_steps`, followed by cosine decay to `minimum_learning_rate` over `[warmup_steps, target_steps]`.
  7. **Step Execution & Telemetry ([L1635-L1915](../../../core/src/main.cpp#L1635-L1915)):**
     - `TrainStatus::Failed` sets `training_aborted = true` and breaks.
     - `TrainStatus::Trained` increments `step`. At `step == 1`, every `report_interval`, at epoch boundaries, or at `step >= target_steps`, reads `TrainingTelemetry`, updates EMA `rolling_loss = 0.95 * rolling_loss + 0.05 * current_loss`, and runs held-out validation (`ai.evaluate_validation`) every `max(report_interval * 5U, 100U)` steps (subtracting validation wall time from training throughput calculations).
     - **Divergence Guard ([L1703-L1737](../../../core/src/main.cpp#L1703-L1737)):** Triggers on non-finite training/validation loss or `step > 20` with `current_loss > 16.0` or `validation_loss > 16.0`. Up to `max_divergence_retries (3)` times, halves `peak_learning_rate` and calls `rewind_and_reset_brain()`. Beyond 3 retries, aborts without overwriting the saved checkpoint.
     - **Early-Stop Convergence Guard ([L1832-L1858](../../../core/src/main.cpp#L1832-L1858)):** When `step >= 100`, `rolling_loss <= effective_target`, `current_loss <= effective_target`, and (if validation ran) `validation_loss <= effective_target + 0.5` (`effective_target = target_stop_loss > 0 ? target_stop_loss : 3.0`), saves checkpoint and exits cleanly.
     - **100% Completion ([L1862-L1914](../../../core/src/main.cpp#L1862-L1914)):** Prints summary metrics and saves checkpoint.
  8. **RAM Pool Refill / Epoch Wrap ([L1919-L1964](../../../core/src/main.cpp#L1919-L1964)):** When `portion.offset == 0`, handles `single_pool_in_ram` continuation, `optimizer.disk_to_ram(portion)` (including one wrap-around refill retry on epoch end when `step < target_steps && steps_per_epoch > 0`), and legacy BF16 buffer refills.
  9. **Post-Loop Shutdown ([L1968-L1980](../../../core/src/main.cpp#L1968-L1980)):** Saves checkpoint if `!checkpoint_saved && !training_aborted`.

#### `void restore_brain(AI& ai, Elements& elements, const std::filesystem::path& weights_path)` ([main.cpp#L1985-L2014](../../../core/src/main.cpp#L1985-L2014))
- **Parameters:** `ai`, `elements`, `weights_path`.
- **Return Value:** `void`.
- **Control Flow:** Checks if `weights_path` exists and succeeds with `ai.load_weights(weights_path.string())`. If absent or incompatible/corrupt/OOM, resets weights via `ai.reset_weights(elements)` and uploads via `ai.upload_weights()`.

#### `bool run_tests(const std::filesystem::path& embedded_path)` ([main.cpp#L2017-L2087](../../../core/src/main.cpp#L2017-L2087))
- **Parameters:** `embedded_path` — temporary token ocean file generated/cleaned up during test execution.
- **Return Value:** `bool` — `true` if all test suites pass (or `test.exe --test` exits with `0`), `false` otherwise.
- **Control Flow:**
  - Under `#ifdef AXIOM_TEST_RUNNER`: invokes `test_path()`, `test_ifstream()`, `test_embeddings()`, `test_tokenization()`, `test_optimizer()`, `test_cuda_transfer()`, `test_transfer()`, `test_ai()`, `test_inference()`, `test_identifier()`, and `test_decompressor()` aggregating bitwise `all_ok &= ...`, removes `embedded_path`, and prints the summary banner.
  - Otherwise: verifies `<locate_core_dir()>/test.exe` exists and executes `"<test_binary>" --test` via `std::system()`.

#### `void EmbeddedDataCleanup::run()` ([main.cpp#L2098-L2117](../../../core/src/main.cpp#L2098-L2117))
- **Parameters:** Implicit `this`.
- **Return Value:** `void`.
- **Control Flow:** Idempotently calls `optimizer.stop_prefetch()`, `optimizer.close_stream()`, clears `portion.ram_buffer_tokens`, `ram_buffer_token_ids`, `validation_token_ids`, `window_order`, resets `portion.offset = 0`, and deletes `path`, `path + ".staging.tmp"`, and `path + ".raw.tmp"`.

#### `EmbeddedDataCleanup::~EmbeddedDataCleanup()` ([main.cpp#L2119-L2122](../../../core/src/main.cpp#L2119-L2122))
- **Parameters:** Implicit `this`.
- **Control Flow:** Invokes `run()`.

#### `bool execute_training_session(AI& ai, Optimizer& optimizer, Portion& portion, Elements& ai_elements, Parser& parser, Input& input, const std::filesystem::path& weights_path, const std::filesystem::path& vocab_path, const std::filesystem::path& embedded_path, const std::filesystem::path& asset_dir, const std::filesystem::path& core_dir, bool developer_mode, size_t max_steps, bool is_interactive, bool auto_archive, bool auto_purge, uint32_t min_frequency = config::default_min_frequency, double target_stop_loss = config::default_target_stop_loss, size_t epochs = config::default_training_epochs)` ([main.cpp#L2126-L2625](../../../core/src/main.cpp#L2126-L2625))
- **Parameters:** Execution context (`ai`, `optimizer`, `portion`, `ai_elements`, `parser`, `input`), resolved file/directory paths (`weights_path`, `vocab_path`, `embedded_path`, `asset_dir`, `core_dir`), mode flags (`developer_mode`, `is_interactive`, `auto_archive`, `auto_purge`), and hyperparameters (`max_steps`, `min_frequency`, `target_stop_loss`, `epochs`).
- **Return Value:** `bool` — `true` on completed training session, `false` on prerequisite/allocation/training failure.
- **Control Flow & Guards:**
  1. Configures `parser.developer_mode`, calls `ai.release_inference_model()`, sets `ai.enable_transformer = true`, calls `ai.release_legacy_weights()`, and registers `EmbeddedDataCleanup embedded_cleanup{optimizer, portion, embedded_path}`.
  2. **Continual-Training Safety ([L2156-L2184](../../../core/src/main.cpp#L2156-L2184)):** If `weights_path` already exists, enforces that `vocab_path` exists, loads vocabulary via `parser.load_vocabulary`, computes `prior_vocabulary_checksum`, and validates `AI::verify_weight_checksum(weights_path.string(), prior_vocabulary_checksum)` before tokenization to keep token IDs frozen and synchronized.
  3. **Asset Ingestion ([L2187-L2225](../../../core/src/main.cpp#L2187-L2225)):** Creates `asset_dir` if absent and streams tokenization via `parser.bulk_tokenize_directory(asset_dir, input, 0, min_frequency, staging_path, true, portion.shuffle_seed, &ingested_tokens, resuming_checkpoint)`; aborts if `processed == 0 || ingested_tokens == 0`.
  4. **Pipeline Preview & Ocean Prep ([L2228-L2298](../../../core/src/main.cpp#L2228-L2298)):** Reads up to `3` preview token IDs from `staging_path`, calls `parser.prepare_training_ocean(...)` to create stratified `portion.validation_token_ids` and shuffled `embedded_path` (`train_tokens`), enables `optimizer.set_token_mode(true)`, resets `Portion`, performs initial `optimizer.disk_to_ram(portion)`, calls `portion.allocate_pinned()`, and verifies `ram_buffer_token_ids.size() >= config::context_window_size + 1`.
  5. **VRAM Model & Vocab Initialization ([L2328-L2416](../../../core/src/main.cpp#L2328-L2416)):**
     - If `resuming_checkpoint`: calls `ai.load_weights(weights_path.string(), prior_vocabulary_checksum)`, expands embedding capacity via `ai.resize_vocabulary(needed_vocab)` if needed, updates `ai.active_vocab_size`, and resets/re-uploads weights if initial validation loss is non-finite or `> 16.0`.
     - Else: resizes vocabulary to `max(config::default_vocab_size, needed_vocab)` and sets `ai.active_vocab_size`.
     - Calls `ai.ensure_training_embeddings(false)`, ensures transformer stack via `ai.build_transformer_block(...)` if missing/mismatched, configures `ai.gradient_accumulation_steps` (`min(max_steps, config::default_grad_accum)` when `max_steps > 0 && max_steps < config::default_grad_accum`), resets `accumulation_micro_step = 0`, sets `ai.vocabulary_checksum`, and saves initial vocabulary when `!resuming_checkpoint`.
  6. **Prefetch & Training Execution ([L2419-L2446](../../../core/src/main.cpp#L2419-L2446)):** Starts 4-slot prefetch (`optimizer.start_prefetch(portion)`) only when `train_tokens > portion.ram_buffer_size`, calls `print_hardware_telemetry`, runs `run_training_loop(...)`, stops prefetch, frees pinned memory, runs `embedded_cleanup.run()`, and returns `false` if `!training_ok`.
  7. **Post-Training Asset Management ([L2455-L2621](../../../core/src/main.cpp#L2455-L2621)):** If `bulk_files` is non-empty, handles `--archive` (move to `asset_dir / "archive"` with epoch-tick suffix on collision and `copy_file`+`remove` cross-device fallback), `--purge` (delete processed files), or interactive `[1] Keep / [2] Archive / [3] Purge` (requiring `y/Y` confirmation for purge).

---

### Entry Point

#### `int main(int argc, char* argv[])` ([main.cpp#L2628-L3172](../../../core/src/main.cpp#L2628-L3172))
- **Parameters:** Standard CLI `argc`, `argv`.
- **Return Value:** `int` — `0` on normal exit / passing tests / `--help`; `1` on decommissioned `--serve`, CLI syntax/value errors, failed `ai.upload_weights()`, failing tests, or failed `--bulk` session.
- **Control Flow:**
  1. Disables stdio sync (`std::ios::sync_with_stdio(false)`) and on `_WIN32` sets console input/output code pages to `CP_UTF8`.
  2. **Argument Parsing ([L2650-L2955](../../../core/src/main.cpp#L2650-L2955)):**

     | Flag(s) | Effect / Validation |
     | :--- | :--- |
     | `--serve` | Prints decommissioned notice and exits `1` |
     | `--test` | Resolves `core_dir`, ensures runtime dirs, immediately runs `run_tests(core_dir / database / embedded_file)` and exits `0`/`1` |
     | `--help`, `-h` | Prints operator manual and exits `0` |
     | `--weights <path>`, `--weights=<path>` | Sets `custom_weights_path` |
     | `--vocab <path>`, `--vocab=<path>` | Sets `custom_vocab_path` |
     | `--lr <val>`, `--learning-rate <val>`, `--lr=<val>` | Sets `learning_rate` (`> 0.0f` enforced) |
     | `--data <dir>`, `--asset-dir <dir>`, `--data=<dir>`, `--asset-dir=<dir>` | Sets `custom_data_dir` |
     | `--min-count <N>`, `--min-freq <N>`, `--min-frequency <N>`, `--min-count=<N>` | Sets `uint32_t min_frequency` |
     | `--seed <N>`, `--seed=<N>` | Sets `uint32_t random_seed` and `custom_seed_set = true` |
     | `--archive` | Sets `auto_archive = true` |
     | `--target-loss <L>`, `--stop-loss <L>`, `--target-loss=<L>` | Sets `double target_stop_loss` |
     | `--epochs <N>`, `--epoch <N>`, `--epochs=<N>` | Sets `size_t training_epochs` (`0` clamped to `1`) |
     | `--purge` | Sets `auto_purge = true` |
     | `--chat` | Sets `primary_mode_arg = "--chat"` |
     | `--use`, `--benchmark` | Sets `primary_mode_arg = a` |
     | `--bulk`, `--train-bulk` `[N]` | Sets `primary_mode_arg = a` and optionally parses trailing non-`-` integer into `max_steps` |
     | Any unrecognized arg | Prints usage message and exits `1` |

  3. **Mode & Path Setup ([L2957-L3023](../../../core/src/main.cpp#L2957-L3023)):** Sets `is_interactive = primary_mode_arg.empty() && custom_vocab_path.empty() && custom_weights_path.empty() && custom_data_dir.empty()`. Maps `--chat` -> `AppMode::Chat` (`developer_mode = true`), `--benchmark` -> `AppMode::Benchmark` (`developer_mode = true`), `--bulk`/`--train-bulk` -> `AppMode::BulkTrain` (`developer_mode = false`); default `mode` initializes to `AppMode::BulkTrain` (so `--use` currently leaves `mode` as `AppMode::BulkTrain`). Resolves `core_dir`, `embedded_path`, `llm_weights_path`, `llm_vocab_path`, `training_weights_path`, `training_vocab_path`, and `asset_dirs` (including optional `test_sandbox_assets` and `training_data/Data` if present).
  4. **Subsystem Instantiation ([L3025-L3058](../../../core/src/main.cpp#L3025-L3058)):** Constructs `Parser`, `Input`, `Portion` (seeded with `random_seed`), `Optimizer`, `Elements`, and `AI` (`allocate_legacy_flat = false`, `allocate_embeddings = false`). Applies `custom_seed_set` reset if provided, and uploads baseline weights via `ai.upload_weights()` (returning `1` on failure after `pause_exit()` if interactive).
  5. **Headless vs Interactive Execution ([L3060-L3171](../../../core/src/main.cpp#L3060-L3171)):**
     - **Headless (`!is_interactive`):** Dispatches `AppMode::Chat` -> `run_chat_engine`, `AppMode::Test` -> `run_tests` + `restore_brain`, `AppMode::Benchmark` -> `run_hardware_benchmark`, or `AppMode::BulkTrain` -> `execute_training_session`.
     - **Interactive (`is_interactive`):** Allocates a persistent `Input session_input` across menu iterations (`collect_user_input()`). Before `AppMode::Test`, frees inference/training/embedding/legacy GPU allocations (`release_inference_model`, `free_training_layers`, `release_training_embeddings`, `release_legacy_weights`), runs tests, and restores state via `restore_brain(...)`. Re-resolves chat paths before each `Chat` entry and calls `pause_menu()` after each completed mode until `AppMode::Exit`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Deferred Startup VRAM Allocation:** `main()` constructs `AI` with `allocate_legacy_flat = false` and `allocate_embeddings = false` ([L3035-L3036](../../../core/src/main.cpp#L3035-L3036)) so interactive/CLI startup does not allocate `24 GiB` legacy perceptron weights or `4.06 GiB` embedding tables unless a mode activates them.
- **Mode Isolation & Teardown:**
  - `execute_training_session()` frees any loaded inference mmap model (`ai.release_inference_model()`) and legacy weights (`ai.release_legacy_weights()`) prior to allocating training VRAM, and pairs `portion.allocate_pinned()` with `portion.free_pinned()` on every exit path.
  - `EmbeddedDataCleanup` guarantees `optimizer.stop_prefetch()` and `optimizer.close_stream()` run before Windows deletes `embedded_data.bin`, `.staging.tmp`, and `.raw.tmp`.
  - Interactive `AppMode::Test` explicitly releases inference, training layer, embedding, and legacy GPU allocations before invoking `run_tests()` and restores live state afterward via `restore_brain()`.
  - `run_hardware_benchmark()` tracks `created_bench_layers` and `created_bench_embeddings` so temporary benchmark VRAM allocations are released only if the benchmark itself allocated them.
- **Concurrency & Non-Blocking Input:**
  - `Optimizer::start_prefetch(portion)` runs a background 4-slot prefetch ring only when `train_tokens > portion.ram_buffer_size` (`is_multi_pool`); single-pool datasets stay resident in RAM without prefetch threads.
  - `run_training_loop()` reads console hotkeys non-blockingly (`_kbhit()` or `in_avail()` / Win32 `PeekNamedPipe`) to avoid stalling CUDA step dispatch.
- **Checkpoint / Vocabulary Invariant:**
  - Continual training (`resuming_checkpoint`) refuses to build a new vocabulary or overwrite an existing `weights_path` if `vocab_path` is missing or `AI::verify_weight_checksum` fails.
  - Divergence abort (`> 3` retries) exits `run_training_loop()` with `training_aborted = true` and `checkpoint_saved = false`, skipping post-loop `save_checkpoint` so corrupted weights never overwrite disk checkpoints.

---

## 6. Cross-References

- **Source File:** [core/src/main.cpp](../../../core/src/main.cpp)
- **Directly Included Project Headers & Docs:**
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](../include/ai_documentation.md)
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](../include/config_documentation.md)
  - [optimizer.hpp](../../../core/include/optimizer.hpp) — [optimizer_documentation.md](../include/optimizer_documentation.md)
  - [telemetry.hpp](../../../core/include/telemetry.hpp) — [telemetry_documentation.md](../include/telemetry_documentation.md)
  - [forward_pass.cuh](../../../core/src/CUDA/kernel/forward_pass.cuh)
- **Related System Chapters:**
  - [02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md](../../02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)
  - [05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md](../../05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md)
  - [08_CLI_MANUAL_AND_OPERATIONS.md](../../08_CLI_MANUAL_AND_OPERATIONS.md)
  - [09_VERIFICATION_AND_TEST_SUITE.md](../../09_VERIFICATION_AND_TEST_SUITE.md)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
