## ⚠️ LICENSE & COPYRIGHT NOTICE (NOT OPEN SOURCE)

**Copyright © 2026 Omid Teimory. All Rights Reserved.**

This repository is **source-available and proprietary**, NOT open source.

- **Permitted:** You may inspect the source code, clone the unmodified repository onto local storage you own or control, and compile/run the unmodified application strictly on your own local hardware for personal, non-commercial evaluation (after affirmatively setting `AXIOM_ACCEPT_LICENSE=ON` as required by [`CMakeLists.txt`](./CMakeLists.txt) and [`Makefile`](./Makefile)).
- **Strictly Prohibited:** You may **not** copy snippets, modify files, create derivative works, redistribute or mirror the codebase, offer any hosted/commercial/API/SaaS wrapper, or use any part of this repository as training/fine-tuning/evaluation/RAG input for AI systems (rights explicitly reserved under EU Directive 2019/790 Art. 4(3), § 42h(6) Austrian UrhG, 17 U.S.C. § 1202, § 90d UrhG, [`robots.txt`](./robots.txt), and machine-readable [`tdmrep.json`](./tdmrep.json)), except strictly to the minimum extent permitted by mandatory unwaivable law (e.g., §§ 40d–40e UrhG / EU Directive 2009/24/EC Arts. 5(3) & 6). Unsolicited PRs require a signed CLA ([`CONTRIBUTING.md`](./CONTRIBUTING.md)).

See [`LICENSE`](./LICENSE) (`LicenseRef-Axiom-Proprietary-2.0`) and [`THIRD_PARTY_NOTICES.md`](./THIRD_PARTY_NOTICES.md) for the complete legally binding agreement. Unauthorized use is prosecuted to the fullest extent of Austrian, EU, US, and international copyright law.

---

<div align="center">

# 🌌 PROJECT AXIOM

### Silicon-Native, Zero-Overhead Multimodal AI Training & Inference Engine

**Engineered from First Principles in Bare-Metal C++23, NVIDIA CUDA 13.3, CUTLASS v4.8.0, and ICU4C**  
**📅 Comprehensive Architectural Reference — `v1.0.0` (As of 31st December 2026)**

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

