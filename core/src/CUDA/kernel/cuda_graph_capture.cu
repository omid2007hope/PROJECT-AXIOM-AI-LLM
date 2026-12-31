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

#include <chrono>
#include <cstdint>
#include <cuda_bf16.h>
#include <cuda_runtime.h>

#include "../util/caching_allocator.cuh"
#include "../util/cuda_utils.cuh"
#include "backward_pass.cuh"
#include "cuda_graph_capture.cuh"
#include "forward_pass.cuh"

// Increment graph-owned step counter in VRAM by 1 (runs inside captured CUDA graph).
//   step_counter -> graph_executor->device_step_counter
__global__ static void advance_step_kernel(uint64_t* step_counter)
{
	if (threadIdx.x == 0 && blockIdx.x == 0 && step_counter != nullptr)
	{
		*step_counter += 1ULL;
	}
}

// Write updated learning rate into device memory on stream without re-capturing graph.
//   device_rate   -> graph_executor->device_learning_rate
//   learning_rate -> updated LR from update_graph_schedule
__global__ static void write_rate_kernel(float* device_rate, float learning_rate)
{
	if (threadIdx.x == 0 && blockIdx.x == 0 && device_rate != nullptr)
	{
		*device_rate = learning_rate;
	}
}

// Allocate and initialize device_step_counter and device_learning_rate on graph_executor.
//   graph_executor -> &gpu_graph_execution
//   initial_step -> gpu_weights->step_count / layer_weights[0].step_count
//   initial_rate -> learning_rate
static bool initialize_graph_scalars(GpuGraphExecution* graph_executor,
                                     uint64_t initial_step,
                                     float initial_rate)
{
	if (!CUDA_CHECK(cudaMalloc(&graph_executor->device_step_counter, sizeof(uint64_t))) ||
	    !CUDA_CHECK(cudaMalloc(&graph_executor->device_learning_rate, sizeof(float))) ||
	    !CUDA_CHECK(cudaMemcpy(graph_executor->device_step_counter,
	                           &initial_step,
	                           sizeof(uint64_t),
	                           cudaMemcpyHostToDevice)) ||
	    !CUDA_CHECK(cudaMemcpy(graph_executor->device_learning_rate,
	                           &initial_rate,
	                           sizeof(float),
	                           cudaMemcpyHostToDevice)))
	{
		free_training_graph(graph_executor);
		return false;
	}
	return true;
}

