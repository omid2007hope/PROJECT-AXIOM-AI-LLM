<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 11 — Roadmap & Scaling Blueprint (V2)

> **Updated as of 2nd December 2026.** Separates verified **Completed Phases (`0–7`)** from **Modularized Subsystems** and **Next Scaling Horizons (`V2+`)**, reflecting commit `f96cc70c` and live RTX 4080 results in [output.md](../output.md).

---

## 1. Completed Engineering Foundations (As of December 2, 2026)

| Phase | Milestone | Verified Implementation & Evidence |
| :--- | :--- | :--- |
| **Phase 0–1** | **Bare-Metal C++20 / CUDA Runtime & Memory Pipeline** | `cuda_transfer.dll` (`sm_89`), `pinned_alloc` vs. `pinned_alloc_readback`, stream-event-deferred `CachingAllocator` BFC (`369.3 GB/s`, `85.5%` RTX 4080 peak), `ChunkRingBuffer<4>` + `token_seam_carry` |
| **Phase 2** | **Lossless Byte-Level BPE (`0 <UNK>`)** | Replaced whitespace splitting in [parser.cpp](../core/util/parser.cpp) with native Byte-Level BPE (`772..1027` bytes + `1028+` merges, `16,384` default budget), producing `10,484,371` tokens (`0 <UNK>`) across `25` corpus files |
| **Phase 3** | **Stratified Validation Split & Shuffled Token Ocean** | `Parser::prepare_training_ocean` creates 10 balanced validation blocks (`9,435,951` train / `1,048,439` val) and globally shuffles `~65,536`-token blocks into `core/database/embedded_data.bin` (`36.0 MB`) |
| **Phase 4** | **CUTLASS v4.8.0 Tensor Cores & Causal SwiGLU** | `64x64x32` EVT GEMMs (`61.6 TFLOPs` / `91.0%` MFU), `rmsnorm.cu`, `rope.cu` ($\theta = 10^6$), `swiglu.cu` (`< 3.1e-7` Jacobian error), FP32 Tiled Cross-Entropy (`<PAD>`/`<UNK>` masking) |
| **Phase 5** | **`AXIOM_V2` Cryptographic Persistence & Recovery** | `64`-byte `AxiomWeightHeader` storing `64`-bit FNV-1a vocab checksum + `TXF3` transformer blocks + `AXVK`/`BPE1` `vocab.axiom` + `restore_brain` error discrimination + `core_dir`-anchored `training/` & `models/` |
| **Phase 6** | **Live 4-Epoch Convergence & Local Chat** | Step `32,000/36,860`: Train Loss `2.6679 (-73%)`, Val `3.0041` (`~20.2` PPL), `\|G\| 0.67`, `Dead 0.1%`, `17,306 tok/s` (`173.91 MB` RSS); KV-cached chat (`step_trained_transformer`) at `247.9–330.7 tok/s` |
| **Phase 7** | **`600 + 4` Automated Verification** | `test.exe --test`: **`600 / 600`** across 11 suites (`test_identifier` deterministic fixture `36/36`, `test_tokenization` `63/63`, `test_ai` `160/160`, etc.) + `test_loss.exe`: **`4 / 4`** + `axiom_core.dll` C ABI |

---

## 2. Built & Unit-Tested Subsystems Modularized for Integration

The following components already exist under [core/](../core/), compile cleanly, and pass unit tests inside `test.exe` (`600/600`), while awaiting production wiring into the primary training/chat driver:

1. **PagedAttention COW Block Manager ([paged_gqa.cu](../core/src/CUDA/kernel/paged_gqa.cu), [paged_cache.hpp](../core/include/paged_cache.hpp)):** `PagedBlockManager` supporting `2,048` blocks x `16` tokens (`32,768` max context) across `32` Q / `8` KV GQA heads with Copy-on-Write sharing.
2. **Sparse Top-2 MoE Routing ([moe_router.cu](../core/src/CUDA/kernel/moe_router.cu)):** `8`-expert (`config::default_num_experts = 8`) routing utilizing `1024`-thread shared-memory histogram tiling instead of global atomic contention.
3. **CUDA Graph Capture ([cuda_graph_capture.cu](../core/src/CUDA/kernel/cuda_graph_capture.cu)):** Static execution DAG replay driven by device-scalar step counters to cut host kernel dispatch latency.
4. **ATen-Style Autograd Primitives ([tensor.hpp](../core/include/tensor.hpp)):** Reference-counted `Tensor` views and dynamic `AutogradTape` verified against analytical gradients.
5. **`24`-Layer `XIOM` v2 Mmap Loader ([ai.cpp](../core/src/ai.cpp)):** Zero-copy Win32 `MapViewOfFile` loader reading `64`-byte `AxiomModelConfig` (`"XIOM"` v2) checkpoints under `core/models/`.

---

## 3. Near-Term Actionable Upgrades (Post-Dec 2, 2026)

Tracked directly from observed behavior in the December 2, 2026 training & chat logs ([output.md](../output.md)):

1. **Dynamic Vocabulary Budget CLI (`--vocab-budget <N>`):** Expose `config::default_token_budget` (`16,384`) on the command line so larger multi-language or code corpora scale smoothly within the `[772..151,039]` BPE space without recompiling.
2. **Streaming UTF-8 Partial-Codepoint Flush Buffer:** Buffer incomplete trailing multi-byte UTF-8 sequences in chat/`axiom_c_api.cpp` callbacks when single-byte BPE pieces emit mid-character before printing cleanly.
3. **Model Scaling & Cosine LR Decay (`3B` / `24L`):** Graduate from the `4`-layer training configuration (`36,860` steps, fixed `3e-4` LR where Epoch 4 val plateaus near `3.00`) to `8–24` layers using `AXIOM_Weight_LAYERS = 24U`, warmup + cosine decay, and multi-epoch corpus expansion (`> 100M` tokens).
4. **Unified MoE & CUDA Graph Active Wiring:** Connect `paged_gqa.cu`, `moe_router.cu`, and `cuda_graph_capture.cu` into `AI::step_trained_transformer` and `training.cpp`.

---

## 4. Long-Term Horizon (`V3+` Ecosystem)

1. **Spector 3-Tier Windows Desktop Agent ([Spector.md](./plan/Spector/Spector.md)):** Standalone native Windows assistant powered locally by `axiom_core.dll` and a 3-tier MCP (`Server` / `Client` / `Host`) tool execution pipeline.
2. **Multi-GPU NCCL Pipeline & Tensor Parallelism:** Scaling beyond single-GPU `12 GB` VRAM limits via synchronous collectives while retaining strict deterministic seeds and `AXIOM_V2` integrity checks.
3. **Native Telemetry Visualization HUD:** Direct desktop GPU/SM/loss visualization replacing purely ANSI console telemetry during week-long runs.
