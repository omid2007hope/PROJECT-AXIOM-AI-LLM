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

#include "../include/hardware.hpp"

#include <filesystem>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi.h>
#ifdef _MSC_VER
#pragma comment(lib, "dxgi.lib")
#endif
#endif

#include "../src/CUDA/util/telemetry.cuh"

bool Hardware::scan_gpu(CurrentHardwareSpec& hardware_spec)
{
	bool found_gpu = false;

#ifdef _WIN32
	IDXGIFactory1* factory = nullptr;
	if (SUCCEEDED(CreateDXGIFactory1(IID_IDXGIFactory1, reinterpret_cast<void**>(&factory))) &&
	    factory != nullptr)
	{
		uint64_t best_vram_bytes = 0;
		for (UINT index = 0;; ++index)
		{
			IDXGIAdapter1* adapter = nullptr;
			const HRESULT hr = factory->EnumAdapters1(index, &adapter);
			if (hr == DXGI_ERROR_NOT_FOUND)
			{
				break;
			}
			if (FAILED(hr) || adapter == nullptr)
			{
				continue;
			}

			DXGI_ADAPTER_DESC1 desc {};
			const HRESULT desc_hr = adapter->GetDesc1(&desc);
			adapter->Release();

			if (FAILED(desc_hr) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) ||
			    desc.VendorId == 0x1414U)
			{
				continue;
			}

			const uint64_t dedicated_vram_bytes = static_cast<uint64_t>(desc.DedicatedVideoMemory);
			if (!found_gpu || dedicated_vram_bytes > best_vram_bytes)
			{
				best_vram_bytes = dedicated_vram_bytes;
				hardware_spec.vram_total_bytes = dedicated_vram_bytes;

				const int utf8_len = WideCharToMultiByte(
				    CP_UTF8, 0, desc.Description, -1, nullptr, 0, nullptr, nullptr);
				if (utf8_len > 1)
				{
					std::string utf8_name(static_cast<size_t>(utf8_len - 1), '\0');
					WideCharToMultiByte(CP_UTF8,
					                    0,
					                    desc.Description,
					                    -1,
					                    utf8_name.data(),
					                    utf8_len,
					                    nullptr,
					                    nullptr);
					hardware_spec.gpu_name = std::move(utf8_name);
				}
				found_gpu = true;
			}
		}
		factory->Release();
	}
#endif

	// Enrich with CUDA compute capability, peak throughput, and live VRAM telemetry
	char cuda_name[256] = {};
	int compute_major = 0;
	int compute_minor = 0;
	int bus_width_bits = 0;
	int memory_clock_khz = 0;
	double peak_bandwidth_gbps = 0.0;
	double peak_dense_tflops = 0.0;
	get_hardware_specs(cuda_name,
	                   static_cast<int>(sizeof(cuda_name)),
	                   &compute_major,
	                   &compute_minor,
	                   &bus_width_bits,
	                   &memory_clock_khz,
	                   &peak_bandwidth_gbps,
	                   &peak_dense_tflops);

	if (cuda_name[0] != '\0')
	{
		hardware_spec.gpu_name = cuda_name;
		found_gpu = true;
	}
	if (compute_major > 0)
	{
		hardware_spec.compute_major = compute_major;
		hardware_spec.compute_minor = compute_minor;
	}
	if (peak_bandwidth_gbps > 0.0)
	{
		hardware_spec.peak_bandwidth_gbps = peak_bandwidth_gbps;
	}
	if (peak_dense_tflops > 0.0)
	{
		hardware_spec.peak_dense_tflops = peak_dense_tflops;
	}

	size_t vram_free = 0;
	size_t vram_total = 0;
	get_gpu_telemetry(&vram_free, &vram_total);
	if (vram_total > 0)
	{
		hardware_spec.vram_total_bytes = static_cast<uint64_t>(vram_total);
		hardware_spec.vram_free_bytes = static_cast<uint64_t>(vram_free);
		found_gpu = true;
	}

	return found_gpu;
}

bool Hardware::scan_cpu(CurrentHardwareSpec& hardware_spec)
{
	hardware_spec.cpu_thread_count = std::thread::hardware_concurrency();
	return hardware_spec.cpu_thread_count > 0U;
}

bool Hardware::scan_ram(CurrentHardwareSpec& hardware_spec)
{
	bool ram_ok = false;

#ifdef _WIN32
	MEMORYSTATUSEX memory_status {};
	memory_status.dwLength = sizeof(memory_status);
	if (GlobalMemoryStatusEx(&memory_status) != 0)
	{
		hardware_spec.ram_total_bytes = static_cast<uint64_t>(memory_status.ullTotalPhys);
		hardware_spec.ram_free_bytes = static_cast<uint64_t>(memory_status.ullAvailPhys);
		ram_ok = true;
	}
#endif

	std::error_code disk_ec;
	const std::filesystem::path current_dir = std::filesystem::current_path(disk_ec);
	if (!disk_ec)
	{
		const std::filesystem::space_info disk_space = std::filesystem::space(current_dir, disk_ec);
		if (!disk_ec)
		{
			hardware_spec.disk_free_bytes = static_cast<uint64_t>(disk_space.available);
		}
	}

	return ram_ok;
}

bool Hardware::scan(CurrentHardwareSpec& hardware_spec)
{
	hardware_spec = {};
	const bool gpu_ok = scan_gpu(hardware_spec);
	const bool cpu_ok = scan_cpu(hardware_spec);
	const bool ram_ok = scan_ram(hardware_spec);
	return gpu_ok && cpu_ok && ram_ok;
}
