## ⚠️ LICENSE & COPYRIGHT NOTICE (NOT OPEN SOURCE)

**Copyright © 2026 Omid Teimory. All Rights Reserved.**

This repository is **source-available and proprietary**, NOT open source.

- **Permitted:** You may inspect the source code, clone the unmodified repository, and build/run the unmodified application locally for personal non-commercial evaluation (after affirmatively enabling `AXIOM_ACCEPT_LICENSE=ON`).
- **Strictly Prohibited:** You may **not** copy snippets, modify files, create derivative works, redistribute/mirror the codebase, offer any hosted/commercial/SaaS wrapper, or use any part of this repository for AI/ML training (all rights reserved under EU Directive 2019/790 Art. 4(3), § 42h(6) Austrian UrhG, and machine-readable [`tdmrep.json`](./tdmrep.json)).

See [`LICENSE`](./LICENSE) for the complete legally binding agreement. Unauthorized use is prosecuted to the fullest extent of Austrian, EU, US, and international copyright law.

---

<div align="center">

# 🌌 PROJECT AXIOM

### The Silicon-Native, Zero-Overhead Multimodal AI Engine

**Engineered from Scratch in Modern C++23 & Bare-Metal NVIDIA CUDA**  
**📅 Updated README — As of 2nd December 2026**

---

## ⚡ Eliminate the Knowledge Gatekeepers

<br/>

> **_Let’s replace the actors._**  
> **_Let’s replace the singers._**  
> **_Let’s replace the writers._**  
> **_Let’s replace the artists._**  
> **_Let’s replace the experts._**
>
> ---
>
> _Let’s teach every gatekeeper who spent decades making life hell for everyone else with degrees stamped by communist brainwash factories exactly what hell looks like when the hardware finally answers._

<br/>

