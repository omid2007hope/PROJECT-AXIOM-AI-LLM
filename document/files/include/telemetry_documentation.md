<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/telemetry.hpp`

[View Source](../../../core/include/telemetry.hpp) | **Lines:** `360` | **Language / Standard:** `C++23` (Header) | **Subsystem:** Hardware Telemetry, CUDA Event Timing & Terminal HUD

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A header-only host telemetry profiler and terminal HUD formatter (`HardwareSpecs` and `AxiomTelemetry`) bridging C++ wall-clock timing (`std::chrono`) with C-ABI CUDA event profiling (`../src/CUDA/util/telemetry.cuh`).
- **What it does:** Queries active GPU device properties and live VRAM occupancy, times inference prefill (TTFT) and total execution duration with hardware-synchronized CUDA events, derives effective memory bandwidth (`GB/s`, `% of Peak`) and Model FLOPs Utilization (`% MFU`) for BF16 workloads, and renders formatted UTF-8 terminal diagnostic boxes (`print_compact_hud`, `print_saturation_hud`).
- **How it works:** On construction, `AxiomTelemetry` creates two opaque CUDA event handles (`start_event`, `stop_event`) and populates `specs` via `query_hardware()`. `begin_inference()` resets per-run counters, snapshots `cpu_start`, and records `start_event` on the default CUDA stream (`nullptr`). `record_first_token()` captures `first_token_time` once and increments `token_count`. `end_inference()` records and strictly synchronizes `stop_event` (`sync_cuda_event`), computes `total_gpu_ms` (falling back to CPU wall time if `<= 0.0f`), calculates throughput, bandwidth saturation, and MFU, and prints the compact HUD.
- **Why it exists:** Decouples host C++ translation units (such as `core/src/main.cpp`) from `<cuda_runtime.h>` headers by wrapping opaque `void*` CUDA event primitives, while standardizing hardware telemetry and benchmark output across `--use` and `--benchmark` execution modes.

---

## 2. Dependencies & Includes

- **Include Guard:** `#pragma once` (line 14)
- **System / Standard Headers:**
  - `<algorithm>` — provides `std::max`.
  - `<chrono>` — provides `std::chrono::high_resolution_clock`, `std::chrono::duration`, and `std::milli`.
  - `<cmath>` — included standard math header.
  - `<cstdint>` — included fixed-width integer definitions header.
  - `<iomanip>` — provides `std::fixed`, `std::setprecision`, `std::right`, and `std::setw`.
  - `<iostream>` — provides `std::cout` (note: `std::ostringstream` is used across `print_compact_hud` and `print_saturation_hud` via transitive inclusion without a direct `#include <sstream>` in this header).
  - `<string>` — provides `std::string` and `std::to_string`.
  - `<vector>` — included standard container header.
- **Project / CUDA C-ABI Headers:**
  - `"../src/CUDA/util/telemetry.cuh"` ([telemetry.cuh](../../../core/src/CUDA/util/telemetry.cuh)) — declares `get_gpu_telemetry`, `get_hardware_specs`, `create_cuda_event`, `destroy_cuda_event`, `record_cuda_event`, `sync_cuda_event`, and `elapsed_cuda_events_ms`.
  - `"config.hpp"` ([config.hpp](../../../core/include/config.hpp)) — included project configuration header.

---

## 3. Constants, Macros, Types & Data Structures

### `struct HardwareSpecs` (lines 28–38)

Stores probed CUDA device properties, theoretical peak ceilings, and live VRAM telemetry with Ada Lovelace (`sm_89` RTX 4080) fallback defaults.

