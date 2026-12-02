<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Project Axiom — Comprehensive Technical Documentation Index

> **Status & Accuracy Date:** Updated **as of 2nd December 2026**. Synchronized with the Byte-Level BPE (`0 <UNK>`) tokenizer, `AXIOM_V2` (`vocab.axiom` 64-bit checksum) weight serialization, `2048D` / `1024`-context Causal SwiGLU transformer, `600/600` (`test.exe`) + `4/4` (`test_loss.exe`) passing test suite, and RTX 4080 training/telemetry runs recorded in [output.md](../output.md). For the top-level project summary, see [README.md](../README.md).

---

## Welcome to Project Axiom's Engineering Blueprint

**Project Axiom** is an independent, deterministic, multimodal AI inference and training engine authored from first principles in **C++20** and raw **CUDA C++** without third-party ML runtime dependencies (`PyTorch`, `libtorch`, `HuggingFace`, or Python inference backends).

Every architectural layer—byte-level Byte-Pair Encoding (`BPE1` over `AXVK`), lock-free host ring-buffer streaming, write-combined PCIe DMA transfers, stream-ordered GPU BFC arena caching, custom CUDA kernels (RMSNorm, RoPE $\theta = 10^6$, SwiGLU, Flash-style causal attention, tiled FP32 cross-entropy, CUTLASS v4.8.0 FP32/BF16 Tensor Core GEMMs, Paged GQA KV cache, Top-2 Sparse MoE, CUDA Graphs), and atomic `AXIOM_V2` / `TXF3` binary persistence—is implemented cleanly under [core/](../core/).

---

## Core Architecture Map

| Subsystem | Verified Implementation | Primary Headers / Sources |
| :--- | :--- | :--- |
| **Compile-Time Geometry** | `151,936` vocab (`2048D`), `1024` train context, `32` Q / `8` KV heads (`64D` head), `6144` SwiGLU FFN, `24` max layers | [shared_params.h](../core/include/shared_params.h), [config.hpp](../core/include/config.hpp) |
| **Multimodal Tokenizer** | Byte-Level BPE (`772..1027` raw bytes + `1028+` merges, `0 <UNK>`), packed `[4..771]` media slots, `64`-bit FNV-1a vocab checksum | [parser.hpp](../core/include/parser.hpp), [parser.cpp](../core/util/parser.cpp) |
| **Host Streaming & Split** | `4,194,304` `uint32_t` RAM pool (`16 MB`), `ChunkRingBuffer<4>`, `LockFreeSPSCRingBuffer`, 10-block stratified val split, `1024`-tok `token_seam_carry` | [optimizer.hpp](../core/include/optimizer.hpp), [optimizer.cpp](../core/util/optimizer.cpp) |
| **GPU Execution & Training** | Active 4-layer Causal SwiGLU + tied LM head; 24-layer GQA `XIOM` v2 mmap inference; AdamW ($\beta_2=0.95$, clip `1.0`, `16`-step accum) | [ai.hpp](../core/include/ai.hpp), [ai.cpp](../core/src/ai.cpp), [training.cpp](../core/src/training.cpp), [interface.cpp](../core/src/interface.cpp) |
| **CUDA Kernels & Memory** | `CachingAllocator` (stream-event-deferred BFC), `pinned_alloc`, CUTLASS v4.8.0 `64x64x32` EVT GEMMs, RMSNorm, RoPE, SwiGLU, Paged GQA, MoE, CUDA Graphs | [gpu_types.cuh](../core/src/CUDA/util/gpu_types.cuh), [caching_allocator.cu](../core/src/CUDA/util/caching_allocator.cu), [forward_pass.cu](../core/src/CUDA/kernel/forward_pass.cu), [backward_pass.cu](../core/src/CUDA/kernel/backward_pass.cu) |
| **Weight & Vocab Persistence** | `AXIOM_V2` (`64 B` header w/ vocab checksum) + `TXF3` (`0x54584633`) transformer blocks; `AXVK` + `BPE1` `vocab.axiom`; `XIOM` v2 mmap | [config.hpp](../core/include/config.hpp), [ai.cpp](../core/src/ai.cpp), [parser.cpp](../core/util/parser.cpp) |
| **CLI, C ABI & Ingestion** | Interactive menu (`1..5`), headless CLI (`--chat`, `--bulk`, `--benchmark`, `--test`), `axiom_core.dll` C API, media/PDF/text ingest | [main.cpp](../core/src/main.cpp), [axiom_c_api.cpp](../core/src/axiom_c_api.cpp), [identifier.cpp](../core/util/identifier.cpp) |

---

## Chapter Map & Reading Guide

