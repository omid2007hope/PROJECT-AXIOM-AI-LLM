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

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cuda_bf16.h>
#include <cuda_runtime.h>
#include <mma.h>
#include <vector>

#include "../util/caching_allocator.cuh"
#include "../util/cuda_utils.cuh"
#include "backward_pass.cuh"
#include "cuda_graph_capture.cuh"
#include "forward_pass.cuh"
#include "moe_router.cuh"
#include "paged_gqa.cuh"
#include "rope.cuh"
#include "swiglu.cuh"

// The CUTLASS visitor headers are not self-contained: gemm_universal.h must come
// first, so this order must not be re-sorted.
// clang-format off
#include "cutlass/cutlass.h"
#include "cutlass/gemm/device/gemm_universal.h"
#include "cutlass/epilogue/thread/activation.h"
#include "cutlass/epilogue/threadblock/fusion/visitors.hpp"
#include "cutlass/gemm/kernel/default_gemm_universal_with_visitor.h"
#include "cutlass/gemm/device/gemm_universal_adapter.h"
// clang-format on

// =============================================================================
// Forward pass:  y = W x + b  as ONE fused CUTLASS kernel on the Tensor Cores
//
// The output layer is deliberately linear: the regression targets are signed
// (sin() in [-1, 1]), and a ReLU can neither output a negative value nor pass a
// gradient once it is at 0, so it permanently kills every neuron it clamps.
//
// The layer is a GEMM   Y[M x N] = X[M x K] * W^T[K x N]
//     M = 1         (one context window per step)
//     N = out_dim   (one output per neuron)
//     K = in_dim    (window elements)
//
// The multiply runs on the Tensor Cores (bf16 inputs, FP32 accumulation). The
// "epilogue" that normally needs separate kernels, each one writing to VRAM and
// reading it back, is an Epilogue Visitor Tree (EVT) executed on the accumulators
// while they are still in registers:
//
//              Store(bf16)
//                  |
//          Add( Accum , Bias )
//           /
//   VisitorAccFetch    VisitorRowBroadcast
// =============================================================================
namespace
{

using ElementIn = cutlass::bfloat16_t; // layout-compatible with __nv_bfloat16
using ElementAccumulator = float;
using ElementCompute = float;

using LayoutX = cutlass::layout::RowMajor;    // x: K contiguous
using LayoutW = cutlass::layout::ColumnMajor; // W is stored [out][in] == W^T column-major
using LayoutY = cutlass::layout::RowMajor;

constexpr int AlignmentIn = 8;  // 128-bit vector loads of bf16 (in_dim must be a multiple of 8)
constexpr int AlignmentOut = 1; // out_dim is tiny, so it is not forced to a multiple of 8

using ThreadblockShape = cutlass::gemm::GemmShape<64, 64, 32>;
using WarpShape = cutlass::gemm::GemmShape<32, 32, 32>;
using InstructionShape = cutlass::gemm::GemmShape<16, 8, 16>; // bf16 mma.sync m16n8k16
constexpr int NumStages = 4;
constexpr int EpilogueStages = 1;

using OutputTileThreadMap = cutlass::epilogue::threadblock::
    OutputTileThreadLayout<ThreadblockShape, WarpShape, ElementIn, AlignmentOut, EpilogueStages>;

using Accum = cutlass::epilogue::threadblock::VisitorAccFetch;

// One bias value per output column, repeated for every row (stride 0 along M)
using Bias = cutlass::epilogue::threadblock::
    VisitorRowBroadcast<OutputTileThreadMap, ElementIn, cute::Stride<cute::_0, cute::_1, int32_t>>;

using AddBias =
    cutlass::epilogue::threadblock::VisitorCompute<cutlass::plus,
	                                               ElementCompute,
	                                               ElementCompute,
	                                               cutlass::FloatRoundStyle::round_to_nearest>;

using EvtAddBias = cutlass::epilogue::threadblock::Sm80EVT<AddBias, Accum, Bias>;

using Store =
    cutlass::epilogue::threadblock::VisitorAuxStore<OutputTileThreadMap,
	                                                ElementIn,
	                                                cutlass::FloatRoundStyle::round_to_nearest,
	                                                cute::Stride<int64_t, cute::_1, int64_t>>;

using EvtStore = cutlass::epilogue::threadblock::Sm80EVT<Store, EvtAddBias>;

using GemmKernel = typename cutlass::gemm::kernel::DefaultGemmWithVisitor<
    ElementIn,
    LayoutX,
    cutlass::ComplexTransform::kNone,
    AlignmentIn,
    ElementIn,
    LayoutW,
    cutlass::ComplexTransform::kNone,
    AlignmentIn,
    ElementIn,
    LayoutY,
    AlignmentOut,
    ElementAccumulator,
    ElementCompute,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80, // Ada (sm_89) runs the Ampere Tensor Core kernels
    ThreadblockShape,
    WarpShape,
    InstructionShape,
    EvtStore,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    NumStages,
    cutlass::arch::OpMultiplyAdd,
    EpilogueStages>::GemmKernel;

using Gemm = cutlass::gemm::device::GemmUniversalAdapter<GemmKernel>;

using CutlassBatchedEpilogue = cutlass::epilogue::thread::
    LinearCombination<ElementIn, AlignmentIn, ElementAccumulator, ElementCompute>;

using CutlassBatchedGemm = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    ThreadblockShape,
    WarpShape,
    InstructionShape,
    CutlassBatchedEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    NumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassBatchedGemmTransB = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::ColumnMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    ThreadblockShape,
    WarpShape,
    InstructionShape,
    CutlassBatchedEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    NumStages,
    AlignmentIn,
    AlignmentIn>;

using LargeThreadblockShape = cutlass::gemm::GemmShape<128, 128, 32>;
using LargeWarpShape = cutlass::gemm::GemmShape<64, 64, 32>;
constexpr int LargeNumStages = 3;
constexpr int AlignmentFloatOut = 4;

using CutlassFloatEpilogue = cutlass::epilogue::thread::
    LinearCombination<float, AlignmentFloatOut, ElementAccumulator, ElementCompute>;

using CutlassBatchedGemmLarge = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    LargeThreadblockShape,
    LargeWarpShape,
    InstructionShape,
    CutlassBatchedEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    LargeNumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassBatchedGemmTransBLarge = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::ColumnMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    LargeThreadblockShape,
    LargeWarpShape,
    InstructionShape,
    CutlassBatchedEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    LargeNumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassGemmTnFloat = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::ColumnMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    float,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    ThreadblockShape,
    WarpShape,
    InstructionShape,
    CutlassFloatEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    NumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassGemmTnFloatLarge = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::ColumnMajor,
    ElementIn,
    cutlass::layout::RowMajor,
    float,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    LargeThreadblockShape,
    LargeWarpShape,
    InstructionShape,
    CutlassFloatEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    LargeNumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassGemmNtFloat = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::ColumnMajor,
    float,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    ThreadblockShape,
    WarpShape,
    InstructionShape,
    CutlassFloatEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    NumStages,
    AlignmentIn,
    AlignmentIn>;

using CutlassGemmNtFloatLarge = cutlass::gemm::device::GemmUniversal<
    ElementIn,
    cutlass::layout::RowMajor,
    ElementIn,
    cutlass::layout::ColumnMajor,
    float,
    cutlass::layout::RowMajor,
    ElementAccumulator,
    cutlass::arch::OpClassTensorOp,
    cutlass::arch::Sm80,
    LargeThreadblockShape,
    LargeWarpShape,
    InstructionShape,
    CutlassFloatEpilogue,
    cutlass::gemm::threadblock::GemmIdentityThreadblockSwizzle<>,
    LargeNumStages,
    AlignmentIn,
    AlignmentIn>;

} // namespace

// Gather BF16 embeddings with recency weight (1 / lag^1.5); invalid IDs -> 1.
//   token_ids      -> gpu_portion->d_token_ids[buf] (forward_pass_with_embeddings)
//   table          -> gpu_embeddings->d_table
//   context_window -> gpu_portion->d_context_window[buf]
//   num_tokens     -> token_count or input_dim / emb_dim
//   embedding_dim  -> gpu_embeddings->embedding_dim (or AXIOM_TOKEN_DIM)
//   vocab_size     -> gpu_embeddings->vocab_size
__global__ static void gather_embeddings_kernel(const uint32_t* __restrict__ token_ids,
                                                const __nv_bfloat16* __restrict__ table,
                                                __nv_bfloat16* __restrict__ context_window,
                                                size_t num_tokens,
                                                size_t embedding_dim,
                                                size_t vocab_size)
{
	size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	size_t total_elements = num_tokens * embedding_dim;
	if (idx < total_elements)
	{
		size_t token_idx = idx / embedding_dim;
		size_t dim_idx = idx % embedding_dim;
		uint32_t tok_id = token_ids[token_idx];
		uint32_t safe_id = (tok_id < vocab_size) ? tok_id : 1u;
		float emb_val = __bfloat162float(table[safe_id * embedding_dim + dim_idx]);
		float lag = static_cast<float>(num_tokens - token_idx);
		float recency_weight = rsqrtf(lag * sqrtf(lag));
		context_window[idx] = __float2bfloat16(emb_val * recency_weight);
	}
}

// Copy one BF16 embedding row; invalid ID -> 1 (or 0 if vocab_size <= 1). Launched by gather_single_token.
//   token_id   -> token_id (gather_single_token)
//   table      -> embeddings->d_table
//   output     -> scratch->d_output
//   hidden_dim -> embeddings->embedding_dim
//   vocab_size -> embeddings->vocab_size
__global__ static void gather_single_kernel(uint32_t token_id,
                                            const __nv_bfloat16* __restrict__ table,
                                            __nv_bfloat16* __restrict__ output,
                                            uint32_t hidden_dim,
                                            uint32_t vocab_size)
{
	uint32_t dim_idx = blockIdx.x * blockDim.x + threadIdx.x;
	if (dim_idx < hidden_dim)
	{
		uint32_t safe_id = (token_id < vocab_size) ? token_id : (vocab_size > 1U ? 1U : 0U);
		output[dim_idx] = table[static_cast<size_t>(safe_id) * hidden_dim + dim_idx];
	}
}

// Launch gather_single_kernel for one decoding token (called by forward_trained_step).
//   token_id   -> AI::step_trained (ai.cpp)
//   table      -> embeddings->d_table
//   output     -> scratch->d_output
//   hidden_dim -> embeddings->embedding_dim
//   vocab_size -> embeddings->vocab_size
//   stream     -> compute_stream_ (ai.cpp)
extern "C" CUDA_API void gather_single_token(uint32_t token_id,
                                             const void* table,
                                             void* output,
                                             uint32_t hidden_dim,
                                             uint32_t vocab_size,
                                             void* stream)
{
	if (!table || !output || hidden_dim == 0 || vocab_size == 0)
	{
		return;
	}
	constexpr uint32_t threads = 256;
	uint32_t blocks = (hidden_dim + threads - 1U) / threads;
	gather_single_kernel<<<blocks, threads, 0, static_cast<cudaStream_t>(stream)>>>(
	    token_id,
	    static_cast<const __nv_bfloat16*>(table),
	    static_cast<__nv_bfloat16*>(output),
	    hidden_dim,
	    vocab_size);
}

// Gather BF16 embeddings for a batch [total_tokens x hidden_dim], no recency weight; invalid ID -> 1. Launched by launch_gather_embeddings_batched.
//   d_token_ids  -> gpu_portion.d_token_ids[buf]
//   d_table      -> gpu_embeddings.d_table
//   d_output     -> gpu_portion.d_context_window[buf]
//   total_tokens -> batch_tokens
//   hidden_dim   -> model_dim
//   vocab_size   -> vocab_size
__global__ static void gather_embeddings_batched_kernel(const uint32_t* __restrict__ d_token_ids,
                                                        const __nv_bfloat16* __restrict__ d_table,
                                                        __nv_bfloat16* __restrict__ d_output,
                                                        uint32_t total_tokens,
                                                        uint32_t hidden_dim,
                                                        uint32_t vocab_size)
{
	uint32_t token_idx = blockIdx.y * blockDim.y + threadIdx.y;
	uint32_t dim_idx = blockIdx.x * blockDim.x + threadIdx.x;

	if (token_idx < total_tokens && dim_idx < hidden_dim)
	{
		uint32_t id = d_token_ids[token_idx];
		uint32_t safe_id = (id < vocab_size) ? id : 1u;
		d_output[token_idx * hidden_dim + dim_idx] = d_table[safe_id * hidden_dim + dim_idx];
	}
}

// Launch gather_embeddings_batched_kernel (32x8 block). Callers: training.cpp, interface.cpp, cuda_graph_capture.cu.
//   d_token_ids  -> gpu_portion.d_token_ids[buf]
//   d_table      -> gpu_embeddings.d_table
//   d_output     -> gpu_portion.d_context_window[buf]
//   batch_tokens -> sequence_length / window_size
//   hidden_dim   -> model_dim
//   vocab_size   -> vocab_size
//   stream       -> gpu_portion.stream[buf]
extern "C" CUDA_API void launch_gather_embeddings_batched(const uint32_t* d_token_ids,
                                                          const void* d_table,
                                                          void* d_output,
                                                          uint32_t batch_tokens,
                                                          uint32_t hidden_dim,
                                                          uint32_t vocab_size,
                                                          void* stream)
{
	dim3 threads(32, 8);

	dim3 blocks((hidden_dim + threads.x - 1) / threads.x,
	            (batch_tokens + threads.y - 1) / threads.y);

	gather_embeddings_batched_kernel<<<blocks, threads, 0, static_cast<cudaStream_t>(stream)>>>(
	    d_token_ids,
	    static_cast<const __nv_bfloat16*>(d_table),
	    static_cast<__nv_bfloat16*>(d_output),
	    batch_tokens,
	    hidden_dim,
	    vocab_size);
}

// Warp-level BF16 dot product in FP32 (Vectorize=true uses uint4 loads). Returns sum on lane 0.
//   Vectorize -> aligned_16 (cutlass_gemm_bf16_kernel / tied_logits_bf16_kernel)
//   x_row     -> X + row * K
//   w_row     -> W + col * K
//   len       -> K / hidden_dim
//   lane      -> threadIdx.x & 31
template <bool Vectorize>
__device__ __forceinline__ float warp_dot_bf16(const __nv_bfloat16* __restrict__ x_row,
                                               const __nv_bfloat16* __restrict__ w_row,
                                               int len,
                                               int lane)
{
	float sum = 0.0f;
	int k_vec_end = 0;
	if constexpr (Vectorize)
	{
		k_vec_end = (len >> 8) << 8;
		for (int base_k = 0; base_k < k_vec_end; base_k += 256)
		{
			int cur_k = base_k + (lane << 3);
			uint4 x4 = *reinterpret_cast<const uint4*>(x_row + cur_k);
			uint4 w4 = *reinterpret_cast<const uint4*>(w_row + cur_k);
			float2 f_x0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&x4.x));
			float2 f_w0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&w4.x));
			sum += f_x0.x * f_w0.x + f_x0.y * f_w0.y;
			float2 f_x1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&x4.y));
			float2 f_w1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&w4.y));
			sum += f_x1.x * f_w1.x + f_x1.y * f_w1.y;
			float2 f_x2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&x4.z));
			float2 f_w2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&w4.z));
			sum += f_x2.x * f_w2.x + f_x2.y * f_w2.y;
			float2 f_x3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&x4.w));
			float2 f_w3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&w4.w));
			sum += f_x3.x * f_w3.x + f_x3.y * f_w3.y;
		}
	}
	for (int cur_k = k_vec_end + lane; cur_k < len; cur_k += 32)
	{
		sum += __bfloat162float(x_row[cur_k]) * __bfloat162float(w_row[cur_k]);
	}

#pragma unroll
	for (int offset = 16; offset > 0; offset >>= 1)
	{
		sum += __shfl_down_sync(0xffffffff, sum, offset);
	}
	return sum;
}

// Direct warp-reduction kernel (not CUTLASS MMA): Y[M,N] = X[M,K] * W[N,K]^T + B[N], FP32 accum -> BF16.
//   Vectorize -> aligned_16 (launch_cutlass_gemm_bf16)
//   M, N, K   -> problem dims from launch_cutlass_gemm_bf16
//   X, W, B   -> d_x, d_w, d_b (nullable)
//   Y         -> d_y (output)
template <bool Vectorize>
__global__ static void cutlass_gemm_bf16_kernel(int M,
                                                int N,
                                                int K,
                                                const __nv_bfloat16* __restrict__ X,
                                                const __nv_bfloat16* __restrict__ W,
                                                const __nv_bfloat16* __restrict__ B,
                                                __nv_bfloat16* __restrict__ Y)
{
	int warp_id = threadIdx.x >> 5;
	int lane = threadIdx.x & 31;
	size_t total = static_cast<size_t>(M) * static_cast<size_t>(N);
	size_t idx = static_cast<size_t>(blockIdx.x) * 4 + warp_id;

	if (idx < total)
	{
		size_t row = idx / static_cast<size_t>(N);
		size_t col = idx % static_cast<size_t>(N);

		const __nv_bfloat16* w_row = W + col * static_cast<size_t>(K);
		const __nv_bfloat16* x_row = X + row * static_cast<size_t>(K);
		float sum = warp_dot_bf16<Vectorize>(x_row, w_row, K, lane);

		if (lane == 0)
		{
			if (B)
			{
				sum += __bfloat162float(B[col]);
			}
			Y[row * static_cast<size_t>(N) + col] = __float2bfloat16(sum);
		}
	}
}

// Launch cutlass_gemm_bf16_kernel (uint4 path if 16B aligned & K%8==0). Caller: test_forward_backward.cu.
//   M, N, K -> test_M, test_N, test_K
//   d_x     -> test_d_x (bf16[M*K])
//   d_w     -> test_d_w (bf16[N*K])
//   d_b     -> test_d_b (bf16[N], nullable)
//   d_y     -> test_d_y (bf16[M*N])
//   stream  -> test_stream
extern "C" CUDA_API void launch_cutlass_gemm_bf16(
    int M, int N, int K, const void* d_x, const void* d_w, const void* d_b, void* d_y, void* stream)
{
	if (M <= 0 || N <= 0 || K <= 0 || !d_x || !d_w || !d_y)
	{
		return;
	}
	const bool aligned_16 =
	    (((reinterpret_cast<uintptr_t>(d_x) | reinterpret_cast<uintptr_t>(d_w)) & 15U) == 0U) &&
	    ((K & 7) == 0);
	size_t total = static_cast<size_t>(M) * static_cast<size_t>(N);
	int blocks = static_cast<int>((total + 3U) / 4U);
	dim3 block(128, 1);
	dim3 grid(blocks, 1);
	if (aligned_16)
	{
		cutlass_gemm_bf16_kernel<true><<<grid, block, 0, static_cast<cudaStream_t>(stream)>>>(
		    M,
		    N,
		    K,
		    static_cast<const __nv_bfloat16*>(d_x),
		    static_cast<const __nv_bfloat16*>(d_w),
		    static_cast<const __nv_bfloat16*>(d_b),
		    static_cast<__nv_bfloat16*>(d_y));
	}
	else
	{
		cutlass_gemm_bf16_kernel<false><<<grid, block, 0, static_cast<cudaStream_t>(stream)>>>(
		    M,
		    N,
		    K,
		    static_cast<const __nv_bfloat16*>(d_x),
		    static_cast<const __nv_bfloat16*>(d_w),
		    static_cast<const __nv_bfloat16*>(d_b),
		    static_cast<__nv_bfloat16*>(d_y));
	}
}