| Member | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `gpu_name` | `std::string` | `"NVIDIA CUDA Device"` | Human-readable CUDA device name reported by `cudaGetDeviceProperties`. |
| `sm_major` | `int` | `8` | Compute capability major version. |
| `sm_minor` | `int` | `9` | Compute capability minor version. |
| `bus_width_bits` | `int` | `256` | Global VRAM memory bus width in bits. |
| `mem_clock_khz` | `int` | `0` | Memory clock rate in kilohertz. |
| `peak_bandwidth_gb_s` | `double` | `716.8` | Theoretical peak memory bandwidth in GB/s (defaults to Ada `sm_89` RTX 4080 figure). |
| `peak_dense_tflops` | `double` | `48.74` | Theoretical peak dense BF16 Tensor Core compute throughput in TFLOP/s (defaults to Ada `sm_89` RTX 4080 figure). |
| `free_vram_bytes` | `size_t` | `0` | Free GPU VRAM reported by `get_gpu_telemetry`. |
| `total_vram_bytes` | `size_t` | `0` | Total GPU VRAM reported by `get_gpu_telemetry`. |

### `class AxiomTelemetry` (lines 40–359)

Non-copyable RAII GPU/CPU telemetry session and static HUD printer.

| Member | Visibility | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- |
| `start_event` | `private` | `void*` | `nullptr` | Opaque CUDA event handle marking inference start. |
| `stop_event` | `private` | `void*` | `nullptr` | Opaque CUDA event handle marking inference end. |
| `cpu_start` | `private` | `std::chrono::high_resolution_clock::time_point` | uninitialized | Host timestamp recorded by `begin_inference()`. |
| `first_token_time` | `private` | `std::chrono::high_resolution_clock::time_point` | uninitialized | Host timestamp recorded on the first `record_first_token()` call. |
| `token_count` | `private` | `int` | `0` | Number of tokens recorded in the current inference run. |
| `first_token_recorded` | `private` | `bool` | `false` | Latch ensuring `first_token_time` is captured only once per run. |
| `total_gpu_ms` | `private` | `float` | `0.0f` | Elapsed GPU milliseconds between `start_event` and `stop_event` (or CPU fallback). |
| `specs` | `private` | `HardwareSpecs` | default `HardwareSpecs` | Cached hardware capabilities and VRAM telemetry snapshot. |

---

## 4. Functions, Methods & Kernels Reference

> Note: All methods below belong to `AxiomTelemetry`. This header defines no free functions or CUDA kernels.

### `AxiomTelemetry::AxiomTelemetry` (lines 55–59)

```cpp
AxiomTelemetry()
```

- **Control Flow:** Allocates `start_event` and `stop_event` via `create_cuda_event()`, then invokes `query_hardware()`.

### Deleted Copy Operations (lines 61–62)

```cpp
AxiomTelemetry(const AxiomTelemetry&) = delete;
AxiomTelemetry& operator=(const AxiomTelemetry&) = delete;
```

- **Purpose:** Prevents copying so opaque CUDA event handles (`start_event`, `stop_event`) remain uniquely owned by a single `AxiomTelemetry` instance.

### `AxiomTelemetry::~AxiomTelemetry` (lines 64–73)

```cpp
~AxiomTelemetry()
```

- **Control Flow:** Calls `destroy_cuda_event(start_event)` and sets `start_event = nullptr` if non-null; repeats for `stop_event`.

### `AxiomTelemetry::query_hardware` (lines 75–100)

```cpp
void query_hardware()
```

- **Control Flow:**
  1. Zero-initializes `char name_buf[256] = {0}` and scalar output variables (`major`, `minor`, `bus`, `clock`, `bw`, `tflops`).
  2. Calls `get_hardware_specs(name_buf, sizeof(name_buf), &major, &minor, &bus, &clock, &bw, &tflops)`.
  3. Conditionally updates `specs` only for valid outputs (`name_buf[0] != '\0'`, `major > 0`, `minor >= 0`, `bus > 0`, `clock > 0`, `bw > 0.0`, `tflops > 0.0`), preserving `HardwareSpecs` defaults if device queries return zero/empty values.
  4. Queries live VRAM via `get_gpu_telemetry(&specs.free_vram_bytes, &specs.total_vram_bytes)`.

### `AxiomTelemetry::get_specs` (lines 102–104)

```cpp
const HardwareSpecs& get_specs() const
```

- **Returns:** `const HardwareSpecs&` — read-only reference to cached `specs`.

