<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 12 — Public Launch & Announcement Kit

> **Updated as of 2nd December 2026.** All engineering metrics, test totals (`600/600` + `4/4`), tokenizer specifications (`Byte-Level BPE`, `0 <UNK>`), and RTX 4080 numbers below reflect verified runs recorded in [README.md](../README.md) and [output.md](../output.md).

---

## 1. LinkedIn / Long-Form Technical Announcement

**Hook:** Modern AI isn't magic—it's matrix multiplications, normalized gradients, and clean data flowing across physical memory buses. **Project Axiom** proves you can build an entire multimodal training and inference engine from scratch in **C++20** and **NVIDIA CUDA** without a single line of PyTorch or Python runtime bloat.

### Verified Engineering Highlights (As of December 2, 2026)

* **Zero Framework Runtime:** Compiled directly into `app.exe`, `cuda_transfer.dll` (`sm_89`), and `axiom_core.dll` (`C ABI`). Zero Python, zero libtorch, zero GC stalls.
* **CUTLASS v4.8.0 `64x64x32` EVT Tensor Cores:** Hits **`61.6 TFLOPs`** (**`91.0%` Model FLOPs Utilization**) on an RTX 4080 Laptop GPU, paired with **`369.3 GB/s`** (`85.5%` peak) sustained memory bandwidth in the stream-event-deferred `CachingAllocator` BFC arena.
* **1024x PCIe Amplification via `pinned_alloc`:** Streams only **`4.00 KB`** of `uint32_t` token IDs per `1,024`-token context window over write-combined pinned DMA, gathering **`4.00 MB`** (`1024 x 2048D` BF16) inside GDDR6 VRAM.
* **Lossless Multimodal Byte-Level BPE (`0 <UNK>`):** Unified `151,936`-slot vocabulary packing Visual (`[4..259]`), Video (`[260..515]`), Acoustic (`[516..771]`), `256` raw UTF-8 bytes (`[772..1027]`), and native BPE merges (`1028+`). Zero dropped characters across code, markdown, and science corpora.
* **Cryptographic Checkpoint Integrity (`AXIOM_V2`):** `64`-byte checkpoint headers store a `64`-bit FNV-1a vocabulary checksum matching `vocab.axiom` (`AXVK` + `BPE1`), failing fast on incompatible weight/tokenizer pairs instead of emitting silent garbage.
* **Real Convergence on Consumer Silicon:** Trained `4`-layer Causal SwiGLU (`2048D`, `32` Q / `8` KV GQA, `6144` FFN) over `10.48M` BPE tokens (`9.44M` train / `1.05M` stratified held-out val) at **`16,905–17,309 tok/s`** while consuming just **`173.91 MB` host RAM** — reducing cross-entropy loss **73%** to **`2.6679`** (**`Val 3.0041`**, `~20.2` PPL) and serving local KV-cached chat at **`247.9–330.7 tok/s`** (**`2.0 ms` TTFT** / `552.6 tok/s` benchmark decode).
* **Exhaustively Verified:** **`600 / 600`** automated tests passing across `11` suites (`test.exe --test`), plus **`4 / 4`** analytical SwiGLU Jacobian (`< 3.1e-7`) and FP64 Cross-Entropy parity checks (`test_loss.exe`).

Read the full architecture index in [00_INDEX.md](./00_INDEX.md) and live benchmarks in [output.md](../output.md).

---

## 2. X (Twitter) Launch Summary

Introducing **Project Axiom**: an end-to-end multimodal LLM training & inference engine built from scratch in **C++20 + NVIDIA CUDA** (`sm_89`). Zero Python. Zero PyTorch.

- `61.6 TFLOPs` (`91.0%` MFU) via CUTLASS v4.8.0 `64x64x32` EVT Tensor Cores
- `369.3 GB/s` (`85.5%` peak) stream-event-deferred BFC VRAM arena
- `4.00 KB` PCIe token DMA -> `4.00 MB` `2048D` BF16 VRAM gather (`1,024` ctx)
- Native Byte-Level BPE (`0 <UNK>`, `151,936` multimodal slots)
- `AXIOM_V2` 64-bit vocab checksum verification + atomic checkpoints
- Live RTX 4080 run: `10.48M` tokens, Loss `2.6679 (-73%)`, Val `3.0041`, `17,306 tok/s`, `173.91 MB` RAM, chat at `248–331 tok/s`
- `600 / 600` core tests + `4 / 4` analytical Jacobian/FP64 loss parity tests passing

Full blueprint & logs: [README.md](../README.md) | [output.md](../output.md)

---

## 3. Technical Community Summary (Show HN / r/MachineLearning / r/CUDA / r/cpp)

**Title:** Project Axiom: Bare-Metal Multimodal Transformer Training & Inference in C++20 and CUDA (CUTLASS EVT, Byte-Level BPE, `0 <UNK>`)

I built **Project Axiom** from scratch in C++20 and CUDA (`sm_89`) to explore training and running multimodal transformers directly against hardware limits with zero ML framework runtime.

### Key Architectural Choices

1. **PCIe Bottleneck Elimination:** Instead of transferring host-computed embeddings, `ChunkRingBuffer<4>` stages `16 MB` pooled `uint32_t` token streams using `cudaHostAllocWriteCombined` (`pinned_alloc`) and `1,023`-token `token_seam_carry`. Only `4.00 KB` (`1,024 x 4 B`) crosses PCIe per window; GPU gather expands it to `4.00 MB` (`2048D` BF16) inside GDDR6.
2. **Stream-Event-Deferred BFC Arena:** `CachingAllocator` avoids `cudaMalloc`/`cudaFree` stalls by recycling slabs only after async CUDA stream events verify consumer completion, sustaining `369.3 GB/s` (`85.5%` RTX 4080 Laptop peak) with `0` leaks.
3. **Native Byte-Level BPE (`0 <UNK>`) + Stratified Ocean:** Replaces word splitting with raw `[772..1027]` byte primitives plus learned `1028+` merges, builds 10 balanced held-out validation blocks, and shuffles `~65,536`-token blocks into `embedded_data.bin`.
4. **CUTLASS v4.8.0 + Numerically Checked Autograd:** Active 4-layer Causal SwiGLU + RoPE ($\theta = 10^6$) + RMSNorm ($\epsilon = 10^{-6}$) + FP32 Tiled Cross-Entropy (`<PAD>`/`<UNK>` mask) + 16-step accumulation + two-pass L2 clip (`1.0`) + FP32 master AdamW ($\beta_2=0.95$). All derivatives verified against FP64 references (`test_loss.exe`: `4/4`).
5. **`AXIOM_V2` Safety:** `64`-byte checkpoint headers verify a 64-bit FNV-1a digest of `vocab.axiom` (`AXVK` + `BPE1`) on every load so mismatched weights and tokenizers fail immediately.

Docs Index: [00_INDEX.md](./00_INDEX.md) | Developer Context: [AI_CONTEXT.md](./AI_CONTEXT.md)
