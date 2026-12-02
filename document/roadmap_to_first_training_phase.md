<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# First Training Phase: Architecture Evolution & Specialization Blueprint

> **Updated as of 2nd December 2026.** Documents how Project Axiom completed its foundational architectural transition—evolving past early single-layer `32D` prototypes into a verified **Causal SwiGLU Transformer (`2048D`, `1024`-ctx, Byte-Level BPE, `17,306 tok/s`)**—and outlines domain specialization (`x86_64` / systems) on this production baseline.

---

## 1. Completed Transition: Prototype -> Active December 2026 Engine

Earlier planning targeted overcoming four scaling gaps (`300 tok/s` throughput, word-splitting fragmentation, missing Transformer attention + SwiGLU depth, and unbatched compute). **As of December 2, 2026, every foundational prerequisite is live and exceeded:**

| Dimension | Early Plan Baseline | Verified Active Engine (Dec 2, 2026) |
| :--- | :--- | :--- |
| **Tokenization** | Whitespace dictionary (`1,024D`, manual pre-seed needed) | Native **Byte-Level BPE** (`[772..1027]` raw bytes + `[1028+]` merges, **`0 <UNK>`**) in [parser.cpp](../core/util/parser.cpp) |
| **Core Model** | Planned `1024D`, `256`-ctx paired blocks | **`2048D`**, **`1024`-token** context, `32` Q / `8` KV GQA, `6144` SwiGLU FFN (`4L` active / `24L` `XIOM` v2 mmap) |
| **Compute Throughput** | Target `4,000 tok/s` (`~35h` per `500M` tok) | **`16,905 – 17,309 tok/s`** actual training (`10.48M` tok x `4` epochs in `~36m`), **`61.6 TFLOPs` (`91.0%` MFU)** |
| **VRAM & Host Footprint** | Estimated `~4.5 GB` / `12 GB` VRAM | **`173.91 MB`** process RAM; **`7,253.00 MB` free / `12,281.50 MB` total VRAM** |
| **Loss Verification** | Planned MSE / softmax parity | **FP32 Tiled Cross-Entropy** (`<PAD>`/`<UNK>` mask) + **`test_loss.exe` `4/4`** + **`Loss 2.6679 (-73%)`**, **`Val 3.0041`** |

---

## 2. How the Four Historical Gaps Were Resolved

1. **Gap 1 — Paired Causal Attention + SwiGLU (`forward_pass.cu`, `rmsnorm.cu`, `rope.cu`, `swiglu.cu`):**
   - Full causal GQA attention (relational routing) paired with gated SwiGLU (`6144` width) and RoPE ($\theta = 10^6$), stacked `4` layers deep for active training and `24` layers via `XIOM` v2 mmap.
2. **Gap 2 — Zero-Fragmentation Byte-Level BPE (`parser.cpp`):**
   - Eliminated `<UNK>` drops cleanly without brittle hardcoded token tables; frequent multi-character opcodes, registers, mathematical symbols, and leading spaces merge automatically (`min_frequency >= 3`, `16,384` default budget, `0 <UNK>`).
3. **Gap 3 — Saturated CUTLASS Tensor Cores (`cuda_transfer.dll`):**
   - CUTLASS v4.8.0 `64x64x32` EVT GEMMs combined with `pinned_alloc` (`4.00 KB` DMA -> `4.00 MB` VRAM gather) and `16`-step gradient accumulation achieve `61.6 TFLOPs` (`91.0%` MFU) and `17.3k tok/s` training speed.
4. **Gap 4 — Stratified Validation & Shuffled Token Ocean (`prepare_training_ocean`):**
   - Prevents epoch memorization bias via a 10-block held-out validation split and global `~65,536`-token block permutation stored in `core/database/embedded_data.bin`.

---

## 3. Executing a Domain-Specialized Run (e.g., x86_64 Assembly / C++ Systems)

With the engine complete, specializing on a curated corpus (`x86_64` NASM with `; [INTENT]` / `; [VAR]` bridges, or C++/CUDA kernels) executes directly via verified CLI flags ([08_CLI_MANUAL_AND_OPERATIONS.md](./08_CLI_MANUAL_AND_OPERATIONS.md)):

```powershell
# Place curated .asm / .nasm / .md / .cpp files into core/asset_sample/ (or custom folder)
.\core\build\app.exe --bulk 4 `
  --data "path/to/curated_corpus" `
  --weights "core/training/domain_weights.axiom" `
  --vocab "core/training/domain_vocab.axiom" `
  --min-freq 3 --lr 0.0003 --target-loss 2.2 --archive
```

- **Byte Safety on Assembly Mnemonics:** Punctuation (`[rax + 32]`, `0x5f3759df`, newlines, indentation) never turns into `<UNK>`; recurring mnemonics (`movss`, `vfmadd231ps`) automatically promote into single BPE IDs in `domain_vocab.axiom`.
- **Safe Checkpoint Binding (`AXIOM_V2`):** `domain_weights.axiom` locks its `64`-bit FNV-1a checksum to `domain_vocab.axiom`, enabling instant isolated chat testing:
  ```powershell
  .\core\build\app.exe --chat --weights "core/training/domain_weights.axiom" --vocab "core/training/domain_vocab.axiom"
  ```

---

## 4. Milestone Status Checklist (As of 2nd December 2026)

- [x] **Milestone 1:** Lossless Byte-Level BPE (`772..1027` raw bytes + merges, `0 <UNK>`) + `AXVK`/`BPE1` serialization in [parser.cpp](../core/util/parser.cpp).
- [x] **Milestone 2:** `4.00 KB` DMA -> `4.00 MB` `2048D` VRAM gather + CUTLASS v4.8.0 `64x64x32` EVT GEMMs (`61.6 TFLOPs`).
- [x] **Milestone 3:** Full 4-layer Causal SwiGLU + RoPE + RMSNorm + FP32 Tiled Cross-Entropy forward/backward (`test_loss.exe` `4/4`, `test.exe` `600/600`).
- [x] **Milestone 4:** Stratified 10-block validation holdout + globally shuffled token ocean + 4-epoch convergence verification (`Loss 2.6679`, `Val 3.0041` at `17,306 tok/s`).
- [ ] **Next Scaling Milestone:** Expose `--vocab-budget <N>`, UTF-8 multi-byte callback buffering, cosine LR scheduling, and `>100M`-token domain pre-training across `8–24` layers.