### `AxiomTelemetry::begin_inference` (lines 107–115)

```cpp
void begin_inference()
```

- **Control Flow:** Resets `token_count = 0`, `first_token_recorded = false`, and `total_gpu_ms = 0.0f`. Captures `cpu_start = std::chrono::high_resolution_clock::now()`. If `start_event` is non-null, calls `record_cuda_event(start_event, nullptr)` on the default CUDA stream.

### `AxiomTelemetry::record_first_token` (lines 118–124)

```cpp
void record_first_token()
```

- **Control Flow:** If `!first_token_recorded`, captures `first_token_time = std::chrono::high_resolution_clock::now()` and sets `first_token_recorded = true`. Always executes `token_count++`.

### `AxiomTelemetry::record_token` (lines 127–129)

```cpp
void record_token()
```

- **Control Flow:** Increments `token_count++`.

### `AxiomTelemetry::end_inference` (lines 132–196)

```cpp
void end_inference(size_t total_model_parameters,
                   const std::string& title = "BARE-METAL HARDWARE SATURATION")
```

- **Parameters:**
  - `total_model_parameters` (`size_t`) — parameter count used to estimate bytes moved and FLOPs per token.
  - `title` (`const std::string&`) — HUD title banner; defaults to `"BARE-METAL HARDWARE SATURATION"`.
- **Control Flow & Formulas:**
  1. If `stop_event` is non-null: calls `record_cuda_event(stop_event, nullptr)`, blocks on `sync_cuda_event(stop_event)` ("STRICT BARRIER: Wait for hardware execution to physically finish"), and computes `total_gpu_ms = elapsed_cuda_events_ms(start_event, stop_event)`.
  2. Captures `cpu_end = std::chrono::high_resolution_clock::now()` and computes `total_cpu_ms = cpu_end - cpu_start` (in milliseconds).
  3. Sets `ttft_ms = (first_token_time - cpu_start).count()` if `first_token_recorded`, else falls back to `total_cpu_ms.count()`.
  4. If `total_gpu_ms <= 0.0f`, falls back to `static_cast<float>(total_cpu_ms.count())`.
  5. Computes derived metrics (guarding against `token_count <= 0`, `total_gpu_ms <= 0.0f`, and zero spec denominators):
     - `tokens_per_second = (token_count > 0 && total_gpu_ms > 0.0f) ? (static_cast<float>(token_count) / total_gpu_ms) * 1000.0f : 0.0f`
     - `bytes_moved = static_cast<double>(total_model_parameters) * 2.0 * std::max(1, token_count)` (assumes 2 bytes/parameter in BF16)
     - `bandwidth_gb_s = (total_gpu_ms > 0.0f) ? (bytes_moved / 1e9) / (total_gpu_ms / 1000.0f) : 0.0`
     - `bandwidth_pct = (specs.peak_bandwidth_gb_s > 0.0) ? static_cast<float>((bandwidth_gb_s / specs.peak_bandwidth_gb_s) * 100.0) : 0.0f`
     - `flops = 2.0 * static_cast<double>(total_model_parameters) * std::max(1, token_count)` (2 FLOPs per weight: 1 multiply + 1 add)
     - `achieved_tflops = (total_gpu_ms > 0.0f) ? (flops / 1e12) / (total_gpu_ms / 1000.0f) : 0.0`
     - `mfu_pct = (specs.peak_dense_tflops > 0.0) ? static_cast<float>((achieved_tflops / specs.peak_dense_tflops) * 100.0) : 0.0f`
     - `arch_tag = "sm_" + std::to_string(specs.sm_major) + std::to_string(specs.sm_minor)`
  6. Calls `print_compact_hud(ttft_ms, tokens_per_second, bandwidth_gb_s, bandwidth_pct, mfu_pct, arch_tag, title)`.

### `AxiomTelemetry::print_box_line` (lines 198–224)

```cpp
static void print_box_line(const std::string& content, int inner_width = 72)
```

