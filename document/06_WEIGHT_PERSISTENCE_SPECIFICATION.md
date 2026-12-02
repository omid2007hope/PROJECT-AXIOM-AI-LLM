<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 06 — Weight & Vocabulary Persistence Specification

> **Updated as of 2nd December 2026.** Documents the exact binary formats defined in [config.hpp](../core/include/config.hpp), [ai.cpp](../core/src/ai.cpp), [parser.cpp](../core/util/parser.cpp), and [main.cpp](../core/src/main.cpp). Supersedes any older notes referencing hypothetical `AXIOM_W1`, `AXIOM_O1`, or `optimizer.axiom` files, which do not exist in the codebase.

---

## 1. Canonical Persistent File Layout (Anchored to `core_dir`)

All runtime paths are deterministically anchored relative to `core_dir` in [main.cpp](../core/src/main.cpp) so CLI behavior never drifts across launch working directories:

| File / Directory | Binary Format / Magic | Purpose |
| :--- | :--- | :--- |
| `core/training/weights.axiom` | `AxiomWeightHeader` (`AXIOM_V2`, 64 B) or `LegacyWeightHeader` (`AXIOM_V1`, 56 B) + `TXF3` (`0x54584633`) | Embedding/head parameters + 4-layer Causal SwiGLU transformer weights |
| `core/training/vocab.axiom` | `AXVK` (version 1) + trailing `BPE1` merge table | Active multimodal + Byte-Level BPE string-to-ID dictionary & merge ranks |
| `core/database/embedded_data.bin` | Raw contiguous little-endian `uint32_t` stream | Globally block-shuffled `~65,536`-token training ocean (`36.0 MB` for Dec 2 run) |
| `core/models/` (`.gitkeep`) | `AxiomModelConfig` (`0x4D4F4958U` `"XIOM"` v2, 64 B) + FP32/BF16 stacked weights | Tracked directory for `axiom.axiom`, `axiom3b.axiom`, `axiom_vocab.axiom` (`MapViewOfFile` mmap) |

---

## 2. `weights.axiom`: `AXIOM_V2`, `AXIOM_V1` & `TXF3` Serialization

### A. Header Layout (`core/include/config.hpp`)

Project Axiom evolved from `LegacyWeightHeader` (`56 bytes`) to **`AxiomWeightHeader` (`64 bytes`)** to prevent silent vocabulary/checkpoint mismatches:

| Field | `LegacyWeightHeader` (`AXIOM_V1`, 56 B) | `AxiomWeightHeader` (`AXIOM_V2`, 64 B) | Role |
| :--- | :--- | :--- | :--- |
| `magic` | `"AXIOM_V1"` (`8 bytes`) | `"AXIOM_V2"` (`8 bytes`) | Format version discriminator |
| Geometry & Metrics | Core dimensions, step/epoch metadata (`48 bytes`) | Core dimensions, step/epoch metadata (`48 bytes`) | Validates dimensions against `shared_params.h` invariants |
| `vocabulary_checksum` | *Not present* | **`uint64_t`** (`8 bytes`) | **64-bit FNV-1a digest** over active `vocab.axiom` entries + `BPE1` merges |

### B. `TXF3` Transformer Block Format (`core/src/ai.cpp`)

Immediately following the embedding/header section, transformer weights serialize under magic **`TXF3` (`0x54584633`)**:
1. Layer metadata (`layers`, `dim`, `ffn`).
2. `final_scale[dim]` (final pre-LM RMSNorm learnable `gamma`).
3. Per-layer contiguous FP32 arrays (`l = 0 .. layers - 1`):
   - Attention projections: `Q`, `K`, `V`, `O`
   - SwiGLU MLP projections: `Gate`, `Up`, `Down`
   - Learnable RMSNorm scales: `attention_scale[dim]` and `feedforward_scale[dim]`

### C. Strict Load-Time Integrity & `restore_brain` Behavior (`main.cpp` & `ai.cpp`)

- **Hard Vocab Checksum Gate:** Loading an `AXIOM_V2` checkpoint compares the embedded `uint64_t vocabulary_checksum` against `Parser::compute_vocabulary_checksum` computed on the active `vocab.axiom`.
  - **Mismatch Behavior:** Fails fast with an explicit vocabulary-checksum mismatch error (exit code `1` in headless checks), blocking garbage chat decoding or corrupted gradient updates.
- **Explicit Error vs. Missing File Distinction (`restore_brain`):** `restore_brain` distinguishes a missing `weights.axiom` from a corrupt/incompatible checkpoint so transformer load failures are never misreported as `"No checkpoint found"`.
- **Crash-Safe Atomic Commits:** Checkpoints stream to a staged temporary path and flush before replacing `weights.axiom`, ensuring Ctrl+C / `[S]` / `[Q]` interrupts cannot leave half-written headers on disk.

---

## 3. `vocab.axiom`: `AXVK` + Byte-Level BPE (`BPE1`) Specification

Defined in [parser.hpp](../core/include/parser.hpp) and implemented in [parser.cpp](../core/util/parser.cpp):

1. **Primary Dictionary (`AXVK` v1):**
   - Begins with `"AXVK"` header + version `1`.
   - Stores each active token tuple as `[uint32_t length][raw byte sequence][uint32_t token_id]`.
   - Slots `772..1027` preserve all **256 byte primitives** (`register_base_bytes`), guaranteeing deterministic `0 <UNK>` encoding/decoding.
2. **Trailing BPE Merge Table (`BPE1`):**
   - Appends magic `"BPE1"`, `uint64_t merge_count`, and `merge_count` sequential `BytePairMerge` tuples `(left, right, merged)`.
   - On `load_vocabulary`, `rebuild_merge_ranks` reconstructs exact priority-ordered pair lookup tables in $O(M)$ time and verifies/updates the 64-bit vocabulary checksum used by `AXIOM_V2`.

---

## 4. `axiom.axiom` (`XIOM` v2) Memory-Mapped Format (`core/models/`)

For full-depth **`24`-layer** (`AXIOM_Weight_LAYERS = 24U`) GQA inference without duplicating tensors into heap buffers:
- **`AxiomModelConfig` (64 bytes, `config.hpp`):** Identified by `magic = 0x4D4F4958U` (`"XIOM"`), `version = 2U`, encoding vocabulary size, `2048` hidden dimension, `32` Q / `8` KV GQA geometry, `6144` FFN, and `24` layers.
- **`AI::load_axiom_model_mmap` (`ai.cpp`):** Opens the model file via Win32 `MapViewOfFile`, validating header magic/version directly over the mapped virtual address space so OS page caching streams multi-gigabyte slices cleanly on demand.

---

## 5. Summary of Data Lifecycle

1. **Bulk Training Writes:** `core/asset_sample/` $\rightarrow$ `vocab.axiom` (`AXVK` + `BPE1`) + `embedded_data.bin` (`uint32_t` shuffled blocks) $\rightarrow$ `weights.axiom` (`AXIOM_V2` w/ vocab checksum + `TXF3`).
2. **Chat / C-API Reads:** Loads `vocab.axiom` (computes 64-bit FNV-1a checksum) $\rightarrow$ validates & restores `weights.axiom` $\rightarrow$ serves autoregressive tokens cleanly with zero drift across restarts.
