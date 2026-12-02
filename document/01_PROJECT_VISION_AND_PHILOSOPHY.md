<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 01 — Project Vision & Philosophy

> **Updated as of 2nd December 2026.** Reflects the Byte-Level BPE (`0 <UNK>`), `2048D` / `1024`-context Causal SwiGLU transformer, `AXIOM_V2` checkpoint verification, and verified RTX 4080 training runs in [output.md](../output.md).

---

## 1. Why Project Axiom Exists

Modern AI tooling often conceals simple hardware mechanics beneath megabytes of Python abstractions, runtime JIT overhead, and opaque framework state. When latency spikes, VRAM fragments, or tokenizers silently drop unknown text into `<UNK>`, engineers frequently lack visibility below the framework boundary.

**Project Axiom** takes the opposite path: **software built from scratch around silicon limits.**

1. **Zero Framework Runtime:** Written purely in standard **C++20** and **CUDA C++** (`sm_89` Ada Lovelace + CUTLASS v4.8.0 headers). No `PyTorch`, `libtorch`, `Transformers`, or external Python inference servers.
2. **Every Byte Accounted For:** From `uint32_t` Byte-Level BPE token IDs on NVMe disk, through `16 MB` pinned write-combined host pools, across PCIe Gen4 DMA into `2048`-dimensional BF16/FP32 tensors in VRAM, every allocation and kernel launch is explicit.
3. **Deterministic Reproducibility:** Given fixed seeds (`AXIOM_RANDOMIZER_SEED = 42`, `config::random_seed = 1337`), uniform Xavier/He initialization bounds (`±0.0011960399f`, i.e., `±sqrt(3 / 2097152)`), and locked checkpoints (`AXIOM_V2`), the engine executes bit-reproducible training and `Temp 0.00` greedy decoding across runs.

---

## 2. The Core Engineering Thesis: Eliminate PCIe & Vocabulary Bottlenecks

Two classic bottlenecks dominate local AI systems: moving massive floating-point activations across PCIe and losing corpus fidelity through brittle word splitting or mismatched vocabularies. Project Axiom solves both at the representation layer:

### A. 1024x PCIe Bandwidth Compression (`uint32_t` IDs In, `2048D` BF16 Out)

Rather than streaming pre-embedded float vectors from CPU RAM to GPU VRAM:
- The host pipeline (`Parser` + `Optimizer`) streams **compact 4-byte `uint32_t` token IDs** (`AXIOM_CONTEXT_WINDOW = 1024` tokens $\Rightarrow$ **`4.00 KB`** per context window).
- On the GPU side, the embedding kernel gathers `1024 x 2048 x 2 bytes (BF16)` = **`4,194,304 bytes (4.00 MB)`** (or `8.00 MB` in FP32) inside high-bandwidth VRAM.
- On an RTX 4080 Laptop GPU (`369.3 GB/s` measured sustained VRAM bandwidth), expanding `4 KB` over PCIe into `4 MB` inside HBM/GDDR6 keeps Tensor Cores fed without starving on host-to-device memory copies.

### B. Zero-`<UNK>` Multimodal Byte-Level BPE (`[0 .. 151,935]`)

Earlier prototypes split text on whitespace and dropped unseen inflections into `<UNK>`. As of December 2, 2026:
- Text tokens occupy `[772 .. 151,039]` inside the global `151,936`-slot vocabulary (`AXIOM_VOCAB_SIZE = 151936U`).
- Slots `772..1027` permanently encode all **256 raw byte values (`0x00..0xFF`)**, guaranteeing **0 `<UNK>` tokens** across arbitrary ASCII, UTF-8 text, punctuation, mathematics, and source code.
- Native **Byte-Level BPE (`BPE1`)** learns merges (`default_min_frequency = 3`, `default_token_budget = 16384` active slots by default) above `1028`, producing **100% lossless round-trip encode/decode**.
- Multimodal tokens share the same integer space seamlessly: Visual `[4..259]`, Video `[260..515]`, Acoustic `[516..771]`, plus reserved chat/control slots (`<|endoftext|>=151643`, `<|im_start|>=151644`, `<|im_end|>=151645`).