| Chapter | Title & Verified Focus | Document |
| :--- | :--- | :--- |
| **01** | **Project Vision & Philosophy** — Zero-framework determinism, `0 <UNK>` Byte-Level BPE, PCIe bottleneck design, current Dec 2026 milestones | [01_PROJECT_VISION_AND_PHILOSOPHY.md](./01_PROJECT_VISION_AND_PHILOSOPHY.md) |
| **02** | **System Architecture & Pipeline** — End-to-end ingestion, `Parser` BPE ocean prep, `Optimizer` ring buffers, active training vs. `XIOM` mmap stack | [02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md](./02_SYSTEM_ARCHITECTURE_AND_PIPELINE.md) |
| **03** | **Memory Hierarchy & PCIe DMA** — `4 KB` token-ID DMA vs. `4 MB` BF16 gather, `pinned_alloc` vs. `pinned_alloc_readback`, `CachingAllocator` BFC arena | [03_MEMORY_HIERARCHY_AND_PCIE_DMA.md](./03_MEMORY_HIERARCHY_AND_PCIE_DMA.md) |
| **04** | **CUDA & Tensor Cores Compute** — CUTLASS v4.8.0 `64x64x32` EVT GEMMs, RoPE/SwiGLU/RMSNorm kernels, Paged GQA, Top-2 MoE, CUDA Graphs | [04_CUDA_AND_TENSOR_CORES_COMPUTE.md](./04_CUDA_AND_TENSOR_CORES_COMPUTE.md) |
| **05** | **Training Optimizer & Backprop** — FP32 Tiled Cross-Entropy (`<PAD>`/`<UNK>` mask), SwiGLU analytical Jacobian, `16`-step grad accum, FP32 master AdamW | [05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md](./05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md) |
| **06** | **Weight Persistence Specification** — `AXIOM_V1` (`56 B`), `AXIOM_V2` (`64 B` + 64-bit vocab checksum), `TXF3`, `AXVK`/`BPE1`, `XIOM` v2 mmap, atomic swap | [06_WEIGHT_PERSISTENCE_SPECIFICATION.md](./06_WEIGHT_PERSISTENCE_SPECIFICATION.md) |
| **07** | **Multimodal Tokenizer & Inference** — Byte-Level BPE (`[772..151,039]`), packed media slots `[4..771]`, KV-cached `step_trained_transformer`, sampling | [07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md](./07_MULTIMODAL_TOKENIZER_AND_INFERENCE.md) |
| **08** | **CLI Manual & Operations** — Interactive menu `[1..5]`, all CLI flags (`--chat`, `--bulk`, `--benchmark`, `--test`, `--archive`, `--purge`), C API | [08_CLI_MANUAL_AND_OPERATIONS.md](./08_CLI_MANUAL_AND_OPERATIONS.md) |
| **09** | **Verification & Test Suite** — `600/600` (`test.exe` across 11 suites), `4/4` (`test_loss.exe`), `test_forward_backward.exe` CUDA isolation | [09_VERIFICATION_AND_TEST_SUITE.md](./09_VERIFICATION_AND_TEST_SUITE.md) |
| **10** | **Mathematical Foundations & Physics** — `2048D` vector geometry, RoPE $\theta = 10^6$, SwiGLU calculus, Cross-Entropy, bit-exact Rewind Test | [10_MATHEMATICAL_FOUNDATIONS_AND_PHYSICS.md](./10_MATHEMATICAL_FOUNDATIONS_AND_PHYSICS.md) |
| **11** | **Roadmap & Scaling V2** — Completed Phases `0..7` (Dec 2, 2026) and next horizons (MoE/Graph wiring, `3B` scaling, multi-GPU, Spector) | [11_ROADMAP_AND_SCALING_V2.md](./11_ROADMAP_AND_SCALING_V2.md) |
| **12** | **Public Launch & Announcement Kit** — Verified engineering messaging, benchmark proofs, technical launch FAQ | [12_PUBLIC_LAUNCH_AND_ANNOUNCEMENT_KIT.md](./12_PUBLIC_LAUNCH_AND_ANNOUNCEMENT_KIT.md) |

---

## Specialized Guides & Reference Designs

| Document | Purpose & Summary | Location |
| :--- | :--- | :--- |
| **AI Developer Context** | Fast-path architectural & invariant reference (`shared_params.h`, `config.hpp`, memory contracts, build targets) for contributors and agents | [AI_CONTEXT.md](./AI_CONTEXT.md) |
| **Training Data & Stream Pipeline** | Detailed engineering breakdown of asset ingestion, BPE construction, stratified validation split, shuffled token ocean, and `ChunkRingBuffer<4>` | [training_structure.md](./training_structure.md) |
| **Efficient Model Training** | Practical compute, VRAM, mixed-precision, gradient-accumulation, and step-budget guidelines anchored to Axiom's hardware profile | [efficient_model_training.md](./efficient_model_training.md) |
| **First Training Phase Roadmap** | Milestone progression from early prototype ingestion to verified 4-epoch December 2, 2026 convergence (`Loss 2.6679`, `Val 3.0041`) | [roadmap_to_first_training_phase.md](./roadmap_to_first_training_phase.md) |
| **Nuclear Detection Scenario** | Domain case study demonstrating Axiom's sparse multimodal tokenization & edge deterministic telemetry framing | [nuclear_detection_scenario.md](./nuclear_detection_scenario.md) |
| **Spector Agent Blueprint** | Standalone 3-tier Windows AI agent architecture (`MCP` Server / Client / Host over `axiom_core.dll`) designed alongside Axiom | [Spector.md](./plan/Spector/Spector.md) |