- **Parameters:**
  - `content` (`const std::string&`) — UTF-8 text line to frame between vertical box borders.
  - `inner_width` (`int`) — target column width between borders; defaults to `72`.
- **Control Flow & Edge-Case Guards:**
  1. Walks `content` byte-by-byte to estimate terminal column width (`display_length`):
     - 1-byte ASCII `(c & 0x80) == 0`: `+1` column, advance `1` byte.
     - 2-byte UTF-8 `(c & 0xE0) == 0xC0`: `+1` column, advance `2` bytes.
     - 3-byte UTF-8 `(c & 0xF0) == 0xE0` (e.g., `'•'` `0xE2 0x80 0xA2`): `+1` column, advance `3` bytes.
     - 4-byte UTF-8 `(c & 0xF8) == 0xF0`: `+2` columns, advance `4` bytes.
     - Fallback for unexpected byte patterns: `+1` column, advance `1` byte.
  2. Computes `pad = inner_width - display_length`; clamps `if (pad < 0) pad = 0;` (does not truncate overflowing content).
  3. Prints `"│" << content << std::string(pad, ' ') << "│\n"` to `std::cout`.

### `AxiomTelemetry::print_compact_hud` (lines 226–287)

```cpp
static void print_compact_hud(double ttft_ms,
                              float tokens_per_second,
                              double bandwidth_gb_s,
                              float bandwidth_pct,
                              float mfu_pct,
                              const std::string& arch_tag = "sm_89",
                              const std::string& title = "BARE-METAL HARDWARE SATURATION")
```

- **Parameters:** `ttft_ms` (`double`), `tokens_per_second` (`float`), `bandwidth_gb_s` (`double`), `bandwidth_pct` (`float`), `mfu_pct` (`float`), `arch_tag` (`const std::string&`, default `"sm_89"`), `title` (`const std::string&`, default `"BARE-METAL HARDWARE SATURATION"`).
- **Control Flow:**
  1. Derives `milliseconds_per_token = (tokens_per_second > 0.0f) ? (1000.0f / tokens_per_second) : 0.0f`.
  2. Emits top border, title `"  PROJECT AXIOM v1.0 • " + title + " [" + arch_tag + "]"`, and divider.
  3. Formats 4 rows via separate `std::ostringstream` instances and `print_box_line(...)`:
     - Row 1 (`PREFILL LATENCY (TTFT)`): `ttft_ms` (`ms`, 1 decimal).
     - Row 2 (`DECODE THROUGHPUT`): `tokens_per_second` (`tok/s`, 1 decimal) and `milliseconds_per_token` (`ms/tok`, 2 decimals).
     - Row 3 (`MEMORY BUS SATURATION`): if `bandwidth_gb_s >= 0.1`, prints 1-decimal `GB/s` and `% of Peak`; else if `bandwidth_gb_s > 0.0001`, prints 2-decimal `GB/s` and `(<0.1% of Peak)`; else prints `0.0 GB/s   (  0.0% of Peak)`.
     - Row 4 (`COMPUTE EFFICIENCY (MFU)`): if `mfu_pct >= 0.1f`, prints 1-decimal `% MFU   (Tensor Core Saturation)`; else if `mfu_pct > 0.0001f`, prints `<0.1% MFU   (Tensor Core L1-Resident)`; else prints `0.0% MFU   (Tensor Core L1-Resident)`.
  4. Closes the box border.

### `AxiomTelemetry::print_saturation_hud` (lines 289–359)

```cpp
static void print_saturation_hud(double sweep_time_ms,
                                 double achieved_tflops,
                                 double bandwidth_gb_s,
                                 float bandwidth_pct,
                                 float mfu_pct,
                                 size_t vram_alloc_bytes = 0,
                                 size_t vram_safety_margin_bytes = 0,
                                 const std::string& arch_tag = "sm_89",
                                 double stability_pct = 100.0)
```