// Tied LM-head logits [M, vocab_size] = X[M, D] * W[vocab_size, D]^T in FP32, one warp per output.
//   Vectorize  -> aligned_16 (launch_tied_logits_bf16)
//   X, W       -> d_normed_x, d_lm_head_weight
//   out_logits -> d_out_logits (float[M*vocab_size])
//   M          -> token count
//   vocab_size -> rows in W
//   hidden_dim -> embedding width
template <bool Vectorize>
__global__ static void tied_logits_bf16_kernel(const __nv_bfloat16* __restrict__ X,
                                               const __nv_bfloat16* __restrict__ W,
                                               float* __restrict__ out_logits,
                                               int M,
                                               int vocab_size,
                                               int hidden_dim)
{
	int warp_id = threadIdx.x >> 5;
	int lane = threadIdx.x & 31;
	size_t total = static_cast<size_t>(M) * static_cast<size_t>(vocab_size);
	size_t idx = static_cast<size_t>(blockIdx.x) * 4 + warp_id;

	if (idx < total)
	{
		size_t m = idx / static_cast<size_t>(vocab_size);
		size_t v = idx % static_cast<size_t>(vocab_size);

		const __nv_bfloat16* w_row = W + v * static_cast<size_t>(hidden_dim);
		const __nv_bfloat16* x_row = X + m * static_cast<size_t>(hidden_dim);
		float sum = warp_dot_bf16<Vectorize>(x_row, w_row, hidden_dim, lane);

		if (lane == 0)
		{
			out_logits[m * static_cast<size_t>(vocab_size) + v] = sum;
		}
	}
}

// Launch tied_logits_bf16_kernel (uint4 path if 16B aligned & hidden_dim%8==0). Caller: test_forward_backward.cu.
//   d_normed_x       -> test_d_normed_x
//   d_lm_head_weight -> test_d_lm_head_weight
//   d_out_logits     -> test_d_out_logits
//   M                -> test_M
//   vocab_size       -> test_vocab_size
//   hidden_dim       -> test_hidden_dim
//   stream           -> test_stream
extern "C" CUDA_API void launch_tied_logits_bf16(const void* d_normed_x,
                                                 const void* d_lm_head_weight,
                                                 float* d_out_logits,
                                                 int M,
                                                 int vocab_size,
                                                 int hidden_dim,
                                                 void* stream)
{
	if (M <= 0 || vocab_size <= 0 || hidden_dim <= 0 || !d_normed_x || !d_lm_head_weight ||
	    !d_out_logits)
	{
		return;
	}
	const bool aligned_16 = (((reinterpret_cast<uintptr_t>(d_normed_x) |
	                           reinterpret_cast<uintptr_t>(d_lm_head_weight)) &
	                          15U) == 0U) &&
	                        ((hidden_dim & 7) == 0);
	size_t total = static_cast<size_t>(M) * static_cast<size_t>(vocab_size);
	int blocks = static_cast<int>((total + 3U) / 4U);
	dim3 block(128, 1);
	dim3 grid(blocks, 1);
	if (aligned_16)
	{
		tied_logits_bf16_kernel<true><<<grid, block, 0, static_cast<cudaStream_t>(stream)>>>(
		    static_cast<const __nv_bfloat16*>(d_normed_x),
		    static_cast<const __nv_bfloat16*>(d_lm_head_weight),
		    d_out_logits,
		    M,
		    vocab_size,
		    hidden_dim);
	}
	else
	{
		tied_logits_bf16_kernel<false><<<grid, block, 0, static_cast<cudaStream_t>(stream)>>>(
		    static_cast<const __nv_bfloat16*>(d_normed_x),
		    static_cast<const __nv_bfloat16*>(d_lm_head_weight),
		    d_out_logits,
		    M,
		    vocab_size,
		    hidden_dim);
	}
}

// Per-token RMSNorm over S rows of width D with non-finite clamp. Callers: forward_pass_with_embeddings, transformer_forward_block, forward_trained_step.
//   source        -> ctx_buf / hidden_states / scratch->d_output
//   destination   -> ctx_buf / d_normalized_{attention,feedforward}
//   inv_rms_out   -> d_inv_rms / d_{attention,feedforward}_scale (nullable)
//   S             -> num_tok / S / 1
//   D             -> emb_dim / D / hidden_dim
//   eps           -> AXIOM_NORM_EPSILON
//   scale_weights -> final_scale / {attention,feedforward}_scale (nullable)
__global__ static void normalize_tokens_kernel(
    const __nv_bfloat16* __restrict__ source,
    __nv_bfloat16* __restrict__ destination,
    float* __restrict__ inv_rms_out,
    size_t S,
    size_t D,
    float eps,
    const __nv_bfloat16* __restrict__ scale_weights = nullptr)
{
	size_t s = blockIdx.x;
	if (s >= S)
		return;

	size_t offset = s * D;
	__shared__ float s_sum[32];
	float sum_sq = 0.0f;

	for (size_t i = threadIdx.x; i < D; i += blockDim.x)
	{
		float val = __bfloat162float(source[offset + i]);
		if (isfinite(val))
		{
			sum_sq += val * val;
		}
	}

	for (int shift = 16; shift > 0; shift /= 2)
	{
		sum_sq += __shfl_down_sync(0xffffffff, sum_sq, shift);
	}

	int lane = threadIdx.x & 31;
	int wid = threadIdx.x >> 5;
	if (lane == 0)
	{
		s_sum[wid] = sum_sq;
	}
	__syncthreads();

	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		for (int shift = 16; shift > 0; shift /= 2)
		{
			warp_sum += __shfl_down_sync(0xffffffff, warp_sum, shift);
		}
		if (lane == 0)
		{
			float mean_sq = warp_sum / static_cast<float>(D > 0 ? D : 1);
			float inv_rms = rsqrtf(mean_sq + eps);
			if (!isfinite(inv_rms) || isinf(inv_rms))
			{
				inv_rms = 1.0f;
			}
			s_sum[0] = inv_rms;
			if (inv_rms_out)
			{
				inv_rms_out[s] = inv_rms;
			}
		}
	}
	__syncthreads();

	float inv_rms = s_sum[0];
	for (size_t i = threadIdx.x; i < D; i += blockDim.x)
	{
		float val = __bfloat162float(source[offset + i]);
		float gamma = scale_weights ? __bfloat162float(scale_weights[i]) : 1.0f;
		float norm_val = val * inv_rms * gamma;
		norm_val = isfinite(norm_val) ? norm_val : 0.0f;
		destination[offset + i] = __float2bfloat16(norm_val);
	}
}

// Fill FP32 array with constant (used to reset d_inv_rms to 1.0f when embeddings are absent).
//   target -> gpu_activations->d_inv_rms (forward_pass_with_embeddings)
//   count  -> gpu_activations->norm_scale_capacity
//   value  -> 1.0f
__global__ static void fill_float_kernel(float* __restrict__ target, size_t count, float value)
{
	size_t idx = blockIdx.x * static_cast<size_t>(blockDim.x) + threadIdx.x;
	if (idx < count)
	{
		target[idx] = value;
	}
}

// Single-token tied logits = (y . table[v]) * inv_temp, one warp per vocab row (uint4 if aligned).
//   y          -> d_output (forward_pass_with_embeddings) or d_normalized_attention (forward_trained_step)
//   table      -> gpu_embeddings->d_table / embeddings->d_table
//   logits     -> d_probs / out_logits
//   vocab_size -> vocabulary_size / vocab_bound
//   emb_dim    -> emb_dim / hidden_dim
//   inv_temp   -> 1.0f / temperature (1.0f if <= 1e-4f)
__global__ static void compute_tied_logits_kernel(const __nv_bfloat16* __restrict__ y,
                                                  const __nv_bfloat16* __restrict__ table,
                                                  float* __restrict__ logits,
                                                  size_t vocab_size,
                                                  size_t emb_dim,
                                                  float inv_temp)
{
	int warp_id = threadIdx.x >> 5;
	int lane = threadIdx.x & 31;
	size_t v = static_cast<size_t>(blockIdx.x) * 4 + warp_id;
	if (v >= vocab_size)
	{
		return;
	}

	const __nv_bfloat16* emb_row = table + v * emb_dim;
	float dot = 0.0f;
	size_t vec_end = (emb_dim >> 8) << 8;
	bool aligned_16 =
	    (((reinterpret_cast<uintptr_t>(y) | reinterpret_cast<uintptr_t>(emb_row)) & 15U) == 0U);
	if (aligned_16 && vec_end > 0)
	{
		for (size_t base_d = 0; base_d < vec_end; base_d += 256)
		{
			size_t cur_d = base_d + (static_cast<size_t>(lane) << 3);
			uint4 y4 = *reinterpret_cast<const uint4*>(y + cur_d);
			uint4 e4 = *reinterpret_cast<const uint4*>(emb_row + cur_d);
			float2 fy0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&y4.x));
			float2 fe0 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&e4.x));
			dot += fy0.x * fe0.x + fy0.y * fe0.y;
			float2 fy1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&y4.y));
			float2 fe1 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&e4.y));
			dot += fy1.x * fe1.x + fy1.y * fe1.y;
			float2 fy2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&y4.z));
			float2 fe2 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&e4.z));
			dot += fy2.x * fe2.x + fy2.y * fe2.y;
			float2 fy3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&y4.w));
			float2 fe3 = __bfloat1622float2(*reinterpret_cast<const __nv_bfloat162*>(&e4.w));
			dot += fy3.x * fe3.x + fy3.y * fe3.y;
		}
	}
	else
	{
		vec_end = 0;
	}
	for (size_t d = vec_end + lane; d < emb_dim; d += 32)
	{
		dot += __bfloat162float(y[d]) * __bfloat162float(emb_row[d]);
	}
#pragma unroll
	for (int offset = 16; offset > 0; offset >>= 1)
	{
		dot += __shfl_down_sync(0xffffffff, dot, offset);
	}
	if (lane == 0)
	{
		logits[v] = dot * inv_temp;
	}
}

// Cast n BF16 elements to FP32 (used when forward_pass_with_embeddings has no embedding table).
//   src -> gpu_activations->d_output
//   dst -> gpu_activations->d_probs
//   n   -> output_dim
__global__ static void copy_bf16_to_float_kernel(const __nv_bfloat16* __restrict__ src,
                                                 float* __restrict__ dst,
                                                 size_t n)
{
	size_t i = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	if (i < n)
	{
		dst[i] = __bfloat162float(src[i]);
	}
}

// Single-block in-place softmax + argmax over logits_and_probs[0..n-1].
//   logits_and_probs -> d_probs / test_d_logits_and_probs (in/out)
//   pred_id          -> d_pred_id (nullable)
//   n                -> vocabulary_size / test_n
//   exclude_pad      -> true skips index 0
__global__ static void softmax_argmax_kernel(float* __restrict__ logits_and_probs,
                                             uint32_t* __restrict__ pred_id,
                                             size_t n,
                                             bool exclude_pad = false)
{
	__shared__ float s_max[32];
	__shared__ uint32_t s_arg[32];
	__shared__ float s_sum[32];

	const size_t start_idx = (exclude_pad && n > 1) ? 1U : 0U;
	float local_max = -1e30f;
	uint32_t local_arg = static_cast<uint32_t>(start_idx);

	for (size_t i = start_idx + threadIdx.x; i < n; i += blockDim.x)
	{
		float val = logits_and_probs[i];
		if (isfinite(val) && val > local_max)
		{
			local_max = val;
			local_arg = static_cast<uint32_t>(i);
		}
	}

	for (int offset = 16; offset > 0; offset /= 2)
	{
		float other_max = __shfl_down_sync(0xffffffff, local_max, offset);
		uint32_t other_arg = __shfl_down_sync(0xffffffff, local_arg, offset);
		if (other_max > local_max)
		{
			local_max = other_max;
			local_arg = other_arg;
		}
	}

	int lane = threadIdx.x % 32;
	int wid = threadIdx.x / 32;
	if (lane == 0)
	{
		s_max[wid] = local_max;
		s_arg[wid] = local_arg;
	}
	__syncthreads();

	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_max = (lane < num_warps) ? s_max[lane] : -1e30f;
		uint32_t warp_arg = (lane < num_warps) ? s_arg[lane] : static_cast<uint32_t>(start_idx);
		for (int offset = 16; offset > 0; offset /= 2)
		{
			float other_max = __shfl_down_sync(0xffffffff, warp_max, offset);
			uint32_t other_arg = __shfl_down_sync(0xffffffff, warp_arg, offset);
			if (other_max > warp_max)
			{
				warp_max = other_max;
				warp_arg = other_arg;
			}
		}
		if (lane == 0)
		{
			s_max[0] = warp_max;
			s_arg[0] = warp_arg;
			if (pred_id)
			{
				*pred_id = warp_arg;
			}
		}
	}
	__syncthreads();

	float global_max = s_max[0];

	if (start_idx > 0 && threadIdx.x == 0)
	{
		logits_and_probs[0] = 0.0f;
	}

	float sum_exp = 0.0f;
	for (size_t i = start_idx + threadIdx.x; i < n; i += blockDim.x)
	{
		float val = logits_and_probs[i];
		float exp_val = 0.0f;
		if (isfinite(val))
		{
			float diff = val - global_max;
			if (isfinite(diff))
			{
				exp_val = expf(fmaxf(-50.0f, fminf(50.0f, diff)));
			}
		}
		logits_and_probs[i] = exp_val;
		sum_exp += exp_val;
	}

	for (int offset = 16; offset > 0; offset /= 2)
	{
		sum_exp += __shfl_down_sync(0xffffffff, sum_exp, offset);
	}
	if (lane == 0)
	{
		s_sum[wid] = sum_exp;
	}
	__syncthreads();

	if (wid == 0)
	{
		int num_warps = (blockDim.x + 31) >> 5;
		float warp_sum = (lane < num_warps) ? s_sum[lane] : 0.0f;
		for (int offset = 16; offset > 0; offset /= 2)
		{
			warp_sum += __shfl_down_sync(0xffffffff, warp_sum, offset);
		}
		if (lane == 0)
		{
			s_sum[0] = warp_sum > 1e-12f ? warp_sum : 1.0f;
		}
	}
	__syncthreads();

	float inv_sum = 1.0f / s_sum[0];
	for (size_t i = start_idx + threadIdx.x; i < n; i += blockDim.x)
	{
		logits_and_probs[i] *= inv_sum;
	}
}

// Launch softmax_argmax_kernel (1x1024). Caller: test_forward_backward.cu.
//   d_logits_and_probs -> test_d_logits_and_probs
//   d_pred_id          -> test_d_pred_id (nullable)
//   n                  -> test_n
//   stream             -> test_stream
//   exclude_pad        -> default false (true skips index 0)
extern "C" CUDA_API void launch_softmax_argmax(
    float* d_logits_and_probs, uint32_t* d_pred_id, size_t n, void* stream, bool exclude_pad)
{
	softmax_argmax_kernel<<<1, 1024, 0, static_cast<cudaStream_t>(stream)>>>(
	    d_logits_and_probs, d_pred_id, n, exclude_pad);
}

