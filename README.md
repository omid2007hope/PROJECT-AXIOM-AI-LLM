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

**Engineered from First Principles in Bare-Metal C++23, NVIDIA CUDA 13.3, CUTLASS v4.8.0, ICU4C, and Electron/React**  
**📅 Architectural & Operator Reference — `v1.0.0` (31 December 2026)**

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

[![Release](https://img.shields.io/badge/Release-v1.0.0_•_31_Dec_2026-blue?style=for-the-badge)]()
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/23)
[![CUDA 13.3](https://img.shields.io/badge/CUDA-13.3-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://developer.nvidia.com/cuda-toolkit)
[![NVIDIA CUTLASS](https://img.shields.io/badge/CUTLASS-v4.8.0-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://github.com/NVIDIA/cutlass)
[![Target Silicon](https://img.shields.io/badge/Target-Ada_Lovelace_sm__89-red?style=for-the-badge&logo=nvidia)](https://developer.nvidia.com/cuda-gpus)
[![Tokenizer](https://img.shields.io/badge/Tokenizer-Byte--Level_BPE_•_ICU4C_•_0_<UNK>-teal?style=for-the-badge)]()
[![Checkpoints](https://img.shields.io/badge/Checkpoints-AXIOM__V2_•_TXF3_•_AXVK-indigo?style=for-the-badge)]()
[![Peak MFU](https://img.shields.io/badge/RTX_4080-64.0_TFLOPs_•_94.6%25_MFU-brightgreen?style=for-the-badge)]()

_Project Axiom is a self-contained multimodal deep learning runtime—not a wrapper around PyTorch, LibTorch, or TensorFlow. Built directly on C++23, PTX/CUDA kernels, CUTLASS v4.8.0 Epilogue Visitor Trees (EVT), ICU4C byte-level BPE tokenization, and a zero-VRAM-overhead Electron desktop orchestrator, it owns every byte from NVMe file descriptor to GPU tensor register._

</div>

---

## 📑 Table of Contents

1. [Architecture & Split-Compiler ABI](#-1-architecture--split-compiler-abi)
2. [Configuration & Model Geometry](#-2-configuration--model-geometry)
3. [Four-Tier Storage, SPSC Ring & PCIe DMA Pipeline](#-3-four-tier-storage-spsc-ring--pcie-dma-pipeline)
4. [Multimodal Identification, Decompression & Output Codecs](#-4-multimodal-identification-decompression--output-codecs)
5. [`AxiomTokenizer`: Byte-Level BPE, ICU4C NFKC & Early-Fusion Codebook](#-5-axiomtokenizer-byte-level-bpe-icu4c-nfkc--early-fusion-codebook)
6. [CUDA Kernels, CUTLASS EVT & Training Mathematics](#-6-cuda-kernels-cutlass-evt--training-mathematics)
7. [Autoregressive Inference, KV Prefix Caching, Paged GQA & Sampling](#-7-autoregressive-inference-kv-prefix-caching-paged-gqa--sampling)
8. [Memory Management, MoE, CUDA Graphs & Autograd Tensor](#-8-memory-management-moe-cuda-graphs--autograd-tensor)
9. [Binary Checkpoint & Serialization Formats (`AXIOM_V2`, `TXF3`, `AXVK`, `XIOM`)](#-9-binary-checkpoint--serialization-formats)
10. [Desktop Orchestrator UI, C ABI (`axiom_core.dll`) & Project Spector MCP Stack](#-10-desktop-orchestrator-ui-c-abi--project-spector-mcp-stack)
11. [Verified RTX 4080 Training & Hardware Benchmarks](#-11-verified-rtx-4080-training--hardware-benchmarks)
12. [Repository Map](#-12-repository-map)
13. [Build, Verification, Desktop UI & CLI Operator Manual](#-13-build-verification-desktop-ui--cli-operator-manual)

---

## 🎯 1. Architecture & Split-Compiler ABI

Standard AI stacks impose four structural costs on single-GPU hardware: Python/dispatcher latency on short-to-medium sequences, opaque host-to-device memory copies and allocator fragmentation, Shannon entropy traps from feeding raw compressed containers into models, and brittle vocabulary/checkpoint drift.

Project Axiom eliminates these bottlenecks by cleanly isolating the **C++23 host runtime** from the **CUDA 13.3 device DLL** behind a plain `extern "C" CUDA_API` boundary:

```text
  ┌─────────────────────────────────────────────────────────────────────────┐
  │          DESKTOP UI — Electron 35 + React 19 + Vite 8 + Tailwind v4     │
  │   ui/backend/{main.js, preload.js, engine_bridge.js}                    │
  │   (disableHardwareAcceleration -> 0 MB CUDA VRAM • NDJSON stdin/stdout) │
  └──────────────────────────────────┬──────────────────────────────────────┘
                                     │  app.exe --json-logs (OS pipes)
                                     ▼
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
  │   • Causal SDPA & Split-K Decode   • RMSNorm / RoPE (θ=1e6) / SwiGLU    │
  │   • Stream-Deferred BFC Allocator  • Top-2 MoE / Paged GQA / Graphs     │
  └─────────────────────────────────────────────────────────────────────────┘
```

- **Zero Header Leakage:** `g++ -std=c++23` never includes CUDA headers; `cuda_transfer.dll` isolates NVCC + MSVC symbols cleanly. Any external language (`ctypes` Python, Node.js, C#, Rust) can also bind directly to `build/axiom_core.dll` ([`axiom_c_api.cpp`](./core/src/axiom_c_api.cpp)).
- **Offline Sovereignty:** Builds, trains, benchmarks, and serves inference locally with zero cloud or Python training runtime dependencies.

> _"An idiot admires complexity; a genius admires simplicity."_ — Terry A. Davis

---

## ⚙️ 2. Configuration & Model Geometry

Every architectural constant originates in [`core/include/shared_params.h`](./core/include/shared_params.h) and re-exports through [`core/include/config.hpp`](./core/include/config.hpp) (`namespace axiom` & `namespace config`):

```cpp
// core/include/shared_params.h — Canonical C / C++ / CUDA Macros
#define AXIOM_VOCAB_SIZE               151936U     // 128-aligned frontier capacity (text + multimodal byte codebooks)
#define AXIOM_TOKEN_DIM                2048U       // Hidden state width D
#define AXIOM_CONTEXT_WINDOW           1024U       // Training sequence length S (12 GB VRAM budget)
#define AXIOM_NUM_HEADS                32U         // Query heads (head_dim = 2048 / 32 = 64)
#define AXIOM_NUM_KV_HEADS             8U          // Key/Value heads (4:1 GQA for mmap inference)
#define AXIOM_HEAD_DIM                 64U         // <= AXIOM_MAX_HEAD_DIM (64)
#define AXIOM_FFN_DIM                  6144U       // SwiGLU hidden width (3 * D, 256-aligned)
#define AXIOM_PAGED_TOTAL_BLOCKS       2048U       // 2048 * 16 = 32,768 max paged KV context
#define AXIOM_PAGED_BLOCK_SIZE         16U         // Physical tokens per KV page
#define AXIOM_ROPE_THETA               1000000.0f  // RoPE base frequency (long context)
#define AXIOM_NORM_EPSILON             1e-6f       // RMSNorm stability epsilon
#define AXIOM_RANDOMIZER_SEED          42U         // Transformer weight init seed
#define AXIOM_TRANSFORMER_LAYERS       24U         // Default stacked GQA mmap layer count
#define AXIOM_SAMPLING_TEMPERATURE     0.7f        // Default generation temperature
#define AXIOM_EMBEDDING_TEMP_FALLBACK  1.0f        // Embedding readout temperature fallback (invariant: 1.0f)
```

Compile-time `static_assert` invariants enforce alignment and layout safety across `shared_params.h` and `config.hpp`:
- `VOCAB_SIZE % 128 == 0`, `TOKEN_DIM % NUM_HEADS == 0`, `NUM_HEADS % NUM_KV_HEADS == 0`
- `HEAD_DIM <= MAX_HEAD_DIM (64)`, `HEAD_DIM * NUM_HEADS == TOKEN_DIM`, `FFN_DIM % 256 == 0`
- `FAN_IN_DIM == CONTEXT_WINDOW * TOKEN_DIM (2,097,152)`
- `ram_buffer_size % context_window_size == 0` (`4,194,304 % 1024 == 0`)
- `sizeof(AxiomWeightHeader) == 64` and `sizeof(AxiomModelConfig) <= 64`
- All `namespace vocab` partitions (`[0..3]`, `[4..7]`, `[8..263]`, `[264..519]`, `[520..775]`, `[776..151043]`, `[151044..151555]`) statically verified contiguous with zero gaps.

### Active Training vs. Stacked GQA Mmap Profiles

| Parameter | Active Tested `v1.0.0` Profile (`config.hpp`) | Reserved Mmap GQA Profile (`AxiomModelConfig`) |
| :--- | :--- | :--- |
| **Transformer Depth** | `training_layer_count = 4` causal blocks | `transformer_layer_count = 24` stacked GQA blocks |
| **Hidden / FFN Width** | `D = 2048`, `FFN = 6144` SwiGLU | `D = 2048`, `FFN = 6144` SwiGLU |
| **Attention Geometry** | `32` MHA heads (`head_dim = 64`), RoPE $\theta = 10^6$ | `32 Q` / `8 KV` (4:1 GQA, `head_dim = 64`) |
| **Vocabulary / Embeddings** | `default_vocabulary_size = 32,768` allocated, `16,384` budget, **tied** LM head | `VOCAB_SIZE = 151,936`, tied or untied |
| **Parameter Count** | `285.2M` (`218.1M` transformer + `67.1M` embeddings @ `V=32,768`) | `~1.47B` (tied) / `~1.78B` (untied) |
| **Optimizer / Regularization** | `lr = 0.0003f`, `beta1 = 0.9`, `beta2 = 0.95`, `wd = 0.01`, `accum = 16`, `clip = 1.0` | Inference-only (`MapViewOfFile` DMA) |
| **Sampling Defaults** | `temp = 0.7f`, `top_k = 40`, `top_p = 0.9f`, `rep = 1.09f`, `rep_window = 128`, `max_new = 512` | Same `SamplingConfig` |
| **Context Length** | `1,024` tokens/window (RoPE-clamped multi-turn chat) | Up to `32,768` tokens (`PagedBlockManager`) |

---

## 🔄 3. Four-Tier Storage, SPSC Ring & PCIe DMA Pipeline

Axiom streams corpora from NVMe disk to Tensor Core registers via a decoupled 4-tier pipeline that holds host RAM near **~174 MB** while saturating PCIe:

```mermaid
graph TB
    subgraph T0["Tier 0: Persistent NVMe Disk (core/)"]
        Assets[("asset_sample/<br/>MD, PDF, DOCX, TXT, Code, JPEG, PNG, BMP, WAV, OGG, MP3, MP4, MKV")]
        Ocean[("database/embedded_data.bin<br/>Shuffled uint32_t Training Ocean")]
        Ckpt[("training/weights.axiom (AXIOM_V2 + TXF3)<br/>training/vocab.axiom (AXVK+BPE1) + JSON/vocab.json")]
    end

    subgraph T1["Tier 1: Host Ingestion, SPSC Prefetch Ring & Seam (~80 MB Max)"]
        ID["Identifier Switchboard + Hardened Decompressors"]
        Tok["AxiomTokenizer (Byte-Level BPE + ICU4C NFKC, 0 UNK, AXVOCAB3)"]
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

- **Single-Handle Streaming (`optimizer.cpp`):** Keeps one persistent `std::ifstream` open against `embedded_data.bin`. When the ocean fits inside `ram_buffer_size` (`4,194,304` tokens = `16.00 MB`), `main.cpp` runs in Single-Pool RAM Mode with zero background thread overhead.
- **Lock-Free SPSC Prefetch Ring (`ChunkRingBuffer<4>`):** For oceans larger than 16 MB, a background producer prefetches up to 4 × 4M-token chunks (`64 MB`) using `alignas(64)` atomic indices with acquire/release ordering.
- **Carry-Forward Seam (`token_seam_carry`):** Preserves the trailing `1,024` tokens across pool boundaries so sliding windows spanning a 16 MB cut are never dropped.
- **Stratified Validation & Block Shuffle (`prepare_training_ocean`):** Holds out 10 balanced slices in RAM for clean validation without gradient updates, and permutes `65,536`-token blocks (`chunk_token_count`) globally into `embedded_data.bin`.
- **4 KB Token-ID PCIe Streaming:** Transfers compact `uint32_t` token IDs (`1024 × 4 B = 4.00 KB`) per step rather than `4.00 MB` BF16 tensors; `launch_gather_embeddings_batched` expands them directly in VRAM.

---

## 🧩 4. Multimodal Identification, Decompression & Output Codecs

### Magic-Byte Format Switchboard ([`core/util/identifier.cpp`](./core/util/identifier.cpp))

`Identifier::detect_magic_bytes()` validates binary headers before trusting extensions, preventing extension spoofing and accidental binary-as-text ingestion:

| Format | Detected Signatures / Validation Guards | Routed Modality |
| :--- | :--- | :--- |
| **PDF** | `%PDF-` magic scan within header window | `ModalityCategory::DOCUMENT` |
| **DOCX / ZIP / GZ** | `PK\x03\x04` (+ `.docx` extension dispatch) / `0x1F 0x8B` | `DOCUMENT` / `ARCHIVE` |
| **JPEG / PNG / GIF / TIFF** | `FF D8 FF` • `89 50 4E 47 0D 0A 1A 0A` • `GIF87a`/`89a` • `II*\0` / `MM\0*` | `IMAGE` |
| **BMP** | `'BM'` header **plus** zeroed reserved bytes `[6..9]` and valid DIB header size (`12, 40, 52, 56, 64, 108, 124`) | `IMAGE` |
| **RIFF Containers** | `'RIFF'` + subtype `WEBP` / `WAVE` / `AVI ` | `IMAGE` / `AUDIO` / `VIDEO` |
| **OGG / FLAC / MP3** | `OggS` • `fLaC` • `ID3v2` or validated MPEG frame bits (rejecting reserved version/layer/bitrate/sample-rate combinations) | `AUDIO` |
| **MP4 / MKV / WebM** | `'ftyp'` at offset 4 (`MP4`), EBML `1A 45 DF A3` (`MKV`/`WebM`) | `VIDEO` |
| **Plain Text / Code** | Rejects NUL bytes or excessive non-whitespace control characters | `DOCUMENT` (or `UNKNOWN_BINARY`) |

### Hardened Container Decompressors & Bit-Accurate Codecs

| Module | Capabilities |
| :--- | :--- |
| **Documents (`decompress_document.cpp`)** | Inflates PDF FlateDecode streams via `zlib` (`inflateInit2`), respects verified `/Length`, resolves `/ToUnicode` CMaps + `<hex>` strings + octal escapes, merges kerned `TJ` glyph arrays, and drops `DCTDecode`/`JBIG2Decode` image streams and high-entropy noise. Parses DOCX ZIP entries, joins split `<w:t>` runs seamlessly, and decodes XML entities. |
| **Images (`decompress_image.cpp`, `compress_image.cpp`)** | Decodes uncompressed 24-bit BMPs, parses JPEG `SOF` markers, inflates PNG `IDAT` streams via `zlib` reconstructing Sub/Up/Average/Paeth scanlines to RGB24, and roundtrips visual tokens (`VISUAL_START_ID..VISUAL_END_ID`) back to valid BMPs with **100% bit-accurate pixel fidelity**. |
| **Audio (`decompress_audio.cpp`, `compress_audio.cpp`)** | Parses RIFF/WAVE containers (even-byte chunk padding, 0-channel rejection), extracts OGG/MP3 metadata/bitstreams, and roundtrips acoustic tokens (`ACOUSTIC_START_ID..ACOUSTIC_END_ID`) to standard PCM `.wav` containers bit-accurately. |
| **Video (`decompress_video.cpp`)** | Extracts MP4 width/height from `tkhd` 16.16 fixed-point matrices + `mdat` payloads, and parses MKV EBML headers. |

---

## 🧬 5. `AxiomTokenizer`: Byte-Level BPE, ICU4C NFKC & Early-Fusion Codebook

Implemented across [`core/include/tokenizer.hpp`](./core/include/tokenizer.hpp), [`core/util/tokenizer.cpp`](./core/util/tokenizer.cpp), [`core/include/parser.hpp`](./core/include/parser.hpp), and [`core/util/parser.cpp`](./core/util/parser.cpp), Axiom’s tokenizer combines **ICU4C NFKC normalization**, **byte-level BPE merges**, **atomic chat control tokens**, **256-byte lossless fallback (`0 <UNK>`)**, and **contiguous multimodal byte codebooks** in one `VOCAB_SIZE = 151,936` address space:

### Contiguous ID Partition (`namespace vocab`)

```text
[   0 ..      3 ]  Special Controls : <PAD>=0, <UNK>=1, <BOS>=2, <EOS>=3
[   4 ..      7 ]  Chat Controls    : <|im_start|>=4, <|im_end|>=5, <|assistance|>=6, <|end_of_turn|>=7
[   8 ..    263 ]  Visual Codebook  : 256 quantized byte values (0x00..0xFF)
[ 264 ..    519 ]  Video Codebook   : 256 disjoint quantized bytes (0x00..0xFF)
[ 520 ..    775 ]  Acoustic Codebook: 256 disjoint quantized bytes (0x00..0xFF)
[ 776 .. 151,043]  Text Space       : 776..872  = 97 canonical printable ASCII characters
                                      873..1031 = 159 remaining raw UTF-8 byte primitives
                                      1032+     = learned byte-level BPE merge tokens (default budget: 16,384)
[151,044..151,555] Expansion        : 512 reserved slots for future modality codebooks
```

Packing chat controls `[4..7]` and multimodal byte codebooks `[8..775]` directly below `TEXT_START_ID = 776` keeps `compute_active_vocabulary()` tightly aligned for Tensor Core LM-head GEMMs without spanning unused upper rows.

### Tokenizer Mechanics & `AXVOCAB3` Checksum

1. **Chunked ICU4C NFKC Normalization (`normalize_text_nfkc`):** Uses `icu::Normalizer2::getNFKCInstance()` in UTF-8-boundary-safe chunks to normalize ligatures (`ﬁ`, `ﬂ`), compatibility forms, and full-width symbols consistently.
2. **256-Byte Base Alphabet (`register_base_tokens`):** Deterministically assigns all 97 printable ASCII characters (`[776..872]`) and the remaining 159 raw byte values (`[873..1031]`). Every byte `0x00..0xFF` has a permanent ID, guaranteeing **`0 <UNK>` lossless UTF-8 roundtrips**.
3. **Byte-Level BPE Training (`count_corpus_words` / `build_vocabulary`):** Pre-tokenizes NFKC-normalized text into case-preserving, leading-space-folding pieces (`max_word_bytes = 32`) and trains ranked byte-level BPE merges up to `default_token_budget` (`16,384`) while honoring `min_frequency` (`3`) and continual-learning vocabulary freeze (`preserve_vocabulary`).
4. **Atomic Chat Controls & Lossless Streaming (`encode_text` / `encode_text_stream` / `decode_tokens`):** Matches `<|im_start|>`, `<|im_end|>`, `<|assistance|>`, and `<|end_of_turn|>` atomically as `[4..7]`, applies ranked BPE merges over raw byte sequences, and decodes losslessly by skipping `[0..7]` controls and concatenating exact token bytes.
5. **Dual Persistence & Canonical 64-Bit `AXVOCAB3` Checksum:** Writes sorted `AXVK` binary vocabularies (with `BPE1` merge trailer) to `core/training/vocab.axiom` and exports the full `[0..151555]` map to [`core/JSON/vocab.json`](./core/JSON/vocab.json). `compute_vocabulary_checksum()` hashes the `"AXVOCAB3"` domain tag, `byte_pair_enabled` flag, sorted `(id, token_bytes)` pairs, and `BytePairMerge` tuples using **64-bit FNV-1a** (`offset = 14695981039346656037ULL`, `prime = 1099511628211ULL`).

---

## ⚡ 6. CUDA Kernels, CUTLASS EVT & Training Mathematics

All 28 `.cu`/`.cuh` files under `core/src/CUDA/` have individual technical reference sheets under [`document/files/CUDA/`](./document/files/CUDA/).

### 1. Sequence-Parallel Causal Transformer (`transformer_forward_block` / `transformer_backward_block`)

Each layer $l \in \{0 \dots L-1\}$ transforms `[S, D]` (`[1024, 2048]`) BF16 hidden states asynchronously on stream $s$:

1. **Out-of-Place Pre-Attention RMSNorm (`normalize_tokens_out`):** Row-wise warp-reduced RMS scale $r = \left(\frac{1}{D}\sum_{i=1}^D x_i^2 + \epsilon\right)^{-1/2}$ ($\epsilon = 10^{-6}$) scaled by learnable FP32-master $\gamma_{\text{attn}}$.
2. **Q/K/V Batched Projections:** Three CUTLASS Tensor Core GEMMs (`batched_gemm_multiply`) projecting $[S \times D] \cdot W_{Q,K,V} \to [S \times D]$.
3. **Rotary Position Embeddings (`rope.cu`):** Rotates half-dim pairs per head with $\omega_j = \theta^{-2j / d_h}$ ($\theta = 10^6$, $d_h = 64$), supporting arbitrary `base_position` offsets (`launch_rope_offset`) for KV-cached prefill.
4. **Fused Causal Attention (`fused_causal_attention` / `fused_causal_backward`):** Enforces strict causality ($t \ge \tau$ cannot attend to future tokens) with WMMA on `sm_80+` for `head_dim == 64` (plus warp FlashAttention fallback), projecting through $W_O$ and adding in-place into the residual stream.
5. **Pre-FFN RMSNorm + SwiGLU FFN (`swiglu.cu`):** Computes $G = \hat{X} W_{\text{gate}}$ and $U = \hat{X} W_{\text{up}}$ ($F = 6144$), with forward $\text{SwiGLU}(G, U) = (G \cdot \sigma(G)) \cdot U$ and analytical Jacobian backward verified against FP64 references ($< 3.1 \times 10^{-7}$ max error in `test_loss.cu`):
   $$\frac{\partial \mathcal{L}}{\partial U} = \delta \cdot (G \cdot \sigma(G)), \qquad \frac{\partial \mathcal{L}}{\partial G} = \delta \cdot U \cdot \left[\sigma(G) + G \cdot \sigma(G)\big(1 - \sigma(G)\big)\right]$$

### 2. Tied Readout, Masked Cross-Entropy & CUTLASS EVT Epilogue

- **Tied LM Head GEMM:** Computes `Y[S × V]` logits via CUTLASS v4.8.0 (`ThreadblockShape<64,64,32>`, `WarpShape<32,32,32>`, `InstructionShape<16,8,16>` BF16 `mma.sync`, plus `LargeThreadblockShape<128,128,32>`) with an in-register EVT epilogue (`VisitorAccFetch + VisitorRowBroadcast`) for fused bias addition without VRAM roundtrips.
- **FP32 Tiled Cross-Entropy (`compute_ce_tile_kernel`):** Online log-sum-exp softmax excludes `<PAD>` (`0`) from the partition denominator and argmax, ignores `PAD` (`0`) and `UNK` (`1`) targets, and normalizes loss and logit gradients strictly by valid non-ignored tokens in FP32.
- **Embedding Recency Scatter Parity:** `backward_scatter_embeddings_kernel` applies the matching forward lag factor $(\text{num\_tokens} - t)^{-3/4}$ via `atomicAdd` into FP32 `d_grad_table` / `d_table_master`.

### 3. Gradient Accumulation & Global L2-Clipped AdamW (`apply_global_adamw`)

1. Across `gradient_accumulation_steps = 16` consecutive 1,024-token windows (**16,384 tokens per optimizer step**), backward kernels scale gradients by $1/16$ into per-tensor FP32 gradient buffers.
2. **Pass 1 (Global L2 Reduction):** `accumulate_norm_squared` sums $\|\nabla \theta\|_2^2$ across active embeddings, readout RMSNorm, and all transformer parameters, reporting the pre-clip norm in `d_loss[telemetry_gradient_square]`.
3. **Pass 2 (Global Clip + FP32 Master Update + BF16 Sync):** `fused_matrix_adamw_kernel` uniformly rescales gradients when $\|\mathbf{g}\|_2 > 1.0$, updates FP32 master weights ($\beta_1 = 0.9$, $\beta_2 = 0.95$, $\epsilon = 10^{-8}$, weight decay `0.01` on matrices / `0.0` on RMSNorm scales), and rounds back to BF16 tensor-core copies.

---

## 🗣️ 7. Autoregressive Inference, KV Prefix Caching, Paged GQA & Sampling

### Dual Inference Engines (`AI`)

1. **Trained Checkpoint Decoding (`step_trained_logits` & `step_chat_logits`):**
   - **KV Prefix Caching & Batched Prompt Prefill:** `AI::cached_prefix_tokens` tracks cached conversation history across turns (`interface.cpp` clamps `prefix_match` to `history.size() - 1` so the final prompt token always emits fresh logits). `AI::step_chat_logits()` dispatches `transformer_forward_block_chat()` (`forward_pass.cu`) using batched Tensor Core GEMMs (`M = token_count`), offset RoPE (`launch_rope_offset`), and `prefill_attention_kernel`—parity-verified at **`0.0` max diff** against sequential single-token decode.
   - **Fast Single-Token Decode (`forward_trained_step`):** Uses a column-coalesced 128-bit `uint4` BF16 GEMV (`gemv_bf16_kernel`) for `M = 1` projections and Split-K FlashDecoding (`split_cached_attention_kernel` + `reduce_split_attention_kernel`) for `head_dim == 64` at `context_length >= 128`, scaling up to `32,768` tokens (`0.0` max diff parity).
   - **Inference-Only VRAM Allocation:** Chat, Benchmark, and `axiom_core.dll` pass `allocate_optimizer_states = false` (`inference_only = true`), skipping FP32 master/AdamW/gradient allocations (`~7×` VRAM reduction; `11,063 MB` free VRAM in Benchmark), and `AI::release_training_state()` reclaims training VRAM on demand.
2. **4:1 GQA Memory-Mapped Engine (`load_axiom_model_mmap` + `forward_transformer_step`):**
   - Streams `24`-layer GQA (`32 Q / 8 KV`, `D = 2048`, `FFN = 6144`, `V = 151,936`) models via read-only Win32 `CreateFileMappingA` / `MapViewOfFile`.
   - Uses [`append_paged_kv_kernel`](./core/src/CUDA/kernel/paged_gqa.cu) and [`paged_gqa_decode_kernel`](./core/src/CUDA/kernel/paged_gqa.cu) (4 warps/block across 16-token KV pages with `__shfl_xor_sync` online softmax and 4:1 GQA head-group mapping).

### PagedAttention COW & Zero-Allocation Stochastic Sampler

- **`PagedBlockManager` ([`core/include/paged_cache.hpp`](./core/include/paged_cache.hpp)):** $O(1)$ 16-token physical VRAM block allocator with per-block reference counting, zero-copy parent context forks (`retain_physical_block`), and intra-block Copy-On-Write duplication on divergence.
- **Sampling Engine ([`core/src/interface.cpp`](./core/src/interface.cpp)):**
  - Builds an `allowed_token` mask strictly from mapped text tokens (blocking media bytes `[8..775]` unless `allow_media_tokens == true`, plus `<PAD>`, `<UNK>`, `<BOS>`, and unmapped holes), while allowing stop tokens (`<EOS>`, `<|im_end|>`, `<|end_of_turn|>`) from `step >= 1`.
  - Zero-allocation decode loop: hoists `std::mt19937_64` PRNG, reusable `candidates` buffer, flat `recent_stamp` repetition table (`repetition_window = 128`, `default_repetition_penalty = 1.09f`), and zero-copy `const float*` views over persistent pinned `trained_host_logits_`.
  - Applies $1/T$ (`0.7f`), Top-K (`40`), re-normalized Top-P nucleus cutoff (`0.9f`), `stop_sequences`, and UTF-8-safe streaming via `token_callback`.

---

## 🛡️ 8. Memory Management, MoE, CUDA Graphs & Autograd Tensor

- **Null → Free → Neutralize Discipline:** Every host/device teardown checks for null, frees deterministically, and neutralizes pointers to `nullptr`.
- **Stream-Event-Deferred BFC Arena (`caching_allocator.cu`):** Starts with a 64 MB 256-byte-aligned VRAM arena (16 MB constrained fallback) with Best-Fit-with-Coalescing splitting and `cudaMallocAsync`/`cudaMalloc` fallback tracking. `deallocate(ptr, stream)` records a `cudaEvent_t` and coalesces blocks only once `cudaEventQuery(release_event) == cudaSuccess`.
- **Write-Combined H2D vs. Cacheable D2H Pinned Memory (`memory_allocation.cu`):** H2D streaming uses `cudaHostAllocWriteCombined`; D2H telemetry readbacks (`h_pinned_loss`, 5 floats) use cacheable `cudaHostAllocDefault` to avoid uncached PCIe read stalls.
- **Modular Subsystems (Unit-Tested & Ready for Production Wiring):**
  - **8-Expert Top-2 MoE (`moe_router.cu`):** Softmax top-2 routing with renormalized gates, atomic load-balance histograms, and 1024-wide shared-memory-tiled SwiGLU forward/backward kernels.
  - **CUDA Graph Capture (`cuda_graph_capture.cu`):** Captures full computation graphs while advancing `active_step_counter` and `active_learning_rate` via GPU-resident pointers.
  - **C++23 Strided `Tensor` & Autograd (`tensor.hpp`):** Reference-counted `TensorImplementation` with deleted copy constructors, `storage_owner` view retention, stride-aware ops, and device/dtype validation.

---

## 💾 9. Binary Checkpoint & Serialization Formats

### 1. `weights.axiom` — `AxiomWeightHeader` (64B `AXIOM_V2`) + `TXF3` Transformer Payload

Every save validates all weights, biases, embeddings, RMSNorm `gamma` scales, and attention/FFN matrices for NaN/Inf, writes to `<path>.tmp`, and atomically replaces the target file:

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

`AI::load_weights()` and `AI::verify_weight_checksum()` enforce `"AXIOM_V2"`, reject trailing garbage bytes, and abort cleanly if `file_checksum != expected_checksum` (`expected != 0`) without mutating live host or GPU state.

### 2. `vocab.axiom` (`AXVK` + `BPE1`) & `core/JSON/vocab.json`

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

`AxiomTokenizer::save_vocabulary_json()` also writes the complete `[0..151555]` slot map to [`core/JSON/vocab.json`](./core/JSON/vocab.json).

### 3. `axiom.axiom` — `AxiomModelConfig` (`"XIOM"` v2 Mmap Arena)

64-byte header (`magic = 0x4D4F4958U`, `version = 2U`, `transformer_layer_count`, `embedding_dimension`, `attention_head_count`, `kv_head_count`, `head_dimension`, `feedforward_dimension`, `vocabulary_size`, `max_sequence_tokens`, `rms_normalization_epsilon`, `rope_theta`) followed by packed BF16 `embed_tokens`, `L` GQA layers, `final_norm_weight`, and optional untied `lm_head_weight`.

---

## 🔌 10. Desktop Orchestrator UI, C ABI & Project Spector MCP Stack

### 1. Native Desktop Orchestrator (`ui/` — Electron 35 + React 19 + Vite 8 + Tailwind CSS v4)

- **Zero-VRAM Electron Shell ([`ui/backend/main.js`](./ui/backend/main.js), [`ui/backend/preload.js`](./ui/backend/preload.js)):** Calls `app.disableHardwareAcceleration()` so Chromium uses **0 MB of CUDA VRAM**, enforces a single-instance lock, and exposes a sandboxed `window.axiomBridge` (`start`, `sendLine`, `stop`, `onEvent`) with `contextIsolation: true` and `nodeIntegration: false`.
- **NDJSON Process Bridge ([`ui/backend/engine_bridge.js`](./ui/backend/engine_bridge.js)):** Spawns `core/app.exe` with `--json-logs` across `--bulk`, `--chat`, `--benchmark`, `--test`, and `--status` over OS `stdin`/`stdout` pipes—keeping GPU execution process-isolated with no local HTTP server required. Verified by [`ui/backend/test/engine_bridge.test.js`](./ui/backend/test/engine_bridge.test.js).
- **React 19 Frontend ([`ui/frontend/src/`](./ui/frontend/src/)):** Implements [`HeaderBar.jsx`](./ui/frontend/src/components/HeaderBar.jsx), [`Sidebar.jsx`](./ui/frontend/src/components/Sidebar.jsx), and four live views: [`BulkView.jsx`](./ui/frontend/src/pages/BulkView.jsx), [`ChatView.jsx`](./ui/frontend/src/pages/ChatView.jsx), [`BenchmarkView.jsx`](./ui/frontend/src/pages/BenchmarkView.jsx), and [`TestsView.jsx`](./ui/frontend/src/pages/TestsView.jsx).
- **Portable Packaging ([`ui/backend/stage_runtime.js`](./ui/backend/stage_runtime.js), [`ui/package.json`](./ui/package.json)):** Stages `core/app.exe`, `cuda_transfer.dll`, and runtime assets via `electron-builder` into a standalone portable Windows binary (`ui/release/Axiom.exe`).

### 2. Universal C-ABI Shared Library (`build/axiom_core.dll` — [`core/src/axiom_c_api.cpp`](./core/src/axiom_c_api.cpp))

Thread-safe multi-session `extern "C"` library for Python (`ctypes`), C, Rust, or C#:

| Exported Symbol | Purpose |
| :--- | :--- |
| `axiom_required_size` / `axiom_extract_document` | Hardened PDF/DOCX/Audio extraction with UTF-8 boundary clamping (`clamp_utf8_boundary`). |
| `axiom_create_engine` / `axiom_destroy_engine` | Opaque per-session handle (`EngineSession`) guarded by per-session `std::mutex`. |
| `axiom_load_engine(handle, model_path, vocab_path)` | Transactional loader distinguishing `AXIOM_V2` trained checkpoints vs. `"XIOM"` v2 GQA mmap files with 64-bit vocab checksum verification. |
| `axiom_generate_engine(handle, prompt, out, max_len, tokens, temp)` | Thread-safe generation with space preservation and UTF-8-safe truncation. |
| `axiom_load_model` / `axiom_generate_text` / `axiom_free_model` | Convenience single-default-session wrappers. |

### 3. Corpus Extractor & Project Spector 3-Tier MCP Stack (`core/tools/`, `We_Know/`)

- **Layout-Aware Corpus Extractor ([`core/tools/scripts/gen_corpus.py`](./core/tools/scripts/gen_corpus.py)):** Python/PyMuPDF pipeline converting PDF/DOCX/TXT/MD/images into normalized `.md` prose/math/tables/code + optional `.png` figures (`--no-images`, `--min-quality`, frontmatter/boilerplate/reference stripping, `\u2217 -> *` normalization) for `core/asset_sample/`.
- **OSINT Orchestrator & 3-Tier MCP Stack** ([`Spector.md`](./We_Know/plan/Spector.md) • [`osint.md`](./We_Know/plan/osint.md) • [`Cherry Studio Guide`](./core/tools/mcp/README_Cherry_Studio_Setup.md)):

| Component | Path | Technical Capabilities |
| :--- | :--- | :--- |
| **OSINT Orchestrator** | [`We_Know/orchestrator.py`](./We_Know/orchestrator.py) | Calls `build/axiom_core.dll` via `ctypes` for native C++ extraction + `VRAMController` eviction for local Analyst/Vision LLMs. |
| **Tier 1: Specter MCP** | [`Specter_MCP.py`](./core/tools/mcp/Specter_MCP.py) | Stateless 5-tool (`research`) / 17-tool (`full`) OSINT & sensory server integrating DuckDuckGo, NASA FIRMS, USGS geo-events, NATO Admiralty grading, RFC 9309 `robots.txt`, and ICD-203 SHA-256 dossiers. |
| **Tier 2: Browser Sandbox MCP** | [`Browser_Sandbox_MCP.py`](./core/tools/mcp/Browser_Sandbox_MCP.py) | 7 isolated Playwright Chromium/Edge SPA tools (`sandbox_open_url` .. `sandbox_close_session`). |
| **Tier 3: Browser Live CDP MCP** | [`Browser_Live_MCP.py`](./core/tools/mcp/Browser_Live_MCP.py) | 9 loopback CDP (`127.0.0.1:9222`) tools controlling a docked browser without touching OS cursor or focus. |

---

## 📊 11. Verified RTX 4080 Training & Hardware Benchmarks

Measured on an **NVIDIA GeForce RTX 4080 Laptop GPU** (`12,281.50 MB` GDDR6, `sm_89`, `192-bit / 432.0 GB/s`, `67.7 peak dense BF16 TFLOPs`):

### 1. Full 4-Epoch Training Convergence (25 Files, 10.48M Tokens, 16,384 Vocab, `0 <UNK>`)

- **Ocean Split:** `9,435,951` train tokens (`144` globally shuffled `65,536`-tok blocks, `36.0 MB`) + `1,048,439` stratified held-out validation tokens (`10` blocks).
- **Footprint:** `173.93 MB` process host RAM, `80.00 MB` streaming pool/ring max, `7,253.00 MB` free GPU VRAM during training.

| Checkpoint | Step | Train Loss | Rolling Loss | Val Loss | `\|G\|` | Dead % | Throughput | Elapsed |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Epoch 1 | 9,215 / 36,860 | 3.6804 | 7.7224 | 3.9016 | 0.75 | 0.0% | 16,756 tok/s | 9m 24s |
| Epoch 2 | 18,430 / 36,860 | 3.0327 | 6.0098 | 3.2878 | 0.78 | 0.1% | 17,088 tok/s | 18m 27s |
| Epoch 3 | 27,645 / 36,860 | 2.6270 | 4.7699 | 3.0392 | 0.66 | 0.1% | 17,200 tok/s | 27m 30s |
| **Epoch 4 (100%)** | **36,860 / 36,860** | **2.3453** | **3.8846 (-76.2%)** | **2.9800** | **0.70** | **0.1%** | **17,254 tok/s** | **36m 33s** |

### 2. Three-Stage Hardware Benchmark HUD (`app.exe --benchmark`, `v1.0.0`)

- **Tested Geometry:** `4L × D=2048, FFN=6144, H=32 MHA, V=32,768` (inference-only VRAM allocation, `11,063 MB Free / 12,281 MB Total`).

```text
[STAGE 1/3] 100 Hardware-Timed KV-Cached Decode Steps (4-Layer + Readout + Tied LM Head, D=2048, FFN=6144, V=32768)
  • PREFILL LATENCY (TTFT) :   2.2 ms
  • DECODE THROUGHPUT      : 450.8 tok/s (2.22 ms/tok)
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

---

## 📂 12. Repository Map

```text
PROJECT-AXIOM/
├── .vscode/tasks.json                     # VS Code clang-format Verify & Format-All tasks
├── .clang-format                          # C++/CUDA formatting rules
├── CMakeLists.txt & Makefile              # Root build wrappers with SHA-256 + AXIOM_ACCEPT_LICENSE=ON gate
├── LICENSE, robots.txt & tdmrep.json      # Proprietary source-available license & W3C TDM opt-out
├── CONTRIBUTING.md & THIRD_PARTY_NOTICES.md
├── README.md                              # This architectural & operator reference (v1.0.0)
├── tools/format-all.ps1                   # Cross-repo clang-format runner & CI dry-run checker
├── core/
│   ├── Makefile                           # Single authoritative build & test entrypoint (NVCC sm_89 + GCC C++23 + ICU4C)
│   ├── JSON/vocab.json                    # Full [0..151555] exported vocabulary JSON
│   ├── include/
│   │   ├── shared_params.h                # Unified C/C++/CUDA hyperparameters (V=151936, D=2048, S=1024, T=0.7)
│   │   ├── config.hpp                     # AXIOM_V2 header (64B), AxiomModelConfig, safety prompts, vocab [0..151555]
│   │   ├── tokenizer.hpp                  # AxiomTokenizer (Byte-Level BPE + ICU4C NFKC, 256 base bytes, AXVK/JSON)
│   │   ├── ai.hpp                         # AI orchestrator (training, KV-cache decode, step_chat_logits, GQA, MoE, Graphs)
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
│   │   ├── main.cpp                       # CLI parser (--bulk/--chat/--use/--benchmark/--test/--status/--json-logs) & Menu
│   │   ├── ai.cpp                         # AXIOM_V2 load/verify, step_trained_logits, step_chat_logits, mmap GQA
│   │   ├── training.cpp                   # 16-step accum train loop, TXF3/AXIOM_V2 atomic save, flush_accumulated_gradients
│   │   ├── interface.cpp                  # AI::generate (KV prefix cache + batched prefill, Top-K/Top-P/RepPenalty)
│   │   ├── axiom_c_api.cpp                # Opaque EngineSession C ABI + UTF-8 boundary-clamped extractors
│   │   ├── cuda_graph.cpp, paged_cache.cpp, transfer.cpp
│   │   └── CUDA/
│   │       ├── transfer.cuh               # Umbrella DLL export header
│   │       ├── gpu/                       # upload.cu, download.cu (pinned & device transfers)
│   │       ├── kernel/                    # forward_pass.cu, backward_pass.cu, rmsnorm.cu, rope.cu, swiglu.cu, paged_gqa.cu, moe_router.cu, cuda_graph_capture.cu
│   │       └── util/                      # caching_allocator.cu, memory_allocation.cu, telemetry.cu, gpu_types.cuh, cuda_utils.cuh, gpu_kernel.cuh
│   ├── util/                              # tokenizer.cpp, parser.cpp, optimizer.cpp, identifier.cpp, compressor/*, decompressor/*
│   ├── test/
│   │   ├── test_*.cpp & test_header.hpp   # 11 host/GPU integration suites (608 checks)
│   │   ├── test_sandbox_assets/           # Isolated multimodal test fixtures
│   │   └── CUDA/                          # test_loss.cu (5 parity suites), isolation/test_forward_backward.cu
│   ├── tools/
│   │   ├── mcp/                           # Specter_MCP.py, Browser_Sandbox_MCP.py, Browser_Live_MCP.py, Cherry Studio guide
│   │   └── scripts/                       # gen_corpus.py unified layout-aware PDF/DOCX/vision extractor
│   ├── asset_sample/, database/, models/, training/
│   └── third_party/                       # cutlass (v4.8.0) & third-party tools
├── document/                              # Architecture docs, training guides & 28 per-file CUDA reference sheets (files/CUDA/)
├── ui/
│   ├── package.json                       # Electron 35 + electron-builder 26 portable desktop orchestrator
│   ├── backend/                           # main.js, preload.js, engine_bridge.js, stage_runtime.js, launch_desktop.js, test/
│   ├── frontend/                          # React 19 + Vite 8 + Tailwind CSS v4 (BulkView, ChatView, BenchmarkView, TestsView)
│   └── ref/                               # Desktop UI bridge specification & reference dashboard HTML
└── We_Know/                               # orchestrator.py, requirements.txt, Specter/OSINT architecture blueprints
```

---

## 🛠️ 13. Build, Verification, Desktop UI & CLI Operator Manual

### Prerequisites

- **OS:** Windows 10 / 11 (64-bit)
- **GPU:** NVIDIA GPU Compute Capability $\ge 8.0$ (Ada Lovelace `sm_89` default; override `CUDA_ARCH` in [`core/Makefile`](./core/Makefile) for other SM targets)
- **CUDA Toolkit:** `v13.3` (default `CUDA_DIR` in [`core/Makefile`](./core/Makefile))
- **Host Toolchains:**
  - MSVC Build Tools 2022 (`cl.exe` v14.44, default `MSVC_BIN` in [`core/Makefile`](./core/Makefile))
  - MSYS2 UCRT64 GCC 14+ (`g++ -std=c++23`), `mingw32-make`, `zlib` (`-lz`), **ICU4C** (`-licuuc -licuin -licudt`), Winsock2 (`-lws2_32`), PSAPI (`-lpsapi`), `clang-format`
  - **Optional (Desktop UI):** Node.js 20+ and npm

### 1. Build C++23 / CUDA Engine (Requires Explicit License Acceptance)

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin;" + $env:PATH
mingw32-make -C core AXIOM_ACCEPT_LICENSE=ON all
```

Targets: `app.exe` • `test.exe` • `dll` • `test_loss` • `test_forward_backward` • `clean`.  
*(Root `Makefile` and `CMakeLists.txt` both enforce `AXIOM_ACCEPT_LICENSE=ON`, and `CMakeLists.txt` verifies the SHA-256 hash of `./LICENSE`.)*

### 2. Launch or Package the Desktop Orchestrator (`ui/`)

```powershell
Set-Location ui
npm install
npm --prefix frontend install
npm run test:bridge      # Verify NDJSON engine bridge unit tests
npm run desktop          # Build React frontend & launch Electron Desktop Orchestrator
npm run package          # Stage core runtime + build portable ui/release/Axiom.exe
```

### 3. Code Formatting (`tools/format-all.ps1`)

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/format-all.ps1 -Check   # Verify only
powershell -NoProfile -ExecutionPolicy Bypass -File tools/format-all.ps1          # Format in-place
```

### 4. Automated Test Verification (`608 / 608` + `5 / 5` CUDA + Isolation Convergence)

```powershell
mingw32-make -C core AXIOM_ACCEPT_LICENSE=ON test
```

`core/Makefile` is the single authoritative build and test entrypoint; `make test` executes all three verification binaries:

| Binary / Suite | Verified Invariants | `v1.0.0` Passed |
| :--- | :--- | :---: |
| **`test_path`** | Canonical `core/`, `asset_sample/`, `models/`, `training/` resolution | **5 / 5** |
| **`test_ifstream`** | Binary asset open & non-zero size checks | **6 / 6** |
| **`test_embeddings`** | Deterministic BF16 embedding tables & codebook slot isolation | **18 / 18** |
| **`test_tokenization`** | Byte-level BPE `AxiomTokenizer` (`0 <UNK>`, lossless UTF-8), `AXVK`/`BPE1` persistence, continual freeze, ocean shuffle | **70 / 70** |
| **`test_optimizer`** | 4M-token pool, SPSC prefetch ring, seam carry-forward, token-ID streaming | **86 / 86** |
| **`test_cuda_transfer`** | BF16 layout, H2D/D2H transfers, CUDA Graph, RoPE, CUTLASS EVT backprop | **59 / 59** |
| **`test_transfer`** | Master host/GPU weight & bias upload/download parity | **7 / 7** |
| **`test_ai`** | `AXIOM_V2` 64-bit vocab checksum mismatch/V1/trailing-byte rejection, `TXF3` RMSNorm scales, Causal SDPA, MoE | **161 / 161** |
| **`test_inference`** | PagedAttention COW, Top-K/Top-P sampling, BFC leak check, truncated header rejection | **86 / 86** |
| **`test_identifier`** | Recursive/non-recursive scans, magic bytes, binary-as-text rejection | **36 / 36** |
| **`test_decompressor`** | Hardened PDF/DOCX/PNG/JPEG/WAV/MP4 parsers & 100% bit-accurate BMP/WAV codecs | **74 / 74** |
| **`test.exe` Total** | **All 11 Host & GPU Integration Suites** | **608 / 608** |
| **`test_loss.exe`** | Real CE differential telemetry, SwiGLU Jacobian ($<3.1\times 10^{-7}$ vs FP64), 4-step accumulation, FP64 CE parity, batched prefill + Split-K FlashDecoding + `M=1` GEMV parity (`0.0` max diff) | **5 / 5** |
| **`test_forward_backward.exe`** | Production `gpu_types.cuh` structs, 2-layer finite-difference gradient check + full-scale convergence | **Pass** |

### 5. CLI Flags & Interactive Console Controls (`core/app.exe`)

Launching `.\app.exe` with no arguments opens the **Interactive Menu**:  
`[1] Chat with Axiom` • `[2] Run Tests` • `[3] Benchmark Hardware (Telemetry HUD)` • `[4] Bulk Training (asset_sample)` • `[5] Exit`.

| Command / Flag | Function & Default |
| :--- | :--- |
| `.\app.exe --bulk [N]` | Ingest assets (`asset_sample/` or `--data <dir>`), prepare shuffled ocean, train up to `N` steps (`0` = all epochs), save `AXIOM_V2` + `AXVK`/`BPE1` + `vocab.json`. |
| `.\app.exe --chat` | Interactive chat REPL (`exit`/`quit`, `clear`/`reset`, `temp <f>`, `rep <f>`, `topk <n>`, `topp <f>`, `max <n>`, `mode raw\|chat`, `stats`). Token-bounded RoPE ceiling (`1024`), inference-only VRAM load, `AXVOCAB3` checksum verification. |
| `.\app.exe --use` | Run interactive inference engine on a checkpoint. |
| `.\app.exe --benchmark` | Run the 3-stage KV-Cached Inference + GDDR6 Bandwidth + CUTLASS Tensor Core Saturation HUD. |
| `.\app.exe --test` | Run verification suites inside `app.exe` and restore saved checkpoint via `restore_brain()`. |
| `.\app.exe --status` | Emit hardware, dataset, and checkpoint metadata and exit. |
| `.\app.exe --json-logs` | Emit unbuffered NDJSON telemetry lines on `stdout` (used by the Electron Desktop UI bridge). |
| `.\app.exe --help` (`-h`) | Print complete operator manual. |
| `--weights <path>` / `--vocab <path>` | Override checkpoint / vocabulary paths (accepts `=` syntax, e.g., `--weights=...`). |
| `--lr <rate>` / `--epochs <N>` | Set AdamW learning rate (default `0.0003`) / training epochs (default `4`). |
| `--data <dir>` / `--min-count <N>` | Set training corpus folder (`asset_sample`) / minimum frequency threshold (`3`). |
| `--seed <N>` / `--target-loss <L>` | Set deterministic RNG seed (`1337`) / early-stop rolling loss threshold (`2.2`). |
| `--archive` / `--purge` | Move processed training files to `archive/` or delete them automatically after bulk training. |

**During Bulk Training Loop:** Press **`[S]`** to flush & save checkpoint atomically, **`[R]`** to reset weights, or **`[Q]`** to save and exit cleanly.

---

<div align="center">
  <b>Project Axiom — Built from scratch. Engineered for the future.</b><br/>
  <i>Release v1.0.0 • 31 December 2026 • Copyright &copy; 2026 Omid Teimory. All rights reserved.</i>
</div>