[![Updated](https://img.shields.io/badge/Release-v1.0.0_•_31_Dec_2026-blue?style=for-the-badge)]()
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/23)
[![CUDA 13.3](https://img.shields.io/badge/CUDA-13.3-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://developer.nvidia.com/cuda-toolkit)
[![NVIDIA CUTLASS](https://img.shields.io/badge/CUTLASS-v4.8.0-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://github.com/NVIDIA/cutlass)
[![Target Silicon](https://img.shields.io/badge/Target-Ada_Lovelace_sm__89-red?style=for-the-badge&logo=nvidia)](https://developer.nvidia.com/cuda-gpus)
[![Tokenizer](https://img.shields.io/badge/Tokenizer-AxiomTokenizer_ICU4C_•_AXVK_•_0_<UNK>-teal?style=for-the-badge)]()
[![Checkpoint](https://img.shields.io/badge/Checkpoints-AXIOM__V2_•_TXF3_•_64--bit_Hash-indigo?style=for-the-badge)]()
[![Peak MFU](https://img.shields.io/badge/RTX_4080-64.0_TFLOPs_•_94.6%25_MFU-brightgreen?style=for-the-badge)]()

_Project Axiom is not a Python wrapper around PyTorch, LibTorch, or TensorFlow. It is a self-contained deep learning runtime written from raw C++23, PTX/CUDA kernels, CUTLASS v4.8.0 Epilogue Visitor Trees (EVT), and ICU4C Unicode normalization. A reader opening only this document can understand the entire `v1.0.0` system end-to-end as of **31 December 2026**: split-compiler ABI boundaries, exact binary file layouts (`AXIOM_V2`, `TXF3`, `AXVK` binary vocab with `AXVOCAB3` FNV-1a checksum domain, `XIOM` v2), `AxiomTokenizer` with atomic chat control tokens `[4..7]` and `0 <UNK>`, lock-free SPSC disk-to-PCIe DMA streaming, 16-step gradient-accumulated global-clipped AdamW training, KV prefix-cached batched prefill (`transformer_forward_block_chat`) + Split-K FlashDecoding & `M=1` BF16 GEMV (`450.8 tok/s`, `2.2 ms` TTFT), inference-only VRAM allocation (`11,063 MB` free VRAM), hardened multimodal codecs, transactional C-ABI bindings (`axiom_core.dll`), verified RTX 4080 benchmarks (`64.0 TFLOPs` / `94.6%` MFU), `608/608` host/GPU + `5/5` CUDA parity tests, and the active engineering roadmap (`sprint_2.md`–`sprint_5.md`)._

</div>

---

## 📑 Table of Contents

1. [Philosophy, Scope & Split-Compiler Architecture](#-1-philosophy-scope--split-compiler-architecture)
2. [October–December 29, 2026 Evolution Log](#-2-octoberdecember-29-2026-evolution-log)
3. [Single-Source Configuration & Model Geometry](#-3-single-source-configuration--model-geometry)
4. [Four-Tier Storage, SPSC Ring & Zero-Copy PCIe DMA Pipeline](#-4-four-tier-storage-spsc-ring--zero-copy-pcie-dma-pipeline)
5. [Multimodal Identification, Decompression & Output Codecs](#-5-multimodal-identification-decompression--output-codecs)
6. [`AxiomTokenizer` (ICU4C NFKC), Atomic Chat Controls & Early-Fusion Codebook](#-6-axiomtokenizer-icu4c-nfkc-atomic-chat-controls--early-fusion-codebook)
7. [CUDA Kernels, CUTLASS EVT & Training Mathematics](#-7-cuda-kernels-cutlass-evt--training-mathematics)
8. [Autoregressive Inference, KV Prefix Caching, Paged GQA & Sampling](#-8-autoregressive-inference-kv-prefix-caching-paged-gqa--sampling)
9. [Memory Management: Stream-Safe BFC Allocator, Pinned Readback & Autograd Tensor](#-9-memory-management-stream-safe-bfc-allocator-pinned-readback--autograd-tensor)
10. [Binary Checkpoint & Serialization Formats (`AXIOM_V2`, `TXF3`, `AXVK`, `XIOM`)](#-10-binary-checkpoint--serialization-formats)
11. [Universal C ABI (`axiom_core.dll`), Corpus Extractors, Desktop UI Bridge & Project Spector MCP Stack](#-11-universal-c-abi-corpus-extractors-desktop-ui-bridge--project-spector-mcp-stack)
12. [Verified RTX 4080 Training Convergence, Hardware HUD & Diagnostic Audit](#-12-verified-rtx-4080-training-convergence-hardware-hud--diagnostic-audit)
13. [Complete Repository & Directory Map](#-13-complete-repository--directory-map)
14. [Build, Automated Verification, Formatting & CLI Operator Manual](#-14-build-automated-verification-formatting--cli-operator-manual)
15. [Active 5-Sprint Engineering Roadmap (`sprint_1.md`–`sprint_5.md`) & Known Issues](#-15-active-5-sprint-engineering-roadmap--known-issues)

---

## 🎯 1. Philosophy, Scope & Split-Compiler Architecture

### Why Bare-Metal C++23 + CUDA?

Standard AI frameworks introduce four structural bottlenecks on single-GPU consumer hardware:
1. **Runtime & Dispatcher Tax:** Python interpreter overhead, dynamic graph construction, and allocator fragmentation stall tensor launches on small-to-medium sequence workloads.
2. **Opaque Memory Footprints:** High-level frameworks hide host-to-device staging copies, pageable-to-pinned implicit synchronizations, and duplicate optimizer copies inside black-box allocators.
3. **Shannon Entropy Compression Traps:** Feeding raw container bytes from `.pdf`, `.docx`, `.png`, `.mp4`, or `.ogg` into a neural model forces it to burn capacity learning DEFLATE Huffman trees ($H \approx 8.0\text{ bits/byte}$) instead of semantics.
4. **Catastrophic Vocabulary & Checkpoint Drift:** Naive word-level frequency filtering collapses rare code symbols, identifiers, and non-ASCII UTF-8 bytes into `<UNK>`, while unsynchronized checkpoint saves corrupt continual training runs.

Project Axiom eliminates these bottlenecks by owning **every byte** from NVMe file descriptor to GPU tensor register:

```text
  ┌─────────────────────────────────────────────────────────────────────────┐
  │            HOST LAYER — GCC 14+ UCRT64 (g++ -std=c++23 + ICU4C)         │
  │   main.cpp • ai.cpp • training.cpp • interface.cpp • parser.cpp         │
  │   tokenizer.cpp • optimizer.cpp • identifier.cpp • decompress/*         │
  │   compress/* • paged_cache.cpp • cuda_graph.cpp • axiom_c_api.cpp       │
  │   (Zero <cuda_runtime.h>, zero __nv_bfloat16, zero MSVC extensions)     │
  └──────────────────────────────────┬──────────────────────────────────────┘
                                     │  Plain extern "C" CUDA_API ABI
                                     │  Opaque void* device pointers + POD structs
                                     ▼
  ┌─────────────────────────────────────────────────────────────────────────┐
  │          DEVICE DLL — NVCC (CUDA 13.3, sm_89) + MSVC cl.exe (-std=c++20)│
  │   cuda_transfer.dll  (transfer.cuh umbrella)                            │
  │   • CUTLASS v4.8.0 EVT GEMMs       • FP32 Master AdamW & Global L2 Clip │
  │   • Causal SDPA & Paged GQA Decode • RMSNorm / RoPE (θ=1e6) / SwiGLU    │
  │   • Stream-Deferred BFC Allocator  • Top-2 MoE / CUDA Graph Capture     │
  └─────────────────────────────────────────────────────────────────────────┘
```

- **Zero Header Leakage:** `g++ -std=c++23` never includes CUDA headers; `cuda_transfer.dll` isolates NVCC + MSVC symbols cleanly behind plain `extern "C" CUDA_API` exports. Any external host language (`ctypes` Python in [`We_Know/orchestrator.py`](./We_Know/orchestrator.py), Node.js, C#, Rust) can link the compiled `build/axiom_core.dll` ([`axiom_c_api.cpp`](./core/src/axiom_c_api.cpp)) directly.
- **Deterministic Offline Sovereignty:** Everything compiles and runs locally without cloud APIs, internet dependency during training/inference, or Python training runtimes.

> _"An idiot admires complexity; a genius admires simplicity."_ — Terry A. Davis

---

## 🔥 2. October–December 29, 2026 Evolution Log

### Phase 1: Late October – December 2, 2026 (Core Engine, CUTLASS EVT & 600-Test Baseline)
- **CUDA Backend Modularization (`core/src/CUDA/`):** Split monolithic CUDA code into `gpu/` (`upload.cu`, `download.cu`), `kernel/` (`forward_pass.cu`, `backward_pass.cu`, `rmsnorm.cu`, `rope.cu`, `swiglu.cu`, `paged_gqa.cu`, `moe_router.cu`, `cuda_graph_capture.cu`), and `util/` (`caching_allocator.cu`, `memory_allocation.cu`, `telemetry.cu`).
- **CUTLASS v4.8.0 EVT & Frontier Scale-Up:** Integrated fused BF16 Tensor Core GEMM + EVT epilogue (`64×64×32` and `128×128×32` shapes), scaled canonical constants to `(V=151,936, D=2048, S=1024, H=32 [8 KV, 4:1 GQA], FFN=6144, ROPE_THETA=10^6, NORM_EPSILON=1e-6)`, and verified 16-step gradient accumulation + two-pass global L2 clipping (`1.0f`) + learnable `TXF3` RMSNorm `gamma` + stream-event-deferred BFC VRAM reclamation.
- **Hardened Decompressors & Licensing:** Implemented `zlib` PDF/PNG decompression, DOCX ZIP/XML parsing, bit-accurate BMP/WAV codecs, statutory `LicenseRef-Axiom-Proprietary-2.0` clickwrap gates (`AXIOM_ACCEPT_LICENSE=ON`), and automated CI license linting.

### Phase 2: December 3 – December 29, 2026 (ICU4C `AxiomTokenizer`, Chat Controls, 5-Sprint Architecture & Batched Prefill)
- **Full 4-Epoch RTX 4080 Benchmark & Forensic Chat Diagnosis (Dec 10, [`output.md`](./output.md)):**
  - Completed 100% of a 4-epoch run (`36,860/36,860` steps, `36m 33s`, `17,254 tok/s`) down to **Train Loss `2.3453`** (`-76.2%`) and **Val Loss `2.9800`**, hitting a new peak **`62.0 TFLOPs` (`91.6%` MFU, `1.11 ms` EVT sweep)**.
  - Tuned `AXIOM_SAMPLING_TEMPERATURE = 0.7f` (`shared_params.h`) and lowered `Config::repetition_penalty` from `1.35f` to **`1.05f`**, eliminating high-penalty symbol corruption.
  - Pinpointed the root causes of multi-turn chat degradation: unbatched token-by-token prompt prefill causing Turn-3 TTFT to stall at `4,705.1 ms` and decode to drop from `285.9` → `110.2 tok/s`, raw textbook extraction artifacts (`### #include`, `§5.2.5`), and lack of instruction tuning (SFT).
- **Corpus Extractor Consolidation (Dec 11–13):**
  - Retired the parallel C11 `gen_corpus.c` extractor and consolidated onto a heavily expanded, layout-aware [`core/tools/scripts/gen_corpus.py`](./core/tools/scripts/gen_corpus.py) (`+473` lines of frontmatter/boilerplate filtering, `--no-images` caption stripping, `\u2217 -> *` normalization, and reference stripping).
- **Atomic Chat Control Tokens `[4..7]` & `AxiomTokenizer` (Dec 14–21, [`tokenizer.hpp`](./core/include/tokenizer.hpp), [`tokenizer.cpp`](./core/util/tokenizer.cpp)):**
  - Introduced **ICU4C** (`-licuuc -licuin -licudt` in [`core/Makefile`](./core/Makefile)) with chunked NFKC normalization (`normalize_text_nfkc`), canonical 97 printable ASCII `[776..872]` + 159 remaining raw bytes `[873..1031]` + ICU-filtered English corpus words `[1032..<=151,043]`, guaranteeing **`0 <UNK>` lossless UTF-8 roundtrips**.
  - Added 4 dedicated atomic chat control IDs right after `<EOS>`: `IM_START=4`, `IM_END=5`, `ASSISTANCE=6`, `END_OF_TURN=7` (shifting Visual/Video/Acoustic/Text/Expansion contiguously by `+4`).
  - Upgraded vocabulary checksum versioning to **`AXVOCAB3`**, added full `[0..151555]` JSON vocabulary export (`core/JSON/vocab.json`), added `Config::positive_prompt` / `Config::negative_prompt` safety guardrails, and removed `LegacyWeightHeader` (`AXIOM_V1`) from `config.hpp` / `ai.cpp` in favor of strict 64-byte `AXIOM_V2`.
- **5-Sprint Master Roadmap & Desktop UI Bridge Spec (Dec 21–22):**
  - Authored structured, ticketed sprint plans ([`sprint_1.md`](./sprint_1.md)–[`sprint_5.md`](./sprint_5.md)) covering `INF-01..08`, `CUDA-01..07`, `CORP-01..06`, `MDL-01..04`, `TRN-01..08`, `SFT-01..04`, `TST-01..03`, `MCP-01`, and `UI-01`.
  - Authored the Electron/Tauri NDJSON pipe bridge specification ([`ui/ref/axiom_desktop_ui_architecture_bridge_specification.md`](./ui/ref/axiom_desktop_ui_architecture_bridge_specification.md)) and visual reference dashboard ([`ui/ref/axiom_orchestrator_dashboard.html`](./ui/ref/axiom_orchestrator_dashboard.html)).
- **28 Per-File CUDA Documentation Sheets, Formatting Automation & Sprint-1 KV Prefix Caching (Dec 27–29):**
  - Generated exhaustive per-file CUDA reference sheets under [`document/files/CUDA/`](./document/files/CUDA/) (all 28 `.cu`/`.cuh` files documented) plus [`document/ai/learn_vocab_for_dunkeys_like_me.md`](./document/ai/learn_vocab_for_dunkeys_like_me.md) and [`document/training_structure.md`](./document/training_structure.md).
  - Added [`tools/format-all.ps1`](./tools/format-all.ps1) and [`.vscode/tasks.json`](./.vscode/tasks.json) and applied uniform `clang-format` styling across `core/` (commit `129ec652`).
- **Sprint-1 Completion & `v1.0.0` Hardening (Dec 31):**
  - Completed all `INF-01..08` and `CUDA-01` tickets: finalized `transformer_forward_block_chat` batched prompt prefill with offset RoPE + causal prefix attention (verified `0.0` max diff vs sequential decode), added coalesced `M=1` `uint4` BF16 `gemv_bf16_kernel` and Split-K FlashDecoding (`split_cached_attention_kernel` + `reduce_split_attention_kernel`, verified `0.0` max diff at `ctx=141`), removed redundant double-prefill loop, lowered stop-token gate to `step >= 1`, bumped `default_repetition_penalty` to `1.09f`, added `stop_sequences`/`allow_media_tokens`/`repetition_window`, replaced char-based history trimming with token-bounded RoPE ceiling + interactive commands (`rep`, `topk`, `topp`, `max`, `mode raw|chat`, `stats`), switched decode to zero-alloc pinned logits views + flat `recent_stamp` table, added inference-only VRAM allocation (`allocate_optimizer_states = false`) + `AI::release_training_state()`, fixed stream-aware CUDA telemetry, hardened `axiom_c_api.cpp` transactional loading + trailing-byte checkpoint rejection, removed duplicated mirror structs in `test_forward_backward.cu` and synthetic simulator in `test_loss.cu`, and wired all 3 test binaries into `core/Makefile`.

---

## ⚙️ 3. Single-Source Configuration & Model Geometry

Every architectural constant originates in [`core/include/shared_params.h`](./core/include/shared_params.h) and re-exports through [`core/include/config.hpp`](./core/include/config.hpp) (`struct Config` & `namespace config`):

```cpp
// core/include/shared_params.h — Canonical C / C++ / CUDA Macros
#define AXIOM_VOCAB_SIZE               151936U     // 128-aligned frontier capacity (text + multimodal byte codebooks)
#define AXIOM_TOKEN_DIM                2048U       // Hidden state width D
#define AXIOM_CONTEXT_WINDOW           1024U       // Training sequence length S (12 GB VRAM budget)
#define AXIOM_NUM_HEADS                32U         // Query heads (head_dim = 2048 / 32 = 64)
#define AXIOM_NUM_KV_HEADS             8U          // Key/Value heads (4:1 GQA for mmap inference)
#define AXIOM_HEAD_DIM                 64U         // <= MAX_HEAD_DIM (64)
#define AXIOM_FFN_DIM                  6144U       // SwiGLU hidden width (3 * D, 256-aligned)
#define AXIOM_PAGED_TOTAL_BLOCKS       2048U       // 2048 * 16 = 32,768 max paged KV context
#define AXIOM_PAGED_BLOCK_SIZE         16U         // Physical tokens per KV page
#define AXIOM_ROPE_THETA               1000000.0f  // RoPE base frequency (long context)
#define AXIOM_NORM_EPSILON             1e-6f       // RMSNorm stability epsilon
#define AXIOM_RANDOMIZER_SEED          42U         // Transformer weight init seed
#define AXIOM_Weight_LAYERS            24U         // Default stacked GQA mmap layer count
#define AXIOM_SAMPLING_TEMPERATURE     0.7f        // Default generation temperature
#define AXIOM_EMBEDDING_TEMP_FALLBACK  1.0f        // Embedding readout temperature fallback (invariant: 1.0f)
```

Compile-time `static_assert` invariants guard every alignment and contiguity rule across `shared_params.h` and `config.hpp`:
- `VOCAB_SIZE % 128 == 0`, `TOKEN_DIM % NUM_HEADS == 0`, `NUM_HEADS % NUM_KV_HEADS == 0`
- `HEAD_DIM <= MAX_HEAD_DIM (64)`, `HEAD_DIM * NUM_HEADS == TOKEN_DIM`, `FFN_DIM % 256 == 0`
- `FAN_IN_DIM == CONTEXT_WINDOW * TOKEN_DIM (2,097,152)`
- `ram_buffer_size % context_window_size == 0` (`4,194,304 % 1024 == 0`)
- `sizeof(AxiomWeightHeader) == 64` and `sizeof(AxiomModelConfig) <= 64`
- All `namespace vocab` partitions (`[0..3]`, `[4..7]`, `[8..263]`, `[264..519]`, `[520..775]`, `[776..151043]`, `[151044..151555]`) statically verified contiguous with zero gaps.

### Active Training vs. Stacked GQA Inference Profiles

> **Authoritative `v1.0.0` Tested Geometry:** All verified `v1.0.0` training, KV-cached decode, and parity tests execute the **4-layer causal transformer** (`D = 2048`, `FFN = 6144`, `32` MHA heads, `head_dim = 64`, `S = 1024`, `V = 32,768` allocated). The 24-layer `AxiomModelConfig` struct is reserved for future mmap GQA weights, and the 12-layer `D = 1024` GQA rebalance is deferred to Sprint 3 (`sprint_3.md`).

| Parameter | Active Tested `v1.0.0` Profile (`config.hpp`) | Reserved Mmap GQA Profile (`AxiomModelConfig`) | Planned Sprint-3 Target (`sprint_3.md`) |
| :--- | :--- | :--- | :--- |
| **Transformer Depth** | `training_layer_count = 4` causal blocks | `transformer_layer_count = 24` stacked GQA blocks | `12` causal GQA blocks |
| **Hidden / FFN Width** | `D = 2048`, `FFN = 6144` SwiGLU | `D = 2048`, `FFN = 6144` SwiGLU | `D = 1024`, `FFN = 3072` SwiGLU |
| **Attention Geometry** | `32` MHA heads (`head_dim = 64`), RoPE $\theta = 10^6$ | `32 Q` / `8 KV` (4:1 GQA, `head_dim = 64`) | `16 Q` / `4 KV` (4:1 GQA, `head_dim = 64`) |
| **Vocabulary / Embeddings** | `default_vocabulary_size = 32,768` allocated, `16,384` budget, **tied** LM head | `VOCAB_SIZE = 151,936`, tied or untied | Tightly 128-aligned to active vocab |
| **Parameter Count** | `285.2M` (`218.1M` xform + `67.1M` emb @ `V=32,768`) | `~1.47B` (tied) / `~1.78B` (untied) | `~151M` (3× deeper, ~3.0 GB FP32 AdamW) |
| **Optimizer / Regularization** | `lr = 0.0003f`, `beta1 = 0.9`, `beta2 = 0.95`, `wd = 0.01`, `accum = 16`, `clip = 1.0` | Inference-only (`MapViewOfFile` DMA) | `wd = 0.1` on matrices (`0.0` on RMSNorm) |
| **Sampling Defaults** | `temp = 0.7f`, `top_k = 40`, `top_p = 0.9f`, `rep = 1.09f`, `step >= 1` stop, `max_new = 512` | Same `SamplingConfig` | Same + SFT alignment |
| **Context Length** | `1,024` tokens/window (RoPE-clamped multi-turn chat) | Up to `32,768` tokens (`PagedBlockManager`) | `1,024` train / RoPE-clamped multi-turn chat |

---

## 🔄 4. Four-Tier Storage, SPSC Ring & Zero-Copy PCIe DMA Pipeline

Axiom moves corpora from NVMe disk to Tensor Core registers via a decoupled 4-tier pipeline designed to keep host RAM around **~174 MB** while maintaining PCIe saturation:

```mermaid
graph TB
    subgraph T0["Tier 0: Persistent NVMe Disk (core/)"]
        Assets[("asset_sample/<br/>PDF, DOCX, TXT, MD, Code, JPEG, PNG, BMP, WAV, OGG, MP3, MP4, MKV")]
        Ocean[("database/embedded_data.bin<br/>Shuffled uint32_t Training Ocean")]
        Ckpt[("training/weights.axiom (AXIOM_V2 + TXF3)<br/>training/vocab.axiom (AXVK) + JSON/vocab.json")]
    end

    subgraph T1["Tier 1: Host Ingestion, SPSC Prefetch Ring & Seam (~80 MB Max)"]
        ID["Identifier Switchboard + Hardened Decompressors"]
        Tok["AxiomTokenizer (ICU4C NFKC, 256 Base Bytes + Words, 0 UNK, AXVOCAB3)"]
        Split["Stratified 10-Block Val Split + 64K-Block Ocean Shuffle"]
        Pool["Active Pool (4,194,304 uint32_t = 16 MB)<br/>+ Lock-Free ChunkRingBuffer<4> (64 MB)<br/>+ token_seam_carry (1,024 tok continuity)"]
    end

    subgraph T2["Tier 2: Pinned Host Memory Bridge (PCIe DMA)"]
        PinH2D["Ping-Pong Write-Combined Host Buffers [0, 1]<br/>1,024 x uint32_t = 4.00 KB per micro-step"]
        PinD2H["Cached Readback Slot (cudaHostAllocDefault)<br/>5-float Telemetry Block (Loss, ||G||^2, NaNs, Dead, ||y||^2)"]
    end

    subgraph T3["Tier 3: RTX 4080 sm_89 VRAM & Dual Non-Blocking Streams"]
        Gather["Stream 0/1 Gather Kernel -> [1024, 2048] BF16 (4.00 MB)"]
        Stack["4-Layer Transformer Stack (RMSNorm + RoPE + Causal SDPA + SwiGLU)"]
        Readout["Final RMSNorm + Tied BF16 LM Head + Tiled FP32 Cross-Entropy"]
        Back["Accumulated Backward (1/16 scale) + Recency Scatter -> apply_global_adamw"]
        Barrier["cudaEvent compute_done[0/1] Strict Step Ordering"]
    end

    Assets --> ID --> Tok --> Split --> Ocean
    Ocean --> Pool --> PinH2D
    PinH2D -. "Async H2D DMA" .-> Gather --> Stack --> Readout --> Back --> Barrier
    Back <--> Ckpt
    Tok <--> Ckpt
    Readout -. "Async D2H Readback" .-> PinD2H
```

### Key Pipeline Mechanics
- **Single-Handle `std::ifstream` (`optimizer.cpp`):** Opens the token ocean file once, eliminating per-batch OS syscall open/close overhead. When the entire training ocean fits inside `ram_buffer_size` (`4,194,304` tokens = `16.00 MB`), `main.cpp` bypasses background disk I/O in Single-Pool RAM Mode (`0` prefetch thread overhead).
- **Lock-Free SPSC Prefetch Ring (`ChunkRingBuffer<4>`):** For oceans exceeding 16 MB, a background producer thread prefetches up to 4 × 4M-token chunks (`64 MB`) using cache-line-aligned (`alignas(64)`) `write_index`/`read_index` atomics with acquire/release ordering—eliminating disk stalls between pools.
- **Carry-Forward Seam (`token_seam_carry`):** Across consecutive pool boundaries within an epoch, the last `context_window` (`1,024`) tokens carry forward so sliding context windows spanning a 16 MB pool cut are never dropped.
- **Validation Stratification & Block Shuffle (`prepare_training_ocean`):** Samples 10 balanced slices across the staging ocean into `validation_token_ids` (held out in RAM, evaluated cleanly without gradient updates) and globally permutes `65,536`-token blocks (`chunk_tokens`) into `embedded_data.bin` to destroy single-document sequential correlation.
- **4 KB Token-ID PCIe Streaming:** Only compact `uint32_t` token IDs (`1024 × 4 B = 4.00 KB`) cross PCIe per forward window instead of materializing `4.00 MB` BF16 vectors on the CPU; the GPU `launch_gather_embeddings_batched` kernel expands them directly from VRAM `d_table`.

---

## 🧩 5. Multimodal Identification, Decompression & Output Codecs

### Stage 1: Magic-Byte Format Switchboard (`core/util/identifier.cpp`)

`Identifier::detect_magic_bytes()` inspects raw file headers before trusting extensions, neutralizing spoofing and accidental binary ingestion:

| Format | Detected Signatures / Validation Guards | Routed Modality |
| :--- | :--- | :--- |
| **PDF** | `%PDF-` magic scan within header window | `ModalityCategory::DOCUMENT` |
| **DOCX / ZIP / GZ** | `PK\x03\x04` (+ `.docx` extension dispatch) / `0x1F 0x8B` | `DOCUMENT` / `ARCHIVE` |
| **JPEG / PNG / GIF / TIFF** | `FF D8 FF` • `89 50 4E 47 0D 0A 1A 0A` • `GIF87a`/`89a` • `II*\0` / `MM\0*` | `IMAGE` |
| **BMP** | `'BM'` header **plus** zeroed reserved bytes `[6..9]` and valid DIB header size (`12, 40, 52, 56, 64, 108, 124`) so plain text like `"BMW"` is never misclassified | `IMAGE` |
| **RIFF Containers** | `'RIFF'` + subtype `WEBP` / `WAVE` / `AVI ` | `IMAGE` / `AUDIO` / `VIDEO` |
| **OGG / FLAC / MP3** | `OggS` • `fLaC` • `ID3v2` or validated MPEG frame bits (rejecting reserved version/layer/bitrate/sample-rate combinations) | `AUDIO` |
| **MP4 / MKV / WebM** | `'ftyp'` at offset 4 (`MP4`), EBML `1A 45 DF A3` (`MKV`/`WebM`) | `VIDEO` |
| **Plain Text / Code** | Rejects NUL bytes or excessive non-whitespace control characters (never labels binary `.txt`/`.csv` as text) | `DOCUMENT` (or `UNKNOWN_BINARY`) |

### Stage 2: Hardened Container Decompressors & Output Codecs

| Module | Verified Capabilities |
| :--- | :--- |
| **Documents (`decompress_document.cpp`)** | Decompresses PDF FlateDecode streams via `zlib` (`inflateInit2`), respects `/Length` when verified, resolves `/ToUnicode` CMap tables + `<hex>` strings + octal escapes, merges kerned `TJ` glyph arrays into clean words, drops `DCTDecode`/`JBIG2Decode` image streams & high-entropy garbage (`is_valid_token` alphanumeric threshold). Parses DOCX ZIP entries, joins split `<w:t>` runs without inserting mid-word spaces, and decodes XML entities. |
| **Images (`decompress_image.cpp`, `compress_image.cpp`)** | Decodes uncompressed 24-bit BMPs (rejecting oversized pixel claims/RLE traps via `std::memcpy`), parses JPEG `SOF` resolution markers, inflates PNG `IDAT` streams via `zlib` reconstructing Sub/Up/Average/Paeth scanline filters to RGB24, and roundtrips visual tokens (`VISUAL_START_ID..VISUAL_END_ID`) back to valid BMPs with **100% bit-accurate pixel fidelity**. |
| **Audio (`decompress_audio.cpp`, `compress_audio.cpp`)** | Parses RIFF/WAVE containers (honoring even-byte chunk padding, rejecting 0-channel headers), extracts OGG/MP3 metadata/bitstreams (`compressed_bitstream` flagged cleanly for telemetry), and roundtrips acoustic tokens (`ACOUSTIC_START_ID..ACOUSTIC_END_ID`) to standard PCM `.wav` containers bit-accurately. |
| **Video (`decompress_video.cpp`)** | Extracts MP4 width/height from `tkhd` 16.16 fixed-point matrices + `mdat` payloads, and parses MKV EBML headers. *(Known bounds-check hardening tracked in Sprint 2 `CORP-06`.)* |

---

## 🧬 6. `AxiomTokenizer` (ICU4C NFKC), Atomic Chat Controls & Early-Fusion Codebook

Implemented across [`core/include/tokenizer.hpp`](./core/include/tokenizer.hpp), [`core/util/tokenizer.cpp`](./core/util/tokenizer.cpp), [`core/include/parser.hpp`](./core/include/parser.hpp), and [`core/util/parser.cpp`](./core/util/parser.cpp), Axiom’s December 2026 tokenization stack combines **ICU4C NFKC normalization**, **atomic chat control tokens**, **256-byte lossless fallback (`0 <UNK>`)**, and **contiguous multimodal byte codebooks** inside one `VOCAB_SIZE = 151,936` address space:

### 1. Contiguous Multimodal & Chat Control ID Partition (`namespace vocab`)

```text
[   0 ..      3 ]  Special Controls : <PAD>=0, <UNK>=1, <BOS>=2, <EOS>=3
[   4 ..      7 ]  Chat Controls    : <|im_start|>=4, <|im_end|>=5, <|assistance|>=6, <|end_of_turn|>=7
[   8 ..    263 ]  Visual Codebook  : 256 quantized byte values (0x00..0xFF)
[ 264 ..    519 ]  Video Codebook   : 256 disjoint quantized bytes (0x00..0xFF)
[ 520 ..    775 ]  Acoustic Codebook: 256 disjoint quantized bytes (0x00..0xFF)
[ 776 .. 151,043]  Text Space       : 776..872  = 97 canonical printable ASCII characters
                                      873..1031 = 159 remaining raw UTF-8 byte primitives
                                      1032+     = corpus vocabulary / learned tokens (default budget: 16,384)
[151,044..151,555] Expansion        : 512 reserved slots for future modality codebooks
```

Packing chat control IDs `[4..7]` and visual/video/acoustic bytes `[8..775]` directly below `TEXT_START_ID = 776` guarantees `compute_active_vocabulary()` returns a tight Tensor-Core-8-aligned bound without spanning empty upper-range rows.

### 2. `AxiomTokenizer` Architecture & `AXVOCAB3` Checksum

1. **Chunked ICU4C NFKC Normalization (`normalize_text_nfkc`):**
   - Uses `icu::Normalizer2::getNFKCInstance()` in 32 MiB UTF-8-boundary-safe chunks to decompose ligatures (`ﬁ`, `ﬂ`), compatibility forms, and full-width symbols consistently before counting or encoding.
2. **Complete 256-Byte Base Alphabet (`register_base_tokens`):**
   - Deterministically registers all 97 printable ASCII characters (`[776..872]`) followed by the remaining 159 raw byte values (`[873..1031]`). Because every byte `0x00..0xFF` has a permanent ID, **unseen words, code identifiers, LaTeX operators, and multi-byte UTF-8 sequences never emit `<UNK>`**.
3. **Filtered Corpus Word Discovery (`count_corpus_words` / `build_vocabulary`):**
   - Filters canonical English/technical corpus words (max 21 bytes, casing/vowel/repeat hygiene) and populates `[1032..<=TEXT_MAX_ID]` up to `default_token_budget` (`16,384`) while respecting `min_frequency` (`3`) and `preserve_vocabulary` continual-learning freeze.
4. **Atomic Chat-Control & Lossless Stream Encoding (`encode_text` / `encode_text_stream` / `decode_tokens`):**
   - Recognizes `<|im_start|>`, `<|im_end|>`, `<|assistance|>`, and `<|end_of_turn|>` atomically as single IDs `[4..7]`, matches whole vocabulary words, falls back to exact raw bytes when needed, and decodes losslessly by skipping `[0..7]` controls and concatenating exact bytes.
5. **Dual Persistence (`AXVK` Binary + Full JSON Export):**
   - `save_vocabulary()` writes sorted `AXVK` binary vocabularies (`core/training/vocab.axiom`, plus `BPE1` trailer when `byte_pair_enabled == true`), and `save_vocabulary_json()` exports the complete `[0..151555]` map to [`core/JSON/vocab.json`](./core/JSON/vocab.json).
6. **Canonical 64-Bit `AXVOCAB3` Checksum (`compute_vocabulary_checksum`):**
   - Hashes the `"AXVOCAB3"` version tag, `byte_pair_enabled` flag, sorted `(id, token_bytes)` entries, and any `BytePairMerge` tuples using **64-bit FNV-1a** (`offset = 14695981039346656037ULL`, `prime = 1099511628211ULL`), making checkpoint-vocabulary matching completely independent of hash-table bucket order.

---

## ⚡ 7. CUDA Kernels, CUTLASS EVT & Training Mathematics

All 28 `.cu`/`.cuh` files under `core/src/CUDA/` are individually documented in [`document/files/CUDA/`](./document/files/CUDA/).

### 1. Sequence-Parallel Causal Transformer Layer (`transformer_forward_block` / `transformer_backward_block`)

Each layer $l \in \{0 \dots L-1\}$ transforms `[S, D]` (`[1024, 2048]`) BF16 hidden states asynchronously on stream $s$:

1. **Out-of-Place Pre-Attention RMSNorm (`normalize_tokens_out`):** Computes row-wise warp-reduced RMS scale $r = \left(\frac{1}{D}\sum_{i=1}^D x_i^2 + \epsilon\right)^{-1/2}$ ($\epsilon = 10^{-6}$) and scales by learnable FP32-master `attention_scale` ($\gamma_{\text{attn}}$).
2. **Q/K/V Batched Projections:** Three CUTLASS Tensor Core GEMMs (`batched_gemm_multiply`) projecting $[S \times D] \cdot W_{Q,K,V} \to [S \times D]$.
3. **Rotary Position Embeddings (`launch_rope_sequence` in `rope.cu`):** Rotates adjacent half-dim pairs $(v_0, v_1)$ per head with frequencies $\omega_j = \theta^{-2j / d_h}$ ($\theta = 10^6$, $d_h = 64$) across positions $0 \dots S-1$ (and supports arbitrary `base_position` offsets for KV-cached prefill).
4. **Fused Causal Attention (`fused_causal_attention` & `fused_causal_backward`):** Enforces strict causality ($t \ge \tau$ cannot influence $t < \tau$). Uses WMMA on `sm_80+` for aligned `head_dim == 64` (with warp FlashAttention fallback). Output projects via $W_O$ and adds directly into the residual stream (`tensor_add_inplace_kernel`, 0 copies).
5. **Pre-FFN RMSNorm + SwiGLU FFN (`swiglu.cu`):**
   - Computes $G = \hat{X} W_{\text{gate}}$, $U = \hat{X} W_{\text{up}}$ ($F = 6144$).
   - **Forward:** $\text{SwiGLU}(G, U) = \text{Swish}(G) \cdot U = (G \cdot \sigma(G)) \cdot U$.
   - **Analytical Backward:** Verified directly against FP64 references in `test_loss.cu` ($< 3.1 \times 10^{-7}$ error):
     $$\frac{\partial \mathcal{L}}{\partial U} = \delta \cdot (G \cdot \sigma(G)), \qquad \frac{\partial \mathcal{L}}{\partial G} = \delta \cdot U \cdot \left[\sigma(G) + G \cdot \sigma(G)\big(1 - \sigma(G)\big)\right]$$
   - Projects down via $W_{\text{down}}$ and adds into the residual stream.

### 2. Tied Readout, Masked Cross-Entropy & CUTLASS EVT Epilogue

- **Tied LM Head GEMM:** Computes `Y[S × V]` logits using CUTLASS v4.8.0 (`ThreadblockShape<64,64,32>`, `WarpShape<32,32,32>`, `InstructionShape<16,8,16>` BF16 `mma.sync`, plus `LargeThreadblockShape<128,128,32>`) with an in-register EVT epilogue (`VisitorAccFetch + VisitorRowBroadcast`) for fused bias addition without VRAM roundtrips.
- **FP32 Tiled Cross-Entropy (`compute_ce_tile_kernel`):**
  - Online log-sum-exp softmax reduction starts at `v = 1` whenever `vocab_size > 1`, completely excluding `<PAD>` (`0`) from both the partition function denominator and argmax prediction.
  - Ignores target tokens equal to `vocab::PAD` (`0`) or `vocab::UNK` (`1`), normalizing loss and logit gradient $\frac{\partial \mathcal{L}}{\partial z_v} = \frac{p_v - \mathbb{1}[v = y]}{N_{\text{valid}} \cdot T}$ strictly by valid non-ignored targets in FP32 before scattering back into embeddings.
- **Embedding Recency Scatter Parity:** `backward_scatter_embeddings_kernel` applies the matching forward lag factor $\text{lag}^{-3/4} = (\text{num\_tokens} - t)^{-3/4}$ via `atomicAdd` into FP32 `d_grad_table` / `d_table_master`.

### 3. Gradient Accumulation & Global L2-Clipped AdamW (`apply_global_adamw`)

1. Across `gradient_accumulation_steps = 16` consecutive 1,024-token windows (**16,384 tokens per optimizer update**), backward kernels scale gradients by $1/16$ and accumulate into per-tensor FP32 gradient buffers (`query_gradient`, `key_gradient`, ..., `d_grad_table`, `final_scale_gradient`).
2. **Pass 1 (Global Squared L2 Reduction):** `accumulate_norm_squared` sums $\|\nabla \theta\|_2^2$ across active embeddings, readout RMSNorm, and every transformer matrix/norm parameter, recording total pre-clip norm into `d_loss[telemetry_gradient_square]`.
3. **Pass 2 (Clip & FP32 Master Update + BF16 Sync):** `fused_matrix_adamw_kernel` rescales all gradients uniformly if $\|\mathbf{g}\|_2 > \text{max\_gradient\_norm} = 1.0$, updates FP32 master weights ($m_t, v_t$ with $\beta_1 = 0.9$, $\beta_2 = 0.95$, $\epsilon = 10^{-8}$, weight decay $0.01$ on projection matrices and $0.0$ on RMSNorm scales), and rounds back to BF16 tensor-core copies.

---

## 🗣️ 8. Autoregressive Inference, KV Prefix Caching, Paged GQA & Sampling

### Dual Inference Paths (`AI`)

1. **Trained Checkpoint Decoding (`step_trained_logits` & `step_chat_logits`):**
   - **Single-Token Decode (`forward_trained_step`, `INF-02`):** Evaluates one token at `token_pos` against per-layer `kv_key_caches` / `kv_value_caches` (`D = 2048`), dispatching a column-coalesced 128-bit `uint4` BF16 GEMV (`gemv_bf16_kernel`) for all `M = 1` projections and Split-K FlashDecoding (`split_cached_attention_kernel` + `reduce_split_attention_kernel`) for `head_dim == 64` at `context_length >= 128`, scaling up to `maximum_sequence_tokens = 32,768`.
   - **KV Prefix Caching & Batched Prompt Prefill (`INF-01` — Complete & Parity-Verified):**
     - `AI::cached_prefix_tokens` and `AI::clear_attention_cache()` track cached conversation history across turns (`interface.cpp` computes `prefix_match` clamped to `history.size() - 1` so the final prompt token always emits fresh logits).
     - `AI::step_chat_logits()` (`ai.cpp`) uploads the uncached prompt token slice to GPU VRAM and dispatches `transformer_forward_block_chat()` (`forward_pass.cu`), running batched Tensor Core GEMMs (`M = token_count`), offset RoPE (`launch_rope_offset`), `prefill_attention_kernel`, and last-row LM-head logits with **0.0 max diff** vs. sequential single-token decode.
   - **Inference-Only VRAM Footprint (`INF-07`):** Chat, Benchmark, and `axiom_core.dll` pass `allocate_optimizer_states = false` (`inference_only = true`), skipping FP32 master/AdamW/gradient allocations (`~7×` VRAM reduction; `11,063 MB` free VRAM in Benchmark) while `AI::release_training_state()` reclaims training VRAM after bulk training.
2. **4:1 GQA Memory-Mapped Engine (`load_axiom_model_mmap` + `forward_transformer_step`):**
   - Streams `24`-layer GQA (`32 Q / 8 KV`, `D = 2048`, `FFN = 6144`, `V = 151,936`) models via read-only Win32 `CreateFileMappingA` / `MapViewOfFile` directly into VRAM.
   - Uses [`append_paged_kv_kernel`](./core/src/CUDA/kernel/paged_gqa.cu) and [`paged_gqa_decode_kernel`](./core/src/CUDA/kernel/paged_gqa.cu): 4 warps per block split time steps across KV pages (`KV_PAGE_BLOCK_SIZE = 16`), load the query into shared memory, accumulate online-softmax dot products across warps with `__shfl_xor_sync`, and normalize across the 4:1 GQA head group mapping (`kv_head = q_head / (num_q_heads / num_kv_heads)`).

### PagedAttention COW & Stochastic Sampler

- **`PagedBlockManager` (`core/include/paged_cache.hpp`):** Allocates fixed 16-token physical VRAM blocks in $O(1)$, tracks per-block reference counts, forks parent contexts without copying (`retain_physical_block`), and performs intra-block Copy-On-Write duplication only when a forked child sequence diverges inside a shared block.
- **Sampling Engine (`core/src/interface.cpp`, `INF-04..06`):**
  - Builds an `allowed_token` mask strictly from mapped text tokens (skipping media bytes `[8..775]` unless `allow_media_tokens == true`), blocking `<PAD>`, `<UNK>`, `<BOS>`, and unmapped ID holes, while allowing stop tokens (`<EOS>`, `<|im_end|>`, `<|end_of_turn|>`) from **`step >= 1`** so 1-token answers stop cleanly.
  - Zero-allocation decode loop: hoists `std::mt19937_64` PRNG, reusable `candidates` vector, flat `recent_stamp` repetition table (`repetition_window = 128`, `default_repetition_penalty = 1.09f`), and zero-copy `const float*` views directly over persistent pinned `trained_host_logits_`.
  - Applies $1/T$ (`default_temperature = 0.7f`), Top-K (`40`), **re-normalizes Top-K probabilities before Top-P nucleus cutoff (`0.9f`)**, enforces `stop_sequences`, and streams UTF-8-safe decoded chunks via `token_callback`.

---

## 🛡️ 9. Memory Management: Stream-Safe BFC Allocator, Pinned Readback & Autograd Tensor

- **Null $\rightarrow$ Free $\rightarrow$ Neutralize Discipline:** Every host/device teardown follows strict null-checking, freeing, and `= nullptr` neutralization (`free_gpu`, `free_legacy_gpu_weights`, `free_gpu_embeddings`, `release_trained_cache`).
- **Stream-Event-Deferred BFC Arena (`caching_allocator.cu`):**
  - Starts with a 64 MB 256-byte-aligned VRAM arena (16 MB constrained fallback) supporting Best-Fit-with-Coalescing splitting and fallback `cudaMallocAsync`/`cudaMalloc` tracking (`fallback_blocks`).
  - `deallocate(ptr, stream)` records a `cudaEvent_t` (`event_pending = true`) rather than returning async scratch buffers prematurely—coalescing blocks only once `cudaEventQuery(release_event) == cudaSuccess`.
- **Uncached vs. Cached Pinned Memory (`memory_allocation.cu`):**
  - **H2D Streaming (`pinned_alloc`):** Uses `cudaHostAllocWriteCombined` to bypass CPU L1/L2/L3 caches straight into PCIe writes.
  - **D2H Telemetry (`pinned_alloc_readback`):** Uses cacheable `cudaHostAllocDefault` for `h_pinned_loss` (`telemetry_slot_count = 5`) and validation loss readbacks so CPU polling suffers zero uncached PCIe read stalls.
- **Sparse MoE, CUDA Graphs & ATen `Tensor` Subsystems:**
  - **8-Expert Top-2 MoE (`moe_router.cu`):** Softmax top-2 routing per token (`expert_first/second`, renormalized gates, atomic load-balance histogram) with 1024-wide shared-memory-tiled SwiGLU forward and backward kernels (`moe_top2_dispatch_kernel`, `moe_top2_backward_kernel`).
  - **CUDA Graph Capture (`cuda_graph_capture.cu`):** Captures the full computation graph and advances optimizer `step_count` and dynamic `learning_rate` via GPU-resident pointers (`active_step_counter`, `active_learning_rate`) rather than baking stale host constants.
  - **C++23 Strided `Tensor` & Autograd (`tensor.hpp`):** Reference-counted `TensorImplementation` with deleted copy constructors, `storage_owner` lifetime retention on views/transposes, stride-aware ops, and device/dtype validation. *(MoE, CUDA Graphs, `PagedBlockManager`, and `Tensor` are verified in unit tests and modularized for production wiring; bulk training currently runs dense 4-layer Causal SwiGLU + tied LM head.)*

---

## 💾 10. Binary Checkpoint & Serialization Formats

### 1. `weights.axiom` — `AxiomWeightHeader` (64B `AXIOM_V2`) + `TXF3` Transformer Payload

Every saved checkpoint passes NaN/Inf validation across weights, biases, embeddings, RMSNorm `gamma` scales, and attention/FFN matrices, writes to `<path>.tmp`, and atomically swaps onto the target path:

```text
Offset   Size  Field                    Description
0x00     8     magic[8]                 "AXIOM_V2" (64 bytes, strict check in AI::load_weights)
0x08     8     input_elements_x_total   Expected S * D (default 1024 * 2048)
0x10     8     target_elements_y_total  Expected D (default 2048)
0x18     8     weight_count             Flat perceptron float count (0 when transformer-only)
0x20     8     bias_count               Flat perceptron bias float count (0 when transformer-only)
0x28     8     vocab_size               Allocated embedding rows (e.g., 32,768)
0x30     8     embedding_dim            Embedding vector width D (2048)
0x38     8     vocabulary_checksum      Canonical 64-bit FNV-1a AXVOCAB3 hash of vocab.axiom
--------------------------------------------------------------------------------------------
Payload:
  [weight_count * 4B float]             Legacy flat weights (if any)
  [bias_count   * 4B float]             Legacy flat biases (if any)
  [vocab_size * embedding_dim * 4B]     FP32 master embedding table
  [uint64 magic = 0x54584633 ("TXF3")]  Transformer block marker (supports legacy TXFM / TXF2)
  [uint64 layers, dim, ffn]             Layer topology (e.g., 4, 2048, 6144)
  [dim * 4B float]                      Readout final RMSNorm gamma (TXF3+)
  Per layer l = 0 .. layers-1:
    Q, K, V, O  (each dim*dim*4B float)
    Gate, Up, Down (each dim*ffn*4B float)
    attention_scale[dim], feedforward_scale[dim] (FP32 RMSNorm gammas)
```

- **Hard Checksum Rejection:** `AI::load_weights(path, expected_checksum)` and `AI::verify_weight_checksum()` enforce `"AXIOM_V2"` magic and abort immediately with hex diagnostics if `file_checksum != expected_checksum` (`expected != 0`), leaving all live host buffers and GPU VRAM untouched.

### 2. `vocab.axiom` (`AXVK` + Optional `BPE1`) & `core/JSON/vocab.json`

```text
[4B magic = "AXVK"]
[8B uint64 vocab_size]
Repeated vocab_size times:
  [4B uint32 len] [len bytes UTF-8 / raw byte token] [4B uint32 id]
Optional BPE Trailer (appended when byte_pair_enabled == true):
  [4B magic = "BPE1"]
  [8B uint64 merge_count]
  Repeated merge_count times:
    [4B uint32 left_token] [4B uint32 right_token] [4B uint32 merged_token]
```

Additionally, `AxiomTokenizer::save_vocabulary_json()` exports the complete `[0..151555]` slot map to [`core/JSON/vocab.json`](./core/JSON/vocab.json) for human inspection and external tooling.

### 3. `axiom.axiom` — `AxiomModelConfig` (`"XIOM"` v2 Mmap Arena)

64-byte header (`magic = 0x4D4F4958U`, `version = 2U`, `num_layers`, `hidden_dim`, `num_q_heads`, `num_kv_heads`, `head_dim`, `feedforward_network_dimension`, `vocab_size`, `max_seq_len`, `rms_norm_eps`, `rope_theta`) followed by packed BF16 `embed_tokens` + `L` layers (`input_layernorm`, Q/K/V/O weights & biases, `post_attn_layernorm`, Gate/Up/Down weights) + `final_norm_weight` + optional untied `lm_head_weight`.

---

## 🔌 11. Universal C ABI, Corpus Extractors, Desktop UI Bridge & Project Spector MCP Stack

### 1. Native C-ABI Shared Library (`build/axiom_core.dll` — [`axiom_c_api.cpp`](./core/src/axiom_c_api.cpp))

Thread-safe multi-session `extern "C"` interface usable from Python (`ctypes`), C, Rust, or C#:

| Exported Symbol | Purpose |
| :--- | :--- |
| `axiom_required_size` / `axiom_extract_document` | Hardened PDF/DOCX/Audio extraction with UTF-8 boundary clamping (`clamp_utf8_boundary`). |
| `axiom_create_engine` / `axiom_destroy_engine` | Opaque per-session handle (`EngineSession`) protected by per-session `std::mutex`. |
| `axiom_load_engine(handle, model_path, vocab_path)` | Detects trained checkpoints (`AXIOM_V1`/`AXIOM_V2`) vs. `"XIOM"` v2 GQA mmap files and enforces 64-bit vocab checksum verification. |
| `axiom_generate_engine(handle, prompt, out, max_len, tokens, temp)` | Thread-safe generation with space-preservation and UTF-8 safe truncation. |
| `axiom_load_model` / `axiom_generate_text` / `axiom_free_model` | Convenience single-default-session wrappers (`default_session`). |

### 2. Unified Layout-Aware Corpus Extractor (`core/tools/scripts/gen_corpus.py`)

- **[`gen_corpus.py`](./core/tools/scripts/gen_corpus.py):** Consolidated Python/PyMuPDF layout-aware extractor (superseding the removed `gen_corpus.c`) converting PDF/DOCX/TXT/MD/images into normalized `.md` prose/math/tables/code + optional `.png` figures (`--no-images`, `--min-quality`, frontmatter/boilerplate/reference stripping, `\u2217 -> *` normalization) ready for `asset_sample/` training ingestion.

### 3. Native Desktop UI Bridge & Reference Dashboard (`ui/`)

- **Bridge Architecture ([`ui/ref/axiom_desktop_ui_architecture_bridge_specification.md`](./ui/ref/axiom_desktop_ui_architecture_bridge_specification.md)):** Specifies a zero-server desktop shell (Electron or Tauri v2) spawning `core/app.exe --json-logs` over OS `stdin`/`stdout` NDJSON pipes via a 4-method `AxiomBridge` (`start`, `sendLine`, `stop`, `onEvent`) so GPU training/inference stays process-isolated.
- **Orchestrator Reference Dashboard ([`ui/ref/axiom_orchestrator_dashboard.html`](./ui/ref/axiom_orchestrator_dashboard.html)):** Glassmorphic dark-mode UI prototype mapping `HeaderBar`, `Sidebar`, `BulkView`, `ChatView`, `BenchmarkView`, and `TestsView`.
- **Workspace Scaffolds:** [`ui/frontend/`](./ui/frontend/) (React 19 + Vite 8 scaffold; packaging/CSS fixes tracked in Sprint 5 `UI-01`) and [`ui/backend/`](./ui/backend/) (placeholder files).

### 4. Project Spector & 3-Tier MCP Stack (`We_Know/`, `core/tools/mcp/`)

> Architecture Specs: [`We_Know/plan/Spector.md`](./We_Know/plan/Spector.md) • [`We_Know/plan/osint.md`](./We_Know/plan/osint.md) • [`Cherry Studio Guide`](./core/tools/mcp/README_Cherry_Studio_Setup.md)

| Component | Path | Technical Capabilities |
| :--- | :--- | :--- |
| **OSINT Orchestrator** | [`We_Know/orchestrator.py`](./We_Know/orchestrator.py) | Connects to `build/axiom_core.dll` via `ctypes` for native C++ PDF/DOCX/WAV extraction + VRAM eviction management (`VRAMController`) for local Analyst/Vision LLMs. |
| **Tier 1: Specter MCP** | [`Specter_MCP.py`](./core/tools/mcp/Specter_MCP.py) | Stateless 5-tool (`research`) / 17-tool (`full`) OSINT & sensory server (`web_search`, `fetch_page`, `run_full_cycle`, `case_status`, `scan_geo_events`) integrating DuckDuckGo, NASA FIRMS thermal anomalies, USGS geo-events, NATO Admiralty grading, RFC 9309 `robots.txt` compliance, and ICD-203 SHA-256 dossiers. |
| **Tier 2: Browser Sandbox MCP** | [`Browser_Sandbox_MCP.py`](./core/tools/mcp/Browser_Sandbox_MCP.py) | 7 Playwright Chromium/Edge SPA tools (`sandbox_open_url` .. `sandbox_close_session`) with clean cookie isolation. |
| **Tier 3: Browser Live CDP MCP** | [`Browser_Live_MCP.py`](./core/tools/mcp/Browser_Live_MCP.py) | 9 loopback CDP (`127.0.0.1:9222`) tools (`live_list_tabs` .. `live_disconnect_session`) controlling a docked browser window without touching OS cursor or focus. |

---

## 📊 12. Verified RTX 4080 Training Convergence, Hardware HUD & Diagnostic Audit

All figures below come directly from the verified December 10, 2026 run captured in [`output.md`](./output.md) on an **NVIDIA GeForce RTX 4080 Laptop GPU** (`12,281.50 MB` GDDR6, `sm_89`, `192-bit / 432.0 GB/s`, `67.7 peak dense BF16 TFLOPs`):

### 1. Full 4-Epoch Training Progression (25 Files, 10.48M Tokens, 16,384 Vocab, `0 <UNK>`)

- **Ocean Split:** `9,435,951` train tokens (`144` globally shuffled `65,536`-tok blocks, `36.0 MB`) + `1,048,439` stratified held-out validation tokens (`10` blocks).
- **Footprint:** `173.93 MB` process host RAM, `80.00 MB` streaming pool/ring max, `7,253.00 MB` free GPU VRAM during training.

| Checkpoint | Step | Train Loss | Rolling Loss | Val Loss | `\|G\|` | Dead % | Throughput | Elapsed |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Epoch 1 | 9,215 / 36,860 | 3.6804 | 7.7224 | 3.9016 | 0.75 | 0.0% | 16,756 tok/s | 9m 24s |
| Epoch 2 | 18,430 / 36,860 | 3.0327 | 6.0098 | 3.2878 | 0.78 | 0.1% | 17,088 tok/s | 18m 27s |
| Epoch 3 | 27,645 / 36,860 | 2.6270 | 4.7699 | 3.0392 | 0.66 | 0.1% | 17,200 tok/s | 27m 30s |
| **Epoch 4 (100%)** | **36,860 / 36,860** | **2.3453** | **3.8846 (-76.2%)** | **2.9800** | **0.70** | **0.1%** | **17,254 tok/s** | **36m 33s** |

### 2. Three-Stage Hardware Benchmark HUD (`app.exe --benchmark`, `v1.0.0` Verified on RTX 4080 Laptop GPU)

- **Tested Geometry & State:** `4L × D=2048, FFN=6144, H=32 MHA, V=32,768` (inference-only VRAM allocation, `11,063 MB Free / 12,281 MB Total`, `HEAD` `b3b7370a+`).

```text
[STAGE 1/3] 100 Hardware-Timed KV-Cached Decode Steps (4-Layer + Readout + Tied LM Head, D=2048, FFN=6144, V=32768)
  • PREFILL LATENCY (TTFT) :   2.2 ms
  • DECODE THROUGHPUT      : 450.8 tok/s (2.22 ms/tok)   [4.1x faster than pre-Sprint-1 110.2 tok/s]
  • MEMORY BUS SATURATION  : 257.1 GB/s  (59.5% of peak)

[STAGE 2/3] Dynamic VRAM Allocation & Vectorized GDDR6 Bandwidth Stress (2.00 GB OS Headroom)
  • 6.00 GB allocated (4.74 GB OS headroom) | 331.1 GB/s GDDR6 streaming (76.6% of physical bus) | 100% pass

[STAGE 3/3] CUTLASS EVT Tensor Core Saturation Sweep (M=2048, N=4096, K=4096, 68.7 GFLOPs/sweep, 1,000 sweeps)
┌────────────────────────────────────────────────────────────────────────┐
│  1. SUSTAINED COMPUTE POWER :    64.0 TFLOPs (BF16 Dense Tensor Cores) │
│  2. COMPUTE EFFICIENCY (MFU):    94.6% MFU   (Peak Saturation)         │
│  3. MEMORY BUS SATURATION   :   331.1 GB/s   ( 76.6% of Peak)          │
│  4. FUSED EVT SWEEP TIME    :    1.07 ms     (100.0% Boost Stability)  │
└────────────────────────────────────────────────────────────────────────┘
```

### 3. Multi-Turn Chat Diagnostic Findings (What Drove Sprints 1–4)

Testing the pure base completion checkpoint (`Temp: 0.70`, `rep: 1.05f`, `512` tokens) across 3 consecutive turns exposed the exact bottlenecks currently being fixed:
- **Turn 1 (`what is a pointer in C/C++?`):** TTFT `111.0 ms` | `285.9 tok/s`
- **Turn 2 (`Give me a code which prints hello worl`):** TTFT `1,875.1 ms` | `157.6 tok/s`
- **Turn 3 (`2+2=`):** TTFT **`4,705.1 ms`** | **`110.2 tok/s`**

**Root Causes Identified & Ticketed:**
1. **Unbatched Token-by-Token Prefill (`INF-01`):** Re-evaluating full multi-turn history with `M=1` CUTLASS tiles read ~469 GB of weights on Turn 3 → being replaced by KV prefix caching + `transformer_forward_block_chat`.
2. **Single-Warp Decode Attention (`INF-02`):** `cached_attention_step<<<num_heads, 32>>>` (<3% SM occupancy) drops decode speed at `ctx=1024` → targeted for Split-K FlashDecoding + `M=1` BF16 GEMV.
3. **Base Model vs. Instruction Tuning (`SFT-02..04`) & Shallow `4L × D=2048` Geometry (`MDL-01..03`):** Raw textbook pretraining (`25` files) predicts chapter prose rather than direct Q&A answers → targeted for corpus purification (`50M–150M+` tokens), `12L × D=1024` 4:1 GQA rebalance, and masked-loss `--sft` instruction tuning.

---

## 📂 13. Complete Repository & Directory Map

```text
PROJECT-AXIOM/
├── .github/workflows/license_linter.yml   # Automated CI statutory license header audit
├── .githooks/pre-commit                   # Local pre-commit hook
├── .vscode/tasks.json                     # VS Code clang-format Verify & Format-All tasks
├── .clang-format & .todo                  # Formatting rules & engineering audit registry
├── CMakeLists.txt & Makefile              # Root build wrappers with SHA-256 + AXIOM_ACCEPT_LICENSE=ON gate
├── LICENSE, robots.txt & tdmrep.json      # Proprietary source-available license & W3C TDM opt-out
├── CONTRIBUTING.md & THIRD_PARTY_NOTICES.md
├── output.md                              # Verified Dec 10 RTX 4080 training, benchmark & chat assessment
├── README.md                              # This comprehensive technical reference (29 Dec 2026)
├── sprint_1.md .. sprint_5.md             # 5-Sprint execution roadmap (INF, CORP, MDL, TRN, CUDA, SFT, TST, MCP, UI)
├── tools/format-all.ps1                   # Cross-repo clang-format runner & CI dry-run checker
├── build/axiom_core.dll                   # Synced C-ABI DLL for Python / external bindings
├── core/
│   ├── Makefile                           # NVCC (sm_89) + MSVC cl.exe + GCC UCRT64 C++23 + ICU4C (-MMD -MP)
│   ├── JSON/vocab.json                    # Full [0..151555] exported vocabulary JSON
│   ├── include/
│   │   ├── shared_params.h                # Unified C/C++/CUDA hyperparameters (V=151936, D=2048, S=1024, T=0.7)
│   │   ├── config.hpp                     # AXIOM_V2 header (64B), AxiomModelConfig, safety prompts, vocab [0..151555]
│   │   ├── tokenizer.hpp                  # AxiomTokenizer (ICU4C NFKC, 97 ASCII + 159 bytes + words, AXVK/JSON)
│   │   ├── ai.hpp                         # AI orchestrator (training, KV-cache decode, step_chat_transformer, GQA, MoE, Graphs)
│   │   ├── parser.hpp                     # Input state, AXVOCAB3 64-bit FNV-1a checksum & Parser streaming API
│   │   ├── optimizer.hpp                  # 4M RAM Pool + Lock-Free SPSC ChunkRingBuffer<4> + Pinned Portion
│   │   ├── paged_cache.hpp                # PagedBlockManager COW reference counting & free-page pool
│   │   ├── tensor.hpp                     # Strided BF16/FP32 TensorImplementation + AutogradTape
│   │   ├── telemetry.hpp                  # cudaEvent_t timer + compact/saturation HUD box renderer
│   │   ├── transfer.hpp                   # Host upload/download wrapper interface
│   │   ├── Identifier.hpp                 # Magic-byte & extension format switchboard
│   │   ├── compressor/                    # compress_image.hpp (24-bit BMP), compress_audio.hpp (RIFF WAV)
│   │   └── decompressor/                  # decompress_{document,image,audio,video}.hpp
│   ├── src/
│   │   ├── main.cpp                       # CLI parser, Interactive Menu, Training/Chat/Benchmark/Test entrypoints
│   │   ├── ai.cpp                         # AXIOM_V2 load/verify, step_trained_transformer, step_chat_transformer, mmap GQA
│   │   ├── training.cpp                   # 16-step accum train loop, TXF3/AXIOM_V2 atomic save, flush_accumulated_gradients
│   │   ├── interface.cpp                  # AI::generate (KV prefix cache + batched prefill wiring, Top-K/Top-P/RepPenalty)
│   │   ├── axiom_c_api.cpp                # Opaque EngineSession C ABI + UTF-8 boundary-clamped extractors
│   │   ├── cuda_graph.cpp, paged_cache.cpp, transfer.cpp
│   │   └── CUDA/
│   │       ├── transfer.cuh               # Umbrella DLL export header
│   │       ├── gpu/                       # upload.cu, download.cu (pinned & device transfers)
│   │       ├── kernel/
│   │       │   ├── forward_pass.cu        # Gather, RMSNorm, CUTLASS EVT GEMMs, Causal SDPA, forward_trained_step, transformer_forward_block_chat (WIP)
│   │       │   ├── backward_pass.cu       # Tiled FP32 CE (mask PAD/UNK), Causal SDPA backprop, recency scatter, apply_global_adamw
│   │       │   ├── rmsnorm.cu             # Warp-reduced BF16 RMSNorm & residual add
│   │       │   ├── rope.cu                # RoPE rotation (θ=1e6, base_position support) & backward rotation
│   │       │   ├── swiglu.cu              # Forward SwiGLU & analytical Jacobian backward
│   │       │   ├── paged_gqa.cu           # append_paged_kv_kernel & 4:1 GQA online-softmax decode
│   │       │   ├── moe_router.cu          # Top-2 softmax router + 1024-tiled shared-memory SwiGLU FFN + backward
│   │       │   └── cuda_graph_capture.cu  # Stream capture with GPU-resident step/LR scalars
│   │       └── util/
│   │           ├── caching_allocator.cu   # Stream-event-deferred 256B-aligned BFC VRAM arena
│   │           ├── memory_allocation.cu   # Pinned write-combined + cached readback allocs, deterministic hash init
│   │           ├── telemetry.cu           # Dynamic sm_89 prop query & CUDA event helpers
│   │           ├── gpu_types.cuh          # GpuPortion, GpuEmbeddings, GpuWeights, GpuActivations, TelemetrySlot
│   │           ├── cuda_utils.cuh & gpu_kernel.cuh
│   ├── util/                              # tokenizer.cpp, parser.cpp, optimizer.cpp, identifier.cpp, compressor/*, decompressor/*
│   ├── test/
│   │   ├── test_*.cpp & test_header.hpp   # 11 host/GPU integration suites (600 checks) + run_test.ps1
│   │   ├── test_sandbox_assets/           # Isolated fixtures (Photo.jpeg, Voice.ogg, 12.4 KB Video.mp4, etc.)
│   │   └── CUDA/
│   │       ├── test_loss.cu               # Differential telemetry, SwiGLU Jacobian, FP64 CE parity (4 suites)
│   │       └── isolation/test_forward_backward.cu # Standalone CUDA transformer step convergence check
│   ├── tools/
│   │   ├── mcp/                           # Specter_MCP.py, Browser_Sandbox_MCP.py, Browser_Live_MCP.py, Cherry Studio config
│   │   └── scripts/                       # gen_corpus.py unified layout-aware PDF/DOCX/vision extractor
│   ├── asset_sample/, database/, models/, training/
│   └── third_party/                       # cutlass (v4.8.0), osint tools (OpenOSINT, etc.)
├── document/
│   ├── 00_INDEX.md .. 12_PUBLIC_LAUNCH_AND_ANNOUNCEMENT_KIT.md
│   ├── AI_CONTEXT.md, efficient_model_training.md, training_structure.md
│   ├── ai/learn_vocab_for_dunkeys_like_me.md
│   ├── files/CUDA/*.md                    # 28 per-file CUDA kernel & utility reference sheets
│   ├── plan/Spector/ & ref/               # Architecture plans & visual diagrams
├── ui/
│   ├── backend/                           # Placeholder Node.js backend files
│   ├── frontend/                          # React 19 + Vite 8 frontend scaffold
│   └── ref/                               # Desktop UI bridge spec & axiom_orchestrator_dashboard.html
└── We_Know/                               # orchestrator.py, requirements.txt, Specter/OSINT architecture blueprints
```

---

## 🛠️ 14. Build, Automated Verification, Formatting & CLI Operator Manual

### Prerequisites

- **OS:** Windows 10 / 11 (64-bit)
- **GPU:** NVIDIA GPU Compute Capability $\ge 8.0$ (Ada Lovelace `sm_89`, RTX 40-series recommended; override `CUDA_ARCH` in `core/Makefile` for other SM targets)
- **CUDA Toolkit:** `v13.3` (default `CUDA_DIR` in [`core/Makefile`](./core/Makefile))
- **Host Toolchains:**
  - MSVC Build Tools 2022 (`cl.exe` v14.44, default `MSVC_BIN` in `core/Makefile`)
  - MSYS2 UCRT64 GCC 14+ (`g++ -std=c++23`), `mingw32-make`, `zlib` (`-lz`), **ICU4C** (`-licuuc -licuin -licudt`), Winsock2 (`-lws2_32`), PSAPI (`-lpsapi`), `clang-format`

### 1. Compilation (Requires Explicit License Acceptance)

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin;" + $env:PATH
mingw32-make -C core AXIOM_ACCEPT_LICENSE=ON all
```

Individual targets: `app.exe` • `test.exe` • `dll` • `test_loss` • `test_forward_backward` • `clean`.  
*(Both root `Makefile` and `CMakeLists.txt` enforce `AXIOM_ACCEPT_LICENSE=ON`, and `CMakeLists.txt` verifies the exact SHA-256 hash of `./LICENSE`.)*

### 2. Code Formatting (`tools/format-all.ps1`)

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/format-all.ps1 -Check   # Verify only
powershell -NoProfile -ExecutionPolicy Bypass -File tools/format-all.ps1          # Format in-place
```

### 3. Automated Test Verification (`608 / 608` + `5 / 5` CUDA + Isolation Convergence)

```powershell
mingw32-make -C core AXIOM_ACCEPT_LICENSE=ON test
```

`core/Makefile` is the single authoritative build and test entrypoint (root `CMakeLists.txt` serves strictly as the SHA-256 clickwrap license verification gate). `make test` executes all three verification binaries:

| Binary / Suite | Verified Invariants | `v1.0.0` Passed |
| :--- | :--- | :---: |
| **`test_path`** | Canonical `core/`, `asset_sample/`, `models/`, `training/` resolution | **5 / 5** |
| **`test_ifstream`** | Binary asset open & non-zero size checks | **6 / 6** |
| **`test_embeddings`** | Deterministic BF16 embedding tables & codebook slot isolation | **18 / 18** |
| **`test_tokenization`** | `AxiomTokenizer` (`0 <UNK>`, lossless UTF-8), `AXVK` persistence, continual freeze, ocean shuffle | **70 / 70** |
| **`test_optimizer`** | 4M-token pool, SPSC prefetch ring, Seam carry-forward, token-ID streaming | **86 / 86** |
| **`test_cuda_transfer`** | BF16 layout, H2D/D2H transfers, CUDA Graph, RoPE, CUTLASS EVT backprop | **59 / 59** |
| **`test_transfer`** | Master host/GPU weight & bias upload/download parity | **7 / 7** |
| **`test_ai`** | `AXIOM_V2` 64-bit vocab checksum mismatch/V1/trailing-byte rejection, `TXF3` RMSNorm scales, Causal SDPA, MoE | **161 / 161** |
| **`test_inference`** | PagedAttention COW, Top-K/Top-P sampling, BFC leak check, truncated header rejection | **86 / 86** |
| **`test_identifier`** | Recursive/non-recursive scans, magic bytes, binary-as-text rejection | **36 / 36** |
| **`test_decompressor`** | Hardened PDF/DOCX/PNG/JPEG/WAV/MP4 parsers & 100% bit-accurate BMP/WAV codecs | **74 / 74** |
| **`test.exe` Total** | **All 11 Host & GPU Integration Suites** | **608 / 608** |
| **`test_loss.exe`** | Real CE differential telemetry, SwiGLU Jacobian ($<3.1\times 10^{-7}$ vs FP64), 4-step real accumulation, FP64 CE parity, and INF-01/INF-02 batched prefill + Split-K FlashDecoding + `M=1` GEMV parity (`0.0` max diff) | **5 / 5** |
| **`test_forward_backward.exe`** | Production `gpu_types.cuh` structs directly, 2-layer finite-difference gradient check + full production-scale convergence | **Pass** |

### 4. CLI Flags & Interactive Console Controls (`app.exe`)

Launching `.\app.exe` with no arguments opens the **Interactive Menu**:  
`[1] Chat with Axiom` • `[2] Run Tests` • `[3] Benchmark Hardware (Telemetry HUD)` • `[4] Bulk Training (asset_sample)` • `[5] Exit`.

| Command / Flag | Function & Default |
| :--- | :--- |
| `.\app.exe --bulk [N]` | Ingest assets (`asset_sample/` or `--data <dir>`), prepare shuffled ocean, train up to `N` steps (`0` = all epochs), save `AXIOM_V2` + `AXVK` + `vocab.json`. |
| `.\app.exe --chat` | Interactive chat REPL (`exit`/`quit`, `clear`/`reset`, `temp <f>`, `rep <f>`, `topk <n>`, `topp <f>`, `max <n>`, `mode raw\|chat`, `stats`). Token-bounded RoPE ceiling (`1024`), inference-only VRAM load, `AXVOCAB3` checksum check. |
| `.\app.exe --benchmark` | Run the 3-stage KV-Cached Inference + GDDR6 Bandwidth + CUTLASS Tensor Core Saturation HUD. |
| `.\app.exe --test` | Run verification suites inside `app.exe` and restore saved checkpoint via `restore_brain()`. |
| `.\app.exe --help` (`-h`) | Print complete operator manual. |
| `--weights <path>` / `--vocab <path>` | Override checkpoint / vocabulary paths (accepts `=` syntax, e.g., `--weights=...`). |
| `--lr <rate>` / `--epochs <N>` | Set AdamW learning rate (default `0.0003`) / training epochs (default `4`). |
| `--data <dir>` / `--min-count <N>` | Set training corpus folder (`asset_sample`) / minimum frequency threshold (`3`). |
| `--seed <N>` / `--target-loss <L>` | Set deterministic RNG seed (`1337`) / early-stop rolling loss threshold (`2.2`). |
| `--archive` / `--purge` | Move processed training files to `archive/` or delete them automatically after bulk training. |

**During Bulk Training Loop:** Press **`[S]`** to flush & save checkpoint atomically, **`[R]`** to reset weights, or **`[Q]`** to save and exit cleanly.

---

## 🚀 15. Active 5-Sprint Engineering Roadmap & Known Issues

Project Axiom’s engineering backlog is organized into five tracked sprints with explicit exit gates:

| Sprint | Spec File | Scope & Exit Gate | Status (31 Dec 2026) |
| :--- | :--- | :--- | :--- |
| **Sprint 1** | [`sprint_1.md`](./sprint_1.md) | **Chat Runtime & Inference Speed (`INF-01..08`, `CUDA-01`):** KV prefix caching + batched prefill (`2.2 ms` TTFT), Split-K FlashDecoding + `M=1` BF16 GEMV (`450.8 tok/s`), token-bounded RoPE ceiling, `step >= 1` stop tokens, `1.09f` rep penalty, zero-alloc pinned decode, transactional C-ABI, and inference-only VRAM (`11,063 MB` free). | **Done (`v1.0.0`)** |
| **Sprint 2** | [`sprint_2.md`](./sprint_2.md) | **Corpus Purification & Scaling (`CORP-01..06`):** Eliminate bold-code-as-heading (`### #include`), image links, Unicode math asterisks, and textbook boilerplate in `gen_corpus.py`; scale to `50M–150M+` clean tokens across 66 unique PDFs + supplemental STEM/code; patch codec bounds/overflow bugs. | **Next Up** |
| **Sprint 3** | [`sprint_3.md`](./sprint_3.md) | **Architecture Rebalance & Training Hardening (`MDL-01..04`, `TRN-01..08`, `CUDA-02..07`):** Rebalance `4L × D=2048` MHA → `12L × D=1024, FFN=3072, 16Q/4KV (4:1 GQA)` (`TXF4`), align vocab allocation, fix `rolling_loss` EMA, epoch phase jitter, crash-atomic `MoveFileExW` + best-val checkpoints, RMSNorm warp/backward fixes, and BFC/Graph safety. | Planned |
| **Sprint 4** | [`sprint_4.md`](./sprint_4.md) | **Stage-1 Base Pretrain → Stage-2 SFT (`SFT-02..04`):** `SFT-01` atomic `[0..7]` tokens **DONE**; add per-token `d_loss_mask` (`t + 1` aligned) in `backward_pass.cu`, build `--sft <path.jsonl>` example-packed trainer (15K–50K curated Q&A), and `--eval` behavioral harness (`Val < 2.10` base, `< 1.20` SFT). | `SFT-01` Done; `SFT-02..04` Planned |
| **Sprint 5 & 6** | [`sprint_5.md`](./sprint_5.md) | **Test Integrity, MCP Security & Frontend (`TST-01..03`, `MCP-01`, `UI-01`):** Run all 3 test binaries in `run_test.ps1` / `make test`, eliminate `NaN`-blind assertions & `1.68 GB` disk churn, add SSRF/path-traversal/password-exfil guards in `We_Know/` + MCP servers, and repair `ui/frontend` `package.json` & CSS comments. | Planned |

### Active Codebase Notices (`v1.0.0` — 31 December 2026)
- **Next Active Milestone:** Sprint 2 ([`sprint_2.md`](./sprint_2.md)) — corpus purification, scaling to `50M–150M+` clean tokens, and C++ codec safety hardening (`CORP-01..06`).
- **`ui/frontend/package.json`:** Contains three extraneous `"license"` entries inside `scripts`, `dependencies`, and `devDependencies` (tracked under Sprint 5 `UI-01`).

---

<div align="center">
  <b>Project Axiom — Built from scratch. Engineered for the future.</b><br/>
  <i>Release v1.0.0 • Updated 31st December 2026 • Copyright &copy; 2026 Omid Teimory. All rights reserved.</i>
</div>
