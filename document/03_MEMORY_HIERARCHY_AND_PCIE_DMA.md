<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Chapter 03 — Memory Hierarchy & PCIe DMA

> **Updated as of 2nd December 2026.** Synchronized with [memory_allocation.cu](../core/src/CUDA/util/memory_allocation.cu), [caching_allocator.cu](../core/src/CUDA/util/caching_allocator.cu), [telemetry.cu](../core/src/CUDA/util/telemetry.cu), [optimizer.hpp](../core/include/optimizer.hpp), and live RTX 4080 telemetry from [output.md](../output.md).

---

## 1. The Storage-to-VRAM Latency Chasm

A GPU core running at GHz clock speeds stalls completely whenever it waits on uncached host paging, OS page faults, or small synchronous transfers across the PCIe bus:

![GPU Memory Hierarchy Pyramid](./ref/gpu_memory_hierarchy_pyramid.jpg)

| Tier | Physical Medium | Project Axiom Footprint / Metric (RTX 4080 Laptop) |
| :--- | :--- | :--- |
| **NVMe Disk** | Persistent Storage | `embedded_data.bin` (`36.0 MB` shuffled uint32 ocean for 9.44M tokens) + `weights.axiom` (`AXIOM_V2`) |
| **Host RAM (Page-Locked)** | DDR5 Write-Combined / Pinned | `16.00 MB` streaming pool (`config::ram_buffer_size = 4,194,304` IDs) + `64.00 MB` `ChunkRingBuffer<4>` (`173.91 MB` total process RSS) |
| **PCIe Gen4 Interconnect** | H2D / D2H DMA Engine | **`4.00 KB`** per context window (`1,024` `uint32_t` token IDs) via `pinned_alloc` |
| **GDDR6 VRAM** | Global Device Memory (192-bit, `432 GB/s` peak) | `12,281.50 MB` total (`7,253.00 MB` free during bulk run); **`369.3 GB/s`** sustained (`85.5%` peak) via `CachingAllocator` |
| **On-Chip SRAM** | Shared Memory & Tensor Registers | `64x64x32` CUTLASS EVT tiles & `1024`-thread shared-memory histogram / softmax tiles |

![Memory Hierarchy Latency Tradeoffs](./ref/memory_hierarchy_latency_tradeoffs.png)

---

## 2. Host Page-Locked Memory: `pinned_alloc` vs. `pinned_alloc_readback`

Standard OS `malloc` / `new[]` allocates pageable virtual memory that the GPU DMA engine cannot address directly; CUDA drivers must shadow-copy pageable buffers into an internal staging buffer on every transfer.

Project Axiom eliminates shadow copies via two purpose-built host allocators in [memory_allocation.cu](../core/src/CUDA/util/memory_allocation.cu):

1. **`pinned_alloc` (Write-Combined H2D Streaming):**
   - Allocates page-locked host buffers with write-combining attributes (`cudaHostAllocWriteCombined`).
   - Bypasses CPU L1/L2/L3 cache pollution during sequential forward writes from `ChunkRingBuffer<4>` into PCIe DMA bursts (`[CPU] L1/L2/L3 Cache: BYPASSED (Pinned Write-Combining)` in the telemetry HUD).
   - **Rule:** Never read repeatedly from `pinned_alloc` memory on the CPU; treat it strictly as write-once-then-DMA.
2. **`pinned_alloc_readback` (Cacheable D2H Telemetry & Loss Readback):**
   - Allocates standard cacheable pinned host buffers without write-combining.
   - Used when the CPU reads scalar training loss (`Loss`, `Val`), global gradient norms (`|G|`), dead-neuron fractions (`Dead %`), or sampled token IDs back from VRAM cleanly.

---

## 3. 1024x PCIe Amplification: Token IDs vs. Dense Embeddings

