<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 07 — Multimodal Tokenizer & Inference Engine

> **Updated as of 2nd December 2026.** Documents the active unified `151,936`-slot vocabulary (`AXIOM_VOCAB_SIZE`), native Byte-Level BPE (`0 <UNK>`), multimodal decompression/compression codecs, `2048D` BF16/FP32 VRAM gather, KV-cached autoregressive generation (`step_trained_transformer`), and PagedAttention block management.

---

## 1. Unified Multimodal Pipeline Overview

Rather than running disconnected tokenizer binaries per modality, Project Axiom processes text, documents, imagery, video, and audio inside a single integer vocabulary `[0 .. 151,935]` defined in [config.hpp](../core/include/config.hpp) and [parser.hpp](../core/include/parser.hpp):

```text
  Raw Corpus / Interactive Prompt
        |
        +--> [Files on Disk] --> Identifier::identify_directory (magic bytes + extension)
        |                              |
        |                              +--> decompress_document (TXT, MD, PDF)
        |                              +--> decompress_image    (RGB frames -> [4..259] / [260..515])
        |                              +--> Decompressor Audio  (PCM -> [516..771])
        |
        +--> [Raw UTF-8 String] -------> Parser::encode_byte_tokens (Byte-Level BPE, 0 <UNK>)
                                               |
                                               v
                             1024 x uint32_t Context Window (4.00 KB DMA)
                                               |
                                               v
                             GPU Gather -> 1024 x 2048D BF16/FP32 Tensor (4.00 MB VRAM)
                                               |
                                               v
                             4-Layer Causal SwiGLU / 24-Layer GQA XIOM Transformer
                                               |
                                               v
                             Logits -> Top-K / Top-P / Temp Sampler -> Token ID
                                               |
                                               +--> [772..151039] decode_byte_tokens -> Console / C ABI
                                               +--> [4..259]      CompressImage -> 24-bit .bmp
                                               +--> [516..771]    CompressAudio -> 16-bit .wav
```

---

## 2. The `151,936`-Slot Multimodal Codebook (`namespace vocab`)

Exact partition boundaries enforced across [shared_params.h](../core/include/shared_params.h) and [config.hpp](../core/include/config.hpp):

| Slot Range | Capacity | Modality / Partition | Encoding Semantics |
| :--- | :--- | :--- | :--- |
| **`[0 .. 3]`** | `4` | **Control Tokens** | `vocab::PAD = 0`, `vocab::UNK = 1`, `vocab::BOS = 2`, `vocab::EOS = 3` |
| **`[4 .. 259]`** | `256` | **Visual Codebook** | Quantized discrete visual byte/patch values |
| **`[260 .. 515]`** | `256` | **Video Codebook** | Quantized discrete video frame values |
| **`[516 .. 771]`** | `256` | **Acoustic Codebook** | Discrete PCM amplitude quantization slots |
| **`[772 .. 1,027]`** | `256` | **BPE Raw Byte Primitives** | Locked byte values `0x00 .. 0xFF` (`Parser::register_base_bytes`) |
| **`[1,028 .. 151,039]`** | `150,012` | **Learned BPE Merges** | Subword/word/phrase merges (`train_from_counts`, `default_token_budget = 16,384`) |
| **`[151,040 .. 151,551]`** | `512` | **Expansion Reserved** | Future latent/codebook slots |
| **`151,643..151,645`** | `3` | **Chat Framing Tokens** | `<|endoftext|> = 151643`, `<|im_start|> = 151644`, `<|im_end|> = 151645` |

---

## 3. Native Byte-Level BPE (`0 <UNK>` Lossless Tokenization)

Replaced whitespace word-splitting in [parser.cpp](../core/util/parser.cpp) with native Byte-Level BPE:

