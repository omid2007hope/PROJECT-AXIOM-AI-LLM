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

#include <cstdio>
#include <cstring>
#include <cuda_runtime.h>
#include <iostream>

#include "telemetry.cuh"

extern "C" void get_gpu_telemetry(size_t* free_mem, size_t* total_mem)
{
	if (free_mem && total_mem)
	{
		cudaError_t err = cudaMemGetInfo(free_mem, total_mem);
		if (err != cudaSuccess)
		{
			*free_mem = 0;
			*total_mem = 0;
		}
	}
}

extern "C" void get_hardware_specs(char* name_buf,
                                   int name_buf_len,
                                   int* sm_major,
                                   int* sm_minor,
                                   int* bus_width_bits,
                                   int* mem_clock_khz,
                                   double* peak_bandwidth_gb_s,
                                   double* peak_dense_tflops)
{
	int device_id = 0;
	if (cudaGetDevice(&device_id) != cudaSuccess)
	{
		cudaGetLastError();
		device_id = 0;
	}

	cudaDeviceProp prop;
	cudaError_t prop_err = cudaGetDeviceProperties(&prop, device_id);
	if (prop_err == cudaSuccess)
	{
		if (name_buf && name_buf_len > 0)
		{
			strncpy(name_buf, prop.name, name_buf_len - 1);
			name_buf[name_buf_len - 1] = '\0';
		}
	}
	else
	{
		std::fprintf(stderr,
		             "[CUDA] cudaGetDeviceProperties failed: %s\n",
		             cudaGetErrorString(prop_err));
	}

	int major = 0, minor = 0, bus_width = 0, mem_clk = 0, sm_clk = 0, sm_count = 0;
	auto query_attr = [device_id](int* out, cudaDeviceAttr attr, const char* label)
	{
		cudaError_t err = cudaDeviceGetAttribute(out, attr, device_id);
		if (err != cudaSuccess)
		{
			std::fprintf(stderr,
			             "[CUDA] cudaDeviceGetAttribute(%s) failed: %s\n",
			             label,
			             cudaGetErrorString(err));
			*out = 0;
		}
	};
	query_attr(&major, cudaDevAttrComputeCapabilityMajor, "ComputeCapabilityMajor");
	query_attr(&minor, cudaDevAttrComputeCapabilityMinor, "ComputeCapabilityMinor");
	query_attr(&bus_width, cudaDevAttrGlobalMemoryBusWidth, "GlobalMemoryBusWidth");
	query_attr(&mem_clk, cudaDevAttrMemoryClockRate, "MemoryClockRate");
	query_attr(&sm_clk, cudaDevAttrClockRate, "ClockRate");
	query_attr(&sm_count, cudaDevAttrMultiProcessorCount, "MultiProcessorCount");

	if (sm_major)
		*sm_major = major;
	if (sm_minor)
		*sm_minor = minor;
	if (bus_width_bits)
		*bus_width_bits = bus_width;
	if (mem_clock_khz)
		*mem_clock_khz = mem_clk;

	// Memory bandwidth formula: (bus_width_bits / 8) * mem_clock_hz * 2 (effective rate)
	double clock_hz = (double)mem_clk * 1000.0;
	double bus_bytes = (double)bus_width / 8.0;
	double bw = 2.0 * bus_bytes * clock_hz / 1e9;

	// Architecture-specific known peak saturation figures for Ada Lovelace (sm_89)
	if (major == 8 && minor == 9)
	{
		if (bus_width >= 384 && bw < 800.0)
			bw = 1008.0; // RTX 4090
		else if (bus_width >= 256 && bw < 500.0)
			bw = 716.8; // RTX 4080
		else if (bus_width == 192 && bw < 350.0)
			bw = 504.2; // RTX 4070 Ti
		else if (bw < 100.0)
			bw = 716.8;
	}
	else if (bw < 50.0)
	{
		bw = 716.8; // Safe default
	}
	if (peak_bandwidth_gb_s)
		*peak_bandwidth_gb_s = bw;

	// Theoretical Dense BF16 Tensor TFLOPs:
	double sm_clock_ghz = (double)sm_clk / 1e6;
	double tflops = (double)sm_count * 512.0 * sm_clock_ghz / 1000.0;
	if (major == 8 && minor == 9 && tflops < 30.0)
	{
		if (sm_count >= 128)
			tflops = 82.58; // RTX 4090
		else if (sm_count >= 76)
			tflops = 48.74; // RTX 4080
		else if (sm_count >= 46)
			tflops = 35.30; // RTX 4070
		else
			tflops = 48.74;
	}
	else if (tflops < 10.0)
	{
		tflops = 48.74; // Safe default
	}
	if (peak_dense_tflops)
		*peak_dense_tflops = tflops;
}

extern "C" void* create_cuda_event()
{
	cudaEvent_t evt = nullptr;
	cudaError_t err = cudaEventCreate(&evt);
	if (err == cudaSuccess)
	{
		return (void*)evt;
	}
	std::fprintf(stderr, "[CUDA] cudaEventCreate failed: %s\n", cudaGetErrorString(err));
	return nullptr;
}

extern "C" void destroy_cuda_event(void* event)
{
	if (event)
	{
		cudaError_t err = cudaEventDestroy((cudaEvent_t)event);
		if (err != cudaSuccess)
		{
			std::fprintf(stderr, "[CUDA] cudaEventDestroy failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" void record_cuda_event(void* event, void* stream)
{
	if (event)
	{
		cudaError_t err = cudaEventRecord((cudaEvent_t)event, (cudaStream_t)stream);
		if (err != cudaSuccess)
		{
			std::fprintf(stderr, "[CUDA] cudaEventRecord failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" void sync_cuda_event(void* event)
{
	if (event)
	{
		cudaError_t err = cudaEventSynchronize((cudaEvent_t)event);
		if (err != cudaSuccess)
		{
			std::fprintf(
			    stderr, "[CUDA] cudaEventSynchronize failed: %s\n", cudaGetErrorString(err));
		}
	}
}

extern "C" float elapsed_cuda_events_ms(void* start_event, void* stop_event)
{
	float ms = 0.0f;
	if (start_event && stop_event)
	{
		cudaError_t err =
		    cudaEventElapsedTime(&ms, (cudaEvent_t)start_event, (cudaEvent_t)stop_event);
		if (err != cudaSuccess)
		{
			std::fprintf(
			    stderr, "[CUDA] cudaEventElapsedTime failed: %s\n", cudaGetErrorString(err));
			return 0.0f;
		}
	}
	return ms;
}
