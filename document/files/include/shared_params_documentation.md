<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/shared_params.h` — Canonical Shared Hyperparameters

- **Source File:** `core/include/shared_params.h` ([View Source](../../../core/include/shared_params.h))
- **Line Count:** `96` lines
- **Language / Standard:** Dual C & C++ header (`#ifdef __cplusplus` guard; compiled under host `g++ -std=c++23` and `nvcc --std=c++20` per [Makefile](../../../core/Makefile))
- **Subsystem:** Compile-Time Model Geometry & Shared Hyperparameters (C++ & CUDA Unified Source of Truth)

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A dual C/C++ preprocessor and `constexpr` header guarded by `CORE_INCLUDE_SHARED_PARAMS_H` that serves as Project Axiom's single compile-time source of truth for neural architecture dimensions, quantization/Tensor Core alignment bounds, PagedAttention geometry, RoPE/RMSNorm numerical constants, and deterministic weight initialization defaults.
- **What it does:** Exports C-compatible `#define` macros (`AXIOM_*`) alongside type-safe C++ constants inside `namespace axiom` and enforces seven compile-time `static_assert` invariants guaranteeing divisibility, alignment, and dimensional consistency across host C++ and CUDA device compilation units.
- **How it works:** Defines raw preprocessor macros first so both pure C/CUDA C translation units and C++ code see identical integer/floating-point values, then mirrors them into `namespace axiom` `constexpr` variables (`uint32_t`, `size_t`, `float`) when `__cplusplus` is defined and validates their relationships at compile time.
- **Why it exists:** Eliminates silent hyperparameter drift between CPU host orchestration (`config.hpp`, `ai.hpp`, `optimizer.hpp`), CUDA C-ABI structs (`gpu_types.cuh`, `memory_allocation.cuh`), and Tensor Core / PagedAttention kernels compiled separately by `g++` and `nvcc`.

---

## 2. Dependencies & Includes

### System Headers