---

## Visual Diagram Library (`document/ref/` & `document/plan/Spector/`)

All reference diagrams reside in [document/ref/](./ref/) (plus the Spector blueprint diagram in [document/plan/Spector/](./plan/Spector/)):

| Category | Diagram Files |
| :--- | :--- |
| **Binary, Memory & CPU Limits** | [byte_and_bits_structure.png](./ref/byte_and_bits_structure.png), [powers_of_two_hardware_table.png](./ref/powers_of_two_hardware_table.png), [binary_combination_growth_curve.png](./ref/binary_combination_growth_curve.png), [cpu_architecture_32bit_vs_64bit_limits.png](./ref/cpu_architecture_32bit_vs_64bit_limits.png) |
| **GPU Hierarchy & Memory** | [gpu_memory_hierarchy_pyramid.jpg](./ref/gpu_memory_hierarchy_pyramid.jpg), [memory_hierarchy_latency_tradeoffs.png](./ref/memory_hierarchy_latency_tradeoffs.png), [gpu_graphics_rendering_pipeline.png](./ref/gpu_graphics_rendering_pipeline.png) |
| **CUDA Execution & Pointers** | [cuda_software_to_hardware_mapping.png](./ref/cuda_software_to_hardware_mapping.png), [cuda_execution_hierarchy_grids_blocks_threads.png](./ref/cuda_execution_hierarchy_grids_blocks_threads.png), [cuda_grid_block_thread_hierarchy.jpg](./ref/cuda_grid_block_thread_hierarchy.jpg), [thread_blocks_to_sm_scheduling.png](./ref/thread_blocks_to_sm_scheduling.png), [cuda_sm_occupancy_calculator.png](./ref/cuda_sm_occupancy_calculator.png), [cuda_pointer_lifecycle_and_hazards.png](./ref/cuda_pointer_lifecycle_and_hazards.png) |
| **Neural Topology & Determinism** | [single_perceptron_binary_model.png](./ref/single_perceptron_binary_model.png), [artificial_neuron_perceptron_model.jpg](./ref/artificial_neuron_perceptron_model.jpg), [neural_network_mlp_layers_diagram.png](./ref/neural_network_mlp_layers_diagram.png), [neural_network_token_dimension_topology.png](./ref/neural_network_token_dimension_topology.png), [hierarchical_feature_representation.jpg](./ref/hierarchical_feature_representation.jpg), [traditional_vs_machine_learning_paradigm.png](./ref/traditional_vs_machine_learning_paradigm.png), [ai_ml_deep_learning_venn_diagram.jpg](./ref/ai_ml_deep_learning_venn_diagram.jpg), [ai_ml_deep_learning_comparison.jpg](./ref/ai_ml_deep_learning_comparison.jpg), [ai_ml_nn_dl_taxonomy_diagram.png](./ref/ai_ml_nn_dl_taxonomy_diagram.png), [cognitive_architecture_pipeline.jpg](./ref/cognitive_architecture_pipeline.jpg), [the_rewind_test_determinism_vs_randomness.jpg](./ref/the_rewind_test_determinism_vs_randomness.jpg) |
| **System Plans** | [Spector.jpg](./plan/Spector/Spector.jpg) |

---

## Build Artifacts & Workspace Paths

Anchored to `core_dir` via [core/Makefile](../core/Makefile) and [core/src/main.cpp](../core/src/main.cpp):

- **Executables & Shared Libraries (`core/build/`):**
  - `core/build/app.exe` — Primary interactive & headless CLI application (linked against `cuda_transfer.dll`).
  - `core/build/cuda_transfer.dll` — Compiled CUDA `sm_89` compute, CUTLASS GEMM, backward pass, and telemetry library.
  - `core/build/axiom_core.dll` — Exported C-ABI shared library (`axiom_create`, `axiom_generate`, `axiom_vocab_size`, streaming token callbacks).
  - `core/build/test.exe` — Main unit & integration runner (**600 / 600 tests** across 11 suites via `--test`).
  - `core/build/test_loss.exe` — Analytical gradient, Jacobian, and FP64 cross-entropy parity verifier (**4 / 4 suites**).
  - `core/build/test_forward_backward.exe` — CUDA forward/backward pipeline isolation test binary.
- **Persistent State Directories (`core/`):**
  - `core/training/` — Active checkpoints: `weights.axiom` (`AXIOM_V2` + `TXF3`) and `vocab.axiom` (`AXVK` + `BPE1`).
  - `core/database/` — `embedded_data.bin` (globally block-shuffled uint32 token ocean).
  - `core/models/` — Pre-tracked directory (`.gitkeep`) reserved for `XIOM` v2 mmap models (`axiom.axiom`, `axiom3b.axiom`, `axiom_vocab.axiom`).
  - `core/asset_sample/` — Default raw corpus ingestion root.
