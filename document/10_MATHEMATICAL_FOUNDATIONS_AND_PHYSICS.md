<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 10 — Mathematical Foundations & Physics

> **Updated as of 2nd December 2026.** Aligns autoregressive cross-entropy mathematics, spectral/gradient-norm stability bounds, RMSNorm/RoPE/SwiGLU operators, Shannon-entropy decompression theory, and **The Rewind Test** with Project Axiom's active `2048D` / `1024`-context architecture (`V = 151,936`).

---

## 1. Autoregressive Next-Token Likelihood & Cross-Entropy Loss

Given a discrete sequence $\mathbf{x} = (x_1, x_2, \dots, x_S)$ up to window length $S = \texttt{AXIOM\_CONTEXT\_WINDOW} = 1024$, the joint sequence probability factorizes via the chain rule:

$$P(x_1, x_2, \dots, x_S) = \prod_{t=1}^S P_\theta(x_t \mid x_{<t})$$

### Causal Masked Objective (`backward_pass.cu` & `test_loss.exe`)

Rather than the early MSE regression experiments over `32D` vectors, active training minimizes **FP32 Tiled Cross-Entropy Loss** across the unified vocabulary ($V = \texttt{AXIOM\_VOCAB\_SIZE} = 151,936$), masking reserved padding and invalid slots (`vocab::PAD = 0`, `vocab::UNK = 1`):

$$\mathcal{L}(\theta) = -\frac{1}{|\mathcal{M}|} \sum_{t \in \mathcal{M}} w_t \log \frac{\exp(z_{t, x_{t+1}})}{\sum_{v=0}^{V-1} \exp(z_{t, v})}, \qquad \mathcal{M} = \{t : x_{t+1} \notin \{\text{PAD}, \text{UNK}\}\}$$

where log-sum-exp stabilization runs in FP32 tiles (`test_loss.exe` verifies exact FP64 forward/backward parity and mask exclusions) and optional `recency_weight` scales positions by $\text{lag}^{-3/4}$ cleanly during weighted objective checks.

---

## 2. Numerical Conditioning, Initialization & Global L2 Clipping

Deep residual networks suffer from exploding or vanishing activations unless spectral variance is preserved across depth:

1. **Bounded Xavier/He Initialization (`config.hpp`):** Embedding and projection tables sample deterministically inside `config::weight_min` / `config::weight_max` = **`±0.0011960399f`** ($\pm\sqrt{3 / \texttt{AXIOM\_FAN\_IN\_DIM}}$, where `AXIOM_FAN_IN_DIM = 2,097,152U`).
2. **Global Two-Pass L2 Norm Clipping:** Accumulating micro-batches over `config::default_grad_accum = 16` steps, Axiom reduces global squared gradient norms $\|g\|_2 = \sqrt{\sum_i g_i^2}$ in two CUDA passes and rescales when $\|g\|_2 > 1.0$ (`config::max_gradient_norm = 1.0f`).
3. **FP32 Master AdamW ($\eta = 3\times 10^{-4}$, $\beta_2 = 0.95$):** First/second moment vectors track empirical gradient velocity and diagonal Fisher curvature in GPU VRAM:
   $$\mathbf{m}_t = \beta_1 \mathbf{m}_{t-1} + (1 - \beta_1)\mathbf{g}_t, \qquad \mathbf{v}_t = \beta_2 \mathbf{v}_{t-1} + (1 - \beta_2)\mathbf{g}_t^2$$
   while learnable RMSNorm scale parameters (`gamma`) receive zero weight decay so channel gain never collapses spuriously.

In the verified December 2, 2026 training log ([output.md](../output.md)), these bounds held gradient norms smoothly within **`|G| = 0.66 – 0.81`** and dead-neuron percentages within **`0.0% – 0.1%`** across `32,000+` steps (`Loss 2.6679`, `Val 3.0041` / `~20.2` perplexity).

---

## 3. Transformer Layer Mathematics (`2048D`, RoPE $\theta = 10^6$, GQA `32/8`, SwiGLU `6144`)

