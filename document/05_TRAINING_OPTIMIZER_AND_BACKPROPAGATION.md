<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 05 — Training Optimizer & Backpropagation

> **Updated as of 2nd December 2026.** Documents Project Axiom's active autoregressive transformer backpropagation, FP32 Tiled Cross-Entropy with `<PAD>`/`<UNK>` masking, `16`-step gradient accumulation, global L2 gradient clipping (`1.0f`), FP32 master AdamW ($\beta_2 = 0.95$), and verified 4-epoch convergence in [output.md](../output.md).

---

## 1. Historical Prototype vs. Active Autoregressive Training

Early exploratory prototypes of Project Axiom tested scalar Mean Squared Error (MSE) regression over `32D` embedding slices to verify PCIe streaming mechanics. **As of December 2026**, that prototype path is fully superseded by an end-to-end **Causal Language Modeling pipeline**:

- **Active Model:** `4`-layer Causal SwiGLU Transformer (`config::default_training_layers = 4`, `AXIOM_TOKEN_DIM = 2048`, `32` Q / `8` KV GQA heads, `AXIOM_FFN_DIM = 6144`, tied output projection over `AXIOM_VOCAB_SIZE = 151,936`).
- **Objective Function:** **FP32 Tiled Cross-Entropy Loss** over next-token logits, computing numerically stable log-sum-exp normalization across the `151,936`-entry vocabulary while strictly masking `vocab::PAD` (`0`) and `vocab::UNK` (`1`) targets so padding or invalid IDs contribute zero loss and zero gradient.

---

## 2. Deterministic Initialization & Numerical Hygiene

All trainable tensors initialize cleanly inside bounded uniform Xavier/He intervals defined in [config.hpp](../core/include/config.hpp):

- **Bounds (`config::weight_min` / `weight_max`):** **`±0.0011960399f`** ($\pm\sqrt{3 / \texttt{AXIOM\_FAN\_IN\_DIM}}$, where `AXIOM_FAN_IN_DIM = 2,097,152U`).
- **Deterministic Seeds:** `AXIOM_RANDOMIZER_SEED = 42U` (`shared_params.h`) and `config::random_seed = 1337U` (`config.hpp`).
- **Norm Scale Parameters:** Learnable per-dimension RMSNorm `gamma` vectors (`attention_scale[2048]`, `feedforward_scale[2048]`, `final_scale[2048]`) initialize safely and receive zero weight decay during optimizer updates.

---

## 3. Backward Pass, Gradient Accumulation & AdamW (`training.cpp` & `backward_pass.cu`)

Training stability across long `1,024`-token contexts relies on five coordinated mechanisms implemented in [training.cpp](../core/src/training.cpp) and [backward_pass.cu](../core/src/CUDA/kernel/backward_pass.cu):

| Mechanism | Verified Configuration / Behavior | Purpose |
| :--- | :--- | :--- |
| **Cross-Entropy Masking** | Masks `vocab::PAD` (`0`) and `vocab::UNK` (`1`); FP32 tiled log-softmax | Prevents padding skew and overflows across `151,936` logits |
| **Analytical SwiGLU Backward** | Exact Jacobian (`< 3.1e-7` vs. FP64 finite diff in `test_loss.exe`) | Accurate gradient flow through gated `6144`-wide MLPs |
| **Recency Weighting** | `recency_weight` ($\text{lag}^{-3/4}$ scaling parity) | Balanced token weighting parity without unstable spikes |
| **Gradient Accumulation** | `config::default_grad_accum = 16` micro-steps per optimizer update | Smooths effective batch statistics within single-GPU VRAM |
| **Global L2 Gradient Clipping** | Two-pass L2 norm reduction clipped at `config::max_gradient_norm = 1.0f` | Caps outlier gradient shocks (`|G|` holds cleanly in `0.66–0.81`) |
| **FP32 Master AdamW** | `learning_rate = 0.0003f`, `adamw_beta2 = 0.95f`, zero-decay `gamma` | Preserves sub-ULP parameter updates even when activations run in BF16 |