| Header | Purpose | Source Line |
| :--- | :--- | :--- |
| `<stddef.h>` | Provides C-compatible `size_t` across C and C++ translation units | [shared_params.h#L17](../../../core/include/shared_params.h#L17) |
| `<stdint.h>` | Provides fixed-width `uint32_t` across C and C++ translation units | [shared_params.h#L18](../../../core/include/shared_params.h#L18) |

### Project & Third-Party Headers

- None. `shared_params.h` sits at the root of Project Axiom's include DAG and has zero internal or third-party header dependencies.

### Include Guard

- `#ifndef CORE_INCLUDE_SHARED_PARAMS_H` / `#define CORE_INCLUDE_SHARED_PARAMS_H` ([shared_params.h#L14-L15](../../../core/include/shared_params.h#L14-L15), closed at [shared_params.h#L96](../../../core/include/shared_params.h#L96)).

---

## 3. Constants, Macros, Types & Data Structures

### Target Hardware & Model Profile (Header Comments)

- **Target Hardware (`shared_params.h#L21`):** RTX 4080 Laptop (`12 GB VRAM`, `SM 8.9`), Intel `i9-13980HX`, `16 GB DDR5`.
- **Target Model (`shared_params.h#L22`):** `2026 Frontier-Mini Dense` (`1.47B` tied / `1.78B` untied parameters, `4:1` GQA, `32K` context).

### Preprocessor Macros (`AXIOM_*`)

| Macro | Value | Meaning & Architectural Role | Source Line |
| :--- | :--- | :--- | :--- |
| `AXIOM_VOCAB_SIZE` | `151936U` | Canonical vocabulary capacity (`V`); 128-aligned frontier BPE + multimodal byte codebooks | [shared_params.h#L25](../../../core/include/shared_params.h#L25) |
| `AXIOM_TOKEN_DIM` | `2048U` | Canonical token representation / model hidden dimension (`D`) | [shared_params.h#L28](../../../core/include/shared_params.h#L28) |
| `AXIOM_CONTEXT_WINDOW` | `1024U` | Canonical training sequence length (`S`); capped at `1024` for `12 GB` VRAM activation safety while inference scales to `32,768` via RoPE + PagedAttention | [shared_params.h#L32](../../../core/include/shared_params.h#L32) |
| `AXIOM_NUM_HEADS` | `32U` | Number of query attention heads (`4:1` GQA query side) | [shared_params.h#L36](../../../core/include/shared_params.h#L36) |
| `AXIOM_NUM_KV_HEADS` | `8U` | Number of key/value attention heads (`4:1` GQA KV side) | [shared_params.h#L37](../../../core/include/shared_params.h#L37) |
| `AXIOM_HEAD_DIM` | `64U` | Per-head dimension (`TOKEN_DIM / NUM_HEADS = 2048 / 32 = 64`) | [shared_params.h#L38](../../../core/include/shared_params.h#L38) |
| `AXIOM_MAX_HEAD_DIM` | `64U` | Maximum supported attention head dimension (`64`) | [shared_params.h#L39](../../../core/include/shared_params.h#L39) |
| `AXIOM_FFN_DIM` | `6144U` | SwiGLU feedforward hidden dimension (`3 * D`), `256`-aligned for Tensor Cores | [shared_params.h#L42](../../../core/include/shared_params.h#L42) |
| `AXIOM_FAN_IN_DIM` | `(AXIOM_CONTEXT_WINDOW * AXIOM_TOKEN_DIM)` | Flattened context fan-in element count (`K = S * D = 2,097,152`) | [shared_params.h#L45](../../../core/include/shared_params.h#L45) |
| `AXIOM_PAGED_TOTAL_BLOCKS` | `2048U` | Total PagedAttention physical KV blocks (`2048 * 16 = 32,768` max cached tokens; `1.50 GiB` KV in FP16 at `24` layers, `8` KV heads per comment) | [shared_params.h#L49](../../../core/include/shared_params.h#L49) |
| `AXIOM_PAGED_BLOCK_SIZE` | `16U` | Number of tokens stored per physical PagedAttention KV block | [shared_params.h#L50](../../../core/include/shared_params.h#L50) |
| `AXIOM_ROPE_THETA` | `1000000.0f` | Rotary Position Embedding (RoPE) base frequency (`theta`) for long-context scaling | [shared_params.h#L53](../../../core/include/shared_params.h#L53) |
| `AXIOM_NORM_EPSILON` | `1e-6f` | Canonical RMSNorm numerical stability epsilon shared across training and inference | [shared_params.h#L56](../../../core/include/shared_params.h#L56) |
| `AXIOM_RANDOMIZER_SEED` | `42U` | Default seed for transformer weight initialization (`allocate_transformer_weights` in `memory_allocation.cuh`) | [shared_params.h#L60](../../../core/include/shared_params.h#L60) |
| `AXIOM_Weight_LAYERS` | `24U` | Canonical transformer layer count (`24` layers at `D=2048`, `FFN=6144` -> `1.47B` tied / `1.78B` untied; note mixed-case `Weight` token) | [shared_params.h#L63](../../../core/include/shared_params.h#L63) |

### Namespace `axiom` (`#ifdef __cplusplus`, lines 65–94)

All constants below are declared `constexpr` inside `namespace axiom`:

| Symbol | Type | Definition | Source Line |
| :--- | :--- | :--- | :--- |
| `axiom::VOCAB_SIZE` | `uint32_t` | `AXIOM_VOCAB_SIZE` (`151936U`) | [shared_params.h#L69](../../../core/include/shared_params.h#L69) |
| `axiom::TRANSFORMER_RANDOMIZER_SEED` | `uint32_t` | `AXIOM_RANDOMIZER_SEED` (`42U`) | [shared_params.h#L70](../../../core/include/shared_params.h#L70) |
| `axiom::TOKEN_DIM` | `size_t` | `AXIOM_TOKEN_DIM` (`2048U`) | [shared_params.h#L71](../../../core/include/shared_params.h#L71) |
| `axiom::CONTEXT_WINDOW` | `size_t` | `AXIOM_CONTEXT_WINDOW` (`1024U`) | [shared_params.h#L72](../../../core/include/shared_params.h#L72) |
| `axiom::NUM_HEADS` | `size_t` | `AXIOM_NUM_HEADS` (`32U`) | [shared_params.h#L73](../../../core/include/shared_params.h#L73) |
| `axiom::NUM_KV_HEADS` | `size_t` | `AXIOM_NUM_KV_HEADS` (`8U`) | [shared_params.h#L74](../../../core/include/shared_params.h#L74) |
| `axiom::HEAD_DIM` | `size_t` | `AXIOM_HEAD_DIM` (`64U`) | [shared_params.h#L75](../../../core/include/shared_params.h#L75) |
| `axiom::MAX_HEAD_DIM` | `size_t` | `AXIOM_MAX_HEAD_DIM` (`64U`) | [shared_params.h#L76](../../../core/include/shared_params.h#L76) |
| `axiom::FFN_DIM` | `size_t` | `AXIOM_FFN_DIM` (`6144U`) | [shared_params.h#L77](../../../core/include/shared_params.h#L77) |
| `axiom::FAN_IN_DIM` | `size_t` | `AXIOM_FAN_IN_DIM` (`2097152U`) | [shared_params.h#L78](../../../core/include/shared_params.h#L78) |
| `axiom::PAGED_TOTAL_BLOCKS` | `size_t` | `AXIOM_PAGED_TOTAL_BLOCKS` (`2048U`) | [shared_params.h#L79](../../../core/include/shared_params.h#L79) |
| `axiom::PAGED_BLOCK_SIZE` | `size_t` | `AXIOM_PAGED_BLOCK_SIZE` (`16U`) | [shared_params.h#L80](../../../core/include/shared_params.h#L80) |
| `axiom::TRANSFORMER_LAYER_COUNT` | `size_t` | `AXIOM_Weight_LAYERS` (`24U`) | [shared_params.h#L81](../../../core/include/shared_params.h#L81) |
| `axiom::NORM_EPSILON` | `float` | `AXIOM_NORM_EPSILON` (`1e-6f`) | [shared_params.h#L82](../../../core/include/shared_params.h#L82) |

> **Note:** `AXIOM_ROPE_THETA` has no `constexpr` alias inside `namespace axiom`; `config.hpp` exposes it as `Config::rope_theta` and `config::rope_theta`.

### Compile-Time `static_assert` Checks (lines 84–91)

| Assertion Expression | Failure Message | Source Line |
| :--- | :--- | :--- |
| `VOCAB_SIZE % 128 == 0` | `"VOCAB_SIZE must be 128-aligned for Tensor Core LM head"` | [shared_params.h#L84](../../../core/include/shared_params.h#L84) |
| `TOKEN_DIM % NUM_HEADS == 0` | `"TOKEN_DIM must be evenly divisible by NUM_HEADS"` | [shared_params.h#L85](../../../core/include/shared_params.h#L85) |
| `NUM_HEADS % NUM_KV_HEADS == 0` | `"NUM_HEADS must be evenly divisible by NUM_KV_HEADS"` | [shared_params.h#L86](../../../core/include/shared_params.h#L86) |
| `HEAD_DIM <= MAX_HEAD_DIM` | `"HEAD_DIM cannot exceed MAX_HEAD_DIM (64)"` | [shared_params.h#L87](../../../core/include/shared_params.h#L87) |
| `HEAD_DIM * NUM_HEADS == TOKEN_DIM` | `"HEAD_DIM * NUM_HEADS must equal TOKEN_DIM"` | [shared_params.h#L88](../../../core/include/shared_params.h#L88) |
| `FFN_DIM % 256 == 0` | `"FFN_DIM must be 256-aligned for Tensor Cores"` | [shared_params.h#L89](../../../core/include/shared_params.h#L89) |
| `FAN_IN_DIM == CONTEXT_WINDOW * TOKEN_DIM` | `"FAN_IN_DIM must equal CONTEXT_WINDOW * TOKEN_DIM"` | [shared_params.h#L90-L91](../../../core/include/shared_params.h#L90-L91) |

- **User-Defined Types / Structs / Classes / Enums / Templates:** None declared in this file.

---

## 4. Functions, Methods & Kernels Reference

- None. `core/include/shared_params.h` declares and defines no functions, class methods, operators, or CUDA `__global__` / `__device__` kernels; it consists solely of preprocessor macros, `constexpr` constants, and compile-time `static_assert` checks.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Ownership & Runtime State:** Zero runtime allocations, static mutable globals, or dynamic state. All symbols are compile-time preprocessor expansions or immutable `constexpr` values.
- **Concurrency & Thread Safety:** Trivially thread-safe and re-entrant across all CPU threads and CUDA host/device compilation contexts because no mutable state exists.
- **Hardware & Dimensional Invariants:**
  - `VOCAB_SIZE` (`151936`) is `128`-aligned for Tensor Core LM-head GEMM tiling (`151936 = 1187 * 128`).
  - `FFN_DIM` (`6144 = 3 * 2048`) is `256`-aligned for Tensor Core SwiGLU projections (`6144 = 24 * 256`).
  - Attention topology enforces `4:1` Grouped-Query Attention (`NUM_HEADS = 32`, `NUM_KV_HEADS = 8`) with `HEAD_DIM = 64 <= MAX_HEAD_DIM`.
  - Training activation safety bounds `CONTEXT_WINDOW` to `1024` (`FAN_IN_DIM = 2,097,152`), while `PAGED_TOTAL_BLOCKS * PAGED_BLOCK_SIZE` provisions `32,768` KV-cache token slots (`2048 * 16`).
  - `TRANSFORMER_LAYER_COUNT` (`24`) and `TRANSFORMER_RANDOMIZER_SEED` (`42`) match the default parameter values of `allocate_transformer_weights` in [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh#L92-L95).

---

## 6. Cross-References

- **Source File:** [shared_params.h](../../../core/include/shared_params.h)
- **Primary Consumers:**
  - [config.hpp](../../../core/include/config.hpp) — [config_documentation.md](./config_documentation.md)
  - [ai.hpp](../../../core/include/ai.hpp) — [ai_documentation.md](./ai_documentation.md)
  - [gpu_types.cuh](../../../core/src/CUDA/util/gpu_types.cuh)
  - [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh) & [memory_allocation.cu](../../../core/src/CUDA/util/memory_allocation.cu)
- **Catalog & Indexes:**
  - [Files Index](../README.md)
  - [Documentation Index](../../00_INDEX.md)