[![Updated](https://img.shields.io/badge/Updated-2_December_2026-blue?style=for-the-badge)]()
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/23)
[![CUDA 13.3](https://img.shields.io/badge/CUDA-13.3-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://developer.nvidia.com/cuda-toolkit)
[![NVIDIA CUTLASS](https://img.shields.io/badge/CUTLASS-v4.8.0-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://github.com/NVIDIA/cutlass)
[![Architecture](https://img.shields.io/badge/Compute_Capability-Ada_sm__89-red?style=for-the-badge&logo=nvidia)](https://developer.nvidia.com/cuda-gpus)
[![Tokenizer](https://img.shields.io/badge/Tokenizer-Byte--Level_BPE_•_0_<UNK>-teal?style=for-the-badge)]()
[![Checkpoint](https://img.shields.io/badge/Checkpoint-AXIOM__V2_•_64--bit_Checksums-indigo?style=for-the-badge)]()
[![Tests](https://img.shields.io/badge/Tests-600%2F600_%2B_4%2F4_CUDA_Passing-brightgreen?style=for-the-badge)]()

_Project Axiom is not a Python wrapper. It is not an abstraction layer. It is a bare-metal deep learning and inference engine written from first principles in C++23 (`g++ -std=c++23`), NVIDIA CUDA 13.3, and CUTLASS v4.8.0. By eliminating garbage collectors, Python dispatch overhead, and opaque allocator churn, Axiom drives Ada Lovelace (`sm_89`) silicon directly—training 4-layer causal transformers (`285.2M` active parameters) with native Byte-Level BPE (`0 <UNK>`), 16-step gradient accumulation, global L2 clipping, and `91.0%` Model FLOPs Utilization (`61.6` sustained BF16 TFLOPs)._

---

[**What Changed (Oct–Dec 2026)**](#-what-changed-october--december-2-2026) • [**Philosophy & Mission**](#-the-philosophy--mission) • [**Architecture & Configuration**](#-system-configuration--architecture) • [**Byte-Level BPE & Multimodal Pipeline**](#-byte-level-bpe--multimodal-ingestion-pipeline) • [**Compute Kernels & Stability**](#-compute-kernels--numerical-stability) • [**Training Results & Benchmark HUD**](#-verified-training-results--hardware-hud-dec-2-2026) • [**Spector & MCP Stack**](#-project-spector--3-tier-mcp-research-stack) • [**Directory Layout**](#-project-directory-layout) • [**Build, Test & CLI Manual**](#-build-test--operator-manual) • [**Roadmap**](#-engineering-roadmap)

---

</div>

## 🔥 What Changed (October – December 2, 2026)

Since the November 9 documentation snapshot, Project Axiom underwent a complete engine-wide hardening, mathematical stabilization, and scale upgrade across **CUDA kernels**, **tokenizer architecture**, **checkpoint security**, **C ABI bindings**, **MCP tooling**, and **test verification**:

1. **Frontier-Scale Unified Geometry ([`shared_params.h`](./core/include/shared_params.h), [`config.hpp`](./core/include/config.hpp)):**
   - Scaled canonical tensor dimensions from `(V=65,536, D=1024, S=256, H=16, FFN=4096)` to **`(VOCAB_SIZE=151,936, TOKEN_DIM=2048, CONTEXT_WINDOW=1024, NUM_HEADS=32, NUM_KV_HEADS=8 [4:1 GQA], HEAD_DIM=64, FFN_DIM=6144, ROPE_THETA=1,000,000.0, NORM_EPSILON=1e-6)`**.
   - Configured practical 12 GB RTX 4080 Laptop training defaults (`default_training_layers = 4`, `default_vocab_size = 32768`, `learning_rate = 0.0003f`, `adamw_beta2 = 0.95f`, `default_grad_accum = 16`, `max_gradient_norm = 1.0f`) alongside a 24-layer mmap GQA inference path (`0x4D4F4958` `"XIOM"` v2).
2. **Native Byte-Level BPE Tokenizer (`0 <UNK>`, Lossless UTF-8 — [`parser.hpp`](./core/include/parser.hpp), [`parser.cpp`](./core/util/parser.cpp)):**
   - Replaced legacy whitespace word-splitting (which collapsed 125,325 rare/inflected/code terms into `<UNK>`) with a **native C++23 Byte-Level BPE trainer & encoder** (`default_token_budget = 16384`).
   - Maps all 256 raw byte primitives at `[TEXT_START_ID .. TEXT_START_ID + 255]` (`772..1027`), trains greedy subword merges with an inverted-index max-heap, freezes existing IDs/ranks during continual learning (`preserve_vocabulary = true`), and persists merge rules in a trailing `BPE1` block inside `vocab.axiom` (`AXVK`).
3. **`AXIOM_V2` Checkpoints & Cryptographic Vocabulary Lock ([`config.hpp`](./core/include/config.hpp), [`ai.cpp`](./core/src/ai.cpp), [`training.cpp`](./core/src/training.cpp)):**
   - Upgraded `AxiomWeightHeader` from 56 bytes (`AXIOM_V1`) to **64 bytes (`AXIOM_V2`)** carrying a deterministic **64-bit FNV-1a `vocabulary_checksum`** computed canonically over sorted token entries and ordered BPE merges.
   - `AI::verify_weight_checksum()` and `AI::load_weights()` **hard-reject** mismatched `weights.axiom` / `vocab.axiom` pairs across continual bulk resume, `--chat`, and `axiom_core.dll` (while remaining backward-compatible with legacy 56-byte `AXIOM_V1` files).
   - Fixed checkpoint lifecycle bugs: anchored `training/` and `models/` to `core_dir`, deferred `vocab.axiom` overwrites until paired weight save on resume, separated missing-file vs. corrupt-load errors in `restore_brain()`, and re-resolved paths dynamically between Interactive Menu runs.
4. **Convergence Math, Gradient Accumulation & Learnable RMSNorm ([`training.cpp`](./core/src/training.cpp), [`forward_pass.cu`](./core/src/CUDA/kernel/forward_pass.cu), [`backward_pass.cu`](./core/src/CUDA/kernel/backward_pass.cu)):**
   - Added **learnable FP32 RMSNorm `gamma` parameters** (`attention_scale`, `feedforward_scale`, `final_scale`, weight-decay excluded) serialized in `TXF3` transformer checkpoints.
   - Added **16-step gradient accumulation** (`16,384` tokens/update), **global L2 gradient clipping (`max_norm = 1.0`)** replacing distorting elementwise clamps, `beta2 = 0.95`, `recency_weight` chain-rule parity in embedding scatter, `<PAD>`/`<UNK>` masking in cross-entropy/softmax/argmax, and FP32 logit/cross-entropy computation.
5. **KV-Cached Trained Transformer Chat & Corrected Sampling ([`interface.cpp`](./core/src/interface.cpp), [`ai.cpp`](./core/src/ai.cpp)):**
   - Routed trained `AXIOM_V2`/`AXIOM_V1` transformers through KV-cached `step_trained_transformer()` instead of $O(S^2)$ full-window recomputation.
   - Fixed `AI::generate()` to filter unmapped vocabulary holes, suppress premature `<EOS>`/`<PAD>`/`<UNK>`, renormalize Top-K probabilities before Top-P nucleus sampling, apply repetition penalty (`1.35f`), and stream BPE tokens without artificial double spacing.
6. **Memory Safety, Hardened Decompressors & Corpus Extraction:**
   - Fixed async stream Use-After-Free in `CachingAllocator::deallocate(ptr, stream)` via deferred `cudaEvent_t` release, added cached `pinned_alloc_readback()` for D2H telemetry, hardened 64-bit kernel indexing, repaired PagedAttention causal bounds + OOM rollback, and secured `tensor.hpp` view lifetimes (`storage_owner`).
   - Hardened PDF (`/Length` validation, `/ToUnicode` CMaps, `TJ` kerning, octal escapes), DOCX (ZIP central-directory scan, XML entities), PNG (`zlib` `IDAT` + Sub/Up filter decoding), and 100% bit-accurate BMP/WAV codecs (`decompress_*` / `compress_*`). Replaced the 7.7 MB `Video.mp4` test asset with a 12.4 KB synthetic fixture to eliminate ~69 GB/run disk churn.
   - Added unified layout-aware PDF/DOCX/vision Markdown corpus extractor ([`gen_corpus.py`](./core/tools/scripts/gen_corpus.py), [`gen_corpus.c`](./core/tools/scripts/gen_corpus.c)), hardened `axiom_core.dll` C ABI ([`axiom_c_api.cpp`](./core/src/axiom_c_api.cpp)) with `EngineSession` handles and UTF-8 boundary clamping, and built the 3-tier MCP Web/OSINT stack ([`core/tools/mcp/`](./core/tools/mcp/)). *(Note: the legacy `--serve` HTTP server was decommissioned in `main.cpp`.)*
7. **Verified Convergence & Full Suite Green (December 2, 2026):**
   - **Test Suite:** Expanded from 431 tests to **600 / 600** passing tests across all 11 suites (`test.exe --test`), plus **4 / 4** CUDA kernel loss & gradient verification checks (`test_loss.exe`) and CUDA forward/backward isolation validation (`test_forward_backward.exe`).
   - **Live Training Run ([`output.md`](./output.md)):** 10.48M BPE tokens trained on an RTX 4080 Laptop GPU dropped held-out validation loss monotonically to **`3.0041`** (`~20.2` perplexity, `0.1%` dead neurons, `17,309 tok/s`, `173.91 MB` host RAM) and served coherent multi-domain chat at **`247.9 – 330.7 tok/s`**.

---

## 🎯 The Philosophy & Mission

### Rejecting Software Bloat

Conventional AI stacks bury simple tensor algebra under millions of lines of Python interpreters, dynamic dispatchers, GC pauses, and allocator fragmentation:

1. **Zero Interpreter Overhead:** Host control logic runs directly in native `g++ -std=c++23` machine code driving CUDA streams asynchronously.
2. **Explicit Physical Memory Control:** Host streaming pools (`16 MB` ID pool + `64 MB` lock-free SPSC ring), write-combined pinned DMA buffers, and GPU VRAM arenas have deterministic lifetimes and explicit deallocation guards.
3. **Sovereign Local Execution:** Runs 100% offline on consumer GPUs (e.g., 12 GB RTX 4080 Laptop) for both training from scratch and low-latency autoregressive inference.
4. **Scientific Sandbox:** Provides exact reproducibility (seeded shuffles, canonical vocab checksums, analytical FP64-checked CUDA backward kernels) alongside experimental studies such as physical entropy / determinism tests ([`10_MATHEMATICAL_FOUNDATIONS_AND_PHYSICS.md`](./document/10_MATHEMATICAL_FOUNDATIONS_AND_PHYSICS.md)).

> _"An idiot admires complexity; a genius admires simplicity."_ — Terry A. Davis

---

## 🏛️ System Configuration & Architecture

All dimensions flow downward from a single shared C/C++/CUDA header ([`core/include/shared_params.h`](./core/include/shared_params.h)) into [`core/include/config.hpp`](./core/include/config.hpp) with compile-time `static_assert` invariants:

```mermaid
flowchart TB
    subgraph SP["shared_params.h (Unified C / C++ / CUDA Macros & namespace axiom)"]
        M_DIM["VOCAB_SIZE = 151,936U (128-aligned)<br/>TOKEN_DIM = 2048U | CONTEXT_WINDOW = 1024U<br/>FAN_IN_DIM = S * D = 2,097,152"]
        M_GQA["NUM_HEADS = 32U | NUM_KV_HEADS = 8U (4:1 GQA)<br/>HEAD_DIM = 64U | FFN_DIM = 6144U (256-aligned)<br/>ROPE_THETA = 1e6 | NORM_EPSILON = 1e-6"]
        M_LAYERS["PAGED_TOTAL_BLOCKS = 2048U (16 tok/blk = 32K ctx)<br/>TRANSFORMER_LAYER_COUNT = 24U (mmap GQA)<br/>RANDOMIZER_SEED = 42U"]
    end

    subgraph CFG_HPP["config.hpp (Type-Safe Runtime Spec)"]
        W_HDR["AxiomWeightHeader (64B AXIOM_V2 + vocab_checksum)<br/>LegacyWeightHeader (56B AXIOM_V1 compatible)<br/>AxiomModelConfig (64B XIOM v2 mmap header)"]
        SC_TRAIN["Training Profile (12 GB VRAM safe):<br/>default_training_layers = 4 | default_vocab_size = 32,768<br/>default_token_budget = 16,384 (BPE)<br/>lr = 0.0003 | grad_accum = 16 | clip = 1.0 | beta2 = 0.95"]
        NS_VOCAB["Dense Multimodal Codebook [0..151,935]:<br/>0..3 Special | 4..259 Visual | 260..515 Video<br/>516..771 Acoustic | 772..151,039 Text BPE<br/>151,040..151,551 Expansion | 151,643..151,645 Chat"]
    end

    subgraph ENGINE["Execution & Storage Targets"]
        CUDA["cuda_transfer.dll (sm_89 CUTLASS v4.8 + custom kernels)"]
        APP["app.exe / test.exe / build/axiom_core.dll"]
    end

    SP --> CFG_HPP
    CFG_HPP --> CUDA
    CFG_HPP --> APP
```

### Four-Tier Zero-Copy Execution Belt

```mermaid
graph TB
    subgraph Tier0["Tier 0: Persistent NVMe Storage"]
        RawAssets[("Corpus Assets<br/>asset_sample/ (PDF, DOCX, MD, TXT, IMG, AUD, VID)")]
        OceanBin[("Shuffled Token Ocean + Validation<br/>database/embedded_data.bin (uint32_t stream)")]
        Checkpoints[("Checkpoints<br/>training/weights.axiom (AXIOM_V2 + TXF3)<br/>training/vocab.axiom (AXVK + BPE1)")]
    end

    subgraph Tier1["Tier 1: CPU Pipeline & Async Prefetch Ring"]
        Ingest["Identifier + Hardened Decompressors<br/>Byte-Level BPE (16,384 vocab, 0 UNK)<br/>Stratified Val Split + 64K-Block Ocean Shuffle"]
        Ring["Optimizer SPSC Ring (4 x 4M tokens)<br/>Carries Seam across Context Blocks"]
    end

    subgraph Tier2["Tier 2: Pinned Write-Combining PCIe DMA"]
        Pinned["Ping-Pong Host Buffers [0, 1]<br/>1,024 uint32_t IDs (4 KB) H2D<br/>Cached Readback Slot for Loss/Grad Telemetry"]
    end

    subgraph Tier3["Tier 3: RTX 4080 sm_89 VRAM & Compute"]
        Gather["Gather Kernel -> [S=1024, D=2048] BF16"]
        Stack["4-Layer Causal Transformer Stack<br/>RMSNorm (gamma) -> QKV GEMM -> Causal SDPA<br/>SwiGLU (FFN=6144) -> Residuals"]
        Head["Tied LM Head (BF16) -> FP32 CE Loss (mask PAD/UNK)"]
        Opt["16-Step Accumulated Gradients -> Global L2 Clip (1.0)<br/>Fused FP32 Master AdamW (beta2=0.95)"]
    end

    RawAssets --> Ingest --> OceanBin --> Ring --> Pinned
    Pinned -->|Async Stream 0/1| Gather --> Stack --> Head --> Opt
    Checkpoints <-->|64-bit Checksum Verified| Stack
```

---

## 🧠 Byte-Level BPE & Multimodal Ingestion Pipeline

Axiom solves the Shannon-entropy trap ($H \approx 8.0\text{ bits/byte}$ on compressed archives) by decoding documents and media into clean semantic manifolds before tokenization:

```text
[Stage 1: Identifier]    ──► Inspects magic bytes & extensions (%PDF, PK ZIP, BM, FF D8, PNG, RIFF, OggS, ID3, ftyp)
         │
[Stage 2: Decompressor]  ──► Extracts clean UTF-8 text (PDF CMap/TJ + DOCX XML) or raw RGB/PCM frames
         │
[Stage 3: Byte BPE]      ──► Pre-tokenizes UTF-8 losslessly ─► 256 byte primitives + greedy heap merges (0 <UNK>)
         │
[Stage 4: Ocean & DMA]   ──► Stratified held-out val split + 65,536-tok block shuffle ─► uint32_t PCIe DMA gather
```

### Contiguous Early-Fusion Codebook (`VOCAB_SIZE = 151,936`)

Media byte slots are packed tightly right above special tokens (`[4..771]`) so image/audio/video samples never inflate `active_vocab_size` across empty text rows during LM-head GEMMs:

| Token ID Range | Slot Count | Modality / Purpose | Source |
| :--- | :---: | :--- | :--- |
| `0 .. 3` | 4 | `<PAD>` (`0`), `<UNK>` (`1`), `<BOS>` (`2`), `<EOS>` (`3`) | Engine control & document delimiters |
| `4 .. 259` | 256 | `VISUAL` quantized bytes (`0x00 .. 0xFF`) | Decompressed BMP / JPEG / PNG RGB pixels |
| `260 .. 515` | 256 | `VIDEO` quantized bytes (`0x00 .. 0xFF`) | Decoded MP4 / MKV frames |
| `516 .. 771` | 256 | `ACOUSTIC` quantized bytes (`0x00 .. 0xFF`) | Decoded WAV / OGG / MP3 waveforms |
| `772 .. 151,039` | 150,268 | `TEXT` Byte-Level BPE (base bytes `772..1027` + merges `1028+`) | Lossless UTF-8 text, math, code, numbers |
| `151,040 .. 151,551` | 512 | `EXPANSION` reserved slots | Future multimodal codebooks |
| `151,643 .. 151,645` | 3 | `<\|endoftext\|>`, `<\|im_start\|>`, `<\|im_end\|>` | Chat template delimiters (Qwen3-compatible) |

### Binary Persistence Formats (`AXIOM_V2` & `AXVK/BPE1`)

| File | Magic & Layout | Security / Compatibility Guarantees |
| :--- | :--- | :--- |
| **`weights.axiom`** | `AXIOM_V2` (64B header + legacy flat/embeddings + `TXF3` transformer stack w/ RMSNorm `gamma`) | Embeds 64-bit FNV-1a `vocabulary_checksum`; rejects mismatched `vocab.axiom` before mutating VRAM; reads legacy 56B `AXIOM_V1`. |
| **`vocab.axiom`** | `AXVK` (version 1 dict entries) + optional trailing `BPE1` ordered `(left, right, merged)` merge table | Atomic `.tmp` write + rollback-safe load; backward-compatible with legacy `AXVK` files. |
| **GQA mmap (`axiom.axiom`)** | `0x4D4F4958` (`"XIOM"` v2, 64B `AxiomModelConfig`) | Zero-copy Win32 `MapViewOfFile` streaming for 24-layer GQA inference models. |

---

## ⚡ Compute Kernels & Numerical Stability

All GPU compute compiles via NVCC + MSVC host into [`core/cuda_transfer.dll`](./core/src/CUDA/transfer.cuh) targeting `sm_89`:

- **CUTLASS v4.8.0 EVT GEMMs:** Fused linear epilogues ($Y = XW^T + b$) and batched sequence GEMMs saturating Ada Lovelace Tensor Cores (`mma.sync` in BF16 with FP32 accumulation).
- **Fused Causal Self-Attention & KV-Cache:** Strict upper-triangular causal masking during sequence training (`fused_causal_attention` / `fused_causal_backward`), plus single-token KV-cached decode (`step_trained_transformer`) and RoPE (`rope.cu`, $\theta = 10^6$).
- **SwiGLU & Learnable RMSNorm:** Exact analytical SwiGLU backward kernel ($\text{Swish}(G) \cdot U$, verified to $<10^{-6}$ vs. FP64 CPU reference) paired with FP32 learnable `gamma` scales across attention norm, FFN norm, and readout norm.
- **FP32 Cross-Entropy & Masking:** Computes log-sum-exp and gradients in FP32 with `<PAD>`/`<UNK>` masking (`target == 0 || target == 1` excluded from loss/grad; `<PAD>` masked from softmax/argmax), preventing `<UNK>`-prediction shortcuts.
- **Accumulated Global-Clipped AdamW (`apply_global_adamw`):** Accumulates micro-batches across 16 context windows (`16,384` tokens/step), rescales uniformly by global L2 norm (`max_gradient_norm = 1.0`), and updates FP32 master parameters with $\beta_2 = 0.95$.
- **Additional Research/Subsystem Kernels:** Stream-safe BFC caching allocator ([`caching_allocator.cu`](./core/src/CUDA/util/caching_allocator.cu)), PagedAttention COW KV-cache ([`paged_gqa.cu`](./core/src/CUDA/kernel/paged_gqa.cu), [`paged_cache.hpp`](./core/include/paged_cache.hpp)), 8-expert Sparse MoE router ([`moe_router.cu`](./core/src/CUDA/kernel/moe_router.cu)), CUDA Graph capture ([`cuda_graph_capture.cu`](./core/src/CUDA/kernel/cuda_graph_capture.cu)), and strided C++23 autograd `Tensor` ([`tensor.hpp`](./core/include/tensor.hpp)).

---

## 📊 Verified Training Results & Hardware HUD (Dec 2, 2026)

All metrics below are directly reproduced from [`output.md`](./output.md) on an **NVIDIA GeForce RTX 4080 Laptop GPU** (`12 GB VRAM`, `sm_89`, `192-bit / 432.0 GB/s`, `67.7 peak dense BF16 TFLOPs`):

### 1. Native Byte-Level BPE Training Convergence (25-File Corpus, 10.48M Tokens)

- **Model:** 4-layer Causal Transformer (`D=2048`, `FFN=6144`, `H=32`, tied embeddings, `285.2M` params)
- **Tokenizer:** `16,384` active tokens (`256` bytes + `16,128` merges, **`0 <UNK>`**)
- **Split:** `9,435,951` train tokens (144 shuffled `64K`-token blocks, `36.0 MB` ocean) / `1,048,439` held-out validation tokens

| Checkpoint | Step | Train Loss | Rolling Loss | Val Loss | `\|G\|` | Dead % | Throughput | Elapsed |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Epoch 1 | 9,215 / 36,860 | 3.6837 | 7.7251 | 3.9137 | 0.73 | 0.0% | 16,905 tok/s | 9m 19s |
| Epoch 2 | 18,430 / 36,860 | 3.0405 | 6.0137 | 3.2907 | 0.81 | 0.1% | 17,186 tok/s | 18m 21s |
| Epoch 3 | 27,645 / 36,860 | 2.6340 | 4.7759 | 3.0507 | 0.66 | 0.1% | 17,309 tok/s | 27m 20s |
| Stop & Save (87%) | 32,000 / 36,860 | **2.6679 (-73%)** | — | **3.0041** | 0.67 | 0.1% | 17,306 tok/s | ~32m |

- **Process Host RAM:** `173.91 MB` during full-speed PCIe DMA streaming (`80.00 MB` pool + SPSC ring, leaving `7,253 MB` free VRAM).

### 2. Hardware Saturation Benchmark (`app.exe --benchmark`)

```text
Hardware Device : NVIDIA GeForce RTX 4080 Laptop GPU
Architecture    : sm_89 (Ada Lovelace) | Memory Bus: 192-bit (432.0 GB/s peak)
Compute Engine  : 67.7 Peak Dense BF16 TFLOPs

[STAGE 1/3] 100 KV-Cached Decode Steps (4-Layer + Readout + Tied LM Head, D=2048, FFN=6144, V=32768)
┌────────────────────────────────────────────────────────────────────────┐
│  1. PREFILL LATENCY (TTFT)  :     2.0 ms                               │
│  2. DECODE THROUGHPUT       :   552.6 tok/s  ( 1.81 ms/tok)            │
│  3. MEMORY BUS SATURATION   :   315.3 GB/s   ( 73.0% of Peak)          │
└────────────────────────────────────────────────────────────────────────┘

[STAGE 2/3] Dynamic VRAM Allocation & Memory Bus Streaming (2.00 GB OS Headroom)
  • Allocated 3.69 GB tensors | 369.3 GB/s vectorized GDDR6 bandwidth (85.5% bus peak) | 100% integrity

[STAGE 3/3] CUTLASS Tensor Core Saturation Sweep (M=2048, N=4096, K=4096, 1,000 sweeps)
┌────────────────────────────────────────────────────────────────────────┐
│  1. SUSTAINED COMPUTE POWER :    61.6 TFLOPs (BF16 Dense Tensor Cores) │
│  2. COMPUTE EFFICIENCY (MFU):    91.0% MFU   (Peak Saturation)         │
│  3. MEMORY BUS SATURATION   :   369.3 GB/s   ( 85.5% of Peak)          │
│  4. FUSED EVT SWEEP TIME    :    1.12 ms     (100.0% Steady Boost)     │
└────────────────────────────────────────────────────────────────────────┘
```

### 3. Live Autoregressive Chat (`app.exe --chat` / Menu `[1]`)

Trained from scratch on the 25-file corpus with zero instruction tuning, live chat switches register cleanly across C++, computer/GPU architecture, and ML textbook domains at **`247.9 – 330.7 tok/s`** (`Temp: 0.70` breaks greedy `Temp: 0.00` loops cleanly—full raw transcripts in [`output.md`](./output.md)).

---

## 🦅 Project Spector & 3-Tier MCP Research Stack

> Blueprints: [`We_Know/plan/Spector.md`](./We_Know/plan/Spector.md) • [`We_Know/plan/osint.md`](./We_Know/plan/osint.md) • [`core/tools/mcp/README_Cherry_Studio_Setup.md`](./core/tools/mcp/README_Cherry_Studio_Setup.md)

Alongside the C++/CUDA neural core, the repository ships an LLM-agnostic **OSINT & 3-Tier Browser MCP Suite** (`core/tools/mcp/`) plus the native C-ABI bridge (`build/axiom_core.dll` used via `ctypes` in [`We_Know/orchestrator.py`](./We_Know/orchestrator.py)):

| Tier | Server Script | Tools | Responsibility |
| :--- | :--- | :---: | :--- |
| **Tier 1** | [`Specter_MCP.py`](./core/tools/mcp/Specter_MCP.py) | 5 / 17 | All-source OSINT search, NASA FIRMS & USGS geo-event telemetry, NATO Admiralty grading, ICD-203 Markdown dossiers with SHA-256 chain of custody (`specter`). |
| **Tier 2** | [`Browser_Sandbox_MCP.py`](./core/tools/mcp/Browser_Sandbox_MCP.py) | 7 | Isolated Playwright Chromium/Edge SPA automation without touching host cookies/profile (`browser-sandbox`). |
| **Tier 3** | [`Browser_Live_MCP.py`](./core/tools/mcp/Browser_Live_MCP.py) | 9 | Loopback CDP (`127.0.0.1:9222`) controller attached to a docked browser window without hijacking OS mouse/keyboard (`browser-live`). |

---

## 📂 Project Directory Layout

```text
PROJECT-AXIOM/
├── .github/workflows/license_linter.yml   # Automated statutory license header check
├── CMakeLists.txt & Makefile              # Root build wrapper with AXIOM_ACCEPT_LICENSE gate
├── LICENSE & tdmrep.json                  # Proprietary source-available license & W3C TDM opt-out
├── output.md                              # Latest verified run assessment, benchmarks & chat logs
├── README.md                              # Master repository overview (this document)
├── build/axiom_core.dll                   # Synced C-ABI DLL for Python / external bindings
├── core/
│   ├── Makefile                           # Unified NVCC (sm_89) + MSVC host + GCC UCRT64 C++23 build
│   ├── include/
│   │   ├── shared_params.h                # Canonical C/C++/CUDA hyperparameters (V=151936, D=2048, S=1024)
│   │   ├── config.hpp                     # AXIOM_V2 / AXIOM_V1 headers, AxiomModelConfig, Config constants
│   │   ├── ai.hpp, optimizer.hpp, parser.hpp, paged_cache.hpp, telemetry.hpp, tensor.hpp, transfer.hpp, Identifier.hpp
│   │   ├── compressor/                    # compress_audio.hpp (WAV), compress_image.hpp (BMP)
│   │   └── decompressor/                  # decompress_{document,image,audio,video}.hpp
│   ├── src/
│   │   ├── main.cpp                       # CLI dispatcher, Interactive Menu, Training/Chat/Benchmark orchestrators
│   │   ├── ai.cpp                         # AXIOM_V2 loader, KV-cache GQA & trained decode, mmap loader
│   │   ├── training.cpp                   # 16-step grad accum, global L2 AdamW, AXIOM_V2/TXF3 serialization
│   │   ├── interface.cpp                  # Autoregressive sampling (Top-K, Top-P, rep penalty) & forward predict
│   │   ├── axiom_c_api.cpp                # Opaque handle C ABI (axiom_create_engine, axiom_load_engine, extractors)
│   │   ├── cuda_graph.cpp, paged_cache.cpp, transfer.cpp
│   │   └── CUDA/
│   │       ├── transfer.cuh               # Umbrella CUDA DLL export interface
│   │       ├── gpu/                       # upload.cu, download.cu
│   │       ├── kernel/                    # forward_pass.cu, backward_pass.cu, rmsnorm.cu, rope.cu, swiglu.cu, moe_router.cu, paged_gqa.cu, cuda_graph_capture.cu
│   │       └── util/                      # caching_allocator.cu, memory_allocation.cu, telemetry.cu, gpu_types.cuh
│   ├── util/                              # identifier.cpp, optimizer.cpp, parser.cpp (Byte BPE), codecs
│   ├── test/
│   │   ├── test_*.cpp                     # 11 C++ host/GPU test suites (600 checks) + run_test.ps1
│   │   ├── test_sandbox_assets/           # Self-contained test media (incl. 12.4 KB Video.mp4)
│   │   └── CUDA/
│   │       ├── test_loss.cu               # Real CE forward/backward parity, SwiGLU Jacobian, atomic telemetry (4 suites)
│   │       └── isolation/test_forward_backward.cu # Isolated multi-step transformer forward/backward sanity harness
│   ├── tools/
│   │   ├── mcp/                           # Specter_MCP.py, Browser_Sandbox_MCP.py, Browser_Live_MCP.py, Cherry Studio config
│   │   └── scripts/                       # gen_corpus.py & gen_corpus.c layout-aware PDF/DOCX/vision extractor
│   ├── asset_sample/, database/, models/, training/, pdfs/, third_party/ (cutlass, osint, ui)
├── document/                              # 15 architectural/math/spec Markdown chapters + diagram assets in ref/
├── ui/                                    # Separate Node.js backend + Vite/React frontend workspace
└── We_Know/                               # orchestrator.py + Specter OSINT architecture plans
```

---

## 🛠️ Build, Test & Operator Manual

### Prerequisites

- **OS:** Windows 10 / 11 (64-bit)
- **GPU:** NVIDIA GPU Compute Capability $\ge 8.0$ (`sm_89` RTX 40-series recommended)
- **CUDA Toolkit:** `v13.3` (default in `core/Makefile`, overridable via `CUDA_DIR`)
- **Host Toolchains:**
  - MSVC Build Tools 2022 (`cl.exe`, `nvcc` host compiler, overridable via `MSVC_BIN`)
  - MSYS2 UCRT64 GCC 14+ (`g++ -std=c++23`) and `mingw32-make` (with `-lz`, `-lws2_32`, `-lpsapi`)

### 1. Build All Targets

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin;" + $env:PATH
cd core
mingw32-make all   # Uses AXIOM_ACCEPT_LICENSE=ON (requires acceptance of root ./LICENSE)
```

Targets produced: `core/cuda_transfer.dll`, `core/app.exe`, `core/test.exe`, `core/test_loss.exe`, `core/test_forward_backward.exe`, `core/build/axiom_core.dll`, and synced `build/axiom_core.dll`.

### 2. Automated Verification (`600 / 600` Host/GPU + `4 / 4` CUDA Kernel Checks)

```powershell
cd core
.\test.exe --test
.\test_loss.exe
```

**Latest Verified Breakdown (December 2, 2026):**

| Suite | Focus & Verified Invariants | Passed | Status |
| :--- | :--- | :---: | :---: |
| **`test_path`** | Canonical `core/`, `asset_sample/`, `models/`, `training/` resolution | **5 / 5** | PASSED |
| **`test_ifstream`** | Binary asset opening & size checks | **6 / 6** | PASSED |
| **`test_embeddings`** | Deterministic BF16 embedding tables & codebook slot isolation | **18 / 18** | PASSED |
| **`test_tokenization`** | Native Byte-Level BPE (`0 <UNK>`, lossless UTF-8), `BPE1` persistence, continual freeze, ocean shuffle | **63 / 63** | PASSED |
| **`test_optimizer`** | RAM pool, SPSC prefetch ring, Seam carry-forward, token-ID streaming | **86 / 86** | PASSED |
| **`test_cuda_transfer`** | BF16 binary layout, H2D/D2H transfers, CUDA Graph, RoPE, CUTLASS EVT backprop | **59 / 59** | PASSED |
| **`test_transfer`** | Master host/GPU weight & bias upload/download parity | **7 / 7** | PASSED |
| **`test_ai`** | `AXIOM_V2` 64-bit vocab checksum mismatch rejection, `AXIOM_V1` compat, `TXF3` RMSNorm scales, Causal SDPA, MoE, Batched GEMM | **160 / 160** | PASSED |
| **`test_inference`** | PagedAttention COW, Top-K/Top-P sampling invariants, BFC VRAM reclamation, sub-56B/60B header rejection | **86 / 86** | PASSED |
| **`test_identifier`** | Recursive/non-recursive directory scans, magic-byte routing, binary-as-text safety | **36 / 36** | PASSED |
| **`test_decompressor`** | Hardened PDF/DOCX/PNG/JPEG/WAV/MP4 parsers & 100% bit-accurate BMP/WAV codecs | **74 / 74** | PASSED |
| **`test.exe` Total** | **All 11 Unit & Integration Test Suites** | **600 / 600** | **100% GREEN** |
| **`test_loss.exe`** | Differential telemetry, analytical SwiGLU Jacobian ($<3.1\times 10^{-7}$ error), FP64 CE parity + `<PAD>`/`<UNK>` mask | **4 / 4** | **100% GREEN** |

### 3. CLI Flags & Interactive Menu (`app.exe`)

Running `.\app.exe` with no arguments opens the Interactive Console Menu (`[1] Chat with Axiom`, `[2] Run Tests`, `[3] Benchmark Hardware`, `[4] Bulk Training`, `[5] Exit`). Non-interactive CLI usage:

| Command / Flag | Description |
| :--- | :--- |
| `.\app.exe --bulk [N]` | Train across `asset_sample/` (or `--data <dir>`) for up to `N` steps (`0` = all epochs) with auto-save (`AXIOM_V2` + `BPE1`). |
| `.\app.exe --chat` | Interactive console chat (`exit`/`quit`, `clear`, `temp <val>`). Automatically resolves `models/` and `training/` checkpoints. |
| `.\app.exe --benchmark` | Execute the 3-stage Hardware Saturation & KV-Cached Inference HUD. |
| `.\app.exe --test` | Run all test suites inside the live binary and restore checkpoints via `restore_brain()`. |
| `--weights <path>` / `--vocab <path>` | Override checkpoint weights / vocabulary file paths (verified via 64-bit checksum on load). |
| `--lr <rate>` / `--epochs <N>` | Override AdamW learning rate (default `0.0003`) / epochs (default `4`). |
| `--data <dir>` / `--min-count <N>` | Override training corpus directory / minimum BPE merge threshold (default `3`). |
| `--seed <N>` / `--target-loss <L>` | Override deterministic RNG seed (default `1337`) / early-stop rolling loss threshold (default `2.2`). |
| `--archive` / `--purge` | Post-training asset handling: move processed files to `archive/` or delete them (default prompts/keeps). |

**Training Loop Keyboard Shortcuts:** `[S]` flush & atomic checkpoint save • `[R]` reset weights • `[Q]` safe save and exit.

---

## 🚀 Engineering Roadmap

- [x] **Phases 0 – 6 Complete:** 4-Stage Multimodal Pipeline, Non-Blocking PCIe DMA, BFC Allocator, Transformer Attention/SwiGLU, PagedAttention COW, CUDA Graph Capture, 8-Expert MoE, BMP/WAV Codecs, C-ABI DLL.
- [x] **December 2, 2026 Stability & Tokenizer Release:** Native Byte-Level BPE (`0 <UNK>`, `BPE1`), `AXIOM_V2` 64-bit vocabulary checksums, 16-step gradient accumulation, global L2 clipping (`1.0`), learnable `TXF3` RMSNorm `gamma`, `<PAD>`/`<UNK>` masking, KV-cached trained decode, and 600 + 4 passing tests.
- [ ] **Immediate Chat & Inference Polish (Next):**
  - Default `run_chat_engine` sampling to `0.7` (with mild repetition penalty & `temp 0.0` option) to prevent greedy base-model loops out of the box.
  - Add an incomplete UTF-8 multi-byte codepoint buffer in chat and C-API token streaming callbacks.
  - Investigate console double-prompt echo behavior on Windows paste (`output.md` lead).
- [ ] **Training & Architecture Scaling:**
  - Full 66-file foundation pretraining run (`~25M+` BPE tokens) targeting held-out validation loss `< 2.5`.
  - Evaluate deeper narrow transformer geometry (`8–12 layers, D=1024, FFN=3072`) + BF16/8-bit optimizer state for lower perplexity under 12 GB VRAM.
  - Expose `--vocab-budget <N>` when scaling to `100M+`-token or multilingual corpora; add post-pretraining SFT instruction tuning.

---

<div align="center">
  <b>Project Axiom — Built from scratch. Engineered for the future.</b><br/>
  <i>Updated December 2, 2026 • Copyright &copy; 2026 Omid Teimory. All rights reserved.</i>
</div>
