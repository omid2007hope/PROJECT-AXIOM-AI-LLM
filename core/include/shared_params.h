// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
 */

#ifndef CORE_INCLUDE_SHARED_PARAMS_H
#define CORE_INCLUDE_SHARED_PARAMS_H

#include <stddef.h>
#include <stdint.h>

// ─── CANONICAL SHARED HYPERPARAMETERS (C++ & CUDA UNIFIED SOURCE OF TRUTH) ──
// Target Hardware: RTX 4080 Laptop (12 GB VRAM, SM 8.9) + i9-13980HX + 16 GB DDR5
// Target Model:    2026 Frontier-Mini Dense (1.47B tied / 1.78B untied, 4:1 GQA, 32K ctx)

// Canonical Vocabulary Capacity (V) — 128-aligned frontier BPE + multimodal byte codebooks
#define AXIOM_VOCAB_SIZE 151936U

// Canonical Token Representation Dimension (D)
#define AXIOM_TOKEN_DIM 2048U

// Canonical Training Context Window / Sequence Length (S)
// Kept at 1024 for 12 GB VRAM training activation safety; inference scales to 32,768 via RoPE + PagedAttention
#define AXIOM_CONTEXT_WINDOW 1024U

// Multi-Head / Grouped-Query Attention Configuration (4:1 GQA)
// Constraint: HEAD_DIM = TOKEN_DIM / NUM_HEADS = 2048 / 32 = 64 <= MAX_HEAD_DIM (64)
#define AXIOM_NUM_HEADS 32U
#define AXIOM_NUM_KV_HEADS 8U
#define AXIOM_HEAD_DIM 64U
#define AXIOM_MAX_HEAD_DIM 64U

// Feedforward SwiGLU Dimension (FFN = 3 * D, 256-aligned for Tensor Cores)
#define AXIOM_FFN_DIM 6144U

// Total Flattened Sequence Fan-in Dimension (K = S * D = 2,097,152)
#define AXIOM_FAN_IN_DIM (AXIOM_CONTEXT_WINDOW * AXIOM_TOKEN_DIM)

// PagedAttention KV-Cache Default Geometry
// 2048 blocks * 16 tokens/block = 32,768 max cached tokens (1.50 GiB KV in FP16 @ 24L, 8 KV heads)
#define AXIOM_PAGED_TOTAL_BLOCKS 2048U
#define AXIOM_PAGED_BLOCK_SIZE 16U

// Rotary Position Embedding Base Frequency (Long-context 2026 standard)
#define AXIOM_ROPE_THETA 1000000.0f

// Canonical RMSNorm stability epsilon shared across training and inference
#define AXIOM_NORM_EPSILON 1e-6f

// Memory allocation params "core\src\CUDA\util\memory_allocation.cuh" for "allocate_transformer_weights"
// Randomizer Seed (Transformer weight initialization) for reproducible training results
#define AXIOM_RANDOMIZER_SEED 42U

// Number of layers in the Transformer (24 layers @ D=2048, FFN=6144 -> 1.47B tied / 1.78B untied)
#define AXIOM_TRANSFORMER_LAYERS 24U

// Default generation sampling temperature (config.hpp / SamplingConfig)
#define AXIOM_SAMPLING_TEMPERATURE 0.7f

// Gpus Embedding Temperature, gpu_types.cuh FALLBACK
// RULE !!!, ALWAYS KEEP 1.0f
#define AXIOM_EMBEDDING_TEMP_FALLBACK 1.0f

#ifdef __cplusplus
namespace axiom
{

constexpr uint32_t VOCAB_SIZE = AXIOM_VOCAB_SIZE;
constexpr uint32_t TRANSFORMER_RANDOMIZER_SEED = AXIOM_RANDOMIZER_SEED;
constexpr size_t TOKEN_DIM = AXIOM_TOKEN_DIM;
constexpr size_t CONTEXT_WINDOW = AXIOM_CONTEXT_WINDOW;
constexpr size_t NUM_HEADS = AXIOM_NUM_HEADS;
constexpr size_t NUM_KV_HEADS = AXIOM_NUM_KV_HEADS;
constexpr size_t HEAD_DIM = AXIOM_HEAD_DIM;
constexpr size_t MAX_HEAD_DIM = AXIOM_MAX_HEAD_DIM;
constexpr size_t FFN_DIM = AXIOM_FFN_DIM;
constexpr size_t FAN_IN_DIM = AXIOM_FAN_IN_DIM;
constexpr size_t PAGED_TOTAL_BLOCKS = AXIOM_PAGED_TOTAL_BLOCKS;
constexpr size_t PAGED_BLOCK_SIZE = AXIOM_PAGED_BLOCK_SIZE;
constexpr size_t TRANSFORMER_LAYER_COUNT = AXIOM_TRANSFORMER_LAYERS;
constexpr float NORM_EPSILON = AXIOM_NORM_EPSILON;
constexpr float SAMPLING_TEMPERATURE = AXIOM_SAMPLING_TEMPERATURE;
constexpr float EMBEDDING_TEMP_FALLBACK = AXIOM_EMBEDDING_TEMP_FALLBACK;

static_assert(VOCAB_SIZE % 128 == 0, "VOCAB_SIZE must be 128-aligned for Tensor Core LM head");
static_assert(TOKEN_DIM % NUM_HEADS == 0, "TOKEN_DIM must be evenly divisible by NUM_HEADS");
static_assert(NUM_HEADS % NUM_KV_HEADS == 0, "NUM_HEADS must be evenly divisible by NUM_KV_HEADS");
static_assert(HEAD_DIM <= MAX_HEAD_DIM, "HEAD_DIM cannot exceed MAX_HEAD_DIM (64)");
static_assert(HEAD_DIM * NUM_HEADS == TOKEN_DIM, "HEAD_DIM * NUM_HEADS must equal TOKEN_DIM");
static_assert(FFN_DIM % 256 == 0, "FFN_DIM must be 256-aligned for Tensor Cores");
static_assert(FAN_IN_DIM == CONTEXT_WINDOW * TOKEN_DIM,
              "FAN_IN_DIM must equal CONTEXT_WINDOW * TOKEN_DIM");

} // namespace axiom
#endif

#endif // CORE_INCLUDE_SHARED_PARAMS_H
