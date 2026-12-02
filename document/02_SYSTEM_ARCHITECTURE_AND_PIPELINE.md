<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 02 — System Architecture & Pipeline

> **Updated as of 2nd December 2026.** Documents the active modular C++20 / CUDA architecture under [core/](../core/): `Identifier`, `Decompressor`, `Parser` (Byte-Level BPE), `Optimizer` (`ChunkRingBuffer<4>` + `token_seam_carry`), `AI` (4-layer Causal SwiGLU + `XIOM` v2 mmap GQA), and `cuda_transfer.dll`.

---

## 1. End-to-End Pipeline Overview

Project Axiom operates as a strictly layered streaming pipeline bridging raw multimodal files on NVMe storage to Tensor Core matrix multiplications on NVIDIA Ada Lovelace (`sm_89`) silicon:

```text
  [1] Storage & Decompression (CPU)
      core/asset_sample/ (PDF, MD, TXT, PNG/JPG/BMP, WAV/PCM, RAW)
        -> Identifier::identify_directory / Decompressor (text, visual, acoustic)
                               |
                               v
  [2] Byte-Level BPE & Token Ocean Preparation (Parser)
      register_base_bytes [772..1027] + train_from_counts [1028+] (0 <UNK>)
        -> 10-block stratified train/val split
        -> globally block-shuffled ~65,536-token blocks -> embedded_data.bin
        -> AXVK + BPE1 serialized -> core/training/vocab.axiom
                               |
                               v
  [3] Lock-Free Pinned Host Streaming (Optimizer)
      Portion (FileRead -> uint32_t RAM Pool [16 MB / 4M IDs])
        -> ChunkRingBuffer<4> (4 double/quad-buffered slots, max 64 MB ring)
        -> 1024-token sliding context with token_seam_carry across chunk boundaries
                               |
                               v
  [4] PCIe DMA & VRAM Compute (AI + cuda_transfer.dll)
      pinned_alloc (write-combined) -> 4 KB uint32_t IDs over PCIe Gen4
        -> GPU Embedding Gather (1024 x 2048D BF16/FP32) + RoPE (theta = 1e6)
        -> 4-Layer Causal SwiGLU + Tied LM Head -> FP32 Tiled Cross-Entropy
        -> 16-Step Grad Accum -> Global L2 Clip (1.0f) -> AdamW (beta2 = 0.95)
                               |
                               v
  [5] Atomic Checkpoint Commit & Verification
      AXIOM_V2 (64 B header w/ 64-bit FNV-1a vocab checksum) + TXF3 blocks
        -> atomic staged write to core/training/weights.axiom
```

---

## 2. Compile-Time Architectural Constants

All CPU ingestion, memory layout, and GPU kernel geometry share one source of truth in [shared_params.h](../core/include/shared_params.h) and [config.hpp](../core/include/config.hpp):

| Parameter | Verified Symbol | Value | Engineering Purpose |
| :--- | :--- | :--- | :--- |
| **Global Vocabulary** | `AXIOM_VOCAB_SIZE` | `151,936` | Unified sparse multimodal + BPE integer space (`vocab::PAD`..`<|im_end|>`) |
| **Hidden Dimension** | `AXIOM_TOKEN_DIM` | `2,048` | Residual stream & embedding width (`32 heads x 64 dim`) |
| **Context Window** | `AXIOM_CONTEXT_WINDOW` | `1,024` | Training sequence width & sliding `token_seam_carry` span |
| **Attention Heads** | `AXIOM_NUM_HEADS` / `KV` | `32` Q / `8` KV | `4:1` Grouped-Query Attention (`AXIOM_HEAD_DIM = 64`) |
| **SwiGLU FFN Width** | `AXIOM_FFN_DIM` | `6,144` | `3x` up/gate/down expansion ratio |
| **RoPE & Norm** | `AXIOM_ROPE_THETA` / `EPS` | `1,000,000.0f` / `1e-6f` | Long-context rotary base & numerical RMSNorm stability |
| **Max Stacked Depth** | `AXIOM_Weight_LAYERS` | `24` | Full `XIOM` v2 mmap depth (`config::default_training_layers = 4`) |
| **Paged KV Pool** | `TOTAL_BLOCKS` x `BLOCK_SIZE` | `2,048 x 16` | `32,768` max dynamic KV tokens across paged blocks |
| **Host RAM Pool** | `config::ram_buffer_size` | `4,194,304` (`16 MB`) | Pinned `uint32_t` stream staging pool |
| **Active BPE Budget** | `config::default_token_budget` | `16,384` | Default active text/merge token budget (`default_min_frequency = 3`) |

---

## 3. Layer-by-Layer Component Breakdown