// Double-buffered forward step: sync prev buffer -> gather -> RMSNorm -> readout copy or CUTLASS y=Wx+b -> optional logits+softmax.
// Callers: training.cpp, interface.cpp, cuda_graph_capture.cu, forward_pass.
//   gpu_portion          -> &gpu_portion / gpu_portion
//   gpu_embeddings       -> &gpu_embeddings / nullptr
//   gpu_weights          -> &gpu_weights / &layer_weights[0]
//   gpu_activations      -> &gpu_activations / readout_activations
//   input_dim            -> input_elements_x_total / input_dim
//   output_dim           -> target_elements_y_total / output_dim
//   buffer_index         -> 0 or 1
//   gather_embeddings    -> default true (false in transformer readout)
//   compute_output_probs -> default true (false in S-token training)
extern "C" CUDA_API bool forward_pass_with_embeddings(const GpuPortion* gpu_portion,
                                                      const GpuEmbeddings* gpu_embeddings,
                                                      const GpuWeights* gpu_weights,
                                                      GpuActivations* gpu_activations,
                                                      size_t input_dim,
                                                      size_t output_dim,
                                                      int buffer_index,
                                                      bool gather_embeddings,
                                                      bool compute_output_probs)
{
	if (!gpu_portion || !gpu_weights || !gpu_activations || input_dim == 0 || output_dim == 0 ||
	    buffer_index < 0 || buffer_index >= 2)
	{
		return false;
	}

	bool is_transformer_readout =
	    (gpu_weights->d_query_weights != nullptr && input_dim > output_dim);
	if (!is_transformer_readout && (!gpu_weights->d_weights || !gpu_weights->d_bias))
	{
		return false;
	}

	cudaStream_t stream = (cudaStream_t)gpu_portion->stream[buffer_index];

	// The two buffers share the weights and the output, so this step may only start
	// after the previous step (other buffer) finished updating them. Its upload is
	// already queued on this stream and still overlaps with that step.
	cudaStreamCaptureStatus capture_status = cudaStreamCaptureStatusNone;
	if (stream)
	{
		cudaError_t cap_err = cudaStreamIsCapturing(stream, &capture_status);
		if (cap_err != cudaSuccess)
		{
			cudaGetLastError();
			capture_status = cudaStreamCaptureStatusNone;
		}
	}
	if (capture_status == cudaStreamCaptureStatusNone)
	{
		cudaEvent_t previous_step_done = (cudaEvent_t)gpu_portion->compute_done[1 - buffer_index];
		if (previous_step_done && gpu_portion->compute_done_recorded[1 - buffer_index])
		{
			if (!CUDA_CHECK(cudaStreamWaitEvent(stream, previous_step_done, 0)))
				return false;
		}
	}

	// Ensure d_context_window is allocated on GPU for the gather scratchpad or GEMM input
	GpuPortion* non_const_gpu = const_cast<GpuPortion*>(gpu_portion);
	for (size_t i = 0; i < non_const_gpu->context_ptr; ++i)
	{
		if (non_const_gpu->context_elements != input_dim || !non_const_gpu->d_context_window[i])
		{
			if (non_const_gpu->d_context_window[i])
			{
				free_vram(non_const_gpu->d_context_window[i], non_const_gpu->stream[i]);
				non_const_gpu->d_context_window[i] = nullptr;
			}
			non_const_gpu->d_context_window[i] =
			    allocate_vram(input_dim * sizeof(__nv_bfloat16), non_const_gpu->stream[i]);
			if (!non_const_gpu->d_context_window[i])
				return false;
		}
	}
	non_const_gpu->context_elements = input_dim;

	// Phase 4: Forward Gather Kernel & PCIe Bandwidth Optimization
	// If token IDs and embedding table are provided, branchlessly gather tokens into d_context_window on the GPU
	if (gather_embeddings && gpu_portion->token_ids_active[buffer_index] && gpu_embeddings &&
	    gpu_embeddings->d_table)
	{
		size_t emb_dim =
		    gpu_embeddings->embedding_dim > 0 ? gpu_embeddings->embedding_dim : AXIOM_TOKEN_DIM;
		size_t num_tok =
		    gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);
		int threads = 256;
		int blocks = static_cast<int>((input_dim + threads - 1) / threads);

		cudaGetLastError(); // Clear any sticky driver error
		gather_embeddings_kernel<<<blocks, threads, 0, stream>>>(
		    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		    static_cast<const __nv_bfloat16*>(gpu_embeddings->d_table),
		    static_cast<__nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]),
		    num_tok,
		    emb_dim,
		    gpu_embeddings->vocab_size);
		if (!CUDA_CHECK(cudaGetLastError()))
			return false;
	}

	if (!gpu_portion->d_context_window[buffer_index])
	{
		return false;
	}

	// Milestone 3: RMSNorm Forward Pass (Normalizes variance per token vector)
	// Applied only when embeddings are active to protect large context windows from variance explosion
	if (gpu_embeddings && gpu_embeddings->d_table)
	{
		size_t emb_dim =
		    gpu_embeddings->embedding_dim > 0 ? gpu_embeddings->embedding_dim : AXIOM_TOKEN_DIM;
		size_t num_tok =
		    gpu_portion->token_count > 0 ? gpu_portion->token_count : (input_dim / emb_dim);
		if (!gpu_activations->d_inv_rms || gpu_activations->norm_scale_capacity != num_tok)
		{
			if (gpu_activations->d_inv_rms)
			{
				free_vram(gpu_activations->d_inv_rms, stream);
				gpu_activations->d_inv_rms = nullptr;
				gpu_activations->norm_scale_capacity = 0;
			}
			gpu_activations->d_inv_rms = allocate_vram(num_tok * sizeof(float), stream);
			if (!gpu_activations->d_inv_rms)
				return false;
			gpu_activations->norm_scale_capacity = num_tok;
		}
		int norm_threads = static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, emb_dim)));
		__nv_bfloat16* ctx_buf =
		    static_cast<__nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]);
		normalize_tokens_kernel<<<static_cast<int>(num_tok), norm_threads, 0, stream>>>(
		    ctx_buf,
		    ctx_buf,
		    static_cast<float*>(gpu_activations->d_inv_rms),
		    num_tok,
		    emb_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(gpu_embeddings->final_scale));
		if (!CUDA_CHECK(cudaGetLastError()))
			return false;
	}
	else if (gpu_activations->d_inv_rms && gpu_activations->norm_scale_capacity > 0)
	{
		int fill_threads = 128;
		int fill_blocks = static_cast<int>(
		    (gpu_activations->norm_scale_capacity + fill_threads - 1) / fill_threads);
		fill_float_kernel<<<fill_blocks, fill_threads, 0, stream>>>(
		    static_cast<float*>(gpu_activations->d_inv_rms),
		    gpu_activations->norm_scale_capacity,
		    1.0f);
	}

	if (gpu_activations->output_elements != output_dim || !gpu_activations->d_output)
	{
		if (gpu_activations->d_output)
		{
			free_vram(gpu_activations->d_output, stream);
			gpu_activations->d_output = nullptr;
		}

		gpu_activations->d_output = allocate_vram(output_dim * sizeof(__nv_bfloat16), stream);
		if (!gpu_activations->d_output)
			return false;
		gpu_activations->output_elements = output_dim;
	}

	// The telemetry block is written by the backward pass; it starts at zero
	if (!gpu_activations->d_loss)
	{
		const size_t telemetry_bytes = telemetry_slot_count * sizeof(float);
		gpu_activations->d_loss = allocate_vram(telemetry_bytes, stream);
		if (!gpu_activations->d_loss)
			return false;
		if (!CUDA_CHECK(cudaMemsetAsync(gpu_activations->d_loss, 0, telemetry_bytes, stream)))
			return false;
	}

	if (is_transformer_readout)
	{
		size_t final_token_offset = input_dim - output_dim;
		if (!CUDA_CHECK(cudaMemcpyAsync(
		        gpu_activations->d_output,
		        static_cast<const __nv_bfloat16*>(gpu_portion->d_context_window[buffer_index]) +
		            final_token_offset,
		        output_dim * sizeof(__nv_bfloat16),
		        cudaMemcpyDeviceToDevice,
		        stream)))
		{
			return false;
		}
	}
	else
	{
		using cute::_0;
		using cute::_1;

		const int M = 1;
		const int N = static_cast<int>(output_dim);
		const int K = static_cast<int>(input_dim);

		// Visitor arguments are listed children first, then the node itself
		typename EvtStore::Arguments callback_args {
		    {
		        {}, // Accum
		        {static_cast<const ElementIn*>(gpu_weights->d_bias),
				 ElementIn(0),
				 {_0 {}, _1 {}, int32_t(N)}}, // Bias
		        {}                            // AddBias
		    },                                // EvtAddBias
		    {static_cast<ElementIn*>(gpu_activations->d_output),
			 {int64_t(N), _1 {}, int64_t(M) * N}} // Store
		};

		typename Gemm::Arguments arguments(cutlass::gemm::GemmUniversalMode::kGemm,
		                                   cutlass::gemm::GemmCoord(M, N, K),
		                                   1, // batch_count
		                                   callback_args,
		                                   gpu_portion->d_context_window[buffer_index], // ptr_A: x
		                                   gpu_weights->d_weights,                      // ptr_B: W
		                                   nullptr,     // ptr_C (the EVT does the store)
		                                   nullptr,     // ptr_D
		                                   int64_t(0),  // batch_stride_A
		                                   int64_t(0),  // batch_stride_B
		                                   int64_t(0),  // batch_stride_C
		                                   int64_t(0),  // batch_stride_D
		                                   int64_t(K),  // lda
		                                   int64_t(K),  // ldb
		                                   int64_t(0),  // ldc
		                                   int64_t(0)); // ldd

		Gemm gemm_op;

		cutlass::Status status = gemm_op.can_implement(arguments);
		if (status != cutlass::Status::kSuccess)
		{
			fprintf(
			    stderr,
			    "[CUTLASS] forward_pass unsupported (in_dim=%zu must be a multiple of %d): %s\n",
			    input_dim,
			    AlignmentIn,
			    cutlass::cutlassGetStatusString(status));
			return false;
		}

		// A single-slice GEMM needs no workspace
		if (Gemm::get_workspace_size(arguments) != 0)
		{
			fprintf(stderr, "[CUTLASS] forward_pass unexpectedly needs a workspace\n");
			return false;
		}

		status = gemm_op(arguments, nullptr, stream);
		if (status != cutlass::Status::kSuccess)
		{
			fprintf(stderr,
			        "[CUTLASS] forward_pass failed: %s\n",
			        cutlass::cutlassGetStatusString(status));
			return false;
		}
	}

	// Skip single-token tied logits/softmax during transformer training when sequence logits follow
	if (!compute_output_probs)
	{
		return CUDA_CHECK(cudaGetLastError());
	}

	// Milestone 3: Discrete Autoregressive Token Classification
	// Compute Softmax probabilities and Argmax winning token on the GPU
	size_t vocabulary_size =
	    (gpu_embeddings && gpu_embeddings->d_table)
	        ? (gpu_embeddings->active_vocab_size > 0 ? gpu_embeddings->active_vocab_size
	                                                 : gpu_embeddings->vocab_size)
	        : output_dim;
	if (gpu_activations->vocab_elements != vocabulary_size || !gpu_activations->d_probs)
	{
		if (gpu_activations->d_probs)
		{
			free_vram(gpu_activations->d_probs, stream);
			gpu_activations->d_probs = nullptr;
		}
		gpu_activations->d_probs = allocate_vram(vocabulary_size * sizeof(float), stream);
		if (!gpu_activations->d_probs)
			return false;
		gpu_activations->vocab_elements = vocabulary_size;
	}
	if (!gpu_activations->d_pred_id)
	{
		gpu_activations->d_pred_id = allocate_vram(sizeof(uint32_t), stream);
		if (!gpu_activations->d_pred_id)
			return false;
	}

	if (gpu_embeddings && gpu_embeddings->d_table)
	{
		size_t emb_dim =
		    gpu_embeddings->embedding_dim > 0 ? gpu_embeddings->embedding_dim : output_dim;

		float inv_temp =
		    (gpu_embeddings->temperature > 1e-4f) ? (1.0f / gpu_embeddings->temperature) : 1.0f;

		int l_threads = 128;
		int l_blocks = static_cast<int>((vocabulary_size + 3) / 4);
		compute_tied_logits_kernel<<<l_blocks, l_threads, 0, stream>>>(
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
		    static_cast<const __nv_bfloat16*>(gpu_embeddings->d_table),
		    static_cast<float*>(gpu_activations->d_probs),
		    vocabulary_size,
		    emb_dim,
		    inv_temp);
	}
	else
	{
		int d_threads = 256;
		int d_blocks = static_cast<int>((output_dim + d_threads - 1) / d_threads);
		copy_bf16_to_float_kernel<<<d_blocks, d_threads, 0, stream>>>(
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_output),
		    static_cast<float*>(gpu_activations->d_probs),
		    output_dim);
	}

	const bool exclude_pad = (gpu_embeddings && gpu_embeddings->d_table);
	softmax_argmax_kernel<<<1, 1024, 0, stream>>>(
	    static_cast<float*>(gpu_activations->d_probs),
	    static_cast<uint32_t*>(gpu_activations->d_pred_id),
	    vocabulary_size,
	    exclude_pad);

	return CUDA_CHECK(cudaGetLastError());
}

// Linear-only wrapper around forward_pass_with_embeddings (gpu_embeddings = nullptr). Callers: training.cpp, test_cuda_transfer.cpp.
//   gpu_portion     -> &gpu_portion / &gpu
//   gpu_weights     -> &gpu_weights / &weights
//   gpu_activations -> &gpu_activations / &acts
//   input_dim       -> input_elements_x_total / in_dim
//   output_dim      -> target_elements_y_total / out_dim
//   buffer_index    -> buffer_index / 0
extern "C" CUDA_API bool forward_pass(const GpuPortion* gpu_portion,
                                      const GpuWeights* gpu_weights,
                                      GpuActivations* gpu_activations,
                                      size_t input_dim,
                                      size_t output_dim,
                                      int buffer_index)
{
	return forward_pass_with_embeddings(gpu_portion,
	                                    nullptr,
	                                    gpu_weights,
	                                    gpu_activations,
	                                    input_dim,
	                                    output_dim,
	                                    buffer_index,
	                                    true);
}

// Benchmark fused CUTLASS BF16 GEMM (K multiple of 8). Caller: main.cpp.
//   M, N, K            -> sat_M (2048), sat_N (4096), sat_K (4096)
//   iterations         -> sat_iters (1000)
//   out_tflops         -> &sat_tflops (nullable)
//   out_bandwidth_gb_s -> &sat_bw (nullable)
//   out_avg_ms         -> &sat_avg_ms (nullable)
//   out_stability_pct  -> &sat_stability_pct (nullable; % within +-15% median)
extern "C" CUDA_API bool benchmark_cutlass_saturation(int M,
                                                      int N,
                                                      int K,
                                                      int iterations,
                                                      double* out_tflops,
                                                      double* out_bandwidth_gb_s,
                                                      float* out_avg_ms,
                                                      double* out_stability_pct)
{
	if (M <= 0 || N <= 0 || K <= 0 || iterations <= 0)
	{
		return false;
	}

	if (K % AlignmentIn != 0)
	{
		return false;
	}

	using cute::_0;
	using cute::_1;

	size_t size_A = static_cast<size_t>(M) * K * sizeof(__nv_bfloat16);
	size_t size_B = static_cast<size_t>(K) * N * sizeof(__nv_bfloat16);
	size_t size_bias = static_cast<size_t>(N) * sizeof(__nv_bfloat16);
	size_t size_out = static_cast<size_t>(M) * N * sizeof(__nv_bfloat16);

	struct ScopedDeviceBuffer
	{
		void* ptr = nullptr;
		ScopedDeviceBuffer() = default;
		ScopedDeviceBuffer(const ScopedDeviceBuffer&) = delete;
		ScopedDeviceBuffer& operator=(const ScopedDeviceBuffer&) = delete;
		~ScopedDeviceBuffer()
		{
			if (ptr)
			{
				cudaFree(ptr);
				ptr = nullptr;
			}
		}
		bool allocate(size_t bytes) { return cudaMalloc(&ptr, bytes) == cudaSuccess; }
	};

	ScopedDeviceBuffer guard_A, guard_B, guard_bias, guard_out;
	if (!guard_A.allocate(size_A) || !guard_B.allocate(size_B) ||
	    !guard_bias.allocate(size_bias) || !guard_out.allocate(size_out))
	{
		return false;
	}
	__nv_bfloat16* d_A = static_cast<__nv_bfloat16*>(guard_A.ptr);
	__nv_bfloat16* d_B = static_cast<__nv_bfloat16*>(guard_B.ptr);
	__nv_bfloat16* d_bias = static_cast<__nv_bfloat16*>(guard_bias.ptr);
	__nv_bfloat16* d_out = static_cast<__nv_bfloat16*>(guard_out.ptr);

	cudaMemset(d_A, 0x3c, size_A);
	cudaMemset(d_B, 0x3c, size_B);
	cudaMemset(d_bias, 0x00, size_bias);
	cudaMemset(d_out, 0x00, size_out);

	typename EvtStore::Arguments callback_args {
	    {
	        {}, // Accum
	        {reinterpret_cast<const ElementIn*>(d_bias),
			 ElementIn(0),
			 {_0 {}, _1 {}, int32_t(N)}},                                          // Bias
	        {}                                                                     // AddBias
	    },                                                                         // EvtAddBias
	    {reinterpret_cast<ElementIn*>(d_out), {int64_t(N), _1 {}, int64_t(M) * N}} // Store
	};

	typename Gemm::Arguments arguments(cutlass::gemm::GemmUniversalMode::kGemm,
	                                   cutlass::gemm::GemmCoord(M, N, K),
	                                   1, // batch_count
	                                   callback_args,
	                                   reinterpret_cast<ElementIn*>(d_A),
	                                   reinterpret_cast<ElementIn*>(d_B),
	                                   nullptr,
	                                   nullptr,
	                                   int64_t(0),
	                                   int64_t(0),
	                                   int64_t(0),
	                                   int64_t(0),
	                                   int64_t(K),
	                                   int64_t(K),
	                                   int64_t(0),
	                                   int64_t(0));

	Gemm gemm_op;

	cutlass::Status status = gemm_op.can_implement(arguments);
	if (status != cutlass::Status::kSuccess)
	{
		return false;
	}

	size_t workspace_size = Gemm::get_workspace_size(arguments);
	ScopedDeviceBuffer guard_workspace;
	if (workspace_size > 0 && !guard_workspace.allocate(workspace_size))
	{
		return false;
	}
	void* d_workspace = guard_workspace.ptr;

	cudaStream_t stream = nullptr;

	// Warm-up passes (locks Ada Lovelace Tensor Cores into P0 boost clock)
	for (int i = 0; i < 30; ++i)
	{
		gemm_op(arguments, d_workspace, stream);
	}
	cudaStreamSynchronize(stream);

	cudaEvent_t start = nullptr, stop = nullptr;
	cudaEventCreate(&start);
	cudaEventCreate(&stop);

	const int batch_count = std::min(10, std::max(1, iterations));
	std::vector<float> batch_avg_ms;
	batch_avg_ms.reserve(static_cast<size_t>(batch_count));
	float total_ms = 0.0f;
	int completed = 0;

	for (int b = 0; b < batch_count; ++b)
	{
		const int remaining_batches = batch_count - b;
		const int remaining_iters = iterations - completed;
		const int step_iters = std::max(1, remaining_iters / remaining_batches);

		cudaEventRecord(start, stream);
		for (int i = 0; i < step_iters; ++i)
		{
			gemm_op(arguments, d_workspace, stream);
		}
		cudaEventRecord(stop, stream);
		cudaEventSynchronize(stop);

		float batch_ms = 0.0f;
		cudaEventElapsedTime(&batch_ms, start, stop);
		if (batch_ms > 0.0f)
		{
			total_ms += batch_ms;
			batch_avg_ms.push_back(batch_ms / static_cast<float>(step_iters));
		}
		completed += step_iters;
	}

	cudaEventDestroy(start);
	cudaEventDestroy(stop);

	if (total_ms <= 0.0f || completed <= 0)
	{
		return false;
	}

	if (out_stability_pct)
	{
		if (batch_avg_ms.size() <= 1)
		{
			*out_stability_pct = 100.0;
		}
		else
		{
			std::vector<float> sorted_ms = batch_avg_ms;
			std::sort(sorted_ms.begin(), sorted_ms.end());
			const float median_ms = sorted_ms[sorted_ms.size() / 2];
			int stable_batches = 0;
			for (float sample_ms : batch_avg_ms)
			{
				if (median_ms > 0.0f && sample_ms <= median_ms * 1.15f &&
				    sample_ms >= median_ms * 0.85f)
				{
					++stable_batches;
				}
			}
			*out_stability_pct = (100.0 * static_cast<double>(stable_batches)) /
			                     static_cast<double>(batch_avg_ms.size());
		}
	}

	float avg_ms = total_ms / static_cast<float>(completed);
	if (out_avg_ms)
		*out_avg_ms = avg_ms;

	double flops_per_iter =
	    2.0 * static_cast<double>(M) * static_cast<double>(N) * static_cast<double>(K);
	double total_flops = flops_per_iter * static_cast<double>(completed);
	double achieved_tflops = (total_flops / 1e12) / (total_ms / 1000.0);
	if (out_tflops)
		*out_tflops = achieved_tflops;

	double bytes_per_iter = static_cast<double>(size_A + size_B + size_bias + size_out);
	double total_bytes = bytes_per_iter * static_cast<double>(completed);
	double achieved_bw_gb_s = (total_bytes / 1e9) / (total_ms / 1000.0);
	if (out_bandwidth_gb_s)
		*out_bandwidth_gb_s = achieved_bw_gb_s;

	return true;
}

