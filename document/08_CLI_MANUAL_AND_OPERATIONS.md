<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 08 — CLI Manual & Operations

> **Updated as of 2nd December 2026.** Documents the exact interactive menu, CLI flags, asset management workflow, runtime training hotkeys, hardware benchmark HUD, and Makefile targets implemented in [main.cpp](../core/src/main.cpp), [axiom_c_api.cpp](../core/src/axiom_c_api.cpp), and [core/Makefile](../core/Makefile).

---

## 1. Interactive Launcher vs. Headless CLI Flags

Launching `.\core\build\app.exe` with no arguments opens the **5-option interactive dashboard**:

```text
======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit
>
```

### Supported CLI Flags (`core/src/main.cpp`)

| Flag | Argument | Verified Behavior |
| :--- | :--- | :--- |
| **`--chat`** | *None* | Restores `weights.axiom` + `vocab.axiom` (`AXIOM_V2` checksum check) and starts interactive autoregressive chat (`step_trained_transformer`, KV-cached). |
| **`--bulk`** / **`--train-bulk`** | `[epochs]` (Optional) | Runs Byte-Level BPE (`0 <UNK>`) ingestion over `core/asset_sample` (or `--data`), builds `embedded_data.bin` + `vocab.axiom`, and trains (default `4` epochs). |
| **`--benchmark`** | *None* | Runs the 3-stage bare-metal CUDA hardware benchmark (`cudaEvent_t` timers) for TTFT/decode, BFC memory bandwidth, and CUTLASS Tensor Core MFU. |
| **`--test`** | *None* | Executes interactive/integrated test mode (use `.\core\build\test.exe --test` for all `600/600` unit/integration tests and `test_loss.exe` for `4/4` gradient checks). |
| **`--weights`** | `<path>` | Custom checkpoint input/output path (`--weights path` or `--weights=path`; defaults to `core/training/weights.axiom`). |
| **`--vocab`** | `<path>` | Custom vocabulary input/output path (defaults to `core/training/vocab.axiom`). |
| **`--data`** / **`--asset-dir`** | `<dir>` | Custom corpus directory overriding `core/asset_sample`. |
| **`--epochs`** | `<int>` | Number of full corpus epochs (`config::default_training_epochs = 4`). |
| **`--lr`** | `<float>` | Learning rate override (default `0.0003f`). |
| **`--min-count`** / **`--min-freq`** / **`--min-frequency`** | `<int>` | Minimum BPE merge frequency threshold (default `3`). |
| **`--seed`** | `<uint>` | Deterministic RNG seed override (`config::random_seed = 1337U`). |
| **`--target-loss`** / **`--stop-loss`** | `<float>` | Early-stopping loss target (default `2.2`). |
| **`--archive`** | *None* | Moves processed assets into `asset_sample/archive/` automatically after bulk training. |
| **`--purge`** | *None* | Deletes processed files after bulk training completion (prompts confirmation in interactive mode). |
| **`--help`** / **`-h`** | *None* | Displays CLI usage help and exits cleanly (`0`). |

> **Note on `--serve`:** The legacy HTTP server (`server.cpp` / `--serve`) has been decommissioned; passing `--serve` prints a decommissioned diagnostic and exits with code `1`. External processes integrate via the native C ABI in `core/build/axiom_core.dll` ([axiom_c_api.cpp](../core/src/axiom_c_api.cpp)).

---

## 2. Interactive Chat Session (`--chat` or Menu `[1]`)

```powershell
.\core\build\app.exe --chat
```

- **Startup Check (`restore_brain`):** Loads `vocab.axiom`, verifies the 64-bit FNV-1a vocabulary checksum against `AxiomWeightHeader` (`AXIOM_V2`), and fails explicitly if `weights.axiom` and `vocab.axiom` do not match (rather than pretending weights are missing).
- **Generation Defaults (`config.hpp`):** `default_temperature = 0.7f`, `default_top_k = 40`, `default_top_p = 0.9f`, `default_max_new_tokens = 512`.
- **Observed Dec 2, 2026 Performance (`output.md`):** Streams at **`247.9 – 330.7 tok/s`** locally; using `Temp 0.70` avoids deterministic `Temp 0.00` greedy repetition loops.

