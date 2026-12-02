<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 04 — CUDA & Tensor Cores Compute

> **Updated as of 2nd December 2026.** Documents Project Axiom's NVIDIA Ada Lovelace (`sm_89`) compute kernels in [core/src/CUDA/kernel/](../core/src/CUDA/kernel/), CUTLASS v4.8.0 `64x64x32` EVT matrix engines, and live RTX 4080 Tensor Core telemetry from [output.md](../output.md).

---

## 1. Massive Thread Parallelism Without Python Dispatch Overhead

Single-stream CPUs are built for sequential branching; modern transformers are dominated by dense matrix-matrix contractions (`GEMM`), elementwise nonlinear activations, and causal attention reductions over thousands of dimensions simultaneously.

![CUDA Execution Hierarchy: Grids, Blocks, and Threads](./ref/cuda_execution_hierarchy_grids_blocks_threads.png)

Project Axiom compiles custom CUDA C++ directly into `cuda_transfer.dll` (`sm_89`) using zero runtime JIT wrappers:
- Every kernel reads compile-time geometry invariants from [shared_params.h](../core/include/shared_params.h) (`AXIOM_TOKEN_DIM = 2048`, `AXIOM_NUM_HEADS = 32`, `AXIOM_NUM_KV_HEADS = 8`, `AXIOM_HEAD_DIM = 64`, `AXIOM_FFN_DIM = 6144`, `AXIOM_CONTEXT_WINDOW = 1024`).
- Shared GPU runtime definitions and allocator state live in [gpu_types.cuh](../core/src/CUDA/util/gpu_types.cuh) and [caching_allocator.cu](../core/src/CUDA/util/caching_allocator.cu).

![Thread Blocks to Streaming Multiprocessor Scheduling](./ref/thread_blocks_to_sm_scheduling.png)

---

## 2. Kernel Inventory (`core/src/CUDA/kernel/`)

| Kernel Module | Architectural Role & Verified Implementation Details | Status (Dec 2, 2026) |
| :--- | :--- | :--- |
| [forward_pass.cu](../core/src/CUDA/kernel/forward_pass.cu) | Causal attention, `2048D` embedding gather from `uint32_t` IDs, CUTLASS `64x64x32` EVT BF16/FP32 Tensor Core GEMMs, tied LM projection | **Active Training & Chat** |
| [backward_pass.cu](../core/src/CUDA/kernel/backward_pass.cu) | FP32 Tiled Cross-Entropy forward/backward (`<PAD>`/`<UNK>` masking), two-pass global L2 norm clip (`1.0f`), FP32 master AdamW ($\beta_2=0.95$) | **Active Training** |
| [rmsnorm.cu](../core/src/CUDA/kernel/rmsnorm.cu) | Root-Mean-Square normalization forward/backward (`AXIOM_NORM_EPSILON = 1e-6f`) with learnable zero-decay per-dimension `gamma` | **Active Training & Chat** |
| [rope.cu](../core/src/CUDA/kernel/rope.cu) | Rotary Position Embeddings over `AXIOM_HEAD_DIM = 64` using long-context base `AXIOM_ROPE_THETA = 1000000.0f` | **Active Training & Chat** |
| [swiglu.cu](../core/src/CUDA/kernel/swiglu.cu) | Fused SwiGLU gated activation & analytical Jacobian (`< 3.1e-7` error verified in `test_loss.exe`) over `AXIOM_FFN_DIM = 6144` | **Active Training & Chat** |
| [paged_gqa.cu](../core/src/CUDA/kernel/paged_gqa.cu) | 4:1 Grouped-Query Attention (`32` Q / `8` KV) backed by [paged_cache.hpp](../core/include/paged_cache.hpp) (`2048 x 16 = 32,768` tokens, COW blocks) | **Verified Unit / Modularized** |
| [moe_router.cu](../core/src/CUDA/kernel/moe_router.cu) | Top-2 Sparse Mixture-of-Experts (`config::default_num_experts = 8`) using `1024`-thread shared-memory histogram tiling | **Verified Unit / Modularized** |
| [cuda_graph_capture.cu](../core/src/CUDA/kernel/cuda_graph_capture.cu) | Single-graph capture & replay driven by device-scalar step/position state to eliminate host kernel-launch overhead | **Verified Unit / Modularized** |

---

## 3. CUTLASS v4.8.0 `64x64x32` Tensor Core EVT GEMMs