// Grid-stride uint4 copy for VRAM bandwidth benchmark (called by benchmark_vram_saturation).
//   src          -> d_src (16B-aligned VRAM)
//   dst          -> d_dst (16B-aligned VRAM)
//   num_elements -> buf_size / sizeof(uint4)
__global__ void vram_saturation_kernel(const uint4* __restrict__ src,
                                       uint4* __restrict__ dst,
                                       size_t num_elements)
{
	size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	size_t stride = static_cast<size_t>(blockDim.x) * gridDim.x;
	for (size_t i = idx; i < num_elements; i += stride)
	{
		dst[i] = src[i];
	}
}

// Grid-stride uint4 compare; atomicAdds mismatches to mismatch_count (called by benchmark_vram_saturation).
//   src            -> d_src
//   dst            -> d_dst
//   num_elements   -> buf_size / sizeof(uint4)
//   mismatch_count -> d_mismatches (device uint32_t, zeroed)
__global__ static void verify_vram_kernel(const uint4* __restrict__ src,
                                          const uint4* __restrict__ dst,
                                          size_t num_elements,
                                          uint32_t* __restrict__ mismatch_count)
{
	size_t idx = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
	size_t stride = static_cast<size_t>(blockDim.x) * gridDim.x;
	uint32_t local_mismatches = 0;
	for (size_t i = idx; i < num_elements; i += stride)
	{
		const uint4 a = src[i];
		const uint4 b = dst[i];
		if (a.x != b.x || a.y != b.y || a.z != b.z || a.w != b.w)
		{
			++local_mismatches;
		}
	}
	if (local_mismatches > 0)
	{
		atomicAdd(mismatch_count, local_mismatches);
	}
}

// Allocate 2 VRAM buffers (<= 3 GB each), time 15 copies, verify integrity. Caller: main.cpp.
//   safety_headroom_bytes -> SAFETY_HEADROOM_BYTES (2 GB)
//   out_allocated_bytes   -> &vram_alloc_bytes (nullable)
//   out_bandwidth_gb_s    -> &vram_bw_gb_s (nullable)
//   out_elapsed_ms        -> &vram_elapsed_ms (nullable)
//   out_remaining_bytes   -> &vram_remaining_bytes (nullable)
extern "C" CUDA_API bool benchmark_vram_saturation(size_t safety_headroom_bytes,
                                                   size_t* out_allocated_bytes,
                                                   double* out_bandwidth_gb_s,
                                                   float* out_elapsed_ms,
                                                   size_t* out_remaining_bytes)
{
	size_t free_vram = 0, total_vram = 0;
	if (cudaMemGetInfo(&free_vram, &total_vram) != cudaSuccess)
	{
		return false;
	}

	if (free_vram <= safety_headroom_bytes)
	{
		return false;
	}

	size_t safe_budget = free_vram - safety_headroom_bytes;
	// Allocate 2 buffers: src and dst, 16-byte aligned
	size_t buf_size = (safe_budget / 2 / 16) * 16;
	constexpr size_t MAX_BUF_PER_SIDE = 3ULL * 1024 * 1024 * 1024; // 3 GB each = 6 GB total max
	if (buf_size > MAX_BUF_PER_SIDE)
	{
		buf_size = MAX_BUF_PER_SIDE;
	}

	struct ScopedDeviceBuffer
	{
		void* ptr = nullptr;
		ScopedDeviceBuffer() = default;
		ScopedDeviceBuffer(const ScopedDeviceBuffer&) = delete;
		ScopedDeviceBuffer& operator=(const ScopedDeviceBuffer&) = delete;
		~ScopedDeviceBuffer()
		{
			if (ptr)
			{
				cudaFree(ptr);
				ptr = nullptr;
			}
		}
		bool allocate(size_t bytes) { return cudaMalloc(&ptr, bytes) == cudaSuccess; }
	};

	ScopedDeviceBuffer guard_src, guard_dst, guard_mismatches;
	if (!guard_src.allocate(buf_size) || !guard_dst.allocate(buf_size) ||
	    !guard_mismatches.allocate(sizeof(uint32_t)))
	{
		return false;
	}
	uint4* d_src = static_cast<uint4*>(guard_src.ptr);
	uint4* d_dst = static_cast<uint4*>(guard_dst.ptr);
	uint32_t* d_mismatches = static_cast<uint32_t*>(guard_mismatches.ptr);

	size_t remaining_free = 0, remaining_total = 0;
	if (cudaMemGetInfo(&remaining_free, &remaining_total) == cudaSuccess && out_remaining_bytes)
	{
		*out_remaining_bytes = remaining_free;
	}

	bool bench_ok = CUDA_CHECK(cudaMemset(d_src, 0x3c, buf_size)) &&
	                CUDA_CHECK(cudaMemset(d_dst, 0x00, buf_size)) &&
	                CUDA_CHECK(cudaMemset(d_mismatches, 0, sizeof(uint32_t)));

	int device_id = 0;
	int sm_count = 0;
	CUDA_CHECK(cudaGetDevice(&device_id));
	CUDA_CHECK(cudaDeviceGetAttribute(&sm_count, cudaDevAttrMultiProcessorCount, device_id));
	if (sm_count <= 0)
	{
		sm_count = 32;
	}

	size_t num_elements = buf_size / sizeof(uint4);
	int threads = 256;
	int blocks = sm_count * 8;

	// Warmup
	if (bench_ok)
	{
		cudaGetLastError();
		vram_saturation_kernel<<<blocks, threads>>>(d_src, d_dst, num_elements);
		bench_ok = CUDA_CHECK(cudaGetLastError()) && CUDA_CHECK(cudaDeviceSynchronize());
	}

	cudaEvent_t start = nullptr, stop = nullptr;
	float total_ms = 0.0f;
	bool verify_ok = false;
	constexpr int passes = 15;

	if (bench_ok && CUDA_CHECK(cudaEventCreate(&start)) && CUDA_CHECK(cudaEventCreate(&stop)))
	{
		bool timed_ok = CUDA_CHECK(cudaEventRecord(start));
		for (int p = 0; p < passes && timed_ok; ++p)
		{
			cudaGetLastError();
			vram_saturation_kernel<<<blocks, threads>>>(d_src, d_dst, num_elements);
			timed_ok = CUDA_CHECK(cudaGetLastError());
		}
		timed_ok = timed_ok && CUDA_CHECK(cudaEventRecord(stop)) &&
		           CUDA_CHECK(cudaEventSynchronize(stop)) &&
		           CUDA_CHECK(cudaEventElapsedTime(&total_ms, start, stop));

		if (timed_ok)
		{
			cudaGetLastError();
			verify_vram_kernel<<<blocks, threads>>>(d_src, d_dst, num_elements, d_mismatches);
			uint32_t h_mismatches = 1U;
			verify_ok = CUDA_CHECK(cudaGetLastError()) &&
			            CUDA_CHECK(cudaMemcpy(&h_mismatches,
			                                  d_mismatches,
			                                  sizeof(uint32_t),
			                                  cudaMemcpyDeviceToHost)) &&
			            (h_mismatches == 0U);
		}
	}

	if (start)
		CUDA_CHECK(cudaEventDestroy(start));
	if (stop)
		CUDA_CHECK(cudaEventDestroy(stop));

	if (total_ms <= 0.0f || !verify_ok)
	{
		return false;
	}

	if (out_allocated_bytes)
		*out_allocated_bytes = buf_size * 2;
	if (out_elapsed_ms)
		*out_elapsed_ms = total_ms;

	double total_bytes_transferred =
	    2.0 * static_cast<double>(buf_size) * static_cast<double>(passes);
	double achieved_bw = (total_bytes_transferred / 1e9) / (total_ms / 1000.0);
	if (out_bandwidth_gb_s)
		*out_bandwidth_gb_s = achieved_bw;

	return true;
}

// =============================================================================
// Phase 3: Multi-Head Attention, SwiGLU & Transformer Block Implementations
// =============================================================================

// 16x16 shared-memory tiled fallback GEMM: C[M,N] = op(A) * op(B), FP32 accum -> BF16.
//   A, B, C                  -> matrix_a, matrix_b, matrix_c (batched_gemm_multiply)
//   M, N, K                  -> rows_a, cols_b, common_dim
//   transpose_A, transpose_B -> transpose_a, transpose_b
__global__ static void batched_gemm_multiply_kernel(const __nv_bfloat16* __restrict__ A,
                                                    const __nv_bfloat16* __restrict__ B,
                                                    __nv_bfloat16* __restrict__ C,
                                                    int M,
                                                    int N,
                                                    int K,
                                                    bool transpose_A,
                                                    bool transpose_B)
{
	__shared__ float tile_a[16][16];
	__shared__ float tile_b[16][16];

	int col = blockIdx.x * 16 + threadIdx.x;
	int row = blockIdx.y * 16 + threadIdx.y;

	float sum = 0.0f;
	for (int base_k = 0; base_k < K; base_k += 16)
	{
		int a_k = base_k + threadIdx.x;
		int b_k = base_k + threadIdx.y;

		if (row < M && a_k < K)
		{
			tile_a[threadIdx.y][threadIdx.x] = transpose_A ? __bfloat162float(A[a_k * M + row])
			                                               : __bfloat162float(A[row * K + a_k]);
		}
		else
		{
			tile_a[threadIdx.y][threadIdx.x] = 0.0f;
		}

		if (b_k < K && col < N)
		{
			tile_b[threadIdx.y][threadIdx.x] = transpose_B ? __bfloat162float(B[col * K + b_k])
			                                               : __bfloat162float(B[b_k * N + col]);
		}
		else
		{
			tile_b[threadIdx.y][threadIdx.x] = 0.0f;
		}

		__syncthreads();

#pragma unroll
		for (int k = 0; k < 16; ++k)
		{
			sum += tile_a[threadIdx.y][k] * tile_b[k][threadIdx.x];
		}

		__syncthreads();
	}

	if (row < M && col < N)
	{
		C[row * N + col] = __float2bfloat16(sum);
	}
}

// BF16 GEMM C = op(A) * op(B); CUTLASS Tensor Cores for NN/NT when aligned, else batched_gemm_multiply_kernel.
// Callers: transformer_forward_block, forward_trained_step, backward_pass.cu.
//   matrix_a                 -> d_normalized_attention / d_attention_output / d_intermediate_swiglu / d_tile_dz_bf16
//   matrix_b                 -> layer weight (Q/K/V/O/gate/up/down) / emb_tbl
//   matrix_c                 -> d_query / d_key / d_value / d_ffn_output / d_dh_bf16
//   rows_a, cols_b           -> S / 1 / chunk_s, D / F
//   common_dim               -> D / F / vocabulary_size
//   transpose_a, transpose_b -> false, false
//   stream                   -> s / stream
// Column-coalesced M=1 BF16 GEMV for row-major W[K x N]: y[N] = x[K] * W[K x N].
// 128 threads/block (4 x 32): each tx lane loads 8 contiguous BF16 weights via uint4 (64B/row),
// while ty splits K across 32 rows and reduces in padded shared memory.
__global__ static void gemv_bf16_kernel(const __nv_bfloat16* __restrict__ input_vector,
                                        const __nv_bfloat16* __restrict__ weight_matrix,
                                        __nv_bfloat16* __restrict__ output_vector,
                                        int cols_b,
                                        int common_dim)
{
	const int tx = threadIdx.x; // 0..3 (4 x 8 = 32 output columns per block)
	const int ty = threadIdx.y; // 0..31 (K split lanes)
	const int block_col_base = static_cast<int>(blockIdx.x) * 32;
	const int col_base = block_col_base + tx * 8;

	float acc[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
	if (col_base + 8 <= cols_b)
	{
		const size_t stride_n = static_cast<size_t>(cols_b);
		for (int k = ty; k < common_dim; k += 32)
		{
			const float x_val = __bfloat162float(__ldg(&input_vector[k]));
			const uint4 packed = *reinterpret_cast<const uint4*>(
			    weight_matrix + static_cast<size_t>(k) * stride_n + col_base);
			const __nv_bfloat162* pairs = reinterpret_cast<const __nv_bfloat162*>(&packed);
#pragma unroll
			for (int p = 0; p < 4; ++p)
			{
				const float2 w_pair = __bfloat1622float2(pairs[p]);
				acc[p * 2] = fmaf(x_val, w_pair.x, acc[p * 2]);
				acc[p * 2 + 1] = fmaf(x_val, w_pair.y, acc[p * 2 + 1]);
			}
		}
	}

	__shared__ float shared_partial[32][33];
#pragma unroll
	for (int i = 0; i < 8; ++i)
	{
		shared_partial[ty][tx * 8 + i] = acc[i];
	}
	__syncthreads();

	const int flat_tid = ty * 4 + tx;
	if (flat_tid < 32 && (block_col_base + flat_tid) < cols_b)
	{
		float total = 0.0f;
#pragma unroll
		for (int r = 0; r < 32; ++r)
		{
			total += shared_partial[r][flat_tid];
		}
		output_vector[block_col_base + flat_tid] = __float2bfloat16(total);
	}
}

extern "C" CUDA_API bool batched_gemm_multiply(const void* matrix_a,
                                               const void* matrix_b,
                                               void* matrix_c,
                                               int rows_a,
                                               int cols_b,
                                               int common_dim,
                                               bool transpose_a,
                                               bool transpose_b,
                                               void* stream)
{
	if (!matrix_a || !matrix_b || !matrix_c || rows_a <= 0 || cols_b <= 0 || common_dim <= 0)
	{
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;

	// Fast-path for M=1 autoregressive decode: coalesced 128-bit uint4 BF16 GEMV
	const bool weight_aligned_16 = ((reinterpret_cast<uintptr_t>(matrix_b) & 15U) == 0U);
	if (rows_a == 1 && !transpose_a && !transpose_b && (cols_b % 8 == 0) && weight_aligned_16)
	{
		dim3 block_dim(4, 32);
		dim3 grid_dim(static_cast<unsigned int>((cols_b + 31) / 32));
		gemv_bf16_kernel<<<grid_dim, block_dim, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(matrix_a),
		    static_cast<const __nv_bfloat16*>(matrix_b),
		    static_cast<__nv_bfloat16*>(matrix_c),
		    cols_b,
		    common_dim);
		return CUDA_CHECK(cudaGetLastError());
	}

	// Fast-path: CUTLASS sm_89 Tensor Core MMA (m16n8k16 BF16 -> FP32 accumulate)
	const bool use_large_tile = (rows_a >= 128 && cols_b >= 128 && common_dim >= 64);
	if (!transpose_a && !transpose_b && (common_dim % AlignmentIn == 0) &&
	    (cols_b % AlignmentIn == 0))
	{
		cutlass::gemm::GemmCoord problem_size(rows_a, cols_b, common_dim);
		auto run_nn = [&](auto gemm_op) -> bool
		{
			using GemmType = decltype(gemm_op);
			typename GemmType::Arguments args(cutlass::gemm::GemmUniversalMode::kGemm,
			                                  problem_size,
			                                  1,
			                                  {ElementCompute(1.0f), ElementCompute(0.0f)},
			                                  reinterpret_cast<const ElementIn*>(matrix_a),
			                                  reinterpret_cast<const ElementIn*>(matrix_b),
			                                  reinterpret_cast<const ElementIn*>(matrix_c),
			                                  reinterpret_cast<ElementIn*>(matrix_c),
			                                  static_cast<int64_t>(rows_a) * common_dim,
			                                  static_cast<int64_t>(common_dim) * cols_b,
			                                  static_cast<int64_t>(rows_a) * cols_b,
			                                  static_cast<int64_t>(rows_a) * cols_b,
			                                  common_dim,
			                                  cols_b,
			                                  cols_b,
			                                  cols_b);
			return gemm_op.can_implement(args) == cutlass::Status::kSuccess &&
			       GemmType::get_workspace_size(args) == 0 &&
			       gemm_op.initialize(args, nullptr, s) == cutlass::Status::kSuccess &&
			       gemm_op.run(s) == cutlass::Status::kSuccess;
		};
		if ((use_large_tile && run_nn(CutlassBatchedGemmLarge {})) || run_nn(CutlassBatchedGemm {}))
		{
			return CUDA_CHECK(cudaGetLastError());
		}
	}
	else if (!transpose_a && transpose_b && (common_dim % AlignmentIn == 0) &&
	         (cols_b % AlignmentIn == 0))
	{
		cutlass::gemm::GemmCoord problem_size(rows_a, cols_b, common_dim);
		auto run_nt = [&](auto gemm_op) -> bool
		{
			using GemmType = decltype(gemm_op);
			typename GemmType::Arguments args(cutlass::gemm::GemmUniversalMode::kGemm,
			                                  problem_size,
			                                  1,
			                                  {ElementCompute(1.0f), ElementCompute(0.0f)},
			                                  reinterpret_cast<const ElementIn*>(matrix_a),
			                                  reinterpret_cast<const ElementIn*>(matrix_b),
			                                  reinterpret_cast<const ElementIn*>(matrix_c),
			                                  reinterpret_cast<ElementIn*>(matrix_c),
			                                  static_cast<int64_t>(rows_a) * common_dim,
			                                  static_cast<int64_t>(cols_b) * common_dim,
			                                  static_cast<int64_t>(rows_a) * cols_b,
			                                  static_cast<int64_t>(rows_a) * cols_b,
			                                  common_dim,
			                                  common_dim,
			                                  cols_b,
			                                  cols_b);
			return gemm_op.can_implement(args) == cutlass::Status::kSuccess &&
			       GemmType::get_workspace_size(args) == 0 &&
			       gemm_op.initialize(args, nullptr, s) == cutlass::Status::kSuccess &&
			       gemm_op.run(s) == cutlass::Status::kSuccess;
		};
		if ((use_large_tile && run_nt(CutlassBatchedGemmTransBLarge {})) ||
		    run_nt(CutlassBatchedGemmTransB {}))
		{
			return CUDA_CHECK(cudaGetLastError());
		}
	}

	dim3 block_dim(16, 16);
	dim3 grid_dim((cols_b + block_dim.x - 1) / block_dim.x,
	              (rows_a + block_dim.y - 1) / block_dim.y);

	batched_gemm_multiply_kernel<<<grid_dim, block_dim, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(matrix_a),
	    static_cast<const __nv_bfloat16*>(matrix_b),
	    static_cast<__nv_bfloat16*>(matrix_c),
	    rows_a,
	    cols_b,
	    common_dim,
	    transpose_a,
	    transpose_b);

	return CUDA_CHECK(cudaGetLastError());
}