- **Parameters:** `sweep_time_ms` (`double`), `achieved_tflops` (`double`), `bandwidth_gb_s` (`double`), `bandwidth_pct` (`float`), `mfu_pct` (`float`), `vram_alloc_bytes` (`size_t`, default `0`), `vram_safety_margin_bytes` (`size_t`, default `0`), `arch_tag` (`const std::string&`, default `"sm_89"`), `stability_pct` (`double`, default `100.0`).
- **Control Flow:**
  1. Emits top border, title `"  PROJECT AXIOM v1.0 • HARDWARE BENCHMARK & SATURATION [" + arch_tag + "]"`, and divider.
  2. Prints up to 6 lines via `std::ostringstream` and `print_box_line(...)`:
     - Row 1 (`SUSTAINED COMPUTE POWER`): `achieved_tflops` (`TFLOPs (BF16 Dense Tensor Cores)`).
     - Row 2 (`COMPUTE EFFICIENCY (MFU)`): `mfu_pct` with status `"Peak Saturation / Optimal"` when `mfu_pct >= 75.0f`, else `"Tensor Core Workload"`.
     - Row 3 (`MEMORY BUS SATURATION`): `bandwidth_gb_s` (`GB/s`) and `bandwidth_pct` (`% of Peak`).
     - Row 4 (`VRAM STRESS ALLOCATION`): emitted only if `vram_alloc_bytes > 0`; converts both `vram_alloc_bytes` and `vram_safety_margin_bytes` using `1024.0 * 1024.0 * 1024.0` into `GB` (GiB) at 2 decimal places (`Safe OS Headroom`).
     - Row 5 (`FUSED EVT SWEEP TIME`): `sweep_time_ms` (`ms`, `Steady-State Clock Locked`).
     - Row 6 (`HARDWARE STABILITY`): `stability_pct` (`% Pass`) with `"Steady Boost Clock"` when `stability_pct >= 90.0`, else `"Clock Variance Detected"`.
  3. Closes the box border.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **CUDA Event Ownership:** `start_event` and `stop_event` are allocated in `AxiomTelemetry()` via `create_cuda_event()` (`cudaEventCreate`) and deterministically freed in `~AxiomTelemetry()` via `destroy_cuda_event()` (`cudaEventDestroy`). Copy construction and copy assignment are deleted to prevent double-free of handles.
- **Stream Synchronization:** `record_cuda_event(..., nullptr)` places events on the legacy default CUDA stream (`0`). `end_inference()` enforces a host-blocking hardware barrier via `sync_cuda_event(stop_event)` before reading `elapsed_cuda_events_ms`.
- **Fallback & Division Guards:** Null CUDA events skip CUDA API calls safely; if `total_gpu_ms <= 0.0f` or `!first_token_recorded`, metrics fall back to `std::chrono::high_resolution_clock` wall time. Zero divisors (`total_gpu_ms`, `specs.peak_bandwidth_gb_s`, `specs.peak_dense_tflops`, `tokens_per_second`) are explicitly guarded.
- **Thread Safety:** `AxiomTelemetry` has no internal locks; instance members (`token_count`, `first_token_recorded`, `cpu_start`, `first_token_time`, `total_gpu_ms`, `specs`) must not be mutated concurrently across threads. Formatting uses local `std::ostringstream` buffers so `std::cout` state flags are left untouched, though concurrent prints to `std::cout` can interleave.

---

## 6. Cross-References

- **Source File:** [telemetry.hpp](../../../core/include/telemetry.hpp)
- **CUDA Telemetry C-ABI & Implementation:** [telemetry.cuh](../../../core/src/CUDA/util/telemetry.cuh), [telemetry.cu](../../../core/src/CUDA/util/telemetry.cu)
- **Configuration & Stream Guard:** [config.hpp](../../../core/include/config.hpp)
- **Call Sites:** [main.cpp](../../../core/src/main.cpp)
- **Architecture & CLI Docs:** [04_CUDA_AND_TENSOR_CORES_COMPUTE.md](../../04_CUDA_AND_TENSOR_CORES_COMPUTE.md), [08_CLI_MANUAL_AND_OPERATIONS.md](../../08_CLI_MANUAL_AND_OPERATIONS.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