1. **Base Byte Primitives (`772..1027`):** `Parser::register_base_bytes` registers all `256` single-byte states before scanning any corpus. Every possible UTF-8 character, Unicode punctuation mark, number, or code symbol already exists as an atomic byte ID.
2. **Pre-Tokenization & Frequency Training (`split_pre_tokens`, `train_from_counts`):** Splits input text cleanly and merges frequent adjacent pairs (`pack_token_pair`, `default_min_frequency = 3`) up to `default_token_budget` (`16,384` active slots in the Dec 2, 2026 corpus: `16,128` merges + `256` bytes = `16,384`, producing **`10,484,371` tokens** with **`0 <UNK>`**).
3. **Priority-Ordered Encoding (`encode_byte_tokens`):** Applies learned `BytePairMerge` ranks deterministically, preserving exact leading spaces (`" University"`, `" Physics"`) and subword morphology.
4. **Vocab Serialization & 64-Bit Integrity (`vocab.axiom`):** Persisted in `AXVK` (v1) + trailing `BPE1` format; `Parser::compute_vocabulary_checksum` generates a 64-bit FNV-1a checksum verified against `AxiomWeightHeader` (`AXIOM_V2`) on every load.

---

## 4. Learnable Embedding Table (`151,936 x 2048`) & VRAM Gather

- **Geometry:** $V \times D = 151,936 \times 2,048$ elements (`AXIOM_VOCAB_SIZE x AXIOM_TOKEN_DIM`).
- **PCIe Amplification:** Uploading a `1,024`-token prompt requires `4.00 KB` over PCIe DMA; GPU lookup produces `4.00 MB` (`BF16`) or `8.00 MB` (`FP32`) inside GDDR6 (`369.3 GB/s` sustained stress bandwidth).
- **Initialization:** Uniform `±0.0011960399f` (`±sqrt(3 / 2097152)`), seeded deterministically via `AXIOM_RANDOMIZER_SEED = 42U` / `config::random_seed = 1337U`.

---

## 5. Autoregressive Inference & Sampling (`--chat`)

### A. Active KV-Cached 4-Layer Causal SwiGLU (`step_trained_transformer`)

When running `app.exe --chat` or [axiom_c_api.cpp](../core/src/axiom_c_api.cpp):
1. `restore_brain` validates `vocab.axiom` (`AXVK` + `BPE1`) and `weights.axiom` (`AXIOM_V2` checksum match + `TXF3` layers).
2. Prompt tokens prefill once and update cached Key/Value slices via `AI::step_trained_transformer` (`AI::forward_transformer_step` / `AI::generate`).
3. **Sampling Parameters (`config.hpp`):**
   - `default_temperature = 0.7f` (`Temp 0.00` performs greedy argmax; `Temp 0.70` breaks greedy loops cleanly in observed chat runs)
   - `default_top_k = 40`, `default_top_p = 0.9f`, `default_max_new_tokens = 512`
4. **Measured Chat Throughput (`output.md`):** **`247.9 – 330.7 tok/s`** locally on RTX 4080 Laptop GPU, with hardware prefill benchmark TTFT at **`2.0 ms`** and decode sweep at **`552.6 tok/s`**.

### B. 24-Layer `XIOM` v2 Memory-Mapped Path (`axiom.axiom`)

`AI::load_axiom_model_mmap` zero-copy maps `64`-byte `AxiomModelConfig` (`0x4D4F4958U` `"XIOM"` v2) `24`-layer (`32` Q / `8` KV GQA) checkpoints from `core/models/` via Win32 `MapViewOfFile`.

---

## 6. Multimodal Output Codecs & Paged KV Cache

- **Visual Output (`CompressImage` — [compress_image.hpp](../core/include/compressor/compress_image.hpp)):** Maps `[4..259]` tokens into 24-bit uncompressed `.bmp` containers with lossless round-trip verification (`test_decompressor`: `74/74`).
- **Acoustic Output (`CompressAudio` — [compress_audio.hpp](../core/include/compressor/compress_audio.hpp)):** Maps `[516..771]` tokens into 16-bit linear PCM `.wav` RIFF containers.
- **PagedAttention KV Allocation (`PagedBlockManager` — [paged_cache.hpp](../core/include/paged_cache.hpp)):** Organizes up to `2,048` physical `16`-token KV pages (`32,768` max context) with Copy-on-Write (COW) prefix sharing validated across `test_inference` (`86/86`).