// 16x16 tiled fallback: FP32 C = alpha * A^T * B + beta * C with non-finite clamp.
//   matrix_a, matrix_b       -> matrix_a, matrix_b (accumulate_transpose_left)
//   matrix_c                 -> FP32 in/out buffer
//   rows_out, cols_out       -> cols of A, cols of B
//   common_dim               -> rows of A and B
//   alpha, beta              -> scales for A^T*B and prior C
__global__ static void transpose_left_kernel(const __nv_bfloat16* __restrict__ matrix_a,
                                             const __nv_bfloat16* __restrict__ matrix_b,
                                             float* __restrict__ matrix_c,
                                             int rows_out,
                                             int cols_out,
                                             int common_dim,
                                             float alpha,
                                             float beta)
{
	__shared__ float tile_a[16][17];
	__shared__ float tile_b[16][17];

	int col = blockIdx.x * 16 + threadIdx.x;
	int row = blockIdx.y * 16 + threadIdx.y;
	int load_row = blockIdx.y * 16 + threadIdx.x;

	float sum = 0.0f;
	for (int base_k = 0; base_k < common_dim; base_k += 16)
	{
		int load_k = base_k + threadIdx.y;
		tile_a[threadIdx.x][threadIdx.y] =
		    (load_row < rows_out && load_k < common_dim)
		        ? __bfloat162float(matrix_a[static_cast<size_t>(load_k) * rows_out + load_row])
		        : 0.0f;
		tile_b[threadIdx.y][threadIdx.x] =
		    (col < cols_out && load_k < common_dim)
		        ? __bfloat162float(matrix_b[static_cast<size_t>(load_k) * cols_out + col])
		        : 0.0f;
		__syncthreads();
#pragma unroll
		for (int k = 0; k < 16; ++k)
		{
			sum += tile_a[threadIdx.y][k] * tile_b[k][threadIdx.x];
		}
		__syncthreads();
	}

	if (row < rows_out && col < cols_out)
	{
		const size_t out_idx = static_cast<size_t>(row) * cols_out + col;
		const float scaled = isfinite(sum) ? (alpha * sum) : 0.0f;
		const float prev =
		    (beta != 0.0f && isfinite(matrix_c[out_idx])) ? (beta * matrix_c[out_idx]) : 0.0f;
		const float combined = prev + scaled;
		matrix_c[out_idx] = isfinite(combined) ? combined : 0.0f;
	}
}

// 16x16 tiled fallback: FP32 C = A * B^T with non-finite clamp.
//   matrix_a, matrix_b -> matrix_a, matrix_b (multiply_transpose_right)
//   matrix_c           -> FP32 output buffer
//   rows_out, cols_out -> rows of A, rows of B
//   common_dim         -> cols of A and B
__global__ static void transpose_right_kernel(const __nv_bfloat16* __restrict__ matrix_a,
                                              const __nv_bfloat16* __restrict__ matrix_b,
                                              float* __restrict__ matrix_c,
                                              int rows_out,
                                              int cols_out,
                                              int common_dim)
{
	__shared__ float tile_a[16][17];
	__shared__ float tile_b[16][17];

	int col = blockIdx.x * 16 + threadIdx.x;
	int row = blockIdx.y * 16 + threadIdx.y;
	int load_col = blockIdx.x * 16 + threadIdx.y;

	float sum = 0.0f;
	for (int base_k = 0; base_k < common_dim; base_k += 16)
	{
		int load_k = base_k + threadIdx.x;
		tile_a[threadIdx.y][threadIdx.x] =
		    (row < rows_out && load_k < common_dim)
		        ? __bfloat162float(matrix_a[static_cast<size_t>(row) * common_dim + load_k])
		        : 0.0f;
		tile_b[threadIdx.x][threadIdx.y] =
		    (load_col < cols_out && load_k < common_dim)
		        ? __bfloat162float(matrix_b[static_cast<size_t>(load_col) * common_dim + load_k])
		        : 0.0f;
		__syncthreads();
#pragma unroll
		for (int k = 0; k < 16; ++k)
		{
			sum += tile_a[threadIdx.y][k] * tile_b[k][threadIdx.x];
		}
		__syncthreads();
	}

	if (row < rows_out && col < cols_out)
	{
		matrix_c[static_cast<size_t>(row) * cols_out + col] = isfinite(sum) ? sum : 0.0f;
	}
}

// FP32 C = alpha * A^T * B + beta * C (CUTLASS TN, else transpose_left_kernel). Caller: backward_pass.cu.
//   matrix_a           -> activations / d_tile_dz_bf16
//   matrix_b           -> x_tile / d_grad_bf16_temp
//   matrix_c           -> d_grad_table / layer grad buffer
//   rows_out, cols_out -> vocabulary_size / F / D, emb_dim / D / F
//   common_dim         -> chunk_s / S
//   alpha, beta        -> gradient_scale / (0.0 overwrite, 1.0 accum)
//   stream             -> stream / s
extern "C" CUDA_API bool accumulate_transpose_left(const void* matrix_a,
                                                   const void* matrix_b,
                                                   float* matrix_c,
                                                   int rows_out,
                                                   int cols_out,
                                                   int common_dim,
                                                   float alpha,
                                                   float beta,
                                                   void* stream)
{
	if (!matrix_a || !matrix_b || !matrix_c || rows_out <= 0 || cols_out <= 0 || common_dim <= 0)
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	const bool use_large_tile = (rows_out >= 128 && cols_out >= 128 && common_dim >= 64);
	if ((rows_out % AlignmentIn == 0) && (cols_out % AlignmentIn == 0))
	{
		cutlass::gemm::GemmCoord problem_size(rows_out, cols_out, common_dim);
		auto run_tn = [&](auto gemm_op) -> bool
		{
			using GemmType = decltype(gemm_op);
			typename GemmType::Arguments args(cutlass::gemm::GemmUniversalMode::kGemm,
			                                  problem_size,
			                                  1,
			                                  {ElementCompute(alpha), ElementCompute(beta)},
			                                  reinterpret_cast<const ElementIn*>(matrix_a),
			                                  reinterpret_cast<const ElementIn*>(matrix_b),
			                                  matrix_c,
			                                  matrix_c,
			                                  static_cast<int64_t>(common_dim) * rows_out,
			                                  static_cast<int64_t>(common_dim) * cols_out,
			                                  static_cast<int64_t>(rows_out) * cols_out,
			                                  static_cast<int64_t>(rows_out) * cols_out,
			                                  rows_out,
			                                  cols_out,
			                                  cols_out,
			                                  cols_out);
			return gemm_op.can_implement(args) == cutlass::Status::kSuccess &&
			       GemmType::get_workspace_size(args) == 0 &&
			       gemm_op.initialize(args, nullptr, s) == cutlass::Status::kSuccess &&
			       gemm_op.run(s) == cutlass::Status::kSuccess;
		};
		if ((use_large_tile && run_tn(CutlassGemmTnFloatLarge {})) || run_tn(CutlassGemmTnFloat {}))
		{
			return CUDA_CHECK(cudaGetLastError());
		}
	}

	dim3 block_dim(16, 16);
	dim3 grid_dim((cols_out + 15) / 16, (rows_out + 15) / 16);
	transpose_left_kernel<<<grid_dim, block_dim, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(matrix_a),
	    static_cast<const __nv_bfloat16*>(matrix_b),
	    matrix_c,
	    rows_out,
	    cols_out,
	    common_dim,
	    alpha,
	    beta);
	return CUDA_CHECK(cudaGetLastError());
}

// FP32 C = A^T * B (forwards to accumulate_transpose_left with alpha=1, beta=0).
//   matrix_a, matrix_b, matrix_c      -> forwarded to accumulate_transpose_left
//   rows_out, cols_out, common_dim    -> forwarded to accumulate_transpose_left
//   stream                            -> forwarded to accumulate_transpose_left
extern "C" CUDA_API bool multiply_transpose_left(const void* matrix_a,
                                                 const void* matrix_b,
                                                 float* matrix_c,
                                                 int rows_out,
                                                 int cols_out,
                                                 int common_dim,
                                                 void* stream)
{
	return accumulate_transpose_left(
	    matrix_a, matrix_b, matrix_c, rows_out, cols_out, common_dim, 1.0f, 0.0f, stream);
}

// FP32 C = A * B^T (CUTLASS NT, else transpose_right_kernel). Caller: backward_pass.cu.
//   matrix_a           -> x_tile / ctx_base / d_grad_bf16_temp
//   matrix_b           -> emb_tbl / layer weight matrix
//   matrix_c           -> d_tile_logits_f32 / d_grad_{gate,mid}_float
//   rows_out, cols_out -> chunk_s / S, vocabulary_size / F / D
//   common_dim         -> emb_dim / D / F
//   stream             -> stream / s
extern "C" CUDA_API bool multiply_transpose_right(const void* matrix_a,
                                                  const void* matrix_b,
                                                  float* matrix_c,
                                                  int rows_out,
                                                  int cols_out,
                                                  int common_dim,
                                                  void* stream)
{
	if (!matrix_a || !matrix_b || !matrix_c || rows_out <= 0 || cols_out <= 0 || common_dim <= 0)
	{
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);
	const bool use_large_tile = (rows_out >= 128 && cols_out >= 128 && common_dim >= 64);
	if ((common_dim % AlignmentIn == 0) && (cols_out % AlignmentFloatOut == 0))
	{
		cutlass::gemm::GemmCoord problem_size(rows_out, cols_out, common_dim);
		auto run_nt = [&](auto gemm_op) -> bool
		{
			using GemmType = decltype(gemm_op);
			typename GemmType::Arguments args(cutlass::gemm::GemmUniversalMode::kGemm,
			                                  problem_size,
			                                  1,
			                                  {ElementCompute(1.0f), ElementCompute(0.0f)},
			                                  reinterpret_cast<const ElementIn*>(matrix_a),
			                                  reinterpret_cast<const ElementIn*>(matrix_b),
			                                  matrix_c,
			                                  matrix_c,
			                                  static_cast<int64_t>(rows_out) * common_dim,
			                                  static_cast<int64_t>(cols_out) * common_dim,
			                                  static_cast<int64_t>(rows_out) * cols_out,
			                                  static_cast<int64_t>(rows_out) * cols_out,
			                                  common_dim,
			                                  common_dim,
			                                  cols_out,
			                                  cols_out);
			return gemm_op.can_implement(args) == cutlass::Status::kSuccess &&
			       GemmType::get_workspace_size(args) == 0 &&
			       gemm_op.initialize(args, nullptr, s) == cutlass::Status::kSuccess &&
			       gemm_op.run(s) == cutlass::Status::kSuccess;
		};
		if ((use_large_tile && run_nt(CutlassGemmNtFloatLarge {})) || run_nt(CutlassGemmNtFloat {}))
		{
			return CUDA_CHECK(cudaGetLastError());
		}
	}

	dim3 block_dim(16, 16);
	dim3 grid_dim((cols_out + 15) / 16, (rows_out + 15) / 16);
	transpose_right_kernel<<<grid_dim, block_dim, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(matrix_a),
	    static_cast<const __nv_bfloat16*>(matrix_b),
	    matrix_c,
	    rows_out,
	    cols_out,
	    common_dim);
	return CUDA_CHECK(cudaGetLastError());
}

// Tiled causal attention with online softmax (head_dim <= 64, 4Q x 32KV tiles). Fallback in fused_causal_attention.
//   query, key, value, output -> buffers from fused_causal_attention
//   sequence_length           -> sequence_length
//   embedding_dim             -> embedding_dim
//   head_dim                  -> embedding_dim / num_heads
//   scale                     -> 1.0f / sqrtf(head_dim)
__global__ static void flash_attention_kernel(const __nv_bfloat16* __restrict__ query,
                                              const __nv_bfloat16* __restrict__ key,
                                              const __nv_bfloat16* __restrict__ value,
                                              __nv_bfloat16* __restrict__ output,
                                              size_t sequence_length,
                                              size_t embedding_dim,
                                              size_t head_dim,
                                              float scale)
{
	constexpr size_t query_tile = 4;
	constexpr size_t key_tile = 32;

	__shared__ __nv_bfloat16 shared_key[key_tile][64];
	__shared__ __nv_bfloat16 shared_value[key_tile][64];

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * head_dim;
	const size_t block_q_start = static_cast<size_t>(blockIdx.x) * query_tile;
	const size_t q_row = block_q_start + static_cast<size_t>(warp_id);

	float q0 = 0.0f;
	float q1 = 0.0f;
	if (q_row < sequence_length)
	{
		const __nv_bfloat16* q_vec = query + q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			q0 = __bfloat162float(q_vec[lane]);
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			q1 = __bfloat162float(q_vec[lane + 32]);
		}
	}

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	float acc0 = 0.0f;
	float acc1 = 0.0f;

	const size_t max_q_in_block = (block_q_start + query_tile - 1 < sequence_length)
	                                  ? (block_q_start + query_tile - 1)
	                                  : (sequence_length - 1);

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		const size_t tile_len =
		    (kv_start + key_tile <= sequence_length) ? key_tile : (sequence_length - kv_start);

#pragma unroll
		for (size_t step = 0; step < key_tile; step += 4)
		{
			const size_t local_row = step + static_cast<size_t>(warp_id);
			if (local_row < tile_len)
			{
				const size_t global_row = kv_start + local_row;
				const size_t base_idx = global_row * embedding_dim + head_offset;
				if (static_cast<size_t>(lane) < head_dim)
				{
					shared_key[local_row][lane] = key[base_idx + lane];
					shared_value[local_row][lane] = value[base_idx + lane];
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					shared_key[local_row][lane + 32] = key[base_idx + lane + 32];
					shared_value[local_row][lane + 32] = value[base_idx + lane + 32];
				}
			}
		}
		__syncthreads();

		if (q_row < sequence_length)
		{
			const size_t causal_end =
			    (q_row >= kv_start)
			        ? ((q_row - kv_start + 1 < tile_len) ? (q_row - kv_start + 1) : tile_len)
			        : 0;
			for (size_t k_idx = 0; k_idx < causal_end; ++k_idx)
			{
				float dot = 0.0f;
				if (static_cast<size_t>(lane) < head_dim)
				{
					dot += q0 * __bfloat162float(shared_key[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					dot += q1 * __bfloat162float(shared_key[k_idx][lane + 32]);
				}
#pragma unroll
				for (int offset = 16; offset > 0; offset >>= 1)
				{
					dot += __shfl_xor_sync(0xffffffff, dot, offset);
				}

				const float score = dot * scale;
				const float new_max = fmaxf(max_score, score);
				const float exp_prev = (sum_exp > 0.0f) ? expf(max_score - new_max) : 0.0f;
				const float exp_curr = expf(score - new_max);
				sum_exp = sum_exp * exp_prev + exp_curr;
				max_score = new_max;

				if (static_cast<size_t>(lane) < head_dim)
				{
					acc0 = acc0 * exp_prev + exp_curr * __bfloat162float(shared_value[k_idx][lane]);
				}
				if (static_cast<size_t>(lane + 32) < head_dim)
				{
					acc1 = acc1 * exp_prev +
					       exp_curr * __bfloat162float(shared_value[k_idx][lane + 32]);
				}
			}
		}
		__syncthreads();
	}

	if (q_row < sequence_length)
	{
		const float inv_sum = 1.0f / (sum_exp > 1e-12f ? sum_exp : 1.0f);
		__nv_bfloat16* out_vec = output + q_row * embedding_dim + head_offset;
		if (static_cast<size_t>(lane) < head_dim)
		{
			out_vec[lane] = __float2bfloat16(acc0 * inv_sum);
		}
		if (static_cast<size_t>(lane + 32) < head_dim)
		{
			out_vec[lane + 32] = __float2bfloat16(acc1 * inv_sum);
		}
	}
}

// Load [row_count x 64] BF16 head tile into padded smem[row][72] via uint4 (zero-pads past sequence_length).
//   source          -> query / key / value (tensor_attention_kernel)
//   destination     -> shared_qo.q_init / shared_k / shared_v
//   row_start       -> block_q_start / kv_start
//   row_count       -> query_tile (64) / key_tile (32)
//   sequence_length -> sequence_length
//   embedding_dim   -> embedding_dim (row stride)
//   head_offset     -> blockIdx.y * 64U
__device__ __forceinline__ void load_head_tile(const __nv_bfloat16* __restrict__ source,
                                               __nv_bfloat16 destination[][72],
                                               size_t row_start,
                                               size_t row_count,
                                               size_t sequence_length,
                                               size_t embedding_dim,
                                               size_t head_offset)
{
	const size_t total_chunks = row_count * 8U;
	for (size_t chunk = threadIdx.x; chunk < total_chunks; chunk += blockDim.x)
	{
		const size_t local_row = chunk >> 3;
		const size_t col = (chunk & 7U) << 3;
		const size_t global_row = row_start + local_row;
		uint4 value = make_uint4(0U, 0U, 0U, 0U);
		if (global_row < sequence_length)
		{
			value = *reinterpret_cast<const uint4*>(source + global_row * embedding_dim +
			                                        head_offset + col);
		}
		*reinterpret_cast<uint4*>(&destination[local_row][col]) = value;
	}
}