> **Clarification on Checkpoint State (No `optimizer.axiom`):** AdamW first/second moment buffers live purely inside GPU VRAM (`CachingAllocator`) during training runs and are cleanly released on exit. Project Axiom does **not** emit an `optimizer.axiom` file; disk persistence consists exclusively of `weights.axiom` (`AXIOM_V2` + `TXF3`) and `vocab.axiom` (`AXVK` + `BPE1`).

---

## 4. Analytical Gradient Verification (`test_loss.exe`: `4 / 4`)

Before trusting live training loss curves, [test_loss](../core/Makefile) verifies every mathematical derivative against high-precision baselines:

1. **Differential Loss Check:** Confirms directional sensitivity and finite-step decrease.
2. **SwiGLU Analytical Jacobian Check:** Matches analytical backward derivatives against centered finite differences with maximum error **`< 3.1e-7`**.
3. **Multi-Step Telemetry Check:** Validates accumulation, norm tracking, and step updates across consecutive iterations.
4. **Cross-Entropy Forward/Backward FP64 Parity & Masking:** Verifies CUDA tiled FP32 cross-entropy logits and gradients against a double-precision (`FP64`) reference implementation, plus exact masking of `<PAD>` and `<UNK>` positions.

---

## 5. Stratified Split, Shuffled Ocean & Dec 2, 2026 Convergence Log

From a raw `25`-file corpus under [core/asset_sample/](../core/asset_sample/), `Parser::prepare_training_ocean` eliminates ordering bias before training starts:
1. **Tokenization:** Byte-Level BPE produces **`10,484,371` total tokens** (`16,384` active vocabulary slots, `16,128` merges, **`0 <UNK>`**, `25` `<EOS>` delimiters).
2. **Stratified Validation Holdout:** Splits **`10` balanced blocks** into **`9,435,951` train tokens** and **`1,048,439` held-out validation tokens**.
3. **Global Block Shuffle:** Permutes **`144`** blocks of `~65,536` tokens (`9,436,092` shuffled training tokens = `36.0 MB`) into `core/database/embedded_data.bin`, streamed via `ChunkRingBuffer<4>` (`173.91 MB` process RAM, `7,253.00 MB` free VRAM).

| Checkpoint Milestone | Step / 36,860 | Train Loss | Rolling Avg | Validation Loss | Grad Norm `\|G\|` | Dead Neurons | Throughput (Elapsed) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Epoch 1 Complete** | `9,215` (25%) | `3.6837` | `7.7251` | `3.9137` | `0.73` | `0.0%` | `16,905 tok/s` (`9m 19s`) |
| **Epoch 2 Complete** | `18,430` (50%) | `3.0405` | `6.0137` | `3.2907` | `0.81` | `0.1%` | `17,186 tok/s` (`18m 21s`) |
| **Epoch 3 Complete** | `27,645` (75%) | `2.6340` | `4.7759` | `3.0507` | `0.66` | `0.1%` | `17,309 tok/s` (`27m 14s`) |
| **Epoch 4 Logged Point** | `32,000` (87%) | **`2.6679`** | `—` | **`3.0041`** (`~20.2` PPL) | `0.67` | `0.1%` | **`17,306 tok/s`** |

- **Convergence Health:** Validation loss descends monotonically from `3.9137 -> 3.2907 -> 3.0507 -> 3.0041` alongside training loss (`-73%` vs. uniform `ln(16384) ≈ 9.70` baseline), proving generalization on unseen text with near-zero (`0.1%`) neuron death and tightly bounded gradients (`0.66–0.81`).
- **Hardware Interrupt Controls (`main.cpp`):** Pressing `[S]` commits `weights.axiom` immediately, `[R]` resets parameters to seeded chaotic state, and `[Q]` triggers clean atomic save-and-quit.