Linear projections inside Attention (`Q`, `K`, `V`, `O`) and SwiGLU (`Gate`, `Up`, `Down`) represent the vast majority of compute FLOPs:
- Axiom integrates **CUTLASS v4.8.0** headers cleanly using **`64x64x32`** Tensor Core threadblock tiles paired with **Epilogue Visitor Trees (`EVT`)**.
- Fusing scaling/bias/residual epilogues inside registers before committing outputs back to GDDR6 avoids extra intermediate global memory round-trips.
- **Stage 3 Telemetry Benchmark (`app.exe --benchmark` on RTX 4080 Laptop GPU):**
  - **Sustained Compute:** **`61.6 TFLOPs`** (**`91.0%` Model FLOPs Utilization / MFU** against card Tensor Core peak).
  - **Sweep Latency:** **`1.12 ms`**.

---

## 4. Long-Context Mechanics: RMSNorm, RoPE, Fused Causal SDPA & SwiGLU

1. **RMSNorm (`rmsnorm.cu`):** Normalizes activations over `2048D` without mean-centering overhead, stabilizing gradient norms (`|G| 0.66–0.81`) and holding dead neurons to `0.0%–0.1%` across `32,000+` training steps. Per-dimension `gamma` parameters receive gradients but bypass AdamW weight decay.
2. **RoPE (`rope.cu`):** Applies rotary frequency encodings directly in register space (`AXIOM_HEAD_DIM = 64`, $\theta = 10^6$), enabling smooth positional extrapolation across the `1,024`-token training context and `32,768`-token paged KV capacity.
3. **SwiGLU (`swiglu.cu`):** Projects `2048 -> 6144` via paired Gate and Up transforms (`SiLU(Gate) * Up -> Down 2048`). Analytical backward derivatives match centered finite-difference perturbations within **`< 3.1e-7`** in `test_loss.exe`.
4. **Tiled FP32 Cross-Entropy & Logit Reduction:** Computes softmax log-sum-exp normalization in numerically stable FP32 tiles across `AXIOM_VOCAB_SIZE = 151,936`, cleanly zeroing `<PAD>` (`0`) and `<UNK>` (`1`) contributions.

---

## 5. Modularized Scaling Kernels (`PagedGQA`, `MoE`, `CUDA Graphs`, `ATen Tensor`)

To keep the core engine ready for `24`-layer and `3B` scaling without cluttering the active 4-layer dense training loop, four major subsystems live cleanly alongside the main pipeline and are validated in `test.exe` (`600/600`):
- **PagedAttention COW (`paged_gqa.cu`, `paged_cache.hpp`):** `PagedBlockManager` partitions KV storage into `2,048` blocks of `16` tokens (`32,768` max context) with Copy-on-Write page sharing for beam search or shared system prompts.
- **Sparse Top-2 MoE (`moe_router.cu`):** Employs `1024`-thread shared-memory histogram tiling across `8` experts (`config::default_num_experts = 8`) to avoid slow global atomics during token-to-expert routing.
- **CUDA Graphs (`cuda_graph_capture.cu`):** Captures recurring decode/forward sequences into reusable device graphs parameterized via device-resident scalars.
- **ATen-Style Autograd Primitives (`tensor.hpp`):** `Tensor` and `AutogradTape` provide dynamic graph recording tests verified inside `test_ai` (`160/160`).

![CUDA SM Occupancy Calculator](./ref/cuda_sm_occupancy_calculator.png)

---

## 6. Measured End-to-End Inference & Training Throughput (`output.md`)

| Metric | Verified RTX 4080 Measurement | Pipeline Stage |
| :--- | :--- | :--- |
| **Time To First Token (TTFT)** | **`2.0 ms`** | Stage 1 Hardware Telemetry |
| **Hardware Benchmark Decode** | **`552.6 tok/s`** (`1.81 ms/tok`, `315.3 GB/s`) | Stage 1 Hardware Telemetry |
| **BFC Arena Stress Bandwidth** | **`369.3 GB/s`** (`85.5%` peak, `3.69 GB` alloc) | Stage 2 Hardware Telemetry |
| **CUTLASS `64x64x32` Compute** | **`61.6 TFLOPs`** (`91.0%` MFU, `1.12 ms` sweep) | Stage 3 Hardware Telemetry |
| **Active 4L Bulk Training Speed** | **`16,905 – 17,309 tok/s`** | 4-Epoch Dec 2 Run (`10.48M` BPE tokens) |
| **Active Interactive Chat Speed** | **`247.9 – 330.7 tok/s`** | KV-cached `step_trained_transformer` |