// WMMA causal FlashAttention for head_dim == 64 on sm_80+ (64Q x 32KV tiles, online softmax).
//   query, key, value, output -> buffers from fused_causal_attention
//   sequence_length           -> sequence_length
//   embedding_dim             -> embedding_dim
//   scale                     -> 1.0f / sqrtf(64.0f)
__global__ static void tensor_attention_kernel(const __nv_bfloat16* __restrict__ query,
                                               const __nv_bfloat16* __restrict__ key,
                                               const __nv_bfloat16* __restrict__ value,
                                               __nv_bfloat16* __restrict__ output,
                                               size_t sequence_length,
                                               size_t embedding_dim,
                                               float scale)
{
#if defined(__CUDA_ARCH__) && __CUDA_ARCH__ >= 800
	using namespace nvcuda::wmma;
	constexpr size_t query_tile = 64;
	constexpr size_t key_tile = 32;

	__shared__ __nv_bfloat16 shared_k[key_tile][72];
	__shared__ __nv_bfloat16 shared_v[key_tile][72];
	union WarpScoreTile
	{
		float scores[16][36];
		__nv_bfloat16 probs[16][40];
	};
	__shared__ WarpScoreTile shared_sp[4];
	__shared__ union
	{
		__nv_bfloat16 q_init[query_tile][72];
		float out[query_tile][68];
	} shared_qo;

	const int warp_id = threadIdx.x >> 5;
	const int lane = threadIdx.x & 31;
	const size_t warp_row = static_cast<size_t>(warp_id) * 16U;
	const size_t head_offset = static_cast<size_t>(blockIdx.y) * 64U;
	const size_t block_q_start = static_cast<size_t>(blockIdx.x) * query_tile;

	load_head_tile(query,
	               shared_qo.q_init,
	               block_q_start,
	               query_tile,
	               sequence_length,
	               embedding_dim,
	               head_offset);
	__syncthreads();

	fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> q_frag[4];
#pragma unroll
	for (int k_sub = 0; k_sub < 4; ++k_sub)
	{
		load_matrix_sync(q_frag[k_sub], &shared_qo.q_init[warp_row][k_sub * 16], 72);
	}
	__syncthreads();

	for (size_t idx = threadIdx.x; idx < query_tile * 64U; idx += blockDim.x)
	{
		shared_qo.out[idx >> 6][idx & 63U] = 0.0f;
	}
	__syncthreads();

	float max_score[16];
	float sum_exp[16];
#pragma unroll
	for (int r = 0; r < 16; ++r)
	{
		max_score[r] = -1e30f;
		sum_exp[r] = 0.0f;
	}

	const size_t max_q_in_block = (block_q_start + query_tile - 1 < sequence_length)
	                                  ? (block_q_start + query_tile - 1)
	                                  : (sequence_length - 1);

	for (size_t kv_start = 0; kv_start <= max_q_in_block; kv_start += key_tile)
	{
		load_head_tile(
		    key, shared_k, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		load_head_tile(
		    value, shared_v, kv_start, key_tile, sequence_length, embedding_dim, head_offset);
		__syncthreads();

#pragma unroll
		for (int n_sub = 0; n_sub < 2; ++n_sub)
		{
			fragment<accumulator, 16, 16, 16, float> s_acc;
			fill_fragment(s_acc, 0.0f);
#pragma unroll
			for (int k_sub = 0; k_sub < 4; ++k_sub)
			{
				fragment<matrix_b, 16, 16, 16, __nv_bfloat16, col_major> k_frag;
				load_matrix_sync(k_frag, &shared_k[n_sub * 16][k_sub * 16], 72);
				mma_sync(s_acc, q_frag[k_sub], k_frag, s_acc);
			}
			store_matrix_sync(&shared_sp[warp_id].scores[0][n_sub * 16], s_acc, 36, mem_row_major);
		}
		__syncwarp();

		float prob_row[16];
		const size_t kv_col = kv_start + static_cast<size_t>(lane);
#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
			if (q_row >= sequence_length || q_row < kv_start)
			{
				prob_row[r] = 0.0f;
				continue;
			}
			const bool valid = (kv_col <= q_row);
			const float val = valid ? (shared_sp[warp_id].scores[r][lane] * scale) : -1e30f;
			float tile_max = val;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1)
			{
				tile_max = fmaxf(tile_max, __shfl_xor_sync(0xffffffff, tile_max, offset));
			}
			const float new_max = fmaxf(max_score[r], tile_max);
			const float exp_prev = (sum_exp[r] > 0.0f) ? __expf(max_score[r] - new_max) : 0.0f;
			const float prob = valid ? __expf(val - new_max) : 0.0f;
			float tile_sum = prob;
#pragma unroll
			for (int offset = 16; offset > 0; offset >>= 1)
			{
				tile_sum += __shfl_xor_sync(0xffffffff, tile_sum, offset);
			}
			sum_exp[r] = sum_exp[r] * exp_prev + tile_sum;
			max_score[r] = new_max;
			prob_row[r] = prob;
			if (exp_prev != 1.0f)
			{
				shared_qo.out[warp_row + r][lane] *= exp_prev;
				shared_qo.out[warp_row + r][lane + 32] *= exp_prev;
			}
		}
		__syncwarp();

#pragma unroll
		for (int r = 0; r < 16; ++r)
		{
			shared_sp[warp_id].probs[r][lane] = __float2bfloat16(prob_row[r]);
		}
		__syncwarp();

		fragment<matrix_a, 16, 16, 16, __nv_bfloat16, row_major> p_frag[2];
		load_matrix_sync(p_frag[0], &shared_sp[warp_id].probs[0][0], 40);
		load_matrix_sync(p_frag[1], &shared_sp[warp_id].probs[0][16], 40);

#pragma unroll
		for (int d_sub = 0; d_sub < 4; ++d_sub)
		{
			fragment<accumulator, 16, 16, 16, float> o_acc;
			load_matrix_sync(o_acc, &shared_qo.out[warp_row][d_sub * 16], 68, mem_row_major);
			fragment<matrix_b, 16, 16, 16, __nv_bfloat16, row_major> v_frag;
			load_matrix_sync(v_frag, &shared_v[0][d_sub * 16], 72);
			mma_sync(o_acc, p_frag[0], v_frag, o_acc);
			load_matrix_sync(v_frag, &shared_v[16][d_sub * 16], 72);
			mma_sync(o_acc, p_frag[1], v_frag, o_acc);
			store_matrix_sync(&shared_qo.out[warp_row][d_sub * 16], o_acc, 68, mem_row_major);
		}
		__syncthreads();
	}

	__syncwarp();
#pragma unroll
	for (int r = 0; r < 16; ++r)
	{
		const size_t q_row = block_q_start + warp_row + static_cast<size_t>(r);
		if (q_row < sequence_length)
		{
			const float inv_sum = (sum_exp[r] > 1e-12f) ? (1.0f / sum_exp[r]) : 0.0f;
			__nv_bfloat16* out_vec = output + q_row * embedding_dim + head_offset;
			out_vec[lane] = __float2bfloat16(shared_qo.out[warp_row + r][lane] * inv_sum);
			out_vec[lane + 32] = __float2bfloat16(shared_qo.out[warp_row + r][lane + 32] * inv_sum);
		}
	}
#else
	(void)query;
	(void)key;
	(void)value;
	(void)output;
	(void)sequence_length;
	(void)embedding_dim;
	(void)scale;
	__trap();
#endif
}

// Cached check: true if active GPU compute capability >= 8.0 (Ampere+).
static bool supports_tensor_attention()
{
	static int cached_major = -1;
	if (cached_major < 0)
	{
		int device_id = 0;
		int major = 0;
		if (cudaGetDevice(&device_id) == cudaSuccess &&
		    cudaDeviceGetAttribute(&major, cudaDevAttrComputeCapabilityMajor, device_id) ==
		        cudaSuccess)
		{
			cached_major = major;
		}
		else
		{
			cudaGetLastError();
			cached_major = 0;
		}
	}
	return cached_major >= 8;
}

// Fused causal MHA: dispatches tensor_attention_kernel (aligned head_dim==64, sm_80+), else flash_attention_kernel.
// Callers: transformer_forward_block, test_ai.cpp.
//   query, key, value -> d_query/d_key/d_value (or d_q/d_k/d_v)
//   output            -> d_attention_output (or d_out)
//   sequence_length   -> sequence_length / seq_len
//   embedding_dim     -> embedding_dim / emb_dim
//   num_heads         -> num_heads / heads
//   stream            -> s / 0
extern "C" CUDA_API bool fused_causal_attention(const void* query,
                                                const void* key,
                                                const void* value,
                                                void* output,
                                                size_t sequence_length,
                                                size_t embedding_dim,
                                                size_t num_heads,
                                                void* stream)
{
	if (!query || !key || !value || !output || sequence_length == 0 || embedding_dim == 0 ||
	    num_heads == 0 || (embedding_dim % num_heads != 0))
	{
		return false;
	}

	size_t head_dim = embedding_dim / num_heads;
	if (head_dim == 0 || head_dim > 64)
	{
		return false;
	}

	float scale = 1.0f / sqrtf(static_cast<float>(head_dim));
	cudaStream_t s = (cudaStream_t)stream;
	const bool aligned_16 =
	    (((reinterpret_cast<uintptr_t>(query) | reinterpret_cast<uintptr_t>(key) |
		   reinterpret_cast<uintptr_t>(value) | reinterpret_cast<uintptr_t>(output)) &
		  15U) == 0U);

	if (head_dim == 64 && aligned_16 && supports_tensor_attention())
	{
		dim3 grid(static_cast<unsigned int>((sequence_length + 63U) / 64U),
		          static_cast<unsigned int>(num_heads));
		dim3 block(128);
		tensor_attention_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(query),
		                                               static_cast<const __nv_bfloat16*>(key),
		                                               static_cast<const __nv_bfloat16*>(value),
		                                               static_cast<__nv_bfloat16*>(output),
		                                               sequence_length,
		                                               embedding_dim,
		                                               scale);
		return CUDA_CHECK(cudaGetLastError());
	}

	dim3 grid(static_cast<unsigned int>((sequence_length + 3) / 4),
	          static_cast<unsigned int>(num_heads));
	dim3 block(128);

	flash_attention_kernel<<<grid, block, 0, s>>>(static_cast<const __nv_bfloat16*>(query),
	                                              static_cast<const __nv_bfloat16*>(key),
	                                              static_cast<const __nv_bfloat16*>(value),
	                                              static_cast<__nv_bfloat16*>(output),
	                                              sequence_length,
	                                              embedding_dim,
	                                              head_dim,
	                                              scale);

	return CUDA_CHECK(cudaGetLastError());
}

// In-place BF16 add with FP32 accum: dst[i] += src[i] (residual connections).
//   dst            -> hidden_states / scratch->d_output
//   src            -> gpu_activations->d_ffn_output / scratch->d_ffn_output
//   total_elements -> total_seq_dim / hidden_dim
__global__ static void tensor_add_inplace_kernel(__nv_bfloat16* __restrict__ dst,
                                                 const __nv_bfloat16* __restrict__ src,
                                                 size_t total_elements)
{
	size_t idx = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (idx < total_elements)
	{
		float d = __bfloat162float(dst[idx]);
		float s = __bfloat162float(src[idx]);
		dst[idx] = __float2bfloat16(d + s);
	}
}

// One Pre-Norm transformer block in-place: Norm -> QKV -> RoPE -> Attn -> O+Res -> Norm -> MoE/SwiGLU+Res.
// Callers: training.cpp, interface.cpp, cuda_graph_capture.cu, ai.cpp.
//   hidden_states                 -> d_context_window[buf] / d_temp
//   gpu_weights                   -> &layer_weights[l]
//   gpu_activations               -> &layer_activations[l]
//   sequence_length               -> sequence_length / window_size
//   embedding_dim                 -> model_dim / hidden_dim
//   num_heads                     -> heads / num_heads / layout.head_count
//   feedforward_dimension -> feedforward_dimension / layout.feedforward_dimension
//   stream                        -> stream / gpu_portion.stream[0] / 0
extern "C" CUDA_API bool transformer_forward_block(void* hidden_states,
                                                   const GpuWeights* gpu_weights,
                                                   GpuActivations* gpu_activations,
                                                   size_t sequence_length,
                                                   size_t embedding_dim,
                                                   size_t num_heads,
                                                   size_t feedforward_dimension,
                                                   void* stream)
{
	if (!hidden_states || !gpu_weights || !gpu_activations || sequence_length == 0 ||
	    embedding_dim == 0 || num_heads == 0 || feedforward_dimension == 0 || !stream ||
	    (embedding_dim % num_heads != 0))
	{
		fprintf(stderr, "transformer_forward_block: invalid arguments\n");
		return false;
	}

	cudaStream_t s = (cudaStream_t)stream;
	size_t total_seq_dim = sequence_length * embedding_dim;
	size_t total_seq_ffn = sequence_length * feedforward_dimension;

	// Allocate intermediate activations using BFC caching allocator
	if (!gpu_activations->d_query || gpu_activations->xform_seq_elements != total_seq_dim ||
	    gpu_activations->xform_ffn_elements != total_seq_ffn)
	{
		void** xform_acts[] = {&gpu_activations->d_query,
		                       &gpu_activations->d_key,
		                       &gpu_activations->d_value,
		                       &gpu_activations->d_attention_output,
		                       &gpu_activations->d_intermediate_gate,
		                       &gpu_activations->d_intermediate_up,
		                       &gpu_activations->d_intermediate_swiglu,
		                       &gpu_activations->d_ffn_output,
		                       &gpu_activations->d_residual_mid,
		                       &gpu_activations->d_residual_out,
		                       &gpu_activations->d_normalized_attention,
		                       &gpu_activations->d_normalized_feedforward,
		                       &gpu_activations->d_attention_scale,
		                       &gpu_activations->d_feedforward_scale};
		for (void** ptr : xform_acts)
		{
			if (*ptr)
			{
				free_vram(*ptr, s);
				*ptr = nullptr;
			}
		}

		gpu_activations->d_query = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_key = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_value = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_attention_output =
		    allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_intermediate_gate =
		    allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		gpu_activations->d_intermediate_up =
		    allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		gpu_activations->d_intermediate_swiglu =
		    allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		gpu_activations->d_ffn_output = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_normalized_attention =
		    allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_normalized_feedforward =
		    allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		gpu_activations->d_attention_scale = allocate_vram(sequence_length * sizeof(float), s);
		gpu_activations->d_feedforward_scale = allocate_vram(sequence_length * sizeof(float), s);
		gpu_activations->xform_seq_elements = total_seq_dim;
		gpu_activations->xform_ffn_elements = total_seq_ffn;
	}

	if (!gpu_activations->d_query || !gpu_activations->d_key || !gpu_activations->d_value ||
	    !gpu_activations->d_attention_output || !gpu_activations->d_intermediate_gate ||
	    !gpu_activations->d_intermediate_up || !gpu_activations->d_intermediate_swiglu ||
	    !gpu_activations->d_ffn_output || !gpu_activations->d_normalized_attention ||
	    !gpu_activations->d_normalized_feedforward || !gpu_activations->d_attention_scale ||
	    !gpu_activations->d_feedforward_scale)
	{
		fprintf(stderr, "transformer_forward_block: activation VRAM allocation failed\n");
		return false;
	}

	int S = static_cast<int>(sequence_length);
	int D = static_cast<int>(embedding_dim);
	int F = static_cast<int>(feedforward_dimension);

	int norm_threads =
	    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, embedding_dim)));

	// 1. Pre-Norm: out-of-place RMSNorm(hidden_states) -> d_normalized_attention (0 memcpys)
	normalize_tokens_kernel<<<S, norm_threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(hidden_states),
	    static_cast<__nv_bfloat16*>(gpu_activations->d_normalized_attention),
	    static_cast<float*>(gpu_activations->d_attention_scale),
	    S,
	    D,
	    AXIOM_NORM_EPSILON,
	    static_cast<const __nv_bfloat16*>(gpu_weights->attention_scale));

	// 2. Q, K, V projections: [S x D] * [D x D] -> [S x D]

	batched_gemm_multiply(gpu_activations->d_normalized_attention,
	                      gpu_weights->d_query_weights,
	                      gpu_activations->d_query,
	                      S,
	                      D,
	                      D,
	                      false,
	                      false,
	                      s);
	batched_gemm_multiply(gpu_activations->d_normalized_attention,
	                      gpu_weights->d_key_weights,
	                      gpu_activations->d_key,
	                      S,
	                      D,
	                      D,
	                      false,
	                      false,
	                      s);
	batched_gemm_multiply(gpu_activations->d_normalized_attention,
	                      gpu_weights->d_value_weights,
	                      gpu_activations->d_value,
	                      S,
	                      D,
	                      D,
	                      false,
	                      false,
	                      s);

	// Apply Rotary Position Embeddings (RoPE) across [0..S-1] to Q and K
	launch_rope_sequence(gpu_activations->d_query,
	                     gpu_activations->d_key,
	                     S,
	                     static_cast<int>(num_heads),
	                     static_cast<int>(embedding_dim / num_heads),
	                     AXIOM_ROPE_THETA,
	                     s);

	// 3. Fused Causal Attention
	if (!fused_causal_attention(gpu_activations->d_query,
	                            gpu_activations->d_key,
	                            gpu_activations->d_value,
	                            gpu_activations->d_attention_output,
	                            sequence_length,
	                            embedding_dim,
	                            num_heads,
	                            s))
	{
		fprintf(stderr, "transformer_forward_block: attention forward failed\n");
		return false;
	}

	// 4. Output projection: O * W_O -> d_ffn_output (temporary holder before residual add)
	batched_gemm_multiply(gpu_activations->d_attention_output,
	                      gpu_weights->d_output_weights,
	                      gpu_activations->d_ffn_output,
	                      S,
	                      D,
	                      D,
	                      false,
	                      false,
	                      s);

	// 5. Pre-Norm Residual Stream directly in-place: hidden_states += O_proj (0 memcpys)
	int add_threads = 256;
	int add_blocks = static_cast<int>((total_seq_dim + add_threads - 1) / add_threads);
	tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
	    static_cast<__nv_bfloat16*>(hidden_states),
	    static_cast<const __nv_bfloat16*>(gpu_activations->d_ffn_output),
	    total_seq_dim);

	// 6. Pre-Norm for FFN: out-of-place RMSNorm(hidden_states) -> d_normalized_feedforward
	normalize_tokens_kernel<<<S, norm_threads, 0, s>>>(
	    static_cast<const __nv_bfloat16*>(hidden_states),
	    static_cast<__nv_bfloat16*>(gpu_activations->d_normalized_feedforward),
	    static_cast<float*>(gpu_activations->d_feedforward_scale),
	    S,
	    D,
	    AXIOM_NORM_EPSILON,
	    static_cast<const __nv_bfloat16*>(gpu_weights->feedforward_scale));

	// 7. FFN Branch: Sparse Mixture of Experts or Dense SwiGLU
	if (gpu_weights->enable_moe && gpu_weights->d_router_weights)
	{
		if (!compute_mixture_experts(gpu_activations->d_normalized_feedforward,
		                             gpu_activations->d_ffn_output,
		                             gpu_weights,
		                             gpu_activations,
		                             sequence_length,
		                             embedding_dim,
		                             feedforward_dimension,
		                             s))
		{
			fprintf(stderr, "transformer_forward_block: MoE forward failed\n");
			return false;
		}
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(hidden_states),
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_ffn_output),
		    total_seq_dim);
	}
	else
	{
		// FFN Projections: G = X_norm2 * W_gate, U = X_norm2 * W_up
		batched_gemm_multiply(gpu_activations->d_normalized_feedforward,
		                      gpu_weights->d_gate_weights,
		                      gpu_activations->d_intermediate_gate,
		                      S,
		                      F,
		                      D,
		                      false,
		                      false,
		                      s);
		batched_gemm_multiply(gpu_activations->d_normalized_feedforward,
		                      gpu_weights->d_up_weights,
		                      gpu_activations->d_intermediate_up,
		                      S,
		                      F,
		                      D,
		                      false,
		                      false,
		                      s);

		// SwiGLU: Swish(G) * U -> d_intermediate_swiglu
		swiglu_forward(gpu_activations->d_intermediate_gate,
		               gpu_activations->d_intermediate_up,
		               gpu_activations->d_intermediate_swiglu,
		               total_seq_ffn,
		               s);

		// Down projection: d_intermediate_swiglu * W_down -> d_ffn_output
		batched_gemm_multiply(gpu_activations->d_intermediate_swiglu,
		                      gpu_weights->d_down_weights,
		                      gpu_activations->d_ffn_output,
		                      S,
		                      D,
		                      F,
		                      false,
		                      false,
		                      s);

		// Final Residual Stream directly in-place: hidden_states += Down (0 memcpys)
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(hidden_states),
		    static_cast<const __nv_bfloat16*>(gpu_activations->d_ffn_output),
		    total_seq_dim);
	}

	return CUDA_CHECK(cudaGetLastError());
}