// Warm up then capture a single-layer forward+backward step into a CUDA Graph. Caller: cuda_graph.cpp.
//   graph_executor    -> &gpu_graph_execution
//   gpu_portion     -> &gpu_portion
//   gpu_embeddings  -> &gpu_embeddings (nullable)
//   gpu_weights     -> &gpu_weights
//   gpu_activations -> &gpu_activations
//   input_dim       -> input_elements_x_total
//   output_dim      -> target_elements_y_total
//   learning_rate   -> learning_rate
//   buffer_index    -> 0 or 1
extern "C" CUDA_API bool capture_training_graph(GpuGraphExecution* graph_executor,
                                                const GpuPortion* gpu_portion,
                                                GpuEmbeddings* gpu_embeddings,
                                                GpuWeights* gpu_weights,
                                                GpuActivations* gpu_activations,
                                                size_t input_dim,
                                                size_t output_dim,
                                                float learning_rate,
                                                int buffer_index)
{
	if (!graph_executor || !gpu_portion || !gpu_weights || !gpu_activations || input_dim == 0 ||
	    output_dim == 0 || buffer_index < 0 || buffer_index >= 2)
	{
		return false;
	}

	free_training_graph(graph_executor);

	cudaStream_t stream = (cudaStream_t)gpu_portion->stream[buffer_index];
	if (!stream)
	{
		return false;
	}
	graph_executor->stream = stream;

	// Warmup execution: ensures all internal static structures and persistent scratchpads
	// are allocated prior to stream capture, fulfilling CUDA graph capture constraints.
	if (!forward_pass_with_embeddings(gpu_portion,
	                                  gpu_embeddings,
	                                  gpu_weights,
	                                  gpu_activations,
	                                  input_dim,
	                                  output_dim,
	                                  buffer_index) ||
	    !backward_pass_with_embeddings(gpu_portion,
	                                   gpu_embeddings,
	                                   gpu_weights,
	                                   gpu_activations,
	                                   input_dim,
	                                   output_dim,
	                                   learning_rate,
	                                   buffer_index,
	                                   true) ||
	    !CUDA_CHECK(cudaStreamSynchronize(stream)))
	{
		return false;
	}

	if (!initialize_graph_scalars(graph_executor, gpu_weights->step_count, learning_rate))
	{
		return false;
	}

	struct GraphPointerGuard
	{
		GpuActivations* acts;
		~GraphPointerGuard()
		{
			if (acts)
			{
				acts->active_step_counter = nullptr;
				acts->active_learning_rate = nullptr;
			}
		}
	} pointer_guard {gpu_activations};
	gpu_activations->active_step_counter = graph_executor->device_step_counter;
	gpu_activations->active_learning_rate = graph_executor->device_learning_rate;

	// Begin stream capture mode
	if (!CUDA_CHECK(cudaStreamBeginCapture(stream, cudaStreamCaptureModeGlobal)))
	{
		free_training_graph(graph_executor);
		return false;
	}

	advance_step_kernel<<<1, 1, 0, stream>>>(
	    static_cast<uint64_t*>(graph_executor->device_step_counter));

	// Capture forward pass
	if (!forward_pass_with_embeddings(gpu_portion,
	                                  gpu_embeddings,
	                                  gpu_weights,
	                                  gpu_activations,
	                                  input_dim,
	                                  output_dim,
	                                  buffer_index))
	{
		cudaGraph_t failed_graph = nullptr;
		cudaStreamEndCapture(stream, &failed_graph);
		if (failed_graph)
			cudaGraphDestroy(failed_graph);
		free_training_graph(graph_executor);
		return false;
	}

	// Capture backward pass
	if (!backward_pass_with_embeddings(gpu_portion,
	                                   gpu_embeddings,
	                                   gpu_weights,
	                                   gpu_activations,
	                                   input_dim,
	                                   output_dim,
	                                   learning_rate,
	                                   buffer_index,
	                                   true))
	{
		cudaGraph_t failed_graph = nullptr;
		cudaStreamEndCapture(stream, &failed_graph);
		if (failed_graph)
			cudaGraphDestroy(failed_graph);
		free_training_graph(graph_executor);
		return false;
	}

	cudaGraph_t captured_graph = nullptr;
	if (!CUDA_CHECK(cudaStreamEndCapture(stream, &captured_graph)))
	{
		if (captured_graph)
			cudaGraphDestroy(captured_graph);
		free_training_graph(graph_executor);
		return false;
	}

	cudaGraphExec_t instantiated_exec = nullptr;
	if (!CUDA_CHECK(cudaGraphInstantiate(&instantiated_exec, captured_graph, nullptr, nullptr, 0)))
	{
		cudaGraphDestroy(captured_graph);
		free_training_graph(graph_executor);
		return false;
	}

	graph_executor->graph = captured_graph;
	graph_executor->graph_exec = instantiated_exec;
	graph_executor->is_instantiated = true;
	return true;
}