---

## 3. Cryptographic & Structural Safety Guarantees

Silent weight/tokenizer mismatches corrupt gradients or emit nonsense with zero warning. Project Axiom enforces hard structural contracts:

- **64-bit FNV-1a Vocabulary Checksum (`AXIOM_V2`):** `AxiomWeightHeader` (`64 bytes`) embeds `uint64_t vocabulary_checksum` alongside layer geometry (`layers`, `dim`, `ffn`, `vocab_size`). Loading `weights.axiom` against an incompatible `vocab.axiom` fails fast with an explicit mismatch diagnostic and non-zero exit code rather than corrupting chat or resumed training.
- **Hard Compile-Time Geometry Assertions:** [shared_params.h](../core/include/shared_params.h) validates `AXIOM_NUM_HEADS * AXIOM_HEAD_DIM == AXIOM_TOKEN_DIM` (`32 * 64 == 2048`), `AXIOM_NUM_HEADS % AXIOM_NUM_KV_HEADS == 0` (`4:1` GQA ratio), and `AXIOM_VOCAB_SIZE` boundaries at compile time via `static_assert`.
- **Two-Stage Masked Cross-Entropy & Global L2 Clipping:** The loss kernel masks `<PAD>` (`0`) and `<UNK>` (`1`) targets cleanly, accumulates gradients over `16` micro-steps (`default_grad_accum = 16`), clips global gradient norms at `1.0f`, and updates FP32 master parameters with AdamW ($\beta_2 = 0.95$).

---

## 4. Operational Simplicity: One Engine, Four Modes

Axiom compiles into standalone binaries (`app.exe`, `axiom_core.dll`, `cuda_transfer.dll`) controlled through either an interactive console menu (`[1] Chat`, `[2] Run Tests`, `[3] Telemetry HUD`, `[4] Bulk Training`, `[5] Exit`) or deterministic CLI flags:

- **Chat & Sampling (`--chat`):** Restores `weights.axiom` + `vocab.axiom` (verifying `AXIOM_V2` checksums) and streams tokens via KV-cached `step_trained_transformer` (`Top-K = 40`, `Top-P = 0.9`, `Temp = 0.7`) at `247.9–330.7 tok/s`.
- **Bulk Ingestion & Training (`--bulk [epochs]`):** Scans `core/asset_sample/` (or `--data`), builds Byte-Level BPE (`0 <UNK>`), partitions a 10-block stratified held-out validation set, writes a globally block-shuffled uint32 token ocean to `core/database/embedded_data.bin`, and trains via `ChunkRingBuffer<4>` at `16,905–17,309 tok/s`.
- **Hardware Telemetry (`--benchmark`):** Runs a 3-stage diagnostic sweep (TTFT / decode latency, BFC arena memory bandwidth, and CUTLASS `64x64x32` Tensor Core compute throughput — hitting `61.6 TFLOPs` / `91.0%` MFU on an RTX 4080 Laptop GPU).
- **Verification (`--test`):** Executes all `600` core tests across `11` suites (`test.exe --test`), paired with `test_loss.exe` (`4/4` numerical & analytical Jacobian parity tests).

---

## 5. Philosophy on Current Status vs. Future Scaling (December 2, 2026)

Project Axiom distinguishes clearly between **production-verified active paths** and **modularized scaling blocks**:
- **Verified Active Path:** Byte-Level BPE ingestion, 4-layer Causal SwiGLU + tied LM head training (`Loss 2.6679`, `Val 3.0041` on Dec 2, 2026), `XIOM` v2 24-layer GQA memory-mapped inference loader, and `600/600` + `4/4` test coverage.
- **Built & Tested Modules Ready for Training Integration:** PagedAttention COW KV allocator (`PagedBlockManager`), Sparse Top-2 MoE (`moe_router.cu`), CUDA Graph capture (`cuda_graph_capture.cu`), and ATen-style `Tensor`/`AutogradTape` primitives ([tensor.hpp](../core/include/tensor.hpp)).

Every figure and mechanism documented across Chapters `02` through `12` maps directly to audited files under [core/](../core/).