// Batched causal attention over KV cache [0..start_pos + q_idx], 1 warp per (token, head).
__global__ static void prefill_attention_kernel(const __nv_bfloat16* __restrict__ queries,
                                                const __nv_bfloat16* __restrict__ key_cache,
                                                const __nv_bfloat16* __restrict__ value_cache,
                                                __nv_bfloat16* __restrict__ outputs,
                                                size_t start_pos,
                                                size_t embedding_dim,
                                                size_t head_dim,
                                                float scale)
{
	const size_t query_index = blockIdx.x;
	const size_t head_index = blockIdx.y;
	const size_t head_offset = head_index * head_dim;
	const size_t query_offset = query_index * embedding_dim + head_offset;
	const size_t context_length = start_pos + query_index + 1U;
	const int lane = threadIdx.x & 31;

	constexpr int max_chunks = 8; // Supports head_dim up to 256
	float q_vals[max_chunks];
	float acc[max_chunks];
	const int chunks = static_cast<int>((head_dim + 31U) / 32U);
	for (int c = 0; c < chunks && c < max_chunks; ++c)
	{
		const size_t d = static_cast<size_t>(lane + c * 32);
		q_vals[c] = (d < head_dim) ? __bfloat162float(queries[query_offset + d]) : 0.0f;
		acc[c] = 0.0f;
	}

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	for (size_t t = 0; t < context_length; ++t)
	{
		const size_t row_base = t * embedding_dim + head_offset;
		float dot = 0.0f;
		for (int c = 0; c < chunks && c < max_chunks; ++c)
		{
			const size_t d = static_cast<size_t>(lane + c * 32);
			if (d < head_dim)
			{
				dot += q_vals[c] * __bfloat162float(key_cache[row_base + d]);
			}
		}
#pragma unroll
		for (int offset = 16; offset > 0; offset >>= 1)
		{
			dot += __shfl_xor_sync(0xffffffff, dot, offset);
		}
		const float score = dot * scale;
		const float new_max = fmaxf(max_score, score);
		const float exp_prev = (sum_exp > 0.0f) ? expf(max_score - new_max) : 0.0f;
		const float exp_curr = expf(score - new_max);
		sum_exp = sum_exp * exp_prev + exp_curr;
		max_score = new_max;
		for (int c = 0; c < chunks && c < max_chunks; ++c)
		{
			const size_t d = static_cast<size_t>(lane + c * 32);
			if (d < head_dim)
			{
				acc[c] = acc[c] * exp_prev + exp_curr * __bfloat162float(value_cache[row_base + d]);
			}
		}
	}

	const float inv_sum = (sum_exp > 1e-12f) ? (1.0f / sum_exp) : 0.0f;
	for (int c = 0; c < chunks && c < max_chunks; ++c)
	{
		const size_t d = static_cast<size_t>(lane + c * 32);
		if (d < head_dim)
		{
			outputs[query_offset + d] = __float2bfloat16(acc[c] * inv_sum);
		}
	}
}

extern "C" CUDA_API bool transformer_forward_block_chat(const void* d_token_ids,
                                                        size_t start_pos,
                                                        size_t token_count,
                                                        const GpuEmbeddings* embeddings,
                                                        const GpuWeights* layers,
                                                        size_t transformer_layer_count,
                                                        size_t num_heads,
                                                        size_t ffn_dim,
                                                        void* const* kv_key_caches,
                                                        void* const* kv_value_caches,
                                                        size_t max_sequence_length,
                                                        GpuActivations* scratch,
                                                        float* out_logits,
                                                        void* stream)
{
	if (!d_token_ids || token_count == 0 || !embeddings || !embeddings->d_table ||
	    embeddings->embedding_dim == 0 || !layers || transformer_layer_count == 0 ||
	    num_heads == 0 || ffn_dim == 0 || !kv_key_caches || !kv_value_caches || !scratch ||
	    (embeddings->embedding_dim % num_heads) != 0 ||
	    start_pos + token_count > max_sequence_length)
	{
		fprintf(stderr, "transformer_forward_block_chat: invalid arguments\n");
		return false;
	}

	const size_t hidden_dim = embeddings->embedding_dim;
	const size_t head_dim = hidden_dim / num_heads;

	if (head_dim == 0 || head_dim > 256)
	{
		fprintf(stderr,
		        "transformer_forward_block_chat: invalid head_dim=%zu (expected 1..256)\n",
		        head_dim);
		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);

	const size_t total_seq_dim = token_count * hidden_dim;
	const size_t total_seq_ffn = token_count * ffn_dim;

	// Memory allocation
	if (!scratch->d_output || scratch->output_elements < total_seq_dim)
	{
		if (scratch->d_output)
		{
			free_vram(scratch->d_output, s);
			scratch->d_output = nullptr;
		}

		scratch->d_output = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);

		if (!scratch->d_output)
		{
			fprintf(stderr, "transformer_forward_block_chat: d_output VRAM allocation failed\n");
			return false;
		}

		scratch->output_elements = total_seq_dim;
	}

	if (!scratch->d_query || scratch->xform_seq_elements < total_seq_dim ||
	    scratch->xform_ffn_elements < total_seq_ffn)
	{
		void** slots[] = {&scratch->d_query,
		                  &scratch->d_key,
		                  &scratch->d_value,
		                  &scratch->d_attention_output,
		                  &scratch->d_intermediate_gate,
		                  &scratch->d_intermediate_up,
		                  &scratch->d_intermediate_swiglu,
		                  &scratch->d_ffn_output,
		                  &scratch->d_normalized_attention,
		                  &scratch->d_normalized_feedforward};
		for (void** ptr : slots)
		{
			if (*ptr)
			{
				free_vram(*ptr, s);
				*ptr = nullptr;
			}
		}
		scratch->d_query = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_key = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_value = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_attention_output = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_gate = allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_up = allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_swiglu = allocate_vram(total_seq_ffn * sizeof(__nv_bfloat16), s);
		scratch->d_ffn_output = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_normalized_attention = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->d_normalized_feedforward = allocate_vram(total_seq_dim * sizeof(__nv_bfloat16), s);
		scratch->xform_seq_elements = total_seq_dim;
		scratch->xform_ffn_elements = total_seq_ffn;
	}

	if (!scratch->d_query || !scratch->d_key || !scratch->d_value || !scratch->d_attention_output ||
	    !scratch->d_intermediate_gate || !scratch->d_intermediate_up ||
	    !scratch->d_intermediate_swiglu || !scratch->d_ffn_output ||
	    !scratch->d_normalized_attention || !scratch->d_normalized_feedforward)
	{
		fprintf(stderr, "transformer_forward_block_chat: scratch VRAM allocation failed\n");
		return false;
	}

	launch_gather_embeddings_batched(static_cast<const uint32_t*>(d_token_ids),
	                                 embeddings->d_table,
	                                 scratch->d_output,
	                                 static_cast<uint32_t>(token_count),
	                                 static_cast<uint32_t>(hidden_dim),
	                                 static_cast<uint32_t>(embeddings->vocab_size),
	                                 stream);

	const int S = static_cast<int>(token_count);
	const int D = static_cast<int>(hidden_dim);
	const int F = static_cast<int>(ffn_dim);
	const int norm_threads =
	    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, hidden_dim)));
	const int add_threads = 256;
	const int add_blocks = static_cast<int>((total_seq_dim + add_threads - 1) / add_threads);
	const float attn_scale = 1.0f / sqrtf(static_cast<float>(head_dim));
	const size_t cache_offset = start_pos * hidden_dim;
	const size_t slice_bytes = total_seq_dim * sizeof(__nv_bfloat16);
	const dim3 prefill_grid(static_cast<unsigned int>(token_count),
	                        static_cast<unsigned int>(num_heads));

	for (size_t i = 0; i < transformer_layer_count; ++i)
	{
		if (!layers[i].d_query_weights || !kv_key_caches[i] || !kv_value_caches[i])
		{
			fprintf(stderr, "transformer_forward_block_chat: missing layer %zu buffers\n", i);
			return false;
		}

		// 1. Pre-Norm
		normalize_tokens_kernel<<<S, norm_threads, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_output),
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_attention),
		    nullptr,
		    S,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(layers[i].attention_scale));

		// 2. Batched Q, K, V projections
		if (!batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[i].d_query_weights,
		                           scratch->d_query,
		                           S,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s) ||
		    !batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[i].d_key_weights,
		                           scratch->d_key,
		                           S,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s) ||
		    !batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[i].d_value_weights,
		                           scratch->d_value,
		                           S,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s))
		{
			fprintf(stderr, "transformer_forward_block_chat: QKV GEMM failed at layer %zu\n", i);
			return false;
		}

		// 3. RoPE with base position = start_pos
		launch_rope_offset(scratch->d_query,
		                   scratch->d_key,
		                   static_cast<int>(start_pos),
		                   S,
		                   static_cast<int>(num_heads),
		                   static_cast<int>(head_dim),
		                   AXIOM_ROPE_THETA,
		                   s);

		// 4. Write new K/V slice into KV cache at [start_pos .. start_pos + token_count - 1]
		__nv_bfloat16* k_slot = static_cast<__nv_bfloat16*>(kv_key_caches[i]) + cache_offset;
		__nv_bfloat16* v_slot = static_cast<__nv_bfloat16*>(kv_value_caches[i]) + cache_offset;
		if (!CUDA_CHECK(cudaMemcpyAsync(
		        k_slot, scratch->d_key, slice_bytes, cudaMemcpyDeviceToDevice, s)) ||
		    !CUDA_CHECK(cudaMemcpyAsync(
		        v_slot, scratch->d_value, slice_bytes, cudaMemcpyDeviceToDevice, s)))
		{
			return false;
		}

		// 5. Batched causal attention over cached [0 .. start_pos + q_idx]
		prefill_attention_kernel<<<prefill_grid, 32, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_query),
		    static_cast<const __nv_bfloat16*>(kv_key_caches[i]),
		    static_cast<const __nv_bfloat16*>(kv_value_caches[i]),
		    static_cast<__nv_bfloat16*>(scratch->d_attention_output),
		    start_pos,
		    hidden_dim,
		    head_dim,
		    attn_scale);
		if (!CUDA_CHECK(cudaGetLastError()))
		{
			return false;
		}

		// 6. Output projection + residual add
		if (!batched_gemm_multiply(scratch->d_attention_output,
		                           layers[i].d_output_weights,
		                           scratch->d_ffn_output,
		                           S,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s))
		{
			fprintf(stderr, "transformer_forward_block_chat: O GEMM failed at layer %zu\n", i);
			return false;
		}
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(scratch->d_output),
		    static_cast<const __nv_bfloat16*>(scratch->d_ffn_output),
		    total_seq_dim);

		// 7. Post-Norm
		normalize_tokens_kernel<<<S, norm_threads, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_output),
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_feedforward),
		    nullptr,
		    S,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(layers[i].feedforward_scale));

		// 8. Feed-forward (MoE or dense SwiGLU) + residual add
		if (layers[i].enable_moe && layers[i].d_router_weights)
		{
			if (!compute_mixture_experts(scratch->d_normalized_feedforward,
			                             scratch->d_ffn_output,
			                             &layers[i],
			                             scratch,
			                             token_count,
			                             hidden_dim,
			                             ffn_dim,
			                             s))
			{
				fprintf(stderr, "transformer_forward_block_chat: MoE failed at layer %zu\n", i);
				return false;
			}
		}
		else
		{
			if (!batched_gemm_multiply(scratch->d_normalized_feedforward,
			                           layers[i].d_gate_weights,
			                           scratch->d_intermediate_gate,
			                           S,
			                           F,
			                           D,
			                           false,
			                           false,
			                           s) ||
			    !batched_gemm_multiply(scratch->d_normalized_feedforward,
			                           layers[i].d_up_weights,
			                           scratch->d_intermediate_up,
			                           S,
			                           F,
			                           D,
			                           false,
			                           false,
			                           s) ||
			    !swiglu_forward(scratch->d_intermediate_gate,
			                    scratch->d_intermediate_up,
			                    scratch->d_intermediate_swiglu,
			                    total_seq_ffn,
			                    s) ||
			    !batched_gemm_multiply(scratch->d_intermediate_swiglu,
			                           layers[i].d_down_weights,
			                           scratch->d_ffn_output,
			                           S,
			                           D,
			                           F,
			                           false,
			                           false,
			                           s))
			{
				fprintf(stderr, "transformer_forward_block_chat: FFN failed at layer %zu\n", i);
				return false;
			}
		}
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(scratch->d_output),
		    static_cast<const __nv_bfloat16*>(scratch->d_ffn_output),
		    total_seq_dim);
	}

	// Compute LM-head logits only for the final token row (token_count - 1)
	if (out_logits)
	{
		const __nv_bfloat16* last_hidden =
		    static_cast<const __nv_bfloat16*>(scratch->d_output) + (token_count - 1U) * hidden_dim;
		normalize_tokens_kernel<<<1, norm_threads, 0, s>>>(
		    last_hidden,
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_attention),
		    nullptr,
		    1,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(embeddings->final_scale));

		const size_t vocab_bound = (embeddings->active_vocab_size > 0)
		                               ? embeddings->active_vocab_size
		                               : embeddings->vocab_size;
		const float inv_temp =
		    (embeddings->temperature > 1e-4f) ? (1.0f / embeddings->temperature) : 1.0f;
		const int l_blocks = static_cast<int>((vocab_bound + 3U) / 4U);
		compute_tied_logits_kernel<<<l_blocks, 128, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_normalized_attention),
		    static_cast<const __nv_bfloat16*>(embeddings->d_table),
		    out_logits,
		    vocab_bound,
		    hidden_dim,
		    inv_temp);
	}

	return CUDA_CHECK(cudaGetLastError());
}

// Single-token causal attention over KV cache [0..context_length-1], 1 warp/head (head_dim <= 256).
//   query          -> scratch->d_query (forward_trained_step)
//   key_cache      -> kv_key_caches[l]
//   value_cache    -> kv_value_caches[l]
//   output         -> scratch->d_attention_output
//   context_length -> token_pos + 1
//   embedding_dim  -> hidden_dim
//   head_dim       -> hidden_dim / num_heads
//   scale          -> 1.0f / sqrtf(head_dim)
__global__ static void cached_attention_kernel(const __nv_bfloat16* __restrict__ query,
                                               const __nv_bfloat16* __restrict__ key_cache,
                                               const __nv_bfloat16* __restrict__ value_cache,
                                               __nv_bfloat16* __restrict__ output,
                                               size_t context_length,
                                               size_t embedding_dim,
                                               size_t head_dim,
                                               float scale)
{
	const size_t head_index = blockIdx.x;
	const size_t head_offset = head_index * head_dim;
	const int lane = threadIdx.x & 31;

	constexpr int max_chunks = 8; // Supports head_dim up to 256
	float q_vals[max_chunks];
	float acc[max_chunks];
	const int chunks = static_cast<int>((head_dim + 31U) / 32U);
	for (int c = 0; c < chunks && c < max_chunks; ++c)
	{
		const size_t d = static_cast<size_t>(lane + c * 32);
		q_vals[c] = (d < head_dim) ? __bfloat162float(query[head_offset + d]) : 0.0f;
		acc[c] = 0.0f;
	}

	float max_score = -1e30f;
	float sum_exp = 0.0f;
	for (size_t t = 0; t < context_length; ++t)
	{
		const size_t row_base = t * embedding_dim + head_offset;
		float dot = 0.0f;
		for (int c = 0; c < chunks && c < max_chunks; ++c)
		{
			const size_t d = static_cast<size_t>(lane + c * 32);
			if (d < head_dim)
			{
				dot += q_vals[c] * __bfloat162float(key_cache[row_base + d]);
			}
		}
#pragma unroll
		for (int offset = 16; offset > 0; offset >>= 1)
		{
			dot += __shfl_xor_sync(0xffffffff, dot, offset);
		}
		const float score = dot * scale;
		const float new_max = fmaxf(max_score, score);
		const float exp_prev = (sum_exp > 0.0f) ? expf(max_score - new_max) : 0.0f;
		const float exp_curr = expf(score - new_max);
		sum_exp = sum_exp * exp_prev + exp_curr;
		max_score = new_max;
		for (int c = 0; c < chunks && c < max_chunks; ++c)
		{
			const size_t d = static_cast<size_t>(lane + c * 32);
			if (d < head_dim)
			{
				acc[c] = acc[c] * exp_prev + exp_curr * __bfloat162float(value_cache[row_base + d]);
			}
		}
	}

	const float inv_sum = (sum_exp > 1e-12f) ? (1.0f / sum_exp) : 0.0f;
	for (int c = 0; c < chunks && c < max_chunks; ++c)
	{
		const size_t d = static_cast<size_t>(lane + c * 32);
		if (d < head_dim)
		{
			output[head_offset + d] = __float2bfloat16(acc[c] * inv_sum);
		}
	}
}