// Warm up then capture gather -> L transformer layers -> readout -> backward -> scatter into a CUDA Graph. Caller: cuda_graph.cpp.
//   graph_executor          -> &gpu_graph_execution
//   gpu_portion           -> &gpu_portion
//   gpu_embeddings        -> &gpu_embeddings
//   layer_weights/acts    -> layer_weights / layer_activations arrays
//   transformer_layer_count -> layer_weights.size()
//   num_heads             -> layout.head_count
//   feedforward_dimension -> layout.feedforward_dimension
//   readout_activations   -> &gpu_activations
//   input_dim/output_dim  -> input_elements_x_total / target_elements_y_total
//   learning_rate         -> learning_rate
//   buffer_index          -> 0 or 1
extern "C" CUDA_API bool capture_transformer_graph(GpuGraphExecution* graph_executor,
                                                   GpuPortion* gpu_portion,
                                                   GpuEmbeddings* gpu_embeddings,
                                                   GpuWeights* layer_weights,
                                                   GpuActivations* layer_activations,
                                                   size_t transformer_layer_count,
                                                   size_t num_heads,
                                                   size_t feedforward_dimension,
                                                   GpuActivations* readout_activations,
                                                   size_t input_dim,
                                                   size_t output_dim,
                                                   float learning_rate,
                                                   int buffer_index)
{
	if (!graph_executor || !gpu_portion || !gpu_embeddings || !layer_weights || !layer_activations ||
	    !readout_activations || transformer_layer_count == 0 || input_dim == 0 || output_dim == 0 ||
	    input_dim % output_dim != 0 || buffer_index < 0 || buffer_index >= 2)
	{
		return false;
	}

	free_training_graph(graph_executor);

	cudaStream_t stream = static_cast<cudaStream_t>(gpu_portion->stream[buffer_index]);
	if (!stream)
	{
		return false;
	}
	graph_executor->stream = stream;

	const size_t sequence_length = input_dim / output_dim;
	const size_t model_dim = output_dim;
	if (!gpu_portion->d_context_window[buffer_index])
	{
		gpu_portion->d_context_window[buffer_index] =
		    allocate_vram(input_dim * sizeof(__nv_bfloat16), stream);
	}
	if (!gpu_portion->d_dx[buffer_index])
	{
		gpu_portion->d_dx[buffer_index] = allocate_vram(input_dim * sizeof(float), stream);
	}
	if (!gpu_portion->d_context_window[buffer_index] || !gpu_portion->d_dx[buffer_index])
	{
		return false;
	}
	gpu_portion->context_elements = input_dim;

	auto run_transformer_step = [&]() -> bool
	{
		launch_gather_embeddings_batched(
		    static_cast<const uint32_t*>(gpu_portion->d_token_ids[buffer_index]),
		    gpu_embeddings->d_table,
		    gpu_portion->d_context_window[buffer_index],
		    static_cast<uint32_t>(sequence_length),
		    static_cast<uint32_t>(model_dim),
		    static_cast<uint32_t>(gpu_embeddings->vocab_size),
		    stream);
		for (size_t l = 0; l < transformer_layer_count; ++l)
		{
			if (!transformer_forward_block(gpu_portion->d_context_window[buffer_index],
			                               &layer_weights[l],
			                               &layer_activations[l],
			                               sequence_length,
			                               model_dim,
			                               num_heads,
			                               feedforward_dimension,
			                               stream))
			{
				return false;
			}
		}
		if (!forward_pass_with_embeddings(gpu_portion,
		                                  gpu_embeddings,
		                                  &layer_weights[0],
		                                  readout_activations,
		                                  input_dim,
		                                  output_dim,
		                                  buffer_index,
		                                  false,
		                                  false))
		{
			return false;
		}
		if (!backward_pass_with_embeddings(gpu_portion,
		                                   gpu_embeddings,
		                                   &layer_weights[0],
		                                   readout_activations,
		                                   input_dim,
		                                   output_dim,
		                                   learning_rate,
		                                   buffer_index,
		                                   true,
		                                   true,
		                                   true))
		{
			return false;
		}
		for (size_t idx = transformer_layer_count; idx-- > 0;)
		{
			layer_weights[idx].step_count = layer_weights[0].step_count;
			if (!transformer_backward_block(gpu_portion->d_dx[buffer_index],
			                                gpu_portion->d_dx[buffer_index],
			                                nullptr,
			                                &layer_weights[idx],
			                                &layer_activations[idx],
			                                sequence_length,
			                                model_dim,
			                                num_heads,
			                                feedforward_dimension,
			                                learning_rate,
			                                stream,
			                                false,
			                                readout_activations))
			{
				return false;
			}
		}
		return backward_scatter_embeddings(gpu_portion,
		                                   gpu_embeddings,
		                                   gpu_portion->d_dx[buffer_index],
		                                   sequence_length,
		                                   model_dim,
		                                   learning_rate,
		                                   buffer_index,
		                                   stream,
		                                   readout_activations,
		                                   &layer_weights[0],
		                                   true);
	};

	// Warmup pass outside graph capture so all lazy scratchpads and grad buffers exist
	if (!run_transformer_step() || !CUDA_CHECK(cudaStreamSynchronize(stream)))
	{
		return false;
	}

	if (!initialize_graph_scalars(graph_executor, layer_weights[0].step_count, learning_rate))
	{
		return false;
	}

	struct MultiLayerPointerGuard
	{
		GpuActivations* readout;
		GpuActivations* layers;
		size_t count;
		~MultiLayerPointerGuard()
		{
			if (readout)
			{
				readout->active_step_counter = nullptr;
				readout->active_learning_rate = nullptr;
			}
			for (size_t i = 0; i < count && layers != nullptr; ++i)
			{
				layers[i].active_step_counter = nullptr;
				layers[i].active_learning_rate = nullptr;
			}
		}
	} pointer_guard {readout_activations, layer_activations, transformer_layer_count};

	readout_activations->active_step_counter = graph_executor->device_step_counter;
	readout_activations->active_learning_rate = graph_executor->device_learning_rate;
	for (size_t i = 0; i < transformer_layer_count; ++i)
	{
		layer_activations[i].active_step_counter = graph_executor->device_step_counter;
		layer_activations[i].active_learning_rate = graph_executor->device_learning_rate;
	}

	if (!CUDA_CHECK(cudaStreamBeginCapture(stream, cudaStreamCaptureModeGlobal)))
	{
		free_training_graph(graph_executor);
		return false;
	}

	advance_step_kernel<<<1, 1, 0, stream>>>(
	    static_cast<uint64_t*>(graph_executor->device_step_counter));

	if (!run_transformer_step())
	{
		cudaGraph_t failed_graph = nullptr;
		cudaStreamEndCapture(stream, &failed_graph);
		if (failed_graph)
			cudaGraphDestroy(failed_graph);
		free_training_graph(graph_executor);
		return false;
	}

	cudaGraph_t captured_graph = nullptr;
	if (!CUDA_CHECK(cudaStreamEndCapture(stream, &captured_graph)))
	{
		if (captured_graph)
			cudaGraphDestroy(captured_graph);
		free_training_graph(graph_executor);
		return false;
	}

	cudaGraphExec_t instantiated_exec = nullptr;
	if (!CUDA_CHECK(cudaGraphInstantiate(&instantiated_exec, captured_graph, nullptr, nullptr, 0)))
	{
		cudaGraphDestroy(captured_graph);
		free_training_graph(graph_executor);
		return false;
	}

	graph_executor->graph = captured_graph;
	graph_executor->graph_exec = instantiated_exec;
	graph_executor->is_instantiated = true;
	return true;
}

