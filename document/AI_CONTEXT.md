<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Project Axiom — AI Context Injection & System Primer

> **Updated as of 2nd December 2026.** Synchronized with Byte-Level BPE (`0 <UNK>`), `AXIOM_V2` 64-bit vocabulary checksums, `2048D` / `1024`-context Causal SwiGLU, `600/600` (`test.exe --test`) + `4/4` (`test_loss.exe`) verified suites, and RTX 4080 runs in [output.md](../output.md).

---

## 1. System Identity & Verified Toolchain

**Project Axiom** is an independent, bare-metal multimodal training and inference engine built from scratch in **C++20** and **CUDA C++** without third-party ML frameworks (`PyTorch`, `libtorch`, `ONNX`, or Python runtimes).

* **Target OS & Workspace:** Windows (`PowerShell`), workspace anchored to `core_dir` via [core/Makefile](../core/Makefile) and [main.cpp](../core/src/main.cpp).
* **GPU Architecture:** NVIDIA Ada Lovelace (`sm_89`), RTX 4080 Laptop GPU (`12,281.50 MB` GDDR6, `192-bit` bus, `432 GB/s` theoretical peak; `369.3 GB/s` sustained stress bandwidth, `61.6 TFLOPs` / `91.0%` MFU via CUTLASS v4.8.0 `64x64x32` EVT).
* **Emitted Binaries (`core/build/`):** `app.exe`, `cuda_transfer.dll`, `axiom_core.dll` (`C ABI`), `test.exe`, `test_loss.exe`, `test_forward_backward.exe`.

---

## 2. Engineering Rules & Naming Invariants

1. **Simplicity & Minimal Diffs:** Cleanest direct implementation; edit only targeted lines; preserve existing comments/docstrings.
2. **Identifier Discipline:** Avoid abbreviations (`decompress_document`, not `docm_doc`); keep identifiers concise (`<= 3` words where practical).
3. **Resource & State Safety:** No silent leaks across host RAM, write-combined pinned memory, or `CachingAllocator` BFC VRAM slabs; release stream-ordered handles cleanly.
4. **Verification Gate:** Never declare core changes done without running `.\core\build\test.exe --test` (**`600/600`** across 11 suites) and `.\core\build\test_loss.exe` (**`4/4`**).

---

## 3. Canonical Architectural Facts (`shared_params.h` & `config.hpp`)

### 3.1 Model & Hardware Constants
* `AXIOM_VOCAB_SIZE = 151,936` (`AXIOM_TOKEN_DIM = 2048`, `AXIOM_CONTEXT_WINDOW = 1024`, `AXIOM_FFN_DIM = 6144`)
* `AXIOM_NUM_HEADS = 32` Q heads, `AXIOM_NUM_KV_HEADS = 8` KV heads (`4:1` GQA, `AXIOM_HEAD_DIM = 64`), `AXIOM_ROPE_THETA = 1,000,000.0f`, `AXIOM_NORM_EPSILON = 1e-6f`
* `AXIOM_Weight_LAYERS = 24` (`XIOM` v2 mmap max depth); active training default: `config::default_training_layers = 4`
* `AXIOM_PAGED_TOTAL_BLOCKS = 2048`, `AXIOM_PAGED_BLOCK_SIZE = 16` (`32,768` max paged KV context)
* Initialization bounds: `±0.0011960399f` (`±sqrt(3 / 2097152)`), seeds `AXIOM_RANDOMIZER_SEED = 42U` / `config::random_seed = 1337U`

### 3.2 Unified Codebook (`namespace vocab`) & Byte-Level BPE (`0 <UNK>`)
* `[0..3]`: `PAD=0`, `UNK=1`, `BOS=2`, `EOS=3`
* `[4..259]`: Visual (`256`), `[260..515]`: Video (`256`), `[516..771]`: Acoustic (`256`)
* `[772..151,039]`: Text/BPE (`772..1027` raw bytes `0x00..0xFF` via `Parser::register_base_bytes`, `1028+` learned `BytePairMerge` merges, `default_min_frequency = 3`, `default_token_budget = 16,384`)
* `[151,040..151,551]`: Expansion; `151643..151645`: `<|endoftext|>`, `<|im_start|>`, `<|im_end|>`