Each residual block interleaves normalization, relational routing, and gated nonlinear transformation:

$$\mathbf{h}' = \mathbf{x} + \text{GQA}\big(\text{RoPE}(\text{RMSNorm}(\mathbf{x}))\big), \qquad \mathbf{y} = \mathbf{h}' + \text{SwiGLU}\big(\text{RMSNorm}(\mathbf{h}')\big)$$

| Operator | Mathematical Definition | Axiom Constants (`shared_params.h`) |
| :--- | :--- | :--- |
| **RMSNorm (`rmsnorm.cu`)** | $\text{RMSNorm}(\mathbf{x}) = \frac{\mathbf{x}}{\sqrt{\frac{1}{D}\sum_{i=1}^D x_i^2 + \epsilon}} \odot \boldsymbol{\gamma}$ | $D = 2048$, $\epsilon = 10^{-6}$ (`AXIOM_NORM_EPSILON`) |
| **RoPE (`rope.cu`)** | Complex rotation per pair $(x_{2j}, x_{2j+1})$ at frequency $\theta^{-2j / d_{\text{head}}}$ | $d_{\text{head}} = 64$, $\theta = 10^6$ (`AXIOM_ROPE_THETA`) |
| **Grouped-Query Attention** | $\text{Softmax}\!\left(\frac{Q K^T}{\sqrt{d_{\text{head}}}} + M_{\text{causal}}\right)V$ shared across $4:1$ Q:KV groups | `32` Q heads, `8` KV heads (`2048D` active `4L` / `24L` mmap) |
| **SwiGLU (`swiglu.cu`)** | $\big(\text{SiLU}(\mathbf{x} W_{\text{gate}}) \odot (\mathbf{x} W_{\text{up}})\big) W_{\text{down}}$ | $F = 6144$ (`AXIOM_FFN_DIM`), `< 3.1e-7` Jacobian error |

---

## 4. Information Theory of Decompression: The Shannon Entropy Trap

Compressing text, pixels, or waveforms via lossless/lossy codecs (PDF `FlateDecode`, JPEG/PNG, MP4, compressed audio) deliberately pushes entropy toward its theoretical uniform ceiling:

$$H(X) = -\sum_{i=1}^{256} p_i \log_2 p_i \;\approx\; 8.0 \text{ bits/byte}, \qquad I(X_t; X_{t+1}) \approx 0$$

Feeding raw compressed containers straight into next-token cross-entropy forces finite weights (`4` to `24` transformer layers) to approximate bitstream entropy decoders rather than semantic or physical structure. Decompressors (`decompress_document.cpp`, `decompress_image.cpp`) strip wrappers upfront, followed by native **Byte-Level BPE (`772..1027` bytes + `1028+` merges, `0 <UNK>`)** so linguistic and numerical co-occurrences preserve mutual information without `<UNK>` blind spots.

---

## 5. Physical Entropy & "The Rewind Test"

Beyond production training, Project Axiom explores the boundary between **seeded deterministic state machines** and **irreducible physical randomness**:

![The Rewind Test: Determinism vs Randomness](./ref/the_rewind_test_determinism_vs_randomness.jpg)

> *"If you can rewind the whole system to one origin — a seed, a singularity, a single initial state — you are not looking at true randomness. You are looking at a generator. Randomness that was actually source-less would not collapse backward onto a point; it would smear into infinitely many unrelated origins."*

- Under fixed seeds (`AXIOM_RANDOMIZER_SEED = 42U`, `config::random_seed = 1337U`), Xavier bounds, and `AXIOM_V2` checkpoints, Axiom executes deterministic greedy trajectories (`Temp 0.00`) that rewind identically across invocations.
- In contrast, sampling hardware noise channels (`std::random_device`) or stochastic nucleus decoding (`Temp 0.70`, `Top-K 40`, `Top-P 0.9`) breaks deterministic attractor cycles (such as observed `Temp 0.00` greedy loops in chat runs) while allowing controlled empirical experiments on silicon jitter predictability.
