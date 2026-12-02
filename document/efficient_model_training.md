<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# High-Density Curated Training Plan: Control-Token Architecture

> **Updated as of 2nd December 2026.** Synchronized with Project Axiom's `151,936`-slot unified codebook (`AXIOM_VOCAB_SIZE`), native Byte-Level BPE (`0 <UNK>`), `2048D` / `1024`-context Causal SwiGLU (`4` active layers / `24` max layers), and verified CLI workflow in [08_CLI_MANUAL_AND_OPERATIONS.md](./08_CLI_MANUAL_AND_OPERATIONS.md).

---

## 1. Core Philosophy

This training strategy complements raw bulk corpora with **High-Density Curated Data** paired with explicit structural markers (**Control Tokens**). Injecting semantic delimiters guides grouped-query causal attention directly onto logical boundaries, steepening early loss convergence across compact runs rather than forcing the network to guess structural transitions over noisy dumps.

---

## 2. Tokenizer Integration in Axiom (`AXIOM_VOCAB_SIZE = 151,936`)

Control markers work best when treated distinctly from ordinary prose tokens:

### Recommended Control Tags (Example: Assembly / Systems Corpus)
* `<|concept_start|>` and `<|concept_end|>`: Delimits a self-contained logical rule.
* `<|rule_register|>`: Anchors attention onto register state changes.
* `<|rule_memory|>`: Anchors attention onto memory addressing and pointers.
* `<|rule_control_flow|>`: Anchors attention onto branches, jumps, and loops.
* `<|commentary|>`: Separates raw instructions from plain-English explanations.

### How Project Axiom Handles Special & Custom Tokens
* **Zero External Framework Required:** Unlike PyTorch/HuggingFace setups that dynamically call `resize_token_embeddings()`, Project Axiom pre-allocates **`AXIOM_VOCAB_SIZE = 151,936`** slots natively in CUDA VRAM (`2048D` BF16/FP32) via [shared_params.h](../core/include/shared_params.h) and [config.hpp](../core/include/config.hpp).
* **Reserved Framing & Expansion Slots:** Built-in chat tags occupy `151643..151645` (`<|endoftext|>`, `<|im_start|>`, `<|im_end|>`), while `[151040..151551]` (`EXPANSION`) reserves `512` expansion slots alongside `[772..151,039]` for native **Byte-Level BPE** (`[772..1027]` raw bytes + `[1028+]` frequent merges, **`0 <UNK>`**).
* **Automatic BPE Compaction:** With `default_min_frequency = 3`, recurring delimiters such as `<|concept_start|>` or `<|rule_register|>` collapse deterministically into single merge tokens inside `vocab.axiom` (`AXVK` + `BPE1`) when repeated across the curated corpus.

---

## 3. Dataset Formatting Specification

Curated `.md` or `.txt` files placed under [core/asset_sample/](../core/asset_sample/) follow a uniform rhythm: *Introduction -> Code -> Marker -> Commentary*:

```text
<|concept_start|>
Moving immediate values into a 32-bit register.
<|code|>
MOV EAX, 42
<|rule_register|>
<|commentary|>
The MOV instruction copies the decimal value 42 directly into EAX.
The destination operand is on the left; the source operand is on the right.
<|concept_end|>
```

Inside each Causal SwiGLU layer (`RMSNorm -> 32Q/8KV GQA + RoPE -> RMSNorm -> 6144D SwiGLU`), Grouped-Query Attention routes relationships between opcode, register (`EAX`), and explanation, while gated SwiGLU transforms that bound representation inside the `1,024`-token context window.

---

## 4. Curriculum Discipline & Axiom's Shuffled Ocean

Notice how [Parser::prepare_training_ocean](../core/util/parser.cpp) works:
- For general multi-domain runs (`app.exe --bulk`), Axiom partitions `10` balanced held-out validation blocks (~10%) and globally shuffles `~65,536`-token blocks into `core/database/embedded_data.bin` to avoid file-order bias.
- For **staged curriculum learning**, feed smaller curated batches sequentially across runs (`AXIOM_V2` checkpoints preserve learned weights safely across stages):
  1. **Stage 1 (Foundational Syntax):** Place core register/arithmetic examples in `core/asset_sample/`, train with `--bulk`, and verify validation descent (`Val`) before archiving via `--archive`.
  2. **Stage 2 (Memory & Pointers):** Add stack/addressing blocks (`<|rule_memory|>`), continuing cleanly from the checksum-verified `weights.axiom` (`AXIOM_V2`) + `vocab.axiom`.
  3. **Stage 3 (Control Flow & Reinforcement):** Train across the combined shuffled corpus (`--epochs 4`) to cement cross-topic generalization.

---

## 5. Hyperparameter Guidance for Small High-Density Corpora

Small, hyper-clean corpora memorize quickly if trained unchecked:

* **Learning Rate (`--lr`):** Active bulk training defaults to `0.0003f` (`16`-step gradient accumulation, global L2 clip `1.0f`, AdamW $\beta_2 = 0.95$). For tiny ultra-dense curated updates (`< 1M` tokens), test lower overrides such as `--lr 0.00005` or `--lr 0.0001` to avoid overshooting narrow loss valleys.
* **Epochs & Early Stopping (`--epochs`, `--target-loss`):** Cap epochs (`2..4`) and monitor held-out `Val` alongside training `Loss`; stop before `Val` begins rising relative to `Loss`.
* **Sampling Evaluation (`--chat`):** After checkpoints commit (`weights.axiom` `AXIOM_V2`), verify unseen prompt synthesis using `Temp 0.70` (`Top-K = 40`, `Top-P = 0.9`) via `.\core\build\app.exe --chat`.
