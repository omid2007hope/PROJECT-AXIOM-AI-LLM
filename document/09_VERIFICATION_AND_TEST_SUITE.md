<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 09 — Verification & Test Suite

> **Updated as of 2nd December 2026.** Synchronized with exact verified counts from `core/build/test.exe --test` (**`600 / 600`** across 11 suites), `core/build/test_loss.exe` (**`4 / 4`** analytical gradient & FP64 cross-entropy checks), and `test_forward_backward.exe` in [core/Makefile](../core/Makefile).

---

## 1. Suite Scorecard (`600 / 600` + `4 / 4` Verified)

### Primary Automated Test Runner (`.\core\build\test.exe --test`)

| Suite | Module | Verified Passing | Scope Verified |
| :--- | :--- | :--- | :--- |
| **Suite 1** | `test_path` | **`5 / 5`** | `core_dir`-anchored `training/`, `models/`, `database/`, and `asset_sample/` resolution |
| **Suite 2** | `test_ifstream` | **`6 / 6`** | Binary file stream sizes, bounds, and error recovery |
| **Suite 3** | `test_embeddings` | **`18 / 18`** | `151,936 x 2048` BF16/FP32 embedding dimensions, byte derivation, and determinism |
| **Suite 4** | `test_tokenization` | **`63 / 63`** | Byte-Level BPE (`772..1027` bytes + `1028+` merges, `0 <UNK>`), `[4..771]` media slots, `AXVK` + `BPE1`, 64-bit checksum |
| **Suite 5** | `test_optimizer` | **`86 / 86`** | `Portion` I/O, `ChunkRingBuffer<4>`, `LockFreeSPSCRingBuffer`, `token_seam_carry` |
| **Suite 6** | `test_cuda_transfer` | **`59 / 59`** | `pinned_alloc`, `pinned_alloc_readback`, stream-event-deferred `CachingAllocator` BFC arena, zero VRAM leak |
| **Suite 7** | `test_transfer` | **`7 / 7`** | Host-to-device and device-to-host master parameter transfers |
| **Suite 8** | `test_ai` | **`160 / 160`** | `AXIOM_V2` / `TXF3` persistence & checksum rejection, CUTLASS EVT, RoPE, SwiGLU, `moe_router.cu`, `cuda_graph_capture.cu`, `Tensor`/`AutogradTape` |
| **Suite 9** | `test_inference` | **`86 / 86`** | KV-cached `step_trained_transformer`, Temp/Top-K/Top-P sampling, `PagedBlockManager` (`2048 x 16` COW blocks) |
| **Suite 10** | `test_identifier` | **`36 / 36`** | Deterministic temporary-fixture modal scan (`recursive = true` & `recursive = false`) + magic-byte classification |
| **Suite 11** | `test_decompressor` | **`74 / 74`** | Text/PDF/image/audio extraction, `CompressImage` (`.bmp`), `CompressAudio` (`.wav`), null/double-free guards |
| **TOTAL** | **`test.exe --test`** | **`600 / 600`** | **100% Pass Across All 11 Suites** |

---

## 2. Analytical Loss & Gradient Suite (`.\core\build\test_loss.exe`: `4 / 4`)

Independent mathematical verification binary ([core/Makefile](../core/Makefile)):

| Check | Description | Verified Threshold / Outcome |
| :--- | :--- | :--- |
| **1. Differential Loss** | Finite-perturbation sensitivity check over active causal step | **PASS** |
| **2. SwiGLU Analytical Jacobian** | Analytical CUDA `swiglu.cu` backward vs. centered numerical derivatives | **PASS** (Error **`< 3.1e-7`**) |
| **3. Multi-Step Telemetry** | Multi-iteration accumulation, norm clipping, and parameter updates | **PASS** |
| **4. FP64 Cross-Entropy Parity & Masking** | CUDA FP32 tiled cross-entropy forward/backward vs. FP64 reference + `<PAD>`/`<UNK>` mask | **PASS** |

- Additional CUDA isolation target: `test_forward_backward.exe` validates end-to-end transformer forward and backward kernel passes cleanly in isolation.

---

## 3. Running Verification & Integrity Checks

```powershell
cd "c:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM"

# 1. Core 11-suite runner (600 tests)
.\core\build\test.exe --test

# 2. Analytical gradient & cross-entropy parity (4 tests)
.\core\build\test_loss.exe

# 3. Runtime AXIOM_V2 vocab checksum enforcement check:
#    Matching vocab + weights -> exit 0; mismatched pair -> explicit error & exit 1
```