### Layer 1: Modality Routing & Decompression
* **Files:** [identifier.cpp](../core/util/identifier.cpp), [decompress_document.cpp](../core/util/decompressor/decompress_document.cpp), [decompress_image.cpp](../core/util/decompressor/decompress_image.cpp), [compress_image.hpp](../core/include/compressor/compress_image.hpp), [compress_audio.hpp](../core/include/compressor/compress_audio.hpp).
* **Behavior:** `Identifier::identify_directory` recursively scans target corpora, classifying files into Document/Text, Visual, and Acoustic streams. Dedicated extractors normalize PDF/Markdown/UTF-8 text, pack 256-slot quantized visual tokens (`[4..259]` / `[260..515]`), and quantize audio frames (`[516..771]`).

### Layer 2: Byte-Level BPE & Stratified Ocean Builder (`Parser`)
* **Files:** [parser.hpp](../core/include/parser.hpp), [parser.cpp](../core/util/parser.cpp).
* **Byte-Level BPE (`0 <UNK>`):** `Parser::register_base_bytes` locks `[772..1027]` to raw bytes `0x00..0xFF`. `split_pre_tokens` and `train_from_counts` iteratively select adjacent `pack_token_pair` merges meeting `min_frequency >= 3` up to `default_token_budget` (`16,384` by default), assigning IDs `1028+`.
* **Stratified Split & Token Ocean (`prepare_training_ocean`):** Streams tokenized files with `<EOS>` (`3`) delimiters, partitions **10 balanced validation blocks** (~10% held-out validation, `9,435,951` train / `1,048,439` val on the Dec 2, 2026 corpus), shuffles `~65,536`-token blocks globally to eliminate document-ordering autocorrelation, and persists `core/database/embedded_data.bin`.
* **Vocab Checksum:** `compute_vocabulary_checksum` calculates a deterministic 64-bit FNV-1a signature serialized with the `AXVK` + `BPE1` table in `vocab.axiom` and stamped into `AxiomWeightHeader` (`AXIOM_V2`).

### Layer 3: Async Host Streaming & Seam Preservation (`Optimizer`)
* **Files:** [optimizer.hpp](../core/include/optimizer.hpp), [optimizer.cpp](../core/util/optimizer.cpp).
* **Architecture:** `Portion` reads binary slices from `embedded_data.bin` into pinned RAM (`16 MB` pool) feeding `ChunkRingBuffer<4>` (`64 MB` ring ceiling) and `LockFreeSPSCRingBuffer` queues.
* **Zero Boundary Loss:** As chunks advance, `token_seam_carry` carries the trailing `1024 - 1` tokens across sequential reads so training batches never slice a `1024`-token context abruptly across chunk seams.

### Layer 4: Neural Execution & CUDA Runtime (`AI` & `cuda_transfer.dll`)
* **Files:** [ai.hpp](../core/include/ai.hpp), [ai.cpp](../core/src/ai.cpp), [training.cpp](../core/src/training.cpp), [interface.cpp](../core/src/interface.cpp), [main.cpp](../core/src/main.cpp).
* **Dual-Path Engine Clarity:**
  1. **Active Training & Chat Engine (`weights.axiom`):** 4-layer Causal SwiGLU transformer (`2048D`, `32` Q / `8` KV GQA heads, `6144` FFN, learnable RMSNorm `gamma`, tied output projection, KV-cached autoregressive `step_trained_transformer` inference).
  2. **24-Layer Memory-Mapped Loader (`axiom.axiom`):** `load_axiom_model_mmap` zero-copy maps `64`-byte `AxiomModelConfig` (`"XIOM"` v2) 24-layer GQA models from `core/models/` via Win32 `MapViewOfFile`.
* **Verified Dec 2, 2026 Training Behavior:** On 25 asset files (`10,484,371` tokens), end-to-end RAM usage stays at **`173.91 MB`** process / **`7,253 MB` free VRAM** (`12,281.50 MB` total), training at **`16,905–17,309 tok/s`** and lowering loss `73%` by Step `32,000` (`Loss 2.6679`, `Val 3.0041` / `~20.2` PPL).

### Layer 5: C ABI & Process Boundaries (`axiom_core.dll`)
* **Files:** [axiom_c_api.cpp](../core/src/axiom_c_api.cpp), [main.cpp](../core/src/main.cpp).
* **Boundary Contract:** `axiom_c_api.cpp` exposes stable C linkage for external hosts and GUIs without tying callers to C++ STL ABI layouts. In interactive/CLI usage (`app.exe`), `restore_brain` validates both file existence and `AXIOM_V2` vocabulary checksum before permitting chat or training resumption.

---

## 4. Visual Reference

For conceptual illustrations of CUDA's software-to-hardware mapping and memory hierarchy layers, see:
- [cuda_software_to_hardware_mapping.png](./ref/cuda_software_to_hardware_mapping.png)
- [memory_hierarchy_latency_tradeoffs.png](./ref/memory_hierarchy_latency_tradeoffs.png)
- [cognitive_architecture_pipeline.jpg](./ref/cognitive_architecture_pipeline.jpg)