// Split-K FlashDecoding phase 1 for head_dim == 64 (16-byte aligned KV cache):
// 128 threads/block = 16 groups of 8 threads; each 8-thread group reads one full 64-BF16 head
// via coalesced 128-bit uint4 loads and maintains online softmax over its token stride.
__global__ static void split_cached_attention_kernel(const __nv_bfloat16* __restrict__ query,
                                                     const __nv_bfloat16* __restrict__ key_cache,
                                                     const __nv_bfloat16* __restrict__ value_cache,
                                                     float* __restrict__ split_partials,
                                                     size_t context_length,
                                                     size_t embedding_dim,
                                                     size_t num_splits,
                                                     float scale)
{
	const size_t head_index = blockIdx.x;
	const size_t split_index = blockIdx.y;
	const size_t head_offset = head_index * 64U;

	const int group_id = threadIdx.x >> 3; // 0..15 (16 parallel tokens per block)
	const int sub_lane = threadIdx.x & 7;  // 0..7  (8 threads x 8 BF16 = 64 head dims)
	const unsigned int group_mask = 0xffU << (threadIdx.x & 24);

	const uint4 q_packed =
	    *reinterpret_cast<const uint4*>(query + head_offset + static_cast<size_t>(sub_lane) * 8U);
	const __nv_bfloat162* q_pairs = reinterpret_cast<const __nv_bfloat162*>(&q_packed);
	float q_vals[8];
#pragma unroll
	for (int p = 0; p < 4; ++p)
	{
		const float2 qf = __bfloat1622float2(q_pairs[p]);
		q_vals[p * 2] = qf.x;
		q_vals[p * 2 + 1] = qf.y;
	}

	const size_t tokens_per_split = (context_length + num_splits - 1U) / num_splits;
	const size_t t_start = split_index * tokens_per_split;
	const size_t t_end =
	    (t_start + tokens_per_split < context_length) ? (t_start + tokens_per_split)
	                                                  : context_length;

	float acc[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
	float max_score = -1e30f;
	float sum_exp = 0.0f;

	for (size_t t = t_start + static_cast<size_t>(group_id); t < t_end; t += 16U)
	{
		const size_t row_base = t * embedding_dim + head_offset + static_cast<size_t>(sub_lane) * 8U;
		const uint4 k_packed = *reinterpret_cast<const uint4*>(key_cache + row_base);
		const __nv_bfloat162* k_pairs = reinterpret_cast<const __nv_bfloat162*>(&k_packed);

		float dot = 0.0f;
#pragma unroll
		for (int p = 0; p < 4; ++p)
		{
			const float2 kf = __bfloat1622float2(k_pairs[p]);
			dot = fmaf(q_vals[p * 2], kf.x, dot);
			dot = fmaf(q_vals[p * 2 + 1], kf.y, dot);
		}
		// Reduce dot product across the 8 threads sharing this token (sub-warp mask prevents sm_70+ deadlock)
		dot += __shfl_xor_sync(group_mask, dot, 4);
		dot += __shfl_xor_sync(group_mask, dot, 2);
		dot += __shfl_xor_sync(group_mask, dot, 1);

		const float score = dot * scale;
		const float new_max = fmaxf(max_score, score);
		const float exp_prev = (sum_exp > 0.0f) ? expf(max_score - new_max) : 0.0f;
		const float exp_curr = expf(score - new_max);
		sum_exp = sum_exp * exp_prev + exp_curr;
		max_score = new_max;

		const uint4 v_packed = *reinterpret_cast<const uint4*>(value_cache + row_base);
		const __nv_bfloat162* v_pairs = reinterpret_cast<const __nv_bfloat162*>(&v_packed);
#pragma unroll
		for (int p = 0; p < 4; ++p)
		{
			const float2 vf = __bfloat1622float2(v_pairs[p]);
			acc[p * 2] = fmaf(exp_curr, vf.x, acc[p * 2] * exp_prev);
			acc[p * 2 + 1] = fmaf(exp_curr, vf.y, acc[p * 2 + 1] * exp_prev);
		}
	}

	__shared__ float shared_max[16];
	__shared__ float shared_sum[16];
	__shared__ float shared_acc[16][65];

	if (sub_lane == 0)
	{
		shared_max[group_id] = max_score;
		shared_sum[group_id] = sum_exp;
	}
#pragma unroll
	for (int i = 0; i < 8; ++i)
	{
		shared_acc[group_id][sub_lane * 8 + i] = acc[i];
	}
	__syncthreads();

	// Combine the 16 group partials into one (O[64], m, l) slot for (head_index, split_index)
	if (threadIdx.x < 64)
	{
		float split_max = -1e30f;
#pragma unroll
		for (int g = 0; g < 16; ++g)
		{
			if (shared_sum[g] > 0.0f)
			{
				split_max = fmaxf(split_max, shared_max[g]);
			}
		}

		float split_sum = 0.0f;
		float split_out = 0.0f;
#pragma unroll
		for (int g = 0; g < 16; ++g)
		{
			if (shared_sum[g] > 0.0f)
			{
				const float factor = expf(shared_max[g] - split_max);
				split_sum += factor * shared_sum[g];
				split_out += factor * shared_acc[g][threadIdx.x];
			}
		}

		constexpr size_t slot_stride = 66U; // 64 output floats + max + sum
		float* slot = split_partials + (head_index * num_splits + split_index) * slot_stride;
		slot[threadIdx.x] = split_out;
		if (threadIdx.x == 0)
		{
			slot[64] = split_max;
			slot[65] = split_sum;
		}
	}
}

// Split-K FlashDecoding phase 2: log-sum-exp reduction across num_splits for head_dim == 64.
__global__ static void reduce_split_attention_kernel(const float* __restrict__ split_partials,
                                                     __nv_bfloat16* __restrict__ output,
                                                     size_t num_splits)
{
	const size_t head_index = blockIdx.x;
	const int d = threadIdx.x; // 0..63
	constexpr size_t slot_stride = 66U;
	const float* head_slots = split_partials + head_index * num_splits * slot_stride;

	float global_max = -1e30f;
	for (size_t s = 0; s < num_splits; ++s)
	{
		const float l_s = head_slots[s * slot_stride + 65U];
		if (l_s > 0.0f)
		{
			global_max = fmaxf(global_max, head_slots[s * slot_stride + 64U]);
		}
	}

	float global_sum = 0.0f;
	float global_out = 0.0f;
	for (size_t s = 0; s < num_splits; ++s)
	{
		const float l_s = head_slots[s * slot_stride + 65U];
		if (l_s > 0.0f)
		{
			const float factor = expf(head_slots[s * slot_stride + 64U] - global_max);
			global_sum += factor * l_s;
			global_out += factor * head_slots[s * slot_stride + d];
		}
	}

	const float inv_sum = (global_sum > 1e-12f) ? (1.0f / global_sum) : 0.0f;
	output[head_index * 64U + d] = __float2bfloat16(global_out * inv_sum);
}

// Single-token KV-cached decode step through all layers; writes optional final logits. Caller: ai.cpp (AI::step_trained).
//   token_id                -> token_id
//   token_pos               -> token_pos (0-based KV slot)
//   embeddings              -> &gpu_embeddings
//   layers                  -> layer_weights.data()
//   transformer_layer_count -> layer_weights.size()
//   num_heads               -> layout.head_count
//   ffn_dim                 -> layout.feedforward_dimension
//   kv_key_caches/kv_value_caches -> kv_{key,value}_caches.data()
//   max_sequence_length     -> trained_cache_capacity
//   scratch                 -> &gpu_activations
//   out_logits              -> trained_logits_buffer (nullable)
//   stream                  -> compute_stream_
extern "C" CUDA_API bool forward_trained_step(uint32_t token_id,
                                              int token_pos,
                                              const GpuEmbeddings* embeddings,
                                              const GpuWeights* layers,
                                              size_t transformer_layer_count,
                                              size_t num_heads,
                                              size_t ffn_dim,
                                              void* const* kv_key_caches,
                                              void* const* kv_value_caches,
                                              size_t max_sequence_length,
                                              GpuActivations* scratch,
                                              float* out_logits,
                                              void* stream)
{
	if (!embeddings || !embeddings->d_table || !layers || transformer_layer_count == 0 ||
	    !kv_key_caches || !kv_value_caches || !scratch || token_pos < 0 ||
	    static_cast<size_t>(token_pos) >= max_sequence_length || num_heads == 0 || ffn_dim == 0 ||
	    embeddings->embedding_dim == 0 || (embeddings->embedding_dim % num_heads) != 0)
	{
		return false;
	}

	const size_t hidden_dim = embeddings->embedding_dim;
	const size_t head_dim = hidden_dim / num_heads;

	if (head_dim == 0 || head_dim > 256)
	{
		fprintf(stderr, "forward_trained_step: invalid head_dim=%zu (expected 1..256)\n", head_dim);

		return false;
	}

	cudaStream_t s = static_cast<cudaStream_t>(stream);

	if (!scratch->d_output || scratch->output_elements < hidden_dim)
	{
		if (scratch->d_output)
		{
			free_vram(scratch->d_output, s);
			scratch->d_output = nullptr;
		}

		scratch->d_output = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);

		if (!scratch->d_output)
		{
			return false;
		}

		scratch->output_elements = hidden_dim;
	}

	if (!scratch->d_query || scratch->xform_seq_elements < hidden_dim ||
	    scratch->xform_ffn_elements < ffn_dim)
	{
		void** slots[] = {&scratch->d_query,
		                  &scratch->d_key,
		                  &scratch->d_value,
		                  &scratch->d_attention_output,
		                  &scratch->d_intermediate_gate,
		                  &scratch->d_intermediate_up,
		                  &scratch->d_intermediate_swiglu,
		                  &scratch->d_ffn_output,
		                  &scratch->d_normalized_attention,
		                  &scratch->d_normalized_feedforward};
		for (void** ptr : slots)
		{
			if (*ptr)
			{
				free_vram(*ptr, s);
				*ptr = nullptr;
			}
		}
		scratch->d_query = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_key = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_value = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_attention_output = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_gate = allocate_vram(ffn_dim * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_up = allocate_vram(ffn_dim * sizeof(__nv_bfloat16), s);
		scratch->d_intermediate_swiglu = allocate_vram(ffn_dim * sizeof(__nv_bfloat16), s);
		scratch->d_ffn_output = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_normalized_attention = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->d_normalized_feedforward = allocate_vram(hidden_dim * sizeof(__nv_bfloat16), s);
		scratch->xform_seq_elements = hidden_dim;
		scratch->xform_ffn_elements = ffn_dim;
	}

	if (!scratch->d_query || !scratch->d_key || !scratch->d_value || !scratch->d_attention_output ||
	    !scratch->d_intermediate_gate || !scratch->d_intermediate_up ||
	    !scratch->d_intermediate_swiglu || !scratch->d_ffn_output ||
	    !scratch->d_normalized_attention || !scratch->d_normalized_feedforward)
	{
		return false;
	}

	gather_single_token(token_id,
	                    embeddings->d_table,
	                    scratch->d_output,
	                    static_cast<uint32_t>(hidden_dim),
	                    static_cast<uint32_t>(embeddings->vocab_size),
	                    stream);

	const int D = static_cast<int>(hidden_dim);
	const int F = static_cast<int>(ffn_dim);

	const int norm_threads =
	    static_cast<int>(std::max<size_t>(32, std::min<size_t>(1024, hidden_dim)));

	const int add_threads = 256;
	const int add_blocks = static_cast<int>((hidden_dim + add_threads - 1) / add_threads);

	const float attn_scale = 1.0f / sqrtf(static_cast<float>(head_dim));
	const size_t cache_offset = static_cast<size_t>(token_pos) * hidden_dim;
	const size_t row_bytes = hidden_dim * sizeof(__nv_bfloat16);

	for (size_t l = 0; l < transformer_layer_count; ++l)
	{
		if (!layers[l].d_query_weights || !kv_key_caches[l] || !kv_value_caches[l])
		{
			return false;
		}
		normalize_tokens_kernel<<<1, norm_threads, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_output),
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_attention),
		    nullptr,
		    1,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(layers[l].attention_scale));

		if (!batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[l].d_query_weights,
		                           scratch->d_query,
		                           1,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s) ||
		    !batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[l].d_key_weights,
		                           scratch->d_key,
		                           1,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s) ||
		    !batched_gemm_multiply(scratch->d_normalized_attention,
		                           layers[l].d_value_weights,
		                           scratch->d_value,
		                           1,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s))
		{
			return false;
		}

		rotate_single_position(scratch->d_query,
		                       scratch->d_key,
		                       token_pos,
		                       static_cast<int>(num_heads),
		                       static_cast<int>(num_heads),
		                       static_cast<int>(head_dim),
		                       AXIOM_ROPE_THETA,
		                       s);

		__nv_bfloat16* k_slot = static_cast<__nv_bfloat16*>(kv_key_caches[l]) + cache_offset;
		__nv_bfloat16* v_slot = static_cast<__nv_bfloat16*>(kv_value_caches[l]) + cache_offset;
		if (!CUDA_CHECK(
		        cudaMemcpyAsync(k_slot, scratch->d_key, row_bytes, cudaMemcpyDeviceToDevice, s)) ||
		    !CUDA_CHECK(
		        cudaMemcpyAsync(v_slot, scratch->d_value, row_bytes, cudaMemcpyDeviceToDevice, s)))
		{
			return false;
		}

		const size_t context_length = static_cast<size_t>(token_pos) + 1U;
		const bool split_aligned_16 =
		    (((reinterpret_cast<uintptr_t>(scratch->d_query) |
		       reinterpret_cast<uintptr_t>(kv_key_caches[l]) |
		       reinterpret_cast<uintptr_t>(kv_value_caches[l])) &
		      15U) == 0U);
		if (head_dim == 64U && context_length >= 128U && split_aligned_16)
		{
			const size_t num_splits = (context_length >= 512U) ? 16U : 8U;
			const size_t required_bytes = num_heads * num_splits * 66U * sizeof(float);
			if (!scratch->d_bwd_scratch || scratch->bwd_scratch_bytes < required_bytes)
			{
				if (scratch->d_bwd_scratch)
				{
					cudaFree(scratch->d_bwd_scratch);
					scratch->d_bwd_scratch = nullptr;
					scratch->bwd_scratch_bytes = 0;
				}
				if (!CUDA_CHECK(cudaMalloc(&scratch->d_bwd_scratch, required_bytes)))
				{
					return false;
				}
				scratch->bwd_scratch_bytes = required_bytes;
			}

			dim3 split_grid(static_cast<unsigned int>(num_heads),
			                static_cast<unsigned int>(num_splits));
			split_cached_attention_kernel<<<split_grid, 128, 0, s>>>(
			    static_cast<const __nv_bfloat16*>(scratch->d_query),
			    static_cast<const __nv_bfloat16*>(kv_key_caches[l]),
			    static_cast<const __nv_bfloat16*>(kv_value_caches[l]),
			    static_cast<float*>(scratch->d_bwd_scratch),
			    context_length,
			    hidden_dim,
			    num_splits,
			    attn_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}
			reduce_split_attention_kernel<<<static_cast<unsigned int>(num_heads), 64, 0, s>>>(
			    static_cast<const float*>(scratch->d_bwd_scratch),
			    static_cast<__nv_bfloat16*>(scratch->d_attention_output),
			    num_splits);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}
		}
		else
		{
			cached_attention_kernel<<<static_cast<unsigned int>(num_heads), 32, 0, s>>>(
			    static_cast<const __nv_bfloat16*>(scratch->d_query),
			    static_cast<const __nv_bfloat16*>(kv_key_caches[l]),
			    static_cast<const __nv_bfloat16*>(kv_value_caches[l]),
			    static_cast<__nv_bfloat16*>(scratch->d_attention_output),
			    context_length,
			    hidden_dim,
			    head_dim,
			    attn_scale);
			if (!CUDA_CHECK(cudaGetLastError()))
			{
				return false;
			}
		}

		if (!batched_gemm_multiply(scratch->d_attention_output,
		                           layers[l].d_output_weights,
		                           scratch->d_ffn_output,
		                           1,
		                           D,
		                           D,
		                           false,
		                           false,
		                           s))
		{
			return false;
		}
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(scratch->d_output),
		    static_cast<const __nv_bfloat16*>(scratch->d_ffn_output),
		    hidden_dim);

		normalize_tokens_kernel<<<1, norm_threads, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_output),
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_feedforward),
		    nullptr,
		    1,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(layers[l].feedforward_scale));

		if (layers[l].enable_moe && layers[l].d_router_weights)
		{
			if (!compute_mixture_experts(scratch->d_normalized_feedforward,
			                             scratch->d_ffn_output,
			                             &layers[l],
			                             scratch,
			                             1,
			                             hidden_dim,
			                             ffn_dim,
			                             s))
			{
				return false;
			}
		}
		else
		{
			if (!batched_gemm_multiply(scratch->d_normalized_feedforward,
			                           layers[l].d_gate_weights,
			                           scratch->d_intermediate_gate,
			                           1,
			                           F,
			                           D,
			                           false,
			                           false,
			                           s) ||
			    !batched_gemm_multiply(scratch->d_normalized_feedforward,
			                           layers[l].d_up_weights,
			                           scratch->d_intermediate_up,
			                           1,
			                           F,
			                           D,
			                           false,
			                           false,
			                           s) ||
			    !swiglu_forward(scratch->d_intermediate_gate,
			                    scratch->d_intermediate_up,
			                    scratch->d_intermediate_swiglu,
			                    ffn_dim,
			                    s) ||
			    !batched_gemm_multiply(scratch->d_intermediate_swiglu,
			                           layers[l].d_down_weights,
			                           scratch->d_ffn_output,
			                           1,
			                           D,
			                           F,
			                           false,
			                           false,
			                           s))
			{
				return false;
			}
		}
		tensor_add_inplace_kernel<<<add_blocks, add_threads, 0, s>>>(
		    static_cast<__nv_bfloat16*>(scratch->d_output),
		    static_cast<const __nv_bfloat16*>(scratch->d_ffn_output),
		    hidden_dim);
	}

	if (out_logits)
	{
		normalize_tokens_kernel<<<1, norm_threads, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_output),
		    static_cast<__nv_bfloat16*>(scratch->d_normalized_attention),
		    nullptr,
		    1,
		    hidden_dim,
		    AXIOM_NORM_EPSILON,
		    static_cast<const __nv_bfloat16*>(embeddings->final_scale));

		const size_t vocab_bound = (embeddings->active_vocab_size > 0)
		                               ? embeddings->active_vocab_size
		                               : embeddings->vocab_size;
		const float inv_temp =
		    (embeddings->temperature > 1e-4f) ? (1.0f / embeddings->temperature) : 1.0f;
		const int l_blocks = static_cast<int>((vocab_bound + 3U) / 4U);
		compute_tied_logits_kernel<<<l_blocks, 128, 0, s>>>(
		    static_cast<const __nv_bfloat16*>(scratch->d_normalized_attention),
		    static_cast<const __nv_bfloat16*>(embeddings->d_table),
		    out_logits,
		    vocab_bound,
		    hidden_dim,
		    inv_temp);
	}

	return CUDA_CHECK(cudaGetLastError());
}