Sending pre-expanded `float` or `BF16` activations for a `1024`-token context (`2048D`) across PCIe would require `4.00 MB` (`BF16`) or `8.00 MB` (`FP32`) on every step:

- **Host-to-Device Payload:** Axiom transfers **`1,024 x 4 bytes = 4,096 bytes (4.00 KB)`** of `uint32_t` token indices (`[GPU] Context Window: 4.00 KB Token IDs (-> 4096.00 KB VRAM gather)`).
- **In-VRAM Gather:** The embedding lookup kernel reads `1,024` rows from the GPU embedding matrix inside `369.3 GB/s` VRAM, inflating `4.00 KB` into **`4,096.00 KB` (`4.00 MB`)** of `BF16` activations (a **1024x** bus amplification).

---

## 4. Stream-Event-Deferred BFC `CachingAllocator`

Repeatedly invoking `cudaMalloc` and `cudaFree` during training micro-steps forces OS/driver synchronization and triggers severe memory fragmentation. Project Axiom implements a Best-Fit with Coalescing (**BFC**) device arena in [caching_allocator.cu](../core/src/CUDA/util/caching_allocator.cu):

1. **Arena Pre-Allocation & Splitting:** Large contiguous VRAM slabs are partitioned on demand using best-fit block matching with minimum granularity rounding and immediate coalescing of adjacent free blocks on return.
2. **Stream-Event-Deferred Recycling (Zero Race Hazard):** Freed scratch tensors are *not* recycled synchronously or immediately exposed to unrelated streams while prior async kernels may still read them. Instead, each free tags an async CUDA stream event; blocks become eligible for reuse only after `cudaEventQuery` confirms the producing stream has retired.
3. **Diagnostic Stage-2 Verification:** In `app.exe --benchmark`, the `CachingAllocator` stress sweep allocates and recycles `3.69 GB` of tensors at **`369.3 GB/s`** (**85.5%** of the RTX 4080 Laptop GPU's `432 GB/s` 192-bit GDDR6 theoretical peak) with zero leaks (`test_cuda_transfer` validates `59/59` assertions).

![CUDA Pointer Lifecycle and Hazards](./ref/cuda_pointer_lifecycle_and_hazards.png)

---

## 5. Double/Quad-Buffered Asynchronous Staging (`ChunkRingBuffer<4>`)

In [optimizer.hpp](../core/include/optimizer.hpp) and [optimizer.cpp](../core/util/optimizer.cpp), `Optimizer` decouples NVMe disk I/O from GPU execution via `ChunkRingBuffer<4>` (`64.00 MB` ring ceiling) and `LockFreeSPSCRingBuffer`:

1. Background reader `Portion` pulls sequential shuffled `~65,536`-token blocks from `embedded_data.bin` into an idle pinned slot while the GPU computes on the active slot.
2. `token_seam_carry` preserves `AXIOM_CONTEXT_WINDOW - 1` (`1,023`) trailing tokens across chunk switches so continuous `1,024`-token sliding windows never drop context boundaries.
3. Because `pinned_alloc` buffers remain resident and recycled inside the `16 MB + 64 MB` ceiling, 4-epoch runs (`36,860` steps across `10.48M` tokens) hold process RAM flat at **`173.91 MB`**.

---

## 6. Verified Hardware Telemetry HUD (`output.md`)

```text
========================================================
LIVE HARDWARE TELEMETRY
========================================================
[CPU] L1/L2/L3 Cache: BYPASSED (Pinned Write-Combining)
[RAM] Engine Stream : 16.00 MB Pool + 64.00 MB Ring (80.00 MB max)
[RAM] Process Usage : 173.91 MB
[RAM] System Avail  : 10.44 GB / 15.63 GB
[GPU] Context Window: 4.00 KB Token IDs (-> 4096.00 KB VRAM gather)
[GPU] VRAM Available: 7253.00 MB / 12281.50 MB
[DSK] Disk Free     : 89.83 GB
========================================================
```