### 3.3 Streaming Memory, Training & Persistence
* **PCIe Amplification:** `pinned_alloc` (write-combined) transfers `1,024` `uint32_t` IDs (`4.00 KB`) across PCIe; GPU gather reads `4.00 MB` (`BF16`) inside GDDR6. `pinned_alloc_readback` handles cacheable D2H loss/norm readback.
* **Host Streaming (`Optimizer`):** `16.00 MB` pool (`4,194,304` IDs) + `64.00 MB` `ChunkRingBuffer<4>` + `LockFreeSPSCRingBuffer` + `token_seam_carry` over `core/database/embedded_data.bin` (globally shuffled `~65,536`-token blocks from 10-block stratified split).
* **Training Objective:** FP32 Tiled Cross-Entropy masking `<PAD>` (`0`) and `<UNK>` (`1`), analytical SwiGLU Jacobian (`< 3.1e-7` error), `16`-step gradient accumulation, two-pass global L2 clip (`1.0f`), FP32 master AdamW (`lr = 0.0003f`, `beta2 = 0.95f`, zero weight decay on RMSNorm `gamma`).
* **Persistence (`core_dir`-anchored):**
  * `core/training/weights.axiom`: `LegacyWeightHeader` (`AXIOM_V1`, `56 B`) or `AxiomWeightHeader` (`AXIOM_V2`, `64 B` w/ 64-bit FNV-1a `vocabulary_checksum`) + `TXF3` (`0x54584633`) layers. Hard load-time rejection on checksum mismatch. **No `optimizer.axiom` file exists** (AdamW moments live in VRAM during training).
  * `core/training/vocab.axiom`: `AXVK` (v1) + trailing `BPE1` merge table.
  * `core/models/.gitkeep`: Directory for `AxiomModelConfig` (`"XIOM"` v2, `64 B`, `24L` GQA) mapped via `load_axiom_model_mmap` (`MapViewOfFile`).

---

## 4. Verified Directory Map

```text
PROJECT-AXIOM/
├── README.md                              # Comprehensive Dec 2, 2026 technical reference
├── output.md                              # Live Dec 2, 2026 RTX 4080 training/telemetry logs
├── document/                              # 00_INDEX..12 + guides + ref/ diagrams + plan/Spector/
└── core/
    ├── Makefile                           # Builds app.exe, cuda_transfer.dll, axiom_core.dll, test.exe, test_loss.exe
    ├── include/                           # shared_params.h, config.hpp, parser.hpp, optimizer.hpp, ai.hpp, paged_cache.hpp, tensor.hpp, telemetry.hpp, compressor/compress_{image,audio}.hpp, decompressor/decompress_*.hpp
    ├── src/
    │   ├── main.cpp, ai.cpp, training.cpp, interface.cpp, axiom_c_api.cpp
    │   └── CUDA/
    │       ├── kernel/                    # forward_pass.cu, backward_pass.cu, rmsnorm.cu, rope.cu, swiglu.cu, paged_gqa.cu, moe_router.cu, cuda_graph_capture.cu
    │       └── util/                      # gpu_types.cuh, caching_allocator.cu, memory_allocation.cu, telemetry.cu
    ├── util/                              # identifier.cpp, parser.cpp, optimizer.cpp, decompressor/decompress_*.cpp, compressor/compress_*.cpp
    ├── training/                          # weights.axiom, vocab.axiom
    ├── models/                            # .gitkeep + XIOM v2 mmap models
    ├── database/                          # embedded_data.bin
    ├── asset_sample/                      # Default corpus input directory
    └── test/                              # 11 suites (600 tests) + test_loss.exe (4 suites)
```

---

## 5. Status Breakdown (December 2, 2026)

* **Active & Verified in Production Runs:** Byte-Level BPE (`10.48M` tokens, `0 <UNK>`), 4-layer Causal SwiGLU training (`Loss 2.6679 (-73%)`, `Val 3.0041` / `~20.2` PPL at Step `32,000`, `17,306 tok/s`, `173.91 MB` RSS), KV-cached `step_trained_transformer` chat (`247.9–330.7 tok/s`), `XIOM` v2 24-layer mmap loader, `AXIOM_V2` checksum enforcement, `600/600` + `4/4` passing tests.
* **Implemented & Unit-Tested (Modularized for Integration):** `PagedBlockManager` (`paged_gqa.cu`), Top-2 Sparse MoE (`moe_router.cu`), `cuda_graph_capture.cu`, ATen `Tensor`/`AutogradTape` (`tensor.hpp`).

---

## 6. Quick Commands

```powershell
cd "c:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core"
mingw32-make all
.\build\test.exe --test          # 600 / 600 across 11 suites
.\build\test_loss.exe            # 4 / 4 Jacobian & FP64 cross-entropy checks
.\build\app.exe --benchmark      # 3-stage hardware telemetry HUD
.\build\app.exe --bulk           # Byte-Level BPE ingestion + 4-epoch training
.\build\app.exe --chat           # Interactive KV-cached inference (note: --serve is decommissioned)
```