---

## 3. Bulk Training & Runtime Controls (`--bulk` or Menu `[4]`)

```powershell
# Default 4 epochs over core/asset_sample:
.\core\build\app.exe --bulk

# Custom corpus, epochs, checkpoint pair, and automatic archive:
.\core\build\app.exe --bulk 4 --data custom_corpus --weights run.axiom --vocab run_vocab.axiom --lr 0.0003 --archive
```

### Pipeline Stages Logged at Runtime (`output.md`)
1. **Discovery & BPE (`Parser`):** Scans `core/asset_sample`, learns Byte-Level BPE (`min frequency >= 3`, `16,384` active slots = `16,128` merges + `256` bytes, `0 <UNK>`), and writes `core/training/vocab.axiom`.
2. **Stratified Split & Token Ocean (`Parser::prepare_training_ocean`):** Partitions 10 balanced held-out validation blocks (`9,435,951` train / `1,048,439` val) and emits globally shuffled `~65,536`-token blocks to `core/database/embedded_data.bin`.
3. **Telemetry HUD Snapshot:** Displays PCIe/RAM/VRAM/Disk status (`16.00 MB Pool + 64.00 MB Ring`, `173.91 MB` RSS, `7,253.00 MB` free VRAM).
4. **Training Loop & Non-Blocking Hotkeys:**

| Hotkey | Action | Internal Execution |
| :--- | :--- | :--- |
| **`[S]`** | Save Checkpoint | Synchronizes CUDA stream and atomically saves `weights.axiom` (`AXIOM_V2` + `TXF3`). |
| **`[R]`** | Reset Weights | Re-initializes transformer parameters to seeded uniform Xavier bounds (`±0.0011960399f`). |
| **`[Q]`** | Save & Quit | Commits atomic `weights.axiom`, releases GPU BFC arena + pinned memory, and exits cleanly. |

---

## 4. Hardware Benchmark Mode (`--benchmark` or Menu `[3]`)

```powershell
.\core\build\app.exe --benchmark
```

Executes three timed hardware stages reported in [output.md](../output.md):
- **Stage 1 (Prefill & Autoregressive Decode Latency):** `2.0 ms` TTFT, **`552.6 tok/s`** decode (`1.81 ms/tok`), `315.3 GB/s`.
- **Stage 2 (`CachingAllocator` BFC Stress Test):** `3.69 GB` tensor allocations at **`369.3 GB/s`** (`85.5%` of RTX 4080 Laptop 192-bit GDDR6 `432 GB/s` peak).
- **Stage 3 (CUTLASS `64x64x32` EVT Tensor Core Sweep):** **`61.6 TFLOPs`** (**`91.0%` MFU**), `1.12 ms` sweep latency.

---

## 5. Build System & Targets ([core/Makefile](../core/Makefile))

All binaries emit into **`core/build/`** (`app.exe`, `cuda_transfer.dll`, `axiom_core.dll`, `test.exe`, `test_loss.exe`, `test_forward_backward.exe`), anchored to the repository workspace:

```powershell
cd "c:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core"

# Build app.exe, cuda_transfer.dll, axiom_core.dll, test.exe, and test_loss.exe
mingw32-make all

# Execute test suites
.\build\test.exe --test
.\build\test_loss.exe

# Clean intermediate build objects (preserves training checkpoints)
mingw32-make clean
```

- **Default Persistent Paths (Anchored to `core_dir`):** `core/training/{weights.axiom,vocab.axiom}`, `core/models/.gitkeep` (for `XIOM` v2 mmap files), `core/database/embedded_data.bin`, `core/asset_sample/`.