// Update device_learning_rate in-place (async kernel if stream != null, else cudaMemcpy). Caller: test_ai.cpp.
//   graph_executor  -> &xform_ai.gpu_graph_execution
//   learning_rate -> new LR value
//   stream        -> stream or nullptr
extern "C" CUDA_API bool update_graph_schedule(GpuGraphExecution* graph_executor,
                                               float learning_rate,
                                               void* stream)
{
	if (!graph_executor || !graph_executor->device_learning_rate)
	{
		return false;
	}
	if (stream != nullptr)
	{
		write_rate_kernel<<<1, 1, 0, static_cast<cudaStream_t>(stream)>>>(
		    static_cast<float*>(graph_executor->device_learning_rate), learning_rate);
		return CUDA_CHECK(cudaGetLastError());
	}
	return CUDA_CHECK(cudaMemcpy(
	    graph_executor->device_learning_rate, &learning_rate, sizeof(float), cudaMemcpyHostToDevice));
}

// Launch instantiated CUDA graph exec on stream (or graph_executor->stream if null). Caller: cuda_graph.cpp.
//   graph_executor -> &gpu_graph_execution
//   stream       -> stream or nullptr (defaults to graph_executor->stream)
extern "C" CUDA_API bool launch_training_graph(GpuGraphExecution* graph_executor, void* stream)
{
	if (!graph_executor || !graph_executor->is_instantiated || !graph_executor->graph_exec)
	{
		return false;
	}
	cudaStream_t s = stream ? (cudaStream_t)stream : (cudaStream_t)graph_executor->stream;
	return CUDA_CHECK(cudaGraphLaunch((cudaGraphExec_t)graph_executor->graph_exec, s));
}

