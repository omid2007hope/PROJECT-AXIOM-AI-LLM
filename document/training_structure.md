<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Domain-Specific Expert Training Architecture & Execution Blueprint

> **Updated as of 2nd December 2026.** Synchronized with Project Axiom's **C++20 / CUDA `sm_89`** Causal SwiGLU architecture (`2048D`, `1024`-ctx, `32` Q / `8` KV GQA, `6144` FFN), native Byte-Level BPE (`0 <UNK>`), and verified **RTX 4080 Laptop (`12 GB` GDDR6)** performance metrics in [output.md](../output.md).

---

## 1. Executive Summary & Core Philosophy

An artificial intelligence model reflects the entropy and consistency of its corpus. Feeding raw container noise, duplicated sludge, or mismatched formats wastes finite `2048`-dimensional capacity. Under desktop GPU limits, clean corpus design paired with bare-metal throughput produces sharp convergence cleanly:

```text
  [PHASE 1: EXPERT BOUNDARY] -> [PHASE 2: CORPUS EXTRACTION] -> [PHASE 3: BPE + STRATIFIED SPLIT] -> [PHASE 4: 4L/24L SWIGLU TRAINING]
   Single cohesive domain        Markdown, code, extracted PDF    Byte-Level BPE (min_freq>=3,        16-step accum, L2 clip 1.0,
   (C++/CUDA, Physics, ASM)      (decompress_document/image)      0 <UNK>) + 10-block Val Holdout     AdamW beta2=0.95 (17.3k tok/s)
```

---

## 2. Phase 1: Defining the Domain Boundary (`12 GB` VRAM Reality)

On a single **NVIDIA GeForce RTX 4080 Laptop GPU** (`12,281.50 MB` GDDR6, `192-bit` `432 GB/s` bus, holding **`7,253.00 MB` free VRAM** during active 4-layer `2048D` training), focused specialization beats sprawling generalist training:

| Domain Option | Focus Area | Clean Inputs | Strength in Axiom (`0 <UNK>` BPE) |
| :--- | :--- | :--- | :--- |
| **Option A: Systems & CUDA** | C++20 & NVIDIA CUDA | `.cpp`, `.hpp`, `.cu`, `.cuh`, `.md` | Exact byte primitives preserve templates, hex constants, and braces |
| **Option B: Physics & Math** | Continuum & analytical physics | Cleaned `.md`, extracted PDF (`decompress_document.cpp`) | Equations and prose share `[772..151,039]` vector space seamlessly |
| **Option C: Stylistic Prose** | Narrative / technical writing | Curated UTF-8 books / essays | Long `1,024`-token sliding window + `token_seam_carry` maintains narrative coherence |
| **Option D: Assembly / ISA** | x86_64 NASM or PTX | Commented `.asm`, `.nasm`, `.ptx` | High-frequency opcodes & registers merge automatically (`min_freq >= 3`) |

---

## 3. Phase 2: Data Gathering & Corpus Extraction

* **Bulk Scale Target:** Clean text corpora from `~25 MB` (`~10.5M` tokens, trained 4 epochs in `~36 min` at `17,306 tok/s`) up to `100–500 MB` (`~125M` tokens in ~2–3 hours per epoch on RTX 4080).
* **Format Discipline:**
  * Strip build folders, `.git/`, compiled `.obj`/`.dll` binaries, and un-annotated compiler dumps before copying corpora into [core/asset_sample/](../core/asset_sample/) (or pass `--data <dir>`).
  * Compressed PDFs/images/audio route through [identifier.cpp](../core/util/identifier.cpp) and native extractors ([02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md](./02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md)) so entropy stays linguistic/structural rather than container-compressed noise.

---

## 4. Specialization Case Study: Bare-Metal Assembly (ISA)