// Destroy CUDA graph, graphExec, and device scalar buffers; resets flags. Callers: cuda_graph.cpp, capture_*.
//   graph_executor -> &gpu_graph_execution
extern "C" CUDA_API void free_training_graph(GpuGraphExecution* graph_executor)
{
	if (!graph_executor)
		return;

	if (graph_executor->graph_exec)
	{
		cudaGraphExecDestroy((cudaGraphExec_t)graph_executor->graph_exec);
		graph_executor->graph_exec = nullptr;
	}
	if (graph_executor->graph)
	{
		cudaGraphDestroy((cudaGraph_t)graph_executor->graph);
		graph_executor->graph = nullptr;
	}
	if (graph_executor->device_step_counter)
	{
		cudaFree(graph_executor->device_step_counter);
		graph_executor->device_step_counter = nullptr;
	}
	if (graph_executor->device_learning_rate)
	{
		cudaFree(graph_executor->device_learning_rate);
		graph_executor->device_learning_rate = nullptr;
	}
	graph_executor->is_instantiated = false;
	graph_executor->launch_latency_ms = 0.0f;
}

// Warm up and measure mean host dispatch latency (ms) over iterations graph launches. Caller: cuda_graph.cpp.
//   graph_executor -> &gpu_graph_execution
//   stream       -> nullptr (uses graph_executor->stream)
//   iterations   -> timed launch count
extern "C" CUDA_API float benchmark_graph_latency(GpuGraphExecution* graph_executor,
                                                  void* stream,
                                                  int iterations)
{
	if (!graph_executor || !graph_executor->is_instantiated || !graph_executor->graph_exec ||
	    iterations <= 0)
	{
		return -1.0f;
	}
	cudaStream_t s = stream ? (cudaStream_t)stream : (cudaStream_t)graph_executor->stream;

	// Warmup launch
	if (!CUDA_CHECK(cudaGraphLaunch((cudaGraphExec_t)graph_executor->graph_exec, s)) ||
	    !CUDA_CHECK(cudaStreamSynchronize(s)))
	{
		return -1.0f;
	}

	// Measure host launch latency (CPU time spent dispatching graph to queue)
	auto start_time = std::chrono::high_resolution_clock::now();
	for (int i = 0; i < iterations; ++i)
	{
		if (!CUDA_CHECK(cudaGraphLaunch((cudaGraphExec_t)graph_executor->graph_exec, s)))
		{
			return -1.0f;
		}
	}
	auto end_time = std::chrono::high_resolution_clock::now();
	if (!CUDA_CHECK(cudaStreamSynchronize(s)))
	{
		return -1.0f;
	}

	double total_elapsed_ms =
	    std::chrono::duration<double, std::milli>(end_time - start_time).count();
	float avg_latency_ms = static_cast<float>(total_elapsed_ms / iterations);
	graph_executor->launch_latency_ms = avg_latency_ms;
	return avg_latency_ms;
}