Training clean assembly within `AXIOM_CONTEXT_WINDOW = 1024` benefits from three practices:
1. **Dialect Isolation:** Keep x86_64 NASM/Intel separate from AArch64 or PTX so syntax priors never cross-contaminate registers.
2. **Intent-to-Opcode Annotation:** Annotate subroutines (`; [INTENT] ...`, `; [VAR] ...`) so causal attention binds natural language reasoning directly to register/memory instructions.
3. **Byte-Level BPE Compaction (`vocab.axiom`):** Unlike brittle word splitters that turned unseen assembly syntax into `<UNK>`, Axiom's Byte-Level BPE (`[772..1027]` bytes + `[1028+]` merges) tokenizes every operand and hex literal with **`0 <UNK>`**, automatically merging common mnemonics (`mov`, `rax`, `xmm0`, `syscall`) once frequency hits `--min-freq` (default `3`).

---

## 5. Phase 3: Preprocessing, Stratified Split & Token Ocean (`Parser`)

When running `.\core\build\app.exe --bulk`, [parser.cpp](../core/util/parser.cpp) executes three automated hygiene stages:
1. **Lossless Pre-Tokenization (`split_pre_tokens` + `register_base_bytes`):** Preserves leading spacing (`" University"`), punctuation, numbers, and UTF-8 bytes without vocabulary drops.
2. **Merge Budget Pruning (`default_min_frequency = 3`, `default_token_budget = 16,384`):** Only pairs occurring `>= 3` times claim merge slots in `vocab.axiom` (`AXVK` + `BPE1`); ultra-rare strings still encode losslessly via base bytes (`[772..1027]`).
3. **Stratified Holdout + Global Block Shuffle (`prepare_training_ocean`):** Reserves `10` balanced held-out validation blocks (`9,435,951` train / `1,048,439` val on the Dec 2, 2026 run) and globally shuffles `~65,536`-token blocks (`36.0 MB` `embedded_data.bin`), preventing sequential file-order memorization.

---

## 6. Phase 4: Multi-Epoch Causal SwiGLU Training (Verified Performance)

Active training feeds `ChunkRingBuffer<4>` (`16 MB` pool + `64 MB` ring, `173.91 MB` total RSS) into `4`-layer Causal SwiGLU (`32` Q / `8` KV GQA, RoPE $\theta = 10^6$, `6144` FFN) utilizing CUTLASS v4.8.0 `64x64x32` EVT Tensor Cores (`61.6 TFLOPs` / `91.0%` MFU):

* **Numerical Stability:** `16`-step gradient accumulation (`default_grad_accum = 16`), two-pass global L2 gradient clipping (`1.0f`), FP32 Tiled Cross-Entropy (`<PAD>`/`<UNK>` masking), and FP32 master AdamW (`lr = 0.0003f`, `beta2 = 0.95f`, zero-decay RMSNorm `gamma`).
* **Verified RTX 4080 Benchmark (`output.md` Dec 2, 2026):**
  * **Sustained Speed:** **`16,905 – 17,309 tok/s`** (`36,860` steps over `4` epochs on `10.48M` tokens).
  * **Loss Curve:** Dropped **73%** to **`Loss 2.6679`**, **`Val 3.0041`** (`~20.2` PPL) by Step `32,000`, holding `|G| = 0.67` and `Dead = 0.1%`.
* **Checkpoints:** Saves atomic `AXIOM_V2` (`64 B` header w/ 64-bit vocab checksum + `TXF3` layers) into `core/training/weights.axiom` — with runtime controls `[S]` Save, `[R]` Reset, `[Q]` Save & Quit ([08_CLI_MANUAL_AND_OPERATIONS.md](./08_CLI_MANUAL_AND_OPERATIONS.md)).

---

## 7. Multimodal Slots Inside `AXIOM_VOCAB_SIZE = 151,936`

Because modalities already inhabit disjoint ID partitions ([07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md](./07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md)):
* **Text / Code / Math (`[772..151,039]`):** Production active path via Byte-Level BPE (`0 <UNK>`).
* **Visual / Video (`[4..259]`, `[260..515]`):** Quantized pixel/patch tokens + lossless 24-bit `.bmp` synthesis (`CompressImage`).
* **Acoustic (`[516..771]`):** Discrete PCM quantization slots + 16-bit `.wav` synthesis (`CompressAudio`).
* **Staged Execution Order:** Prove convergence on Text/Code first (`--bulk` + `--chat`), monitor `Val` vs. `Loss`, archive clean batches (`--archive`), and layer specialized visual/acoustic streams only once `24`-layer `XIOM` scaling and latent codecs are engaged cleanly.
