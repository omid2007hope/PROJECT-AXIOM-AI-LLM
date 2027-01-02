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

// =============================================================================
// AXIOM — main.cpp
//
// main() is the orchestrator. Every path, hyperparameter and sample value is
// decided in this file and handed down to the Parser, Optimizer and AI. The
// utility layers never decide anything on their own.
//
//   app.exe            interactive menu
//   app.exe --bulk     bulk train on asset_sample
//   app.exe --test     run the test suites
// =============================================================================

#define NOMINMAX // keep <windows.h> from defining min()/max() macros

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdfloat> // Required for std::bfloat16_t (C++23)
#include <string>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#include <conio.h> // For _kbhit() and _getch()
#include <io.h>    // For _isatty() and _fileno()
// psapi.h needs the types from windows.h, so this order must not be re-sorted
// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on
#else
#include <unistd.h>
inline int _kbhit()
{
	return 0;
}
inline int _getch()
{
	return getchar();
}
inline int _isatty(int fd)
{
	return isatty(fd);
}
inline int _fileno(FILE* stream)
{
	return fileno(stream);
}
#endif

#include "../include/ai.hpp"
#include "../include/config.hpp"
#include "../include/corpus_scrubber.hpp"
#include "../include/estimator.hpp"
#include "../include/main.hpp"
#include "../include/optimizer.hpp"
#include "../include/telemetry.hpp"
#include "../src/CUDA/kernel/forward_pass.cuh"

#ifdef AXIOM_TEST_RUNNER
bool test_path();
bool test_ifstream();
bool test_embeddings();
bool test_tokenization();
bool test_optimizer();
bool test_cuda_transfer();
bool test_transfer();
bool test_ai();
bool test_inference();
bool test_identifier();
bool test_decompressor();
#endif

// *****************************************************************************
// Configuration: the single source of truth for everything the backend uses
// *****************************************************************************

// core/ folder, located from the executable binary with fallbacks
std::filesystem::path locate_core_dir()
{
#ifdef _WIN32
	wchar_t buf[MAX_PATH];
	DWORD len = GetModuleFileNameW(NULL, buf, MAX_PATH);
	if (len > 0 && len < MAX_PATH)
	{
		std::filesystem::path exe_dir = std::filesystem::path(buf).parent_path();
		if (std::filesystem::exists(exe_dir / config::asset_folder))
		{
			return exe_dir;
		}
	}
#endif
	const std::filesystem::path cur = std::filesystem::current_path();
	if (std::filesystem::exists(cur / config::asset_folder))
	{
		return cur;
	}
	if (std::filesystem::exists(cur / "core" / config::asset_folder))
	{
		return cur / "core";
	}
	std::filesystem::path p = std::filesystem::absolute(__FILE__).parent_path().parent_path();
	return p.empty() ? cur : p;
}

void ensure_runtime_directories(const std::filesystem::path& core_dir)
{
	std::error_code dir_ec;
	std::filesystem::create_directories(core_dir / config::training_folder, dir_ec);
	dir_ec.clear();
	std::filesystem::create_directories(core_dir / config::models_folder, dir_ec);
}

void resolve_chat_paths(const std::filesystem::path& core_dir,
                        const std::filesystem::path& custom_weights,
                        const std::filesystem::path& custom_vocab,
                        std::filesystem::path& out_weights,
                        std::filesystem::path& out_vocab)
{
	const std::filesystem::path training_dir = core_dir / config::training_folder;
	const std::filesystem::path model_dir = core_dir / config::models_folder;
	const std::filesystem::path parent_models = core_dir.parent_path() / config::models_folder;
	const std::filesystem::path parent_training = core_dir.parent_path() / config::training_folder;

	if (!custom_weights.empty())
	{
		out_weights = custom_weights;
	}
	else
	{
		out_weights = model_dir / config::llm_weights_file;
		const std::vector<std::filesystem::path> weight_candidates = {
		    model_dir / config::llm_weights_file,
		    parent_models / config::llm_weights_file,
		    model_dir / config::llm_weights_3b_file,
		    parent_models / config::llm_weights_3b_file,
		    training_dir / config::weights_file,
		    parent_training / config::weights_file,
		    model_dir / config::weights_file,
		    parent_models / config::weights_file};
		for (const auto& candidate : weight_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				out_weights = candidate;
				break;
			}
		}
	}

	if (!custom_vocab.empty())
	{
		out_vocab = custom_vocab;
	}
	else
	{
		out_vocab = model_dir / config::llm_vocab_file;
		const std::vector<std::filesystem::path> vocab_candidates = {
		    model_dir / config::llm_vocab_file,
		    parent_models / config::llm_vocab_file,
		    training_dir / config::vocab_file,
		    parent_training / config::vocab_file,
		    model_dir / config::vocab_file,
		    parent_models / config::vocab_file};
		for (const auto& candidate : vocab_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				out_vocab = candidate;
				break;
			}
		}
	}
}

// *****************************************************************************
// Console input
// *****************************************************************************

// Formats second count into human-readable duration (HHh MMm, MMm SSs, or SSs)
std::string format_duration(uint64_t total_seconds)
{
	const uint64_t hours = total_seconds / 3600;
	const uint64_t minutes = (total_seconds % 3600) / 60;
	const uint64_t seconds = total_seconds % 60;

	std::ostringstream stream;
	if (hours > 0)
	{
		stream << hours << "h " << std::setfill('0') << std::setw(2) << minutes << "m";
	}
	else if (minutes > 0)
	{
		stream << minutes << "m " << std::setfill('0') << std::setw(2) << seconds << "s";
	}
	else
	{
		stream << seconds << "s";
	}
	return stream.str();
}

// Strips optional UTF-8 Byte Order Mark (0xEF, 0xBB, 0xBF) often prepended by PowerShell pipes
inline void strip_utf8_bom(std::string& s)
{
	if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
	    static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF)
	{
		s.erase(0, 3);
	}
}

// ! Clears input stream errors and flushes invalid buffer characters
void safeCin()
{
	if (!std::cin)
	{
		std::cin.clear();
	}
	std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// Reads a menu choice; returns 0 when the input is not a valid clean integer
int read_choice()
{
	std::string line;
	while (std::getline(std::cin, line))
	{
		strip_utf8_bom(line);
		size_t start = line.find_first_not_of(" \t\r\n");
		if (start == std::string::npos)
		{
			continue;
		}
		std::istringstream iss(line.substr(start));
		int choice = 0;
		char extra = 0;
		if ((iss >> choice) && !(iss >> extra))
		{
			return choice;
		}
		return 0;
	}
	return 0;
}

// Pauses and waits for a key press before console window closes
void pause_exit()
{
	if (!_isatty(_fileno(stdin)))
	{
		return;
	}
	std::cout << "\nPress any key to exit...\n";
	while (_kbhit())
	{
		_getch();
	}
	_getch();
}

// Pauses before returning to the main menu in interactive mode
void pause_menu()
{
	if (!_isatty(_fileno(stdin)))
	{
		std::string dummy;
		if (std::cin && !std::cin.eof())
		{
			std::getline(std::cin, dummy);
		}
		return;
	}
	while (_kbhit())
	{
		_getch();
	}
	std::cout << "\nPress Enter to return to main menu...\n" << std::flush;
	std::string dummy;
	std::getline(std::cin, dummy);
}

// fetch arguments
std::string fetch_argument(int count, char* argument[])
{
	return count > 1 ? std::string(argument[1]) : std::string();
}

// Interactive menu. Returns the selected AppMode.
AppMode collect_user_input()
{
	int option = 0;
	while (true)
	{
		std::cout << "======================================\n"
		          << "           Welcome to AXIOM           \n"
		          << "======================================\n"
		          << "[1] Chat with Axiom\n"
		          << "[2] Run Tests\n"
		          << "[3] Benchmark Hardware (Telemetry HUD)\n"
		          << "[4] Bulk Training (asset_sample)\n"
		          << "[5] Exit\n"
		          << "> ";

		option = read_choice();

		if (!std::cin || std::cin.eof())
		{
			return AppMode::Exit;
		}

		if (option == 1)
		{
			return AppMode::Chat;
		}

		if (option == 2)
		{
			return AppMode::Test;
		}

		if (option == 3)
		{
			return AppMode::Benchmark;
		}

		if (option == 4)
		{
			return AppMode::BulkTrain;
		}

		if (option == 5 || option == 8)
		{
			return AppMode::Exit;
		}

		std::cout << "\n[!] Invalid option.\n";
		if (!_isatty(_fileno(stdin)))
		{
			return AppMode::Exit;
		}
	}
}

// *****************************************************************************
// Live hardware telemetry
// *****************************************************************************
void print_hardware_telemetry(const Portion& portion, const Optimizer& optimizer)
{
	double process_ram_mb = 0.0;
	double sys_avail_gb = 0.0;
	double sys_total_gb = 0.0;

#ifdef _WIN32
	PROCESS_MEMORY_COUNTERS pmc {};
	GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
	process_ram_mb = pmc.WorkingSetSize / 1024.0 / 1024.0;

	MEMORYSTATUSEX memInfo {};
	memInfo.dwLength = sizeof(MEMORYSTATUSEX);
	GlobalMemoryStatusEx(&memInfo);
	sys_avail_gb = memInfo.ullAvailPhys / 1024.0 / 1024.0 / 1024.0;
	sys_total_gb = memInfo.ullTotalPhys / 1024.0 / 1024.0 / 1024.0;
#endif

	size_t gpu_free = 0, gpu_total = 0;
	get_gpu_telemetry(&gpu_free, &gpu_total);

	std::error_code ec;
	const std::filesystem::space_info disk_space =
	    std::filesystem::space(std::filesystem::current_path(ec), ec);
	const double disk_free_gb = ec ? 0.0 : disk_space.available / 1024.0 / 1024.0 / 1024.0;

	{
		FormatGuard fmt(std::cout);
		std::cout << "\n========================================================\n"
		          << "                LIVE HARDWARE TELEMETRY                 \n"
		          << "========================================================\n"
		          << std::fixed << std::setprecision(2)
		          << "[CPU] L1/L2/L3 Cache: BYPASSED (Pinned Write-Combining)\n";
		if (optimizer.is_token_mode())
		{
			const double pool_mb = (portion.ram_buffer_size * sizeof(uint32_t)) / 1024.0 / 1024.0;
			const double active_mb =
			    (portion.ram_buffer_token_ids.size() * sizeof(uint32_t)) / 1024.0 / 1024.0;
			if (optimizer.is_prefetch_running())
			{
				std::cout << "[RAM] Engine Stream : " << pool_mb << " MB Pool + " << (pool_mb * 4.0)
				          << " MB Ring (" << (pool_mb * 5.0) << " MB max)\n";
			}
			else
			{
				std::cout << "[RAM] Engine Stream : " << active_mb
				          << " MB Single-Pool (ring bypassed)\n";
			}
			std::cout << "[RAM] Process Usage : " << process_ram_mb << " MB\n"
			          << "[RAM] System Avail  : " << sys_avail_gb << " GB / " << sys_total_gb
			          << " GB\n"
			          << "[GPU] Context Window: "
			          << (portion.context_window_size * sizeof(uint32_t) / 1024.0)
			          << " KB Token IDs (-> "
			          << (portion.all_elements * sizeof(std::bfloat16_t) / 1024.0)
			          << " KB VRAM gather)\n";
		}
		else
		{
			std::cout << "[RAM] Engine Stream : "
			          << (portion.ram_buffer_size * sizeof(std::bfloat16_t) / 1024.0 / 1024.0)
			          << " MB\n"
			          << "[RAM] Process Usage : " << process_ram_mb << " MB\n"
			          << "[RAM] System Avail  : " << sys_avail_gb << " GB / " << sys_total_gb
			          << " GB\n"
			          << "[GPU] Context Window: "
			          << (portion.all_elements * sizeof(std::bfloat16_t) / 1024.0) << " KB\n";
		}
		std::cout << "[GPU] VRAM Available: " << (gpu_free / 1024.0 / 1024.0) << " MB / "
		          << (gpu_total / 1024.0 / 1024.0) << " MB\n"
		          << "[DSK] Disk Free     : " << disk_free_gb << " GB\n"
		          << "========================================================\n\n"
		          << std::flush;
	}
}

// *****************************************************************************
// Loss report: the proof that the network is learning
// *****************************************************************************

// Prints the mean loss of the last interval next to the very first one. A falling
// number means the weights are really being pulled toward the token sequences.
void print_loss(AI& ai, size_t step, std::optional<double>& first_loss)
{
	double loss = 0.0;
	size_t steps = 0;

	if (!ai.read_loss(loss, steps))
	{
		std::cerr << "[!] Could not read the loss from the GPU.\n";
		return;
	}

	if (!first_loss)
	{
		first_loss = loss;
	}

	{
		FormatGuard fmt(std::cout);
		std::cout << std::fixed << std::setprecision(6) << "[Step " << step << "] loss " << loss;

		if (*first_loss > 0.0)
		{
			std::cout << std::showpos << std::setprecision(1) << "  ("
			          << (loss - *first_loss) / *first_loss * 100.0 << "% vs first)"
			          << std::noshowpos;
		}

		std::cout << "\n" << std::flush;
	}
}

// *****************************************************************************
// Structured NDJSON Bridge Emitter (--json-logs)
// *****************************************************************************
namespace
{

std::string escape_json_string(std::string_view text)
{
	std::string escaped;
	escaped.reserve(text.size() + 16);
	for (unsigned char c : text)
	{
		switch (c)
		{
			case '"':
				escaped += "\\\"";
				break;
			case '\\':
				escaped += "\\\\";
				break;
			case '\b':
				escaped += "\\b";
				break;
			case '\f':
				escaped += "\\f";
				break;
			case '\n':
				escaped += "\\n";
				break;
			case '\r':
				escaped += "\\r";
				break;
			case '\t':
				escaped += "\\t";
				break;
			default:
				if (c < 0x20U)
				{
					char hex_buf[8];
					std::snprintf(
					    hex_buf, sizeof(hex_buf), "\\u%04x", static_cast<unsigned int>(c));
					escaped += hex_buf;
				}
				else
				{
					escaped.push_back(static_cast<char>(c));
				}
				break;
		}
	}
	return escaped;
}

double query_process_ram_mb()
{
#ifdef _WIN32
	PROCESS_MEMORY_COUNTERS pmc {};
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
	{
		return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
	}
#endif
	return 0.0;
}

void scan_asset_directory_summary(const std::filesystem::path& asset_dir,
                                  size_t& out_file_count,
                                  uint64_t& out_total_bytes)
{
	out_file_count = 0;
	out_total_bytes = 0;
	std::error_code ec;
	if (!std::filesystem::exists(asset_dir, ec) || !std::filesystem::is_directory(asset_dir, ec))
	{
		return;
	}
	for (auto it = std::filesystem::recursive_directory_iterator(
	         asset_dir, std::filesystem::directory_options::skip_permission_denied, ec);
	     !ec && it != std::filesystem::recursive_directory_iterator();
	     it.increment(ec))
	{
		const std::filesystem::path& p = it->path();
		if (it->is_directory(ec))
		{
			if (p.filename() == config::archive_folder)
			{
				it.disable_recursion_pending();
			}
			continue;
		}
		if (it->is_regular_file(ec))
		{
			++out_file_count;
			const uintmax_t sz = it->file_size(ec);
			if (!ec)
			{
				out_total_bytes += static_cast<uint64_t>(sz);
			}
			ec.clear();
		}
	}
}

void emit_json_log(std::string_view level, std::string_view text)
{
	std::cout << "{\"type\":\"log\",\"level\":\"" << escape_json_string(level) << "\",\"text\":\""
	          << escape_json_string(text) << "\"}\n"
	          << std::flush;
}

struct JsonStatusPayload
{
	std::string mode = "idle";
	size_t layers = config::training_layer_count;
	size_t dim = config::token_dim;
	size_t ffn_dim = axiom::FFN_DIM;
	size_t heads = axiom::NUM_HEADS;
	size_t kv_heads = axiom::NUM_KV_HEADS;
	size_t context_window = config::context_window_size;
	float learning_rate = config::learning_rate;
	size_t grad_accum = config::gradient_accumulation_default;
	double stop_loss = config::default_target_stop_loss;
	size_t vocab_size = 0;
	size_t active_vocab = 0;
	std::string asset_dir = config::asset_folder;
	size_t asset_files = 0;
	uint64_t asset_bytes = 0;
	size_t ingested_tokens = 0;
	uint64_t ocean_bytes = 0;
	std::string weights_file = config::weights_file;
	bool weights_exists = false;
	bool vocab_exists = false;
	size_t cached_prefix = 0;
	size_t cache_capacity = config::context_window_size;
	uint64_t estimated_size_bytes = 0;
	uint64_t estimated_parameters = 0;
	float estimated_time_seconds = 0.0f;
};

void emit_json_status(const JsonStatusPayload& payload)
{
	AxiomTelemetry hw;
	const HardwareSpecs& specs = hw.get_specs();
	CurrentHardwareSpec host_spec {};
	Hardware::scan(host_spec);
	size_t gpu_free = 0;
	size_t gpu_total = 0;
	get_gpu_telemetry(&gpu_free, &gpu_total);
	if (gpu_total == 0)
	{
		gpu_free = specs.free_vram_bytes;
		gpu_total = specs.total_vram_bytes;
	}
	const uint64_t vram_free_mb = static_cast<uint64_t>(gpu_free / (1024ULL * 1024ULL));
	const uint64_t vram_total_mb = static_cast<uint64_t>(gpu_total / (1024ULL * 1024ULL));
	const uint64_t ram_free_mb = host_spec.ram_free_bytes / (1024ULL * 1024ULL);
	const uint64_t ram_total_mb = host_spec.ram_total_bytes / (1024ULL * 1024ULL);
	const std::string arch =
	    "sm_" + std::to_string(specs.sm_major) + std::to_string(specs.sm_minor);

	FormatGuard fmt(std::cout);
	std::cout << std::fixed << std::setprecision(6) << "{\"type\":\"status\",\"mode\":\""
	          << escape_json_string(payload.mode) << "\",\"device\":\""
	          << escape_json_string(specs.gpu_name) << "\",\"arch\":\"" << escape_json_string(arch)
	          << "\",\"vram_free_mb\":" << vram_free_mb << ",\"vram_total_mb\":" << vram_total_mb
	          << ",\"ram_free_mb\":" << ram_free_mb << ",\"ram_total_mb\":" << ram_total_mb
	          << ",\"disk_free_bytes\":" << host_spec.disk_free_bytes
	          << ",\"cpu_threads\":" << host_spec.cpu_thread_count
	          << ",\"bus_width_bits\":" << specs.bus_width_bits
	          << ",\"peak_bw_gbs\":" << std::setprecision(1) << specs.peak_bandwidth_gb_s
	          << ",\"peak_tflops\":" << std::setprecision(2) << specs.peak_dense_tflops
	          << ",\"layers\":" << payload.layers << ",\"dim\":" << payload.dim
	          << ",\"ffn_dim\":" << payload.ffn_dim << ",\"heads\":" << payload.heads
	          << ",\"kv_heads\":" << payload.kv_heads
	          << ",\"context_window\":" << payload.context_window << ",\"lr\":" << std::scientific
	          << std::setprecision(4) << payload.learning_rate << std::fixed
	          << ",\"grad_accum\":" << payload.grad_accum
	          << ",\"stop_loss\":" << std::setprecision(2) << payload.stop_loss
	          << ",\"vocab_size\":" << payload.vocab_size
	          << ",\"active_vocab\":" << payload.active_vocab << ",\"asset_dir\":\""
	          << escape_json_string(payload.asset_dir)
	          << "\",\"asset_files\":" << payload.asset_files
	          << ",\"asset_bytes\":" << payload.asset_bytes
	          << ",\"ingested_tokens\":" << payload.ingested_tokens
	          << ",\"ocean_bytes\":" << payload.ocean_bytes << ",\"weights_file\":\""
	          << escape_json_string(payload.weights_file)
	          << "\",\"weights_exists\":" << (payload.weights_exists ? "true" : "false")
	          << ",\"vocab_exists\":" << (payload.vocab_exists ? "true" : "false")
	          << ",\"cached_prefix\":" << payload.cached_prefix
	          << ",\"cache_capacity\":" << payload.cache_capacity
	          << ",\"estimated_size_bytes\":" << payload.estimated_size_bytes
	          << ",\"estimated_parameters\":" << payload.estimated_parameters
	          << ",\"estimated_time_seconds\":" << std::setprecision(2)
	          << payload.estimated_time_seconds << "}\n"
	          << std::flush;
}

size_t find_json_value_start(std::string_view json, std::string_view key)
{
	const std::string needle = "\"" + std::string(key) + "\"";
	size_t pos = json.find(needle);
	if (pos == std::string_view::npos)
	{
		return std::string_view::npos;
	}
	pos += needle.size();
	while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t'))
	{
		++pos;
	}
	if (pos >= json.size() || json[pos] != ':')
	{
		return std::string_view::npos;
	}
	++pos;
	while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t'))
	{
		++pos;
	}
	return (pos < json.size()) ? pos : std::string_view::npos;
}

bool extract_json_string(std::string_view json, std::string_view key, std::string& out_value)
{
	const size_t start = find_json_value_start(json, key);
	if (start == std::string_view::npos || json[start] != '"')
	{
		return false;
	}
	std::string parsed;
	for (size_t i = start + 1; i < json.size(); ++i)
	{
		if (json[i] == '\\' && i + 1 < json.size())
		{
			parsed.push_back(json[++i]);
			continue;
		}
		if (json[i] == '"')
		{
			out_value = std::move(parsed);
			return true;
		}
		parsed.push_back(json[i]);
	}
	return false;
}

bool extract_json_double(std::string_view json, std::string_view key, double& out_value)
{
	const size_t start = find_json_value_start(json, key);
	if (start == std::string_view::npos)
	{
		return false;
	}
	size_t end = start;
	while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ' ' &&
	       json[end] != '\t' && json[end] != '\r' && json[end] != '\n')
	{
		++end;
	}
	if (end <= start)
	{
		return false;
	}
	try
	{
		const std::string token(json.substr(start, end - start));
		size_t parsed_len = 0;
		const double val = std::stod(token, &parsed_len);
		if (parsed_len != token.size() || !std::isfinite(val))
		{
			return false;
		}
		out_value = val;
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool extract_json_int64(std::string_view json, std::string_view key, int64_t& out_value)
{
	double numeric = 0.0;
	if (!extract_json_double(json, key, numeric))
	{
		return false;
	}
	out_value = static_cast<int64_t>(std::llround(numeric));
	return true;
}

size_t count_utf8_replacement(std::string_view text)
{
	size_t count = 0;
	size_t pos = 0;
	while ((pos = text.find("\xEF\xBF\xBD", pos)) != std::string_view::npos)
	{
		++count;
		pos += 3;
	}
	return count;
}

void emit_json_diag_alert(std::string_view code,
                          std::string_view severity,
                          std::string_view message,
                          std::string_view detail_json = "{}")
{
	std::cout << "{\"type\":\"diag_alert\",\"code\":\"" << escape_json_string(code)
	          << "\",\"severity\":\"" << escape_json_string(severity) << "\",\"message\":\""
	          << escape_json_string(message) << "\",\"detail\":" << detail_json << "}\n"
	          << std::flush;
}

void emit_json_param_ack(int64_t seq,
                         std::string_view key,
                         std::string_view requested_json,
                         std::string_view applied_json,
                         bool clamped,
                         bool chat_mode,
                         float temp,
                         float rep,
                         int top_k,
                         float top_p,
                         size_t max_tokens)
{
	FormatGuard fmt(std::cout);
	std::cout << std::fixed << std::setprecision(4) << "{\"type\":\"param_ack\",\"seq\":" << seq
	          << ",\"key\":\"" << escape_json_string(key) << "\",\"requested\":" << requested_json
	          << ",\"applied\":" << applied_json << ",\"clamped\":" << (clamped ? "true" : "false")
	          << ",\"mode\":\"" << (chat_mode ? "chat" : "raw")
	          << "\",\"temp\":" << std::setprecision(2) << temp << ",\"rep\":" << rep
	          << ",\"topk\":" << top_k << ",\"topp\":" << top_p << ",\"max\":" << max_tokens
	          << ",\"eos_id\":" << vocab::EOS << "}\n"
	          << std::flush;
}

void emit_json_cmd_ack(int64_t seq, std::string_view op, bool ok, std::string_view mode)
{
	std::cout << "{\"type\":\"cmd_ack\",\"seq\":" << seq << ",\"op\":\"" << escape_json_string(op)
	          << "\",\"ok\":" << (ok ? "true" : "false") << ",\"mode\":\""
	          << escape_json_string(mode) << "\"}\n"
	          << std::flush;
}

} // namespace

// *****************************************************************************
// Direct Chat Engine (Native GQA Transformer & Multimodal Perceptron)
// *****************************************************************************
void start_chat_engine(AI& ai,
                       Parser& parser,
                       Input& input,
                       const std::filesystem::path& weights_path,
                       const std::filesystem::path& vocab_path,
                       bool json_logs = false)
{
#ifdef _WIN32
	HANDLE h_console = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD console_mode = 0;
	if (GetConsoleMode(h_console, &console_mode))
	{
		SetConsoleMode(h_console, console_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	}
#endif

	const std::filesystem::path core_dir = locate_core_dir();
	const std::filesystem::path training_dir = core_dir / config::training_folder;
	const std::filesystem::path model_dir = core_dir / config::models_folder;
	const std::filesystem::path parent_models = core_dir.parent_path() / config::models_folder;
	const std::filesystem::path parent_training = core_dir.parent_path() / config::training_folder;

	std::filesystem::path target_weights = weights_path;
	std::filesystem::path target_vocab = vocab_path;

	const std::vector<std::filesystem::path> weights_candidates = {
	    training_dir / config::weights_file,
	    parent_training / config::weights_file,
	    model_dir / config::weights_file,
	    parent_models / config::weights_file};

	const std::vector<std::filesystem::path> vocab_candidates = {
	    training_dir / config::vocab_file,
	    parent_training / config::vocab_file,
	    model_dir / config::vocab_file,
	    parent_models / config::vocab_file};

	if (!std::filesystem::exists(target_weights))
	{
		for (const auto& candidate : weights_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				target_weights = candidate;
				break;
			}
		}
	}

	if (!std::filesystem::exists(target_vocab))
	{
		for (const auto& candidate : vocab_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				target_vocab = candidate;
				break;
			}
		}
	}

	bool is_perceptron = false;
	if (std::filesystem::exists(target_weights))
	{
		std::ifstream probe(target_weights, std::ios::binary);
		if (probe.is_open())
		{
			char magic_bytes[8] = {};
			probe.read(magic_bytes, 8);
			if (std::memcmp(magic_bytes, "AXIOM_V1", 8) == 0 ||
			    std::memcmp(magic_bytes, "AXIOM_V2", 8) == 0)
			{
				is_perceptron = true;
			}
		}
	}

	if (is_perceptron)
	{
		if (!std::filesystem::exists(target_vocab))
		{
			const std::vector<std::filesystem::path> perceptron_vocab_candidates = {
			    training_dir / config::vocab_file,
			    parent_training / config::vocab_file,
			    core_dir / config::vocab_file,
			    model_dir / config::vocab_file,
			    parent_models / config::vocab_file};
			for (const auto& cand : perceptron_vocab_candidates)
			{
				if (std::filesystem::exists(cand))
				{
					target_vocab = cand;
					break;
				}
			}
		}

		if (std::filesystem::exists(target_vocab))
		{
			if (json_logs)
			{
				emit_json_log(
				    "info",
				    "Restoring vocabulary from: " + target_vocab.filename().string() + "...");
			}
			else
			{
				std::cout << "\033[90m[..] Restoring vocabulary from: "
				          << target_vocab.filename().string() << "...\033[0m\n"
				          << std::flush;
			}
			if (!parser.load_vocabulary(target_vocab, input))
			{
				if (json_logs)
				{
					emit_json_log("error",
					              "Failed to load vocabulary from: " + target_vocab.string());
				}
				else
				{
					std::cerr << "\033[31m[!] Failed to load vocabulary from: " << target_vocab
					          << "\033[0m\n"
					          << std::flush;
				}
				return;
			}
		}

		const uint64_t expected_vocabulary_checksum = compute_vocabulary_checksum(input);
		if (json_logs)
		{
			emit_json_log("info",
			              "Loading trained Axiom weights from: " +
			                  target_weights.filename().string() + "...");
		}
		else
		{
			std::cout << "\033[90m[..] Loading trained Axiom weights from: "
			          << target_weights.filename().string() << "...\033[0m\n"
			          << std::flush;
		}
		if (!ai.load_weights(
		        target_weights.string(), expected_vocabulary_checksum, true /* inference_only */))
		{
			if (json_logs)
			{
				emit_json_log("error",
				              "Failed to load model weights from: " + target_weights.string());
			}
			else
			{
				std::cerr << "\033[31m[!] Failed to load model weights from: " << target_weights
				          << "\033[0m\n"
				          << std::flush;
			}
			return;
		}

		const size_t active_bound = compute_active_vocabulary(input, ai.vocab_size);
		if (active_bound > 0)
		{
			ai.active_vocab_size = active_bound;
		}

		const bool is_trained_transformer = (ai.enable_transformer && !ai.layer_weights.empty() &&
		                                     ai.layer_weights[0].d_query_weights != nullptr);
		const TransformerLayout active_layout = ai.resolve_transformer_layout();
		if (json_logs)
		{
			JsonStatusPayload status {};
			status.mode = "chat";
			status.layers = is_trained_transformer ? active_layout.transformer_layer_count : 1;
			status.dim = active_layout.model_dimension;
			status.ffn_dim = active_layout.feedforward_dimension;
			status.heads = active_layout.head_count;
			status.kv_heads =
			    is_trained_transformer ? active_layout.head_count : axiom::NUM_KV_HEADS;
			status.context_window = config::context_window_size;
			status.vocab_size = input.main_dictionary.size();
			status.active_vocab = (ai.active_vocab_size > 0 ? ai.active_vocab_size : ai.vocab_size);
			status.weights_file = target_weights.filename().string();
			status.weights_exists = true;
			status.vocab_exists = std::filesystem::exists(target_vocab);
			status.cached_prefix = ai.cached_prefix_tokens.size();
			status.cache_capacity = ai.trained_cache_capacity > 0 ? ai.trained_cache_capacity
			                                                      : config::context_window_size;
			emit_json_status(status);
			emit_json_log("ok",
			              "Loaded " + target_weights.filename().string() + " (" +
			                  std::to_string(status.layers) + "L, D=" + std::to_string(status.dim) +
			                  ", active vocab=" + std::to_string(status.active_vocab) + ")");
		}
		else
		{
			std::cout
			    << "\033[1;36m========================================================================\033[0m\n"
			    << (is_trained_transformer
			            ? "\033[1;37m       PROJECT AXIOM — Ada Lovelace sm_89 Trained Transformer Brain     \033[0m\n"
						: "\033[1;37m     PROJECT AXIOM — Ada Lovelace sm_89 Multimodal Perceptron Brain     \033[0m\n")
			    << "\033[1;36m========================================================================\033[0m\n";
			if (is_trained_transformer)
			{
				const size_t layer_params =
				    active_layout.transformer_layer_count *
				    (4U * active_layout.model_dimension * active_layout.model_dimension +
					 3U * active_layout.model_dimension * active_layout.feedforward_dimension +
					 2U * active_layout.model_dimension);
				const size_t embedding_params =
				    ai.vocab_size * active_layout.model_dimension + active_layout.model_dimension;
				std::cout << "  Model Architecture : \033[1;32mMulti-Layer Causal Transformer ("
				          << active_layout.transformer_layer_count
				          << " layers, D=" << active_layout.model_dimension
				          << ", FFN=" << active_layout.feedforward_dimension
				          << ", H=" << active_layout.head_count << ")\033[0m\n"
				          << "  Weights Checkpoint : \033[1;33m"
				          << target_weights.filename().string() << " (" << layer_params
				          << " transformer + " << embedding_params
				          << " tied embedding params)\033[0m\n";
			}
			else
			{
				std::cout
				    << "  Model Architecture : \033[1;32mSingle Dedicated Multimodal Perceptron\033[0m\n"
				    << "  Weights Checkpoint : \033[1;33m" << target_weights.filename().string()
				    << " (" << ai.host_weights.size() << " weights | " << ai.host_bias.size()
				    << " biases)\033[0m\n";
			}
			std::cout
			    << "  Context Window     : \033[1;33m" << config::context_window_size
			    << " tokens\033[0m ("
			    << (config::context_window_size * config::token_dim * sizeof(std::bfloat16_t))
			    << " bytes BF16)\n"
			    << "  Compute Hardware   : \033[1;32mCUTLASS v4.8.0 Tensor Cores (sm_89) + GPU Argmax\033[0m\n"
			    << "  Vocabulary Size    : \033[1;33m" << input.main_dictionary.size()
			    << " tokens mapped (active bound: "
			    << (ai.active_vocab_size > 0 ? ai.active_vocab_size : ai.vocab_size) << ")\033[0m\n"
			    << "\033[1;36m------------------------------------------------------------------------\033[0m\n"
			    << "\033[90mCommands: 'exit' | 'clear' | 'temp <f>' | 'rep <f>' | 'topk <n>' | 'topp <f>' | 'max <n>' | 'mode raw|chat' | 'stats'\033[0m\n"
			    << "\033[1;36m------------------------------------------------------------------------\033[0m\n";
		}
	}
	else
	{
		if (json_logs)
		{
			emit_json_log("error",
			              "No valid model checkpoint found at: " + target_weights.string() +
			                  ". Run Bulk Training first to create weights.axiom and vocab.axiom.");
		}
		else
		{
			std::cerr
			    << "\033[31m[!] No valid model checkpoint found at: " << target_weights
			    << "\033[0m\n"
			    << "[!] Tip: Run Option [4] Bulk Training to train the brain first,\n"
			    << "[!] or convert a GGUF model via 'python tools/convert_gguf_to_axiom.py'.\n"
			    << std::flush;
		}
		return;
	}

	struct ChatTurn
	{
		std::string user;
		std::string assistant;
	};

	const std::string system_prompt = std::string("<|im_start|>system\n") +
	                                  config::positive_prompt + "\n\n" + config::negative_prompt +
	                                  "<|im_end|>\n";
	const size_t trained_max_context = config::context_window_size;
	std::vector<ChatTurn> turns;

	float current_temp = config::default_temperature;
	float current_rep = config::default_repetition_penalty;
	int current_top_k = config::default_top_k;
	float current_top_p = config::default_top_p;
	size_t current_max_tokens = config::max_output_tokens;
	bool chat_mode = false;
	std::string user_input;

	if (json_logs)
	{
		emit_json_param_ack(0,
		                    "init",
		                    "\"raw\"",
		                    "\"raw\"",
		                    false,
		                    chat_mode,
		                    current_temp,
		                    current_rep,
		                    current_top_k,
		                    current_top_p,
		                    current_max_tokens);
	}

	auto format_chat_prompt = [&](const std::string& next_user_input) -> std::string
	{
		if (!chat_mode)
		{
			return next_user_input;
		}
		std::string prompt = system_prompt;
		for (const ChatTurn& turn : turns)
		{
			prompt += "<|im_start|>user\n" + turn.user +
			          "<|im_end|>\n<|im_start|><|assistance|>\n" + turn.assistant +
			          "<|im_end|><|end_of_turn|>\n";
		}
		prompt +=
		    "<|im_start|>user\n" + next_user_input + "<|im_end|>\n<|im_start|><|assistance|>\n";
		return prompt;
	};

	while (true)
	{
		if (!json_logs)
		{
			std::cout << "\n\033[1;36mYou ❯ \033[0m" << std::flush;
		}

		if (!std::getline(std::cin, user_input))
		{
			break;
		}

		strip_utf8_bom(user_input);

		while (!user_input.empty() &&
		       (user_input.back() == '\r' || user_input.back() == ' ' || user_input.back() == '\t'))
		{
			user_input.pop_back();
		}

		if (user_input.empty())
			continue;

		// Structured JSON control frames from Desktop UI / diagnostic bridge
		if (user_input.size() >= 2 && user_input.front() == '{' && user_input.back() == '}')
		{
			std::string frame_type;
			if (extract_json_string(user_input, "type", frame_type))
			{
				int64_t seq = 0;
				extract_json_int64(user_input, "seq", seq);

				if (frame_type == "set_param")
				{
					std::string key;
					if (extract_json_string(user_input, "key", key))
					{
						if (key == "mode")
						{
							std::string req_mode;
							if (extract_json_string(user_input, "value", req_mode))
							{
								const bool req_valid = (req_mode == "raw" || req_mode == "chat");
								if (req_valid)
								{
									const bool next_chat = (req_mode == "chat");
									if (next_chat != chat_mode)
									{
										chat_mode = next_chat;
										ai.clear_attention_cache();
									}
								}
								const std::string applied_mode = chat_mode ? "chat" : "raw";
								emit_json_param_ack(seq,
								                    key,
								                    "\"" + escape_json_string(req_mode) + "\"",
								                    "\"" + applied_mode + "\"",
								                    !req_valid,
								                    chat_mode,
								                    current_temp,
								                    current_rep,
								                    current_top_k,
								                    current_top_p,
								                    current_max_tokens);
							}
						}
						else
						{
							double req_num = 0.0;
							if (extract_json_double(user_input, "value", req_num))
							{
								double applied_num = req_num;
								bool clamped = false;
								if (key == "temp")
								{
									applied_num = std::clamp(req_num, 0.0, 5.0);
									clamped = (std::fabs(applied_num - req_num) > 1e-4);
									current_temp = static_cast<float>(applied_num);
								}
								else if (key == "rep")
								{
									applied_num = std::clamp(req_num, 1.0, 3.0);
									clamped = (std::fabs(applied_num - req_num) > 1e-4);
									current_rep = static_cast<float>(applied_num);
								}
								else if (key == "topk")
								{
									applied_num = std::clamp(std::round(req_num), 0.0, 50000.0);
									clamped = (std::fabs(applied_num - req_num) > 1e-4);
									current_top_k = static_cast<int>(applied_num);
								}
								else if (key == "topp")
								{
									applied_num = std::clamp(req_num, 0.01, 1.0);
									clamped = (std::fabs(applied_num - req_num) > 1e-4);
									current_top_p = static_cast<float>(applied_num);
								}
								else if (key == "max")
								{
									applied_num =
									    std::clamp(std::round(req_num),
										           1.0,
										           static_cast<double>(trained_max_context));
									clamped = (std::fabs(applied_num - req_num) > 1e-4);
									current_max_tokens = static_cast<size_t>(applied_num);
								}
								else
								{
									clamped = true;
								}
								std::ostringstream req_ss;
								std::ostringstream app_ss;
								req_ss << std::fixed << std::setprecision(4) << req_num;
								app_ss << std::fixed << std::setprecision(4) << applied_num;
								emit_json_param_ack(seq,
								                    key,
								                    req_ss.str(),
								                    app_ss.str(),
								                    clamped,
								                    chat_mode,
								                    current_temp,
								                    current_rep,
								                    current_top_k,
								                    current_top_p,
								                    current_max_tokens);
							}
						}
					}
					continue;
				}

				if (frame_type == "cmd")
				{
					std::string op;
					if (extract_json_string(user_input, "op", op))
					{
						if (op == "clear")
						{
							turns.clear();
							ai.clear_attention_cache();
							emit_json_cmd_ack(seq, op, true, "chat");
							std::cout << "{\"type\":\"chat_cleared\",\"cached_prefix\":0,"
							             "\"cache_capacity\":"
							          << (ai.trained_cache_capacity > 0 ? ai.trained_cache_capacity
							                                            : trained_max_context)
							          << "}\n"
							          << std::flush;
							continue;
						}
						if (op == "quit" || op == "exit")
						{
							emit_json_cmd_ack(seq, op, true, "chat");
							break;
						}
						emit_json_cmd_ack(seq, op, false, "chat");
					}
					continue;
				}
			}
		}

		if (user_input == "exit" || user_input == "quit" || user_input == ":q")
		{
			if (json_logs)
			{
				emit_json_log("info", "Exiting chat session.");
			}
			else
			{
				std::cout << "\033[90mExiting chat session.\033[0m\n";
			}
			break;
		}

		if (user_input == "clear" || user_input == "reset")
		{
			turns.clear();
			ai.clear_attention_cache();

			if (json_logs)
			{
				emit_json_log("info", "[Axiom] Context memory reset.");
				std::cout << "{\"type\":\"chat_cleared\",\"cached_prefix\":0,\"cache_capacity\":"
				          << (ai.trained_cache_capacity > 0 ? ai.trained_cache_capacity
				                                            : trained_max_context)
				          << "}\n"
				          << std::flush;
			}
			else
			{
				std::cout << "\033[33m[Axiom] Context memory reset.\033[0m\n";
			}
			continue;
		}

		if (user_input.rfind("temp ", 0) == 0)
		{
			bool valid = false;
			float parsed_value = 0.0f;
			try
			{
				const std::string temperature_text = user_input.substr(5);
				size_t parsed_length = 0;
				parsed_value = std::stof(temperature_text, &parsed_length);
				valid = (parsed_length == temperature_text.size() && std::isfinite(parsed_value) &&
				         parsed_value >= 0.0f && parsed_value <= 5.0f);
			}
			catch (...)
			{
				valid = false;
			}
			if (valid)
			{
				current_temp = parsed_value;
				if (json_logs)
				{
					std::ostringstream ss;
					ss << std::fixed << std::setprecision(4) << current_temp;
					emit_json_param_ack(0,
					                    "temp",
					                    ss.str(),
					                    ss.str(),
					                    false,
					                    chat_mode,
					                    current_temp,
					                    current_rep,
					                    current_top_k,
					                    current_top_p,
					                    current_max_tokens);
				}
				else
				{
					std::cout << "\033[33m[Axiom] Generation temperature set to: " << current_temp
					          << "\033[0m\n";
				}
			}
			else if (json_logs)
			{
				emit_json_log("error", "Invalid temperature value (expected 0.0 to 5.0).");
			}
			else
			{
				std::cout
				    << "\033[31m[!] Invalid temperature value (expected 0.0 to 5.0).\033[0m\n";
			}
			continue;
		}

		if (user_input.rfind("rep ", 0) == 0)
		{
			bool valid = false;
			float parsed_value = 1.0f;
			try
			{
				const std::string arg = user_input.substr(4);
				size_t parsed_length = 0;
				parsed_value = std::stof(arg, &parsed_length);
				valid = (parsed_length == arg.size() && std::isfinite(parsed_value) &&
				         parsed_value >= 1.0f && parsed_value <= 3.0f);
			}
			catch (...)
			{
				valid = false;
			}
			if (valid)
			{
				current_rep = parsed_value;
				if (json_logs)
				{
					std::ostringstream ss;
					ss << std::fixed << std::setprecision(4) << current_rep;
					emit_json_param_ack(0,
					                    "rep",
					                    ss.str(),
					                    ss.str(),
					                    false,
					                    chat_mode,
					                    current_temp,
					                    current_rep,
					                    current_top_k,
					                    current_top_p,
					                    current_max_tokens);
				}
				else
				{
					std::cout << "\033[33m[Axiom] Repetition penalty set to: " << current_rep
					          << "\033[0m\n";
				}
			}
			else if (json_logs)
			{
				emit_json_log("error", "Invalid repetition penalty (expected 1.0 to 3.0).");
			}
			else
			{
				std::cout
				    << "\033[31m[!] Invalid repetition penalty (expected 1.0 to 3.0).\033[0m\n";
			}
			continue;
		}

		if (user_input.rfind("topk ", 0) == 0)
		{
			bool valid = false;
			int parsed_value = 0;
			try
			{
				const std::string arg = user_input.substr(5);
				size_t parsed_length = 0;
				parsed_value = std::stoi(arg, &parsed_length);
				valid = (parsed_length == arg.size() && parsed_value >= 0 && parsed_value <= 50000);
			}
			catch (...)
			{
				valid = false;
			}
			if (valid)
			{
				current_top_k = parsed_value;
				if (json_logs)
				{
					const std::string s = std::to_string(current_top_k);
					emit_json_param_ack(0,
					                    "topk",
					                    s,
					                    s,
					                    false,
					                    chat_mode,
					                    current_temp,
					                    current_rep,
					                    current_top_k,
					                    current_top_p,
					                    current_max_tokens);
				}
				else
				{
					std::cout << "\033[33m[Axiom] Top-K set to: " << current_top_k << "\033[0m\n";
				}
			}
			else if (json_logs)
			{
				emit_json_log("error", "Invalid topk value (expected 0 to 50000).");
			}
			else
			{
				std::cout << "\033[31m[!] Invalid topk value (expected 0 to 50000).\033[0m\n";
			}
			continue;
		}

		if (user_input.rfind("topp ", 0) == 0)
		{
			bool valid = false;
			float parsed_value = 0.9f;
			try
			{
				const std::string arg = user_input.substr(5);
				size_t parsed_length = 0;
				parsed_value = std::stof(arg, &parsed_length);
				valid = (parsed_length == arg.size() && std::isfinite(parsed_value) &&
				         parsed_value > 0.0f && parsed_value <= 1.0f);
			}
			catch (...)
			{
				valid = false;
			}
			if (valid)
			{
				current_top_p = parsed_value;
				if (json_logs)
				{
					std::ostringstream ss;
					ss << std::fixed << std::setprecision(4) << current_top_p;
					emit_json_param_ack(0,
					                    "topp",
					                    ss.str(),
					                    ss.str(),
					                    false,
					                    chat_mode,
					                    current_temp,
					                    current_rep,
					                    current_top_k,
					                    current_top_p,
					                    current_max_tokens);
				}
				else
				{
					std::cout << "\033[33m[Axiom] Top-P set to: " << current_top_p << "\033[0m\n";
				}
			}
			else if (json_logs)
			{
				emit_json_log("error", "Invalid topp value (expected (0.0, 1.0]).");
			}
			else
			{
				std::cout << "\033[31m[!] Invalid topp value (expected (0.0, 1.0]).\033[0m\n";
			}
			continue;
		}

		if (user_input.rfind("max ", 0) == 0)
		{
			bool valid = false;
			unsigned long long parsed_value = 0;
			try
			{
				const std::string arg = user_input.substr(4);
				size_t parsed_length = 0;
				parsed_value = std::stoull(arg, &parsed_length);
				valid = (parsed_length == arg.size() && parsed_value >= 1ULL &&
				         parsed_value <= trained_max_context);
			}
			catch (...)
			{
				valid = false;
			}
			if (valid)
			{
				current_max_tokens = static_cast<size_t>(parsed_value);
				if (json_logs)
				{
					const std::string s = std::to_string(current_max_tokens);
					emit_json_param_ack(0,
					                    "max",
					                    s,
					                    s,
					                    false,
					                    chat_mode,
					                    current_temp,
					                    current_rep,
					                    current_top_k,
					                    current_top_p,
					                    current_max_tokens);
				}
				else
				{
					std::cout << "\033[33m[Axiom] Max output tokens set to: " << current_max_tokens
					          << "\033[0m\n";
				}
			}
			else if (json_logs)
			{
				emit_json_log("error",
				              "Invalid max tokens (expected 1 to " +
				                  std::to_string(trained_max_context) + ").");
			}
			else
			{
				std::cout << "\033[31m[!] Invalid max tokens (expected 1 to " << trained_max_context
				          << ").\033[0m\n";
			}
			continue;
		}

		if (user_input == "mode raw" || user_input == "mode chat")
		{
			chat_mode = (user_input == "mode chat");
			ai.clear_attention_cache();
			if (json_logs)
			{
				const std::string m = chat_mode ? "\"chat\"" : "\"raw\"";
				emit_json_param_ack(0,
				                    "mode",
				                    m,
				                    m,
				                    false,
				                    chat_mode,
				                    current_temp,
				                    current_rep,
				                    current_top_k,
				                    current_top_p,
				                    current_max_tokens);
			}
			else
			{
				std::cout << "\033[33m[Axiom] Prompt mode set to: " << (chat_mode ? "chat" : "raw")
				          << "\033[0m\n";
			}
			continue;
		}

		if (user_input == "stats")
		{
			size_t free_vram = 0;
			size_t total_vram = 0;
			get_gpu_telemetry(&free_vram, &total_vram);
			FormatGuard fmt(std::cout);
			std::cout << "\033[33m[Axiom Stats] mode=" << (chat_mode ? "chat" : "raw")
			          << " | turns=" << turns.size()
			          << " | cached_prefix=" << ai.cached_prefix_tokens.size() << "/"
			          << ai.trained_cache_capacity << " | max_ctx=" << trained_max_context
			          << " | temp=" << std::fixed << std::setprecision(2) << current_temp
			          << " | rep=" << current_rep << " | topk=" << current_top_k
			          << " | topp=" << current_top_p << " | max_new=" << current_max_tokens
			          << " | VRAM=" << (free_vram / (1024ULL * 1024ULL)) << "/"
			          << (total_vram / (1024ULL * 1024ULL)) << " MiB free\033[0m\n";
			continue;
		}

		// Token-bounded RoPE ceiling: drop oldest turns before overflowing trained_max_context (INF-03)
		std::string prompt = format_chat_prompt(user_input);
		if (chat_mode)
		{
			std::vector<uint32_t> prompt_tokens = parser.tokenize_for_inference(input, prompt);
			while (prompt_tokens.size() + current_max_tokens > trained_max_context &&
			       !turns.empty())
			{
				turns.erase(turns.begin());
				prompt = format_chat_prompt(user_input);
				prompt_tokens = parser.tokenize_for_inference(input, prompt);
			}
		}

		SamplingConfig sampling {};
		sampling.temperature = current_temp;
		sampling.top_k = current_top_k;
		sampling.top_p = current_top_p;
		sampling.repetition_penalty = current_rep;
		if (chat_mode)
		{
			sampling.stop_sequences = {"<|im_end|>", "<|end_of_turn|>", "<|im_start|>"};
		}

		if (!json_logs)
		{
			std::cout << "\n\033[1;32mAxiom ❯ \033[0m" << std::flush;
		}
		std::string assistant_reply;
		auto t_start = std::chrono::steady_clock::now();
		auto t_first = t_start;
		bool first_token = true;
		size_t token_count = 0;
		size_t turn_ffd_count = 0;
		const size_t active_cache_cap =
		    ai.trained_cache_capacity > 0 ? ai.trained_cache_capacity : trained_max_context;

		ai.generate(
		    prompt,
		    parser,
		    input,
		    current_max_tokens,
		    sampling,
		    [&](const std::string& tok)
		    {
			    const auto t_now = std::chrono::steady_clock::now();
			    if (first_token)
			    {
				    t_first = t_now;
				    first_token = false;
			    }
			    ++token_count;
			    const std::string piece = input.byte_pair_enabled ? tok : (tok + " ");
			    assistant_reply += piece;
			    const size_t piece_ffd = count_utf8_replacement(piece);
			    if (piece_ffd > 0)
			    {
				    turn_ffd_count += piece_ffd;
				    if (json_logs)
				    {
					    emit_json_diag_alert(
					        "utf8_replacement",
					        "warn",
					        "UTF-8 replacement character (U+FFFD) decoded in token stream",
					        "{\"count\":" + std::to_string(piece_ffd) +
					            ",\"turn_total\":" + std::to_string(turn_ffd_count) + "}");
				    }
			    }
			    if (json_logs)
			    {
				    const double cur_ttft =
				        std::chrono::duration<double, std::milli>(t_first - t_start).count();
				    const double cur_gen_sec =
				        std::chrono::duration<double>(t_now - t_first).count();
				    const double cur_tps =
				        (cur_gen_sec > 0.001 && token_count > 1)
					        ? (static_cast<double>(token_count - 1) / cur_gen_sec)
					        : 0.0;
				    const size_t live_cap = ai.trained_cache_capacity > 0
					                            ? ai.trained_cache_capacity
					                            : active_cache_cap;
				    const size_t live_prefix =
				        std::min(live_cap, ai.cached_prefix_tokens.size() + 1U);
				    FormatGuard fmt(std::cout);
				    std::cout << std::fixed << std::setprecision(1)
				              << "{\"type\":\"chat_token\",\"text\":\"" << escape_json_string(piece)
				              << "\",\"ttft_ms\":" << cur_ttft << ",\"tok_s\":" << cur_tps
				              << ",\"tokens\":" << token_count
				              << ",\"cached_prefix\":" << live_prefix
				              << ",\"cache_capacity\":" << live_cap << "}\n"
				              << std::flush;
			    }
			    else
			    {
				    std::cout << piece << std::flush;
			    }
		    });
		if (!json_logs)
		{
			std::cout << "\n";
		}
		if (chat_mode)
		{
			turns.push_back(ChatTurn {user_input, assistant_reply});
		}

		auto t_end = std::chrono::steady_clock::now();
		double ttft_ms = std::chrono::duration<double, std::milli>(t_first - t_start).count();
		double gen_sec = std::chrono::duration<double>(t_end - t_first).count();
		double tps = (gen_sec > 0.001 && token_count > 1) ? ((token_count - 1) / gen_sec) : 0.0;

		if (json_logs)
		{
			const size_t cache_cap =
			    ai.trained_cache_capacity > 0 ? ai.trained_cache_capacity : trained_max_context;
			const std::string& stop_reason = ai.last_stop_reason;
			const bool eos_hit = (stop_reason == "eos" || stop_reason == "im_end" ||
			                      stop_reason == "end_of_turn" || stop_reason == "stop_sequence");
			size_t free_vram = 0;
			size_t total_vram = 0;
			get_gpu_telemetry(&free_vram, &total_vram);
			FormatGuard fmt(std::cout);
			std::cout << std::fixed << std::setprecision(1)
			          << "{\"type\":\"chat_done\",\"tokens\":" << token_count
			          << ",\"ttft_ms\":" << ttft_ms << ",\"tok_s\":" << tps
			          << ",\"cached_prefix\":" << ai.cached_prefix_tokens.size()
			          << ",\"cache_capacity\":" << cache_cap << ",\"reason\":\""
			          << escape_json_string(stop_reason)
			          << "\",\"eos_hit\":" << (eos_hit ? "true" : "false")
			          << ",\"ffd_count\":" << turn_ffd_count
			          << ",\"vram_free_mb\":" << (free_vram / (1024ULL * 1024ULL))
			          << ",\"vram_total_mb\":" << (total_vram / (1024ULL * 1024ULL)) << "}\n"
			          << std::flush;
			if (token_count >= current_max_tokens && !eos_hit)
			{
				emit_json_diag_alert("eos_missing_at_cap",
				                     "warn",
				                     "Generation hit max_tokens without emitting EOS/stop token",
				                     "{\"tokens\":" + std::to_string(token_count) +
				                         ",\"max_tokens\":" + std::to_string(current_max_tokens) +
				                         "}");
			}
			if (token_count > 0 && ai.cached_prefix_tokens.empty() && ai.enable_transformer)
			{
				emit_json_diag_alert("kv_cache_zero_after_gen",
				                     "error",
				                     "KV cache prefix count remained 0 after non-empty generation",
				                     "{\"tokens\":" + std::to_string(token_count) + "}");
			}
		}
		else
		{
			FormatGuard fmt(std::cout);
			std::cout << "\033[90m── [TTFT: " << std::fixed << std::setprecision(1) << ttft_ms
			          << " ms"
			          << " | Speed: " << std::fixed << std::setprecision(1) << tps << " t/s"
			          << " | Generated: " << token_count << " tokens"
			          << " | Temp: " << std::fixed << std::setprecision(2) << current_temp
			          << "] ──\033[0m\n";
		}
	}
}

void start_inference_engine(AI& ai,
                            Parser& parser,
                            Input& input,
                            const std::filesystem::path& weights_path,
                            const std::filesystem::path& vocab_path)
{
	std::cout << "\n========================================================\n"
	          << "             AXIOM INFERENCE ENGINE ('Use it')          \n"
	          << "========================================================\n";

	std::filesystem::path target_weights = weights_path;
	std::filesystem::path target_vocab = vocab_path;

	if (!std::filesystem::exists(target_weights))
	{
		const std::filesystem::path core_dir = locate_core_dir();
		const std::filesystem::path training_dir = core_dir / config::training_folder;
		const std::filesystem::path model_dir = core_dir / config::models_folder;
		const std::filesystem::path parent_models = core_dir.parent_path() / config::models_folder;
		const std::filesystem::path parent_training =
		    core_dir.parent_path() / config::training_folder;
		const std::vector<std::filesystem::path> weights_candidates = {
		    training_dir / config::weights_file,
		    parent_training / config::weights_file,
		    model_dir / config::weights_file,
		    parent_models / config::weights_file};
		const std::vector<std::filesystem::path> vocab_candidates = {
		    training_dir / config::vocab_file,
		    parent_training / config::vocab_file,
		    model_dir / config::vocab_file,
		    parent_models / config::vocab_file};
		for (const auto& candidate : weights_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				target_weights = candidate;
				break;
			}
		}
		for (const auto& candidate : vocab_candidates)
		{
			if (std::filesystem::exists(candidate))
			{
				target_vocab = candidate;
				break;
			}
		}
	}

	{
		if (std::filesystem::exists(target_vocab))
		{
			std::cout << "[..] Loading vocabulary from: " << target_vocab.filename().string()
			          << "\n";
			if (parser.load_vocabulary(target_vocab, input))
			{
				std::cout << "[OK] Vocabulary successfully restored ("
				          << input.main_dictionary.size() << " tokens).\n\n";
			}
			else
			{
				std::cerr << "\033[1;31m[!] Failed to load vocabulary from: "
				          << target_vocab.string() << "\033[0m\n\n";
				return;
			}
		}
		else if (target_vocab.filename().string() != config::vocab_file)
		{
			std::cerr << "[!] Specified vocabulary file not found: " << target_vocab.string()
			          << "\n";
		}

		const uint64_t expected_vocabulary_checksum = compute_vocabulary_checksum(input);
		if (std::filesystem::exists(target_weights))
		{
			std::cout << "\033[1;36m[..] Loading model weights from: "
			          << target_weights.filename().string() << "\033[0m\n";
			if (ai.load_weights(target_weights.string(),
			                    expected_vocabulary_checksum,
			                    true /* inference_only */))
			{
				std::cout
				    << "\033[1;32m[OK] Model weights successfully loaded into VRAM.\033[0m\n\n";
			}
			else
			{
				std::cerr
				    << "\033[1;31m[!] Refusing inference: failed to load compatible weights from "
				    << target_weights.string() << ".\033[0m\n\n";
				return;
			}
		}
		else if (target_weights.filename().string() != config::weights_file)
		{
			std::cerr << "[!] Specified weights file not found: " << target_weights.string() << "\n"
			          << "[!] Running with baseline initialized weights.\n\n";
		}
		else
		{
			std::cout << "[!] Notice: '" << target_weights.filename().string() << "' not found.\n"
			          << "[!] Running with baseline initialized weights.\n"
			          << "[!] Tip: Run 'app.exe --bulk' to train and save trained weights.\n\n";
		}

		parser.build_embedding_table(input);
		const size_t active_bound = compute_active_vocabulary(input, ai.vocab_size);
		if (active_bound > 0)
		{
			ai.active_vocab_size = active_bound;
		}
	}

	{
		const bool is_trained_transformer = (ai.enable_transformer && !ai.layer_weights.empty() &&
		                                     ai.layer_weights[0].d_query_weights != nullptr);
		const TransformerLayout active_layout = ai.resolve_transformer_layout();
		if (is_trained_transformer)
		{
			std::cout << "Model Architecture: Multi-Layer Causal Transformer ("
			          << active_layout.transformer_layer_count
			          << " layers, D=" << active_layout.model_dimension
			          << ", FFN=" << active_layout.feedforward_dimension
			          << ", H=" << active_layout.head_count << ")\n";
		}
		else
		{
			std::cout << "Model Architecture: Single Dedicated Multimodal Perceptron\n";
		}
		std::cout << "Context Window    : " << config::context_window_size << " tokens ("
		          << (config::context_window_size * config::token_dim * sizeof(std::bfloat16_t))
		          << " bytes BF16)\n"
		          << "Tensor Cores      : CUTLASS v4.8.0 Tensor Cores (Ada Lovelace sm_89)\n"
		          << "Vocabulary Size   : " << input.embedding_table.size() << " tokens mapped\n"
		          << "--------------------------------------------------------\n"
		          << "Enter text or prompt to predict next token (type 'exit' to quit):\n";
	}

	std::string line;

	while (true)
	{
		std::cout << "\nPrompt > ";
		if (!std::getline(std::cin, line))
		{
			break;
		}

		strip_utf8_bom(line);

		while (_isatty(_fileno(stdin)) && _kbhit())
		{
			std::string next_line;
			if (std::getline(std::cin, next_line))
			{
				strip_utf8_bom(next_line);
				line += " " + next_line;
			}
			else
			{
				break;
			}
		}

		if (line.empty())
		{
			continue;
		}

		if (line == "exit" || line == "quit" || line == ":q")
		{
			std::cout << "Exiting inference engine.\n";
			break;
		}

		// Read-only tokenization: unseen words become <UNK>, never a new untrained ID
		std::vector<uint32_t> tokens = parser.tokenize_for_inference(input, line);

		std::cout << "[Tokens] (" << tokens.size() << " tokens): ";
		for (size_t i = 0; i < tokens.size(); ++i)
		{
			std::cout << tokens[i] << (i + 1 < tokens.size() ? ", " : "\n");
		}

		// Right-aligned token ID window (PAD = 0 on the left), same layout as training
		std::vector<uint32_t> context_ids =
		    parser.build_context_ids(tokens, config::context_window_size);

		AxiomTelemetry telemetry;
		telemetry.begin_inference();

		// Run forward prediction on Tensor Cores
		std::vector<float> prediction;
		if (!ai.predict_tokens(context_ids, prediction))
		{
			std::cerr << "[!] Forward prediction failed.\n";
			continue;
		}
		telemetry.record_first_token();

		// Milestone 3: GPU Argmax decoding (bypasses CPU distance bottleneck)
		uint32_t predicted_token_id = ai.last_predicted_token_id;
		if (predicted_token_id == 0 && !input.embedding_table.empty())
		{
			predicted_token_id = parser.decode_token(input, prediction);
		}
		std::string predicted_token_string = parser.token_to_string(input, predicted_token_id);
		telemetry.end_inference(ai.host_weights.size());

		{
			FormatGuard fmt(std::cout);
			std::cout << std::fixed << std::setprecision(4) << "[Tensor Output] [";
			for (size_t idx = 0; idx < std::min<size_t>(prediction.size(), 4); ++idx)
			{
				if (idx > 0)
					std::cout << ", ";
				std::cout << prediction[idx];
			}
			std::cout << "]\n"
			          << "[Next Token ID] #" << predicted_token_id << "\n"
			          << "[Prediction]    \"" << predicted_token_string << "\"\n";
		}

		std::cout << "[Autoregressive Stream]: ";
		ai.generate(line,
		            parser,
		            input,
		            config::max_output_tokens,
		            SamplingConfig {config::embedding_temperature_default,
		                            config::default_top_k,
		                            config::default_top_p},
		            [&](const std::string& token_string)
		            {
			            if (input.byte_pair_enabled)
			            {
				            std::cout << token_string << std::flush;
			            }
			            else
			            {
				            std::cout << token_string << " " << std::flush;
			            }
		            });
		std::cout << "\n";
	}
}

// *****************************************************************************
// Hardware Benchmark
// *****************************************************************************
void benchmark_hardware_throughput(AI& ai, Parser& parser, Input& input, bool json_logs = false)
{
	AxiomTelemetry telemetry;
	const HardwareSpecs& specs = telemetry.get_specs();

	if (json_logs)
	{
		JsonStatusPayload status {};
		status.mode = "benchmark";
		emit_json_status(status);
		emit_json_log("info",
		              "Starting 3-stage hardware saturation benchmark on " + specs.gpu_name);
	}
	else
	{
		std::cout << "\n========================================================\n"
		          << "       AXIOM HARDWARE BENCHMARK & KERNEL SATURATION      \n"
		          << "========================================================\n";
		FormatGuard fmt(std::cout);
		std::cout << "Hardware Device : " << specs.gpu_name << "\n"
		          << "Architecture    : sm_" << specs.sm_major << specs.sm_minor
		          << " (Ada Lovelace)\n"
		          << "Memory Bus      : " << specs.bus_width_bits
		          << "-bit | Peak Bandwidth: " << std::fixed << std::setprecision(1)
		          << specs.peak_bandwidth_gb_s << " GB/s\n"
		          << "Compute Engine  : " << specs.peak_dense_tflops << " Peak Dense BF16 TFLOPs\n"
		          << "VRAM Footprint  : " << (specs.free_vram_bytes / (1024 * 1024))
		          << " MB Free / " << (specs.total_vram_bytes / (1024 * 1024)) << " MB Total\n";
		std::cout << "--------------------------------------------------------\n"
		          << "[STAGE 1/3] Micro-Dispatch Latency & Decode Throughput Profile\n"
		          << "[..] Warming up Tensor Cores (10 forward passes)...\n";
	}

	constexpr int bench_passes = 100;
	InferenceMetrics stage1_metrics {};
	bool stage1_ok = false;
	if (!ai.host_weights.empty() && ai.gpu_weights.d_weights != nullptr)
	{
		std::vector<std::bfloat16_t> dummy_ctx(config::context_window_size * config::token_dim,
		                                       static_cast<std::bfloat16_t>(0.05f));
		std::vector<float> pred;
		for (int i = 0; i < 10; ++i)
		{
			ai.predict(dummy_ctx, pred);
		}

		if (!json_logs)
		{
			std::cout << "[..] Executing " << bench_passes
			          << " Hardware-Timed Tensor Core Inferences...\n";
		}

		telemetry.begin_inference();
		for (int i = 0; i < bench_passes; ++i)
		{
			ai.predict(dummy_ctx, pred);
			if (i == 0)
			{
				telemetry.record_first_token();
			}
			else
			{
				telemetry.record_token();
			}
		}
		telemetry.end_inference(ai.host_weights.size(),
		                        "INFERENCE DISPATCH LATENCY",
		                        nullptr,
		                        &stage1_metrics,
		                        !json_logs);
		stage1_ok = true;
	}
	else
	{
		const bool created_bench_layers = ai.layer_weights.empty();
		const bool created_bench_embeddings = (ai.gpu_embeddings.d_table == nullptr);
		const TransformerLayout bench_layout = ai.resolve_transformer_layout();
		const size_t bench_dim = bench_layout.model_dimension;
		const size_t bench_heads = bench_layout.head_count;
		const size_t bench_ffn = bench_layout.feedforward_dimension;
		const size_t benchmark_layer_count =
		    created_bench_layers ? config::training_layer_count : ai.layer_weights.size();

		bool bench_ready = (!created_bench_layers ||
		                    ai.build_transformer_block(bench_dim,
		                                               bench_heads,
		                                               bench_ffn,
		                                               benchmark_layer_count,
		                                               config::transformer_random_seed,
		                                               false /* allocate_optimizer_states */)) &&
		                   ai.ensure_training_embeddings(false /* populate_host */,
		                                                 false /* allocate_optimizer_states */) &&
		                   ai.ensure_trained_cache(static_cast<size_t>(bench_passes + 16));
		if (!bench_ready)
		{
			if (json_logs)
			{
				emit_json_log("error",
				              "Failed to allocate benchmark transformer stack & KV cache in VRAM.");
			}
			else
			{
				std::cerr
				    << "[!] Failed to allocate benchmark transformer stack & KV cache in VRAM.\n";
			}
		}
		else
		{
			const size_t active_vocab =
			    (ai.active_vocab_size > 0 && ai.active_vocab_size <= ai.vocab_size)
			        ? ai.active_vocab_size
			        : ai.vocab_size;
			std::vector<float> bench_logits;
			for (int i = 0; i < 10; ++i)
			{
				ai.step_trained_transformer(vocab::TEXT_START_ID + static_cast<uint32_t>(i),
				                            static_cast<size_t>(i),
				                            &bench_logits);
			}

			if (!json_logs)
			{
				std::cout << "[..] Executing " << bench_passes
				          << " Hardware-Timed KV-Cached Decode Steps (" << ai.layer_weights.size()
				          << "-Layer Transformer + Readout + Tied LM Head, D=" << bench_dim
				          << ", FFN=" << bench_ffn << ", V=" << active_vocab << ")...\n";
			}

			telemetry.begin_inference(ai.compute_stream_);
			for (int i = 0; i < bench_passes; ++i)
			{
				const uint32_t tok = vocab::TEXT_START_ID + static_cast<uint32_t>(i % 64);
				ai.step_trained_transformer(tok, static_cast<size_t>(i), &bench_logits);
				if (i == 0)
				{
					telemetry.record_first_token();
				}
				else
				{
					telemetry.record_token();
				}
			}
			const size_t active_params =
			    ai.layer_weights.size() *
			        (4U * bench_dim * bench_dim + 3U * bench_dim * bench_ffn + 2U * bench_dim) +
			    (active_vocab * bench_dim) + bench_dim;
			telemetry.end_inference(active_params,
			                        "INFERENCE DISPATCH LATENCY",
			                        ai.compute_stream_,
			                        &stage1_metrics,
			                        !json_logs);
			stage1_ok = true;
			ai.release_trained_cache();
		}

		if (created_bench_layers)
		{
			ai.free_training_layers();
			ai.enable_transformer = false;
		}
		if (created_bench_embeddings)
		{
			ai.release_training_embeddings();
		}
	}

	if (json_logs && stage1_ok)
	{
		size_t vram_free = 0;
		size_t vram_total = 0;
		get_gpu_telemetry(&vram_free, &vram_total);
		FormatGuard fmt(std::cout);
		std::cout << std::fixed << std::setprecision(2)
		          << "{\"type\":\"bench\",\"stage\":1,\"passes\":" << bench_passes
		          << ",\"ttft_ms\":" << stage1_metrics.ttft_ms
		          << ",\"tok_s\":" << std::setprecision(1) << stage1_metrics.tokens_per_second
		          << ",\"latency_ms\":" << std::setprecision(2)
		          << stage1_metrics.milliseconds_per_token << ",\"tflops\":" << std::setprecision(2)
		          << stage1_metrics.achieved_tflops << ",\"bw_gbs\":" << std::setprecision(1)
		          << stage1_metrics.bandwidth_gb_s << ",\"bw_pct\":" << std::setprecision(1)
		          << stage1_metrics.bandwidth_pct << ",\"mfu\":" << std::setprecision(1)
		          << stage1_metrics.mfu_pct
		          << ",\"vram_free_mb\":" << (vram_free / (1024ULL * 1024ULL))
		          << ",\"vram_total_mb\":" << (vram_total / (1024ULL * 1024ULL)) << "}\n"
		          << std::flush;
	}

	// Stage 2: High-Capacity VRAM Allocation & Memory Bus Saturation Stress
	if (!json_logs)
	{
		std::cout << "--------------------------------------------------------\n"
		          << "[STAGE 2/3] High-Capacity VRAM Allocation & Memory Bus Saturation\n"
		          << "[..] Querying dynamic GPU memory constraints & safety margin...\n";
	}

	constexpr size_t SAFETY_HEADROOM_BYTES = 2048ULL * 1024 * 1024; // 2.0 GB Headroom for OS & DWM
	size_t vram_alloc_bytes = 0;
	size_t vram_remaining_bytes = SAFETY_HEADROOM_BYTES;
	double vram_bw_gb_s = 0.0;
	float vram_elapsed_ms = 0.0f;

	if (benchmark_vram_saturation(SAFETY_HEADROOM_BYTES,
	                              &vram_alloc_bytes,
	                              &vram_bw_gb_s,
	                              &vram_elapsed_ms,
	                              &vram_remaining_bytes))
	{
		double alloc_gb = static_cast<double>(vram_alloc_bytes) / (1024.0 * 1024.0 * 1024.0);
		double remain_gb = static_cast<double>(vram_remaining_bytes) / (1024.0 * 1024.0 * 1024.0);
		double bw_pct = (specs.peak_bandwidth_gb_s > 0.0)
		                    ? (vram_bw_gb_s / specs.peak_bandwidth_gb_s) * 100.0
		                    : 0.0;
		if (json_logs)
		{
			size_t vram_free = 0;
			size_t vram_total = 0;
			get_gpu_telemetry(&vram_free, &vram_total);
			FormatGuard fmt(std::cout);
			std::cout << std::fixed << std::setprecision(2)
			          << "{\"type\":\"bench\",\"stage\":2,\"alloc_gb\":" << alloc_gb
			          << ",\"headroom_gb\":" << remain_gb << ",\"bw_gbs\":" << std::setprecision(1)
			          << vram_bw_gb_s << ",\"bw_pct\":" << std::setprecision(1) << bw_pct
			          << ",\"elapsed_ms\":" << std::setprecision(2) << vram_elapsed_ms
			          << ",\"vram_free_mb\":" << (vram_free / (1024ULL * 1024ULL))
			          << ",\"vram_total_mb\":" << (vram_total / (1024ULL * 1024ULL)) << "}\n"
			          << std::flush;
		}
		else
		{
			FormatGuard fmt(std::cout);
			std::cout
			    << "[OK] Dynamically allocated " << std::fixed << std::setprecision(2) << alloc_gb
			    << " GB synthetic tensors in VRAM (leaving " << remain_gb
			    << " GB free VRAM headroom)\n"
			    << "[OK] Vectorized GDDR6 memory streaming bandwidth: " << std::setprecision(1)
			    << vram_bw_gb_s << " GB/s (" << std::setprecision(1) << bw_pct
			    << "% of physical bus)\n"
			    << "[OK] 100% GPU memory copy integrity verified; VRAM cleanly deallocated.\n";
		}
	}
	else
	{
		if (json_logs)
		{
			emit_json_log("warn", "VRAM saturation test failed or insufficient free VRAM.");
		}
		else
		{
			std::cout
			    << "[!] VRAM saturation test failed or insufficient free VRAM for allocation.\n";
		}
	}

	// Stage 3: Tensor Core Saturation Sweep
	if (!json_logs)
	{
		std::cout
		    << "--------------------------------------------------------\n"
		    << "[STAGE 3/3] Tensor Core Saturation Sweep (" << specs.gpu_name << ")\n"
		    << "            Configuration: M=2048, N=4096, K=4096 (68.7 GFLOPs/sweep)\n"
		    << "[..] Locking GPU into P0 Boost Clock and executing 1,000 sustained sweeps...\n"
		    << std::flush;
	}

	constexpr int sat_M = 2048;
	constexpr int sat_N = 4096;
	constexpr int sat_K = 4096;
	constexpr int sat_iters = 1000;

	double sat_tflops = 0.0;
	double sat_bw = 0.0;
	float sat_avg_ms = 0.0f;
	double sat_stability_pct = 0.0;

	if (benchmark_cutlass_saturation(
	        sat_M, sat_N, sat_K, sat_iters, &sat_tflops, &sat_bw, &sat_avg_ms, &sat_stability_pct))
	{
		double best_bw = (vram_bw_gb_s > sat_bw) ? vram_bw_gb_s : sat_bw;
		float best_bw_pct = (specs.peak_bandwidth_gb_s > 0.0)
		                        ? static_cast<float>((best_bw / specs.peak_bandwidth_gb_s) * 100.0)
		                        : 0.0f;
		float sat_mfu_pct = (specs.peak_dense_tflops > 0.0)
		                        ? static_cast<float>((sat_tflops / specs.peak_dense_tflops) * 100.0)
		                        : 0.0f;
		if (json_logs)
		{
			size_t vram_free = 0;
			size_t vram_total = 0;
			get_gpu_telemetry(&vram_free, &vram_total);
			FormatGuard fmt(std::cout);
			std::cout << std::fixed << std::setprecision(1)
			          << "{\"type\":\"bench\",\"stage\":3,\"tflops\":" << sat_tflops
			          << ",\"mfu\":" << sat_mfu_pct << ",\"bw_gbs\":" << best_bw
			          << ",\"bw_pct\":" << best_bw_pct << ",\"sweep_ms\":" << std::setprecision(2)
			          << sat_avg_ms << ",\"stability_pct\":" << std::setprecision(1)
			          << sat_stability_pct << ",\"m\":" << sat_M << ",\"n\":" << sat_N
			          << ",\"k\":" << sat_K << ",\"iters\":" << sat_iters
			          << ",\"vram_free_mb\":" << (vram_free / (1024ULL * 1024ULL))
			          << ",\"vram_total_mb\":" << (vram_total / (1024ULL * 1024ULL)) << "}\n"
			          << std::flush;
			emit_json_log("ok", "Hardware saturation benchmark completed.");
		}
		else
		{
			std::string arch_tag =
			    "sm_" + std::to_string(specs.sm_major) + std::to_string(specs.sm_minor);

			AxiomTelemetry::print_saturation_hud(sat_avg_ms,
			                                     sat_tflops,
			                                     best_bw,
			                                     best_bw_pct,
			                                     sat_mfu_pct,
			                                     vram_alloc_bytes,
			                                     vram_remaining_bytes,
			                                     arch_tag,
			                                     sat_stability_pct);
		}
	}
	else
	{
		if (json_logs)
		{
			emit_json_log("error", "CUTLASS saturation benchmark failed.");
		}
		else
		{
			std::cerr << "[!] CUTLASS saturation benchmark failed.\n";
		}
	}
}

// *****************************************************************************
// Training loop
// *****************************************************************************
bool execute_training_loop(AI& ai,
                           Optimizer& optimizer,
                           Portion& portion,
                           Elements& elements,
                           Parser& parser,
                           const Input& input,
                           const std::filesystem::path& weights_path,
                           const std::filesystem::path& vocab_path,
                           size_t max_steps = 0,
                           double target_stop_loss = config::default_target_stop_loss,
                           size_t epochs = config::default_training_epochs,
                           bool json_logs = false)
{
	size_t total_dataset_tokens = 0;
	std::error_code ec;
	const uintmax_t file_bytes = std::filesystem::file_size(optimizer.data_path, ec);
	if (optimizer.is_token_mode() && !ec && file_bytes > 0)
	{
		total_dataset_tokens = static_cast<size_t>(file_bytes / sizeof(uint32_t));
	}
	else if (!portion.ram_buffer_token_ids.empty())
	{
		total_dataset_tokens = portion.ram_buffer_token_ids.size();
	}
	else if (!ec && file_bytes > 0)
	{
		total_dataset_tokens =
		    static_cast<size_t>(file_bytes / (portion.token_dim * sizeof(std::bfloat16_t)));
	}
	const size_t available_span = (total_dataset_tokens > portion.context_window_size)
	                                  ? (total_dataset_tokens - portion.context_window_size)
	                                  : 0;
	const size_t window_stride =
	    ((optimizer.is_token_mode() || !portion.ram_buffer_token_ids.empty()) &&
		 portion.context_window_size > 0)
	        ? std::min<size_t>(portion.context_window_size, 2048)
	        : 1;
	const size_t steps_per_epoch =
	    (available_span > 0) ? (1 + (available_span - 1 + window_stride - 1) / window_stride) : 0;

	const bool single_pool_in_ram =
	    optimizer.is_token_mode() && !optimizer.is_prefetch_running() &&
	    (total_dataset_tokens <= portion.ram_buffer_size) &&
	    (portion.ram_buffer_token_ids.size() >= portion.context_window_size + 1);

	const size_t target_steps =
	    (max_steps > 0) ? max_steps : (steps_per_epoch * std::max<size_t>(1, epochs));

	if (target_steps == 0)
	{
		std::cerr << "[!] No training data available in " << optimizer.data_path.filename().string()
		          << "\n";
		return false;
	}

	const size_t total_epochs_planned =
	    (steps_per_epoch > 0) ? ((target_steps + steps_per_epoch - 1) / steps_per_epoch) : 1;

	std::cout << "Beginning training session (" << target_steps << " steps across "
	          << total_epochs_planned << " epoch(s) to 100% completion)...\n";
	std::cout << "Controls:\n"
	          << "  [S] Save current model weights to " << weights_path.filename().string() << "\n"
	          << "  [R] Reset AI brain to chaotic state\n"
	          << "  [Q] Save and quit training loop\n\n"
	          << std::flush;

	float peak_learning_rate =
	    (optimizer.learning_rate > 0.0f) ? optimizer.learning_rate : config::learning_rate;
	float minimum_learning_rate = peak_learning_rate * 0.10f;
	float initial_learning_rate = peak_learning_rate * 0.10f;
	const size_t warmup_steps =
	    (target_steps >= 100) ? (target_steps * 2 / 100) : (target_steps / 4);

	// Steps trained since the start (or the last reset) and the first loss reported
	size_t step = 0;
	std::optional<double> first_loss;
	double rolling_loss = 0.0;
	bool has_rolling_loss = false;
	size_t rolling_windows = 0;
	double last_validation_loss = 0.0;
	double best_validation_loss = std::numeric_limits<double>::infinity();
	bool has_last_validation = false;
	TrainingTelemetry last_telemetry {};
	size_t last_epoch_logged = 0;
	size_t divergence_retries = 0;
	constexpr size_t max_divergence_retries = 3;
	double validation_seconds = 0.0;
	auto session_start_time = std::chrono::steady_clock::now();
	bool checkpoint_saved = false;
	bool training_aborted = false;
	std::string stdin_line_buf;

	auto save_checkpoint = [&](bool mark_saved) -> bool
	{
		if (!ai.flush_accumulated_gradients(optimizer.learning_rate))
		{
			std::cerr << "[!] Failed to flush accumulated gradients before saving.\n";
			return false;
		}
		const uint64_t active_vocabulary_checksum = compute_vocabulary_checksum(input);
		const bool weights_ok = ai.save_weights(weights_path.string(), active_vocabulary_checksum);
		if (!weights_ok)
		{
			std::cerr << "[!] Failed to save weights to " << weights_path.string() << "\n";
			return false;
		}
		const bool vocab_ok = parser.save_vocabulary(vocab_path, input);
		if (!vocab_ok)
		{
			std::cerr << "[!] Failed to save vocabulary to " << vocab_path.string() << "\n";
			return false;
		}
		if (mark_saved)
		{
			checkpoint_saved = true;
		}
		return true;
	};

	auto rewind_and_reset_brain = [&]() -> bool
	{
		ai.reset_weights(elements, true);
		if (!ai.upload_weights())
		{
			return false;
		}
		if (single_pool_in_ram)
		{
			portion.offset = 0;
			portion.window_order.clear();
		}
		else
		{
			optimizer.reset_stream(portion, optimizer.is_prefetch_running());
		}
		step = 0;
		first_loss.reset();
		has_rolling_loss = false;
		rolling_loss = 0.0;
		rolling_windows = 0;
		last_validation_loss = 0.0;
		best_validation_loss = std::numeric_limits<double>::infinity();
		has_last_validation = false;
		last_telemetry = {};
		last_epoch_logged = 0;
		validation_seconds = 0.0;
		session_start_time = std::chrono::steady_clock::now();
		return true;
	};

	while (true)
	{
		// Check for interactive user commands without blocking
		char ch = 0;
		int64_t cmd_seq = 0;
		bool is_json_cmd = false;
		if (_kbhit())
		{
			ch = _getch();
		}
		else if (!_isatty(_fileno(stdin)))
		{
			auto drain_available = [&]()
			{
				while (std::cin.rdbuf()->in_avail() > 0)
				{
					char c = 0;
					if (!std::cin.get(c))
					{
						break;
					}
					stdin_line_buf.push_back(c);
				}
#ifdef _WIN32
				HANDLE hStdin = GetStdHandle(STD_INPUT_HANDLE);
				DWORD bytesAvail = 0;
				while (PeekNamedPipe(hStdin, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
				{
					char c = 0;
					if (!std::cin.get(c))
					{
						break;
					}
					stdin_line_buf.push_back(c);
				}
#endif
			};
			drain_available();
			size_t nl_pos = stdin_line_buf.find('\n');
			while (nl_pos != std::string::npos && ch == 0)
			{
				std::string line = stdin_line_buf.substr(0, nl_pos);
				stdin_line_buf.erase(0, nl_pos + 1);
				strip_utf8_bom(line);
				while (!line.empty() &&
				       (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
				{
					line.pop_back();
				}
				size_t first_non_ws = line.find_first_not_of(" \t");
				if (first_non_ws != std::string::npos)
				{
					line.erase(0, first_non_ws);
					if (line.size() >= 2 && line.front() == '{' && line.back() == '}')
					{
						std::string frame_type;
						std::string op;
						if (extract_json_string(line, "type", frame_type) && frame_type == "cmd" &&
						    extract_json_string(line, "op", op))
						{
							extract_json_int64(line, "seq", cmd_seq);
							is_json_cmd = true;
							if (op == "save")
							{
								ch = 'S';
							}
							else if (op == "reset")
							{
								ch = 'R';
							}
							else if (op == "quit")
							{
								ch = 'Q';
							}
							else if (json_logs)
							{
								emit_json_cmd_ack(cmd_seq, op, false, "bulk");
							}
						}
					}
					else if (line.size() == 1)
					{
						const char c = line[0];
						if (c == 'q' || c == 'Q' || c == 's' || c == 'S' || c == 'r' || c == 'R')
						{
							ch = c;
						}
					}
				}
				nl_pos = stdin_line_buf.find('\n');
			}
		}

		if (ch != 0)
		{
			if (ch == 'r' || ch == 'R')
			{
				if (json_logs)
				{
					emit_json_log("warn",
					              "Manual Reset Triggered! Wiping Brain & Rewinding Ocean...");
				}
				else
				{
					std::cout
					    << "\n[!] Manual Reset Triggered! Wiping Brain & Rewinding Ocean...\n";
				}
				const bool ok = rewind_and_reset_brain();
				if (is_json_cmd && json_logs)
				{
					emit_json_cmd_ack(cmd_seq, "reset", ok, "bulk");
				}
				if (ok)
				{ // push new chaotic weights to VRAM & rewind stream
					if (json_logs)
					{
						emit_json_log("ok",
						              "Brain wipe and ocean rewind complete. Resuming training.");
					}
					else
					{
						std::cout
						    << "[!] Brain wipe and ocean rewind complete. Resuming training.\n\n";
					}
				}
				else
				{
					if (json_logs)
					{
						emit_json_log("error", "Brain wipe failed: could not upload weights.");
					}
					else
					{
						std::cerr << "[!] Brain wipe failed: could not upload weights.\n\n";
					}
				}
			}
			else if (ch == 's' || ch == 'S')
			{
				if (json_logs)
				{
					emit_json_log("info", "Manual Checkpoint Triggered! Saving weights...");
				}
				else
				{
					std::cout << "\n[!] Manual Checkpoint Triggered! Saving weights...\n";
				}
				const bool ok = save_checkpoint(false);
				if (is_json_cmd && json_logs)
				{
					emit_json_cmd_ack(cmd_seq, "save", ok, "bulk");
				}
				if (ok)
				{
					if (json_logs)
					{
						emit_json_log(
						    "ok", "Model checkpoint saved to " + weights_path.filename().string());
					}
					else
					{
						std::cout << "[OK] Model checkpoint saved to "
						          << weights_path.filename().string() << "\n\n";
					}
				}
			}
			else if (ch == 'q' || ch == 'Q')
			{
				if (json_logs)
				{
					emit_json_log("warn", "Stopping training loop. Saving checkpoint...");
				}
				else
				{
					std::cout << "\n[!] Stopping training loop. Saving checkpoint...\n";
				}
				const bool ok = save_checkpoint(true);
				if (is_json_cmd && json_logs)
				{
					emit_json_cmd_ack(cmd_seq, "quit", ok, "bulk");
				}
				if (ok)
				{
					if (json_logs)
					{
						emit_json_log("ok", "Checkpoint saved. Exiting training.");
					}
					else
					{
						std::cout << "[OK] Checkpoint saved. Exiting training.\n";
					}
				}
				break;
			}
		}

		// Compute dynamic learning rate (linear warmup + cosine decay)
		float dynamic_learning_rate = peak_learning_rate;
		if (step < warmup_steps)
		{
			const float progress =
			    (warmup_steps > 0) ? (static_cast<float>(step) / static_cast<float>(warmup_steps))
				                   : 1.0f;
			dynamic_learning_rate =
			    initial_learning_rate + (peak_learning_rate - initial_learning_rate) * progress;
		}
		else if (target_steps > warmup_steps)
		{
			const float progress = static_cast<float>(step - warmup_steps) /
			                       static_cast<float>(target_steps - warmup_steps);
			constexpr float math_pi = 3.14159265358979323846f;
			dynamic_learning_rate =
			    minimum_learning_rate + 0.5f * (peak_learning_rate - minimum_learning_rate) *
			                                (1.0f + std::cos(math_pi * progress));
		}
		else
		{
			dynamic_learning_rate = minimum_learning_rate;
		}
		optimizer.learning_rate = dynamic_learning_rate;

		// Feed forward & backward pass
		const TrainStatus status = ai.train(optimizer, portion);

		if (status == TrainStatus::Failed)
		{
			std::cerr << "\n[!] Training stopped: a GPU step failed.\n";
			training_aborted = true;
			break;
		}

		if (status == TrainStatus::Trained)
		{
			++step;

			double current_loss = 0.0;
			const size_t report_interval =
			    (config::loss_report_interval > 0 && config::loss_report_interval < target_steps)
			        ? config::loss_report_interval
			        : std::max<size_t>(1, std::min<size_t>(20, target_steps));
			const bool at_epoch_boundary =
			    (steps_per_epoch > 0 && (step % steps_per_epoch == 0) && step < target_steps);

			if (step == 1 || step % report_interval == 0 || at_epoch_boundary ||
			    step >= target_steps)
			{
				TrainingTelemetry telemetry {};
				if (ai.read_telemetry(telemetry))
				{
					last_telemetry = telemetry;
					current_loss = telemetry.mean_loss;

					if (!first_loss)
					{
						first_loss = current_loss;
					}

					if (!has_rolling_loss || (rolling_windows == 1 && telemetry.steps >= 16))
					{
						rolling_loss = current_loss;
						has_rolling_loss = true;
					}
					else
					{
						constexpr double ema_alpha = 0.35;
						rolling_loss = (1.0 - ema_alpha) * rolling_loss + ema_alpha * current_loss;
					}
					++rolling_windows;
					if (json_logs && rolling_windows >= 3 &&
					    std::fabs(rolling_loss - current_loss) < 1e-6 && first_loss &&
					    std::fabs(current_loss - *first_loss) > 1e-3)
					{
						emit_json_diag_alert(
						    "rolling_equals_loss",
						    "warn",
						    "Rolling EMA loss matched instantaneous window loss identically",
						    "{\"step\":" + std::to_string(step) + "}");
					}

					const size_t validation_interval = std::max<size_t>(report_interval * 5U, 100U);
					const bool run_validation = !portion.validation_token_ids.empty() &&
					                            (step == 1 || step % validation_interval == 0 ||
					                             at_epoch_boundary || step >= target_steps);
					bool val_measured_this_step = false;
					if (run_validation)
					{
						const auto val_start = std::chrono::steady_clock::now();
						double measured_validation = 0.0;
						if (ai.evaluate_validation(portion.validation_token_ids,
						                           portion.context_window_size,
						                           measured_validation))
						{
							last_validation_loss = measured_validation;
							has_last_validation = true;
							val_measured_this_step = true;
							if (measured_validation < best_validation_loss)
							{
								best_validation_loss = measured_validation;
							}
						}
						else if (json_logs)
						{
							emit_json_diag_alert(
							    "validation_eval_failed",
							    "warn",
							    "evaluate_validation() returned false at reporting step",
							    "{\"step\":" + std::to_string(step) + "}");
						}
						const auto val_end = std::chrono::steady_clock::now();
						validation_seconds +=
						    std::chrono::duration<double>(val_end - val_start).count();
					}
					const bool has_validation = has_last_validation;
					const double validation_loss = last_validation_loss;

					// Divergence guard with bounded retry budget & LR halving
					if (!std::isfinite(current_loss) ||
					    (has_validation && !std::isfinite(validation_loss)) ||
					    (step > 20 &&
					     (current_loss > 16.0 || (has_validation && validation_loss > 16.0))))
					{
						++divergence_retries;
						if (divergence_retries > max_divergence_retries)
						{
							std::cerr << "\n[!] Divergence persisted after "
							          << max_divergence_retries
							          << " retries (Loss: " << current_loss
							          << "). Aborting training without overwriting checkpoint.\n"
							          << std::flush;
							training_aborted = true;
							break;
						}
						peak_learning_rate *= 0.5f;
						minimum_learning_rate = peak_learning_rate * 0.10f;
						initial_learning_rate = peak_learning_rate * 0.10f;
						std::cout << "\n[!] Divergence detected at Step " << step
						          << " (Loss: " << current_loss
						          << (has_validation ? ", Val: " + std::to_string(validation_loss)
						                             : "")
						          << "). Retry " << divergence_retries << "/"
						          << max_divergence_retries
						          << " with peak LR=" << peak_learning_rate << "...\n"
						          << std::flush;
						if (!rewind_and_reset_brain())
						{
							std::cerr << "[!] Brain reset failed after divergence. Aborting.\n";
							training_aborted = true;
							break;
						}
						continue;
					}

					const double pct =
					    (target_steps > 0)
					        ? std::min(100.0, (static_cast<double>(step) * 100.0 / target_steps))
					        : 100.0;
					constexpr int bar_width = 16;
					int filled = static_cast<int>((pct / 100.0) * bar_width);
					if (filled > bar_width)
						filled = bar_width;
					std::string bar = "[";
					for (int b = 0; b < bar_width; ++b)
					{
						if (b < filled)
							bar += '=';
						else if (b == filled && filled < bar_width)
							bar += '>';
						else
							bar += ' ';
					}
					bar += "]";

					// Calculate throughput and time until finish (exclude held-out validation pauses)
					const auto current_time = std::chrono::steady_clock::now();
					const double elapsed_seconds =
					    std::chrono::duration<double>(current_time - session_start_time).count();
					const double training_seconds =
					    std::max(1e-6, elapsed_seconds - validation_seconds);
					const double steps_per_second = static_cast<double>(step) / training_seconds;
					const double tokens_per_second =
					    steps_per_second * static_cast<double>(window_stride);
					const size_t remaining_steps =
					    (target_steps > step) ? (target_steps - step) : 0;
					const uint64_t eta_seconds =
					    (steps_per_second > 0.0)
					        ? static_cast<uint64_t>(remaining_steps / steps_per_second)
					        : 0;

					const bool is_tty = _isatty(_fileno(stdout)) != 0;
					const size_t current_epoch_index =
					    (steps_per_epoch > 0) ? std::min<size_t>(total_epochs_planned,
						                                         ((step - 1) / steps_per_epoch) + 1)
						                      : 1;
					if (json_logs)
					{
						size_t vram_free_bytes = 0;
						size_t vram_total_bytes = 0;
						get_gpu_telemetry(&vram_free_bytes, &vram_total_bytes);
						const double proc_ram_mb = query_process_ram_mb();
						FormatGuard fmt(std::cout);
						std::cout
						    << std::fixed << std::setprecision(4)
						    << "{\"type\":\"step\",\"step\":" << step
						    << ",\"max_steps\":" << target_steps
						    << ",\"epoch\":" << current_epoch_index
						    << ",\"total_epochs\":" << total_epochs_planned
						    << ",\"loss\":" << current_loss << ",\"rolling_loss\":" << rolling_loss
						    << ",\"first_loss\":" << (first_loss ? *first_loss : current_loss)
						    << ",\"val_loss\":" << (val_measured_this_step ? validation_loss : 0.0)
						    << ",\"has_val\":" << (val_measured_this_step ? "true" : "false")
						    << ",\"best_val_loss\":"
						    << (has_last_validation ? best_validation_loss : 0.0)
						    << ",\"has_best_val\":" << (has_last_validation ? "true" : "false")
						    << ",\"grad_norm\":" << std::setprecision(3) << telemetry.gradient_norm
						    << ",\"dead_pct\":" << std::setprecision(2)
						    << (telemetry.dead_fraction * 100.0)
						    << ",\"steps_s\":" << std::setprecision(2) << steps_per_second
						    << ",\"tok_s\":" << std::setprecision(1) << tokens_per_second
						    << ",\"lr\":" << std::scientific << std::setprecision(4)
						    << dynamic_learning_rate << std::fixed
						    << ",\"elapsed_s\":" << std::setprecision(1) << elapsed_seconds
						    << ",\"eta_s\":" << eta_seconds
						    << ",\"vram_free_mb\":" << (vram_free_bytes / (1024ULL * 1024ULL))
						    << ",\"vram_total_mb\":" << (vram_total_bytes / (1024ULL * 1024ULL))
						    << ",\"ram_mb\":" << std::setprecision(1) << proc_ram_mb << "}\n"
						    << std::flush;
					}
					else
					{
						FormatGuard fmt(std::cout);
						if (is_tty)
						{
							std::cout << "\r\033[K";
						}
						std::cout << "  [" << bar << " " << std::fixed << std::setprecision(0)
						          << pct << "%] " << step << "/" << target_steps << " | "
						          << format_duration(eta_seconds) << " (" << std::setprecision(1)
						          << steps_per_second << " st/s, " << std::setprecision(0)
						          << tokens_per_second << " tok/s) | Loss " << std::setprecision(4)
						          << current_loss;
						if (*first_loss > 0.0)
						{
							double delta_pct = (current_loss - *first_loss) / *first_loss * 100.0;
							std::cout << " (" << std::showpos << std::setprecision(0) << delta_pct
							          << "%)" << std::noshowpos;
						}
						std::cout << " | |G| " << std::setprecision(2) << telemetry.gradient_norm
						          << " | Dead " << std::setprecision(1)
						          << (telemetry.dead_fraction * 100.0) << "%";
						if (has_validation)
						{
							std::cout << " | Val " << std::setprecision(4) << validation_loss;
						}
						std::cout << (is_tty ? "" : "\n") << std::flush;
					}

					if (at_epoch_boundary && !json_logs)
					{
						const size_t completed_epoch = step / steps_per_epoch;
						if (completed_epoch > last_epoch_logged)
						{
							last_epoch_logged = completed_epoch;
							FormatGuard fmt(std::cout);
							std::cout << (is_tty ? "\r\033[K" : "") << "  [Epoch "
							          << completed_epoch << "/" << total_epochs_planned << "] Step "
							          << step << "/" << target_steps << " | Loss " << std::fixed
							          << std::setprecision(4) << current_loss << " | Rolling "
							          << rolling_loss;
							if (has_validation)
							{
								std::cout << " | Val " << validation_loss;
							}
							std::cout
							    << " | |G| " << std::setprecision(2) << telemetry.gradient_norm
							    << " | Dead " << std::setprecision(1)
							    << (telemetry.dead_fraction * 100.0) << "% | "
							    << std::setprecision(0) << tokens_per_second << " tok/s ("
							    << format_duration(static_cast<uint64_t>(elapsed_seconds)) << ")\n"
							    << std::flush;
						}
					}

					// Stabilized stop condition: Halt training only when rolling average stabilizes below target
					const double effective_target =
					    (target_stop_loss > 0.0) ? target_stop_loss : 3.0;
					if (step >= 100 && rolling_loss <= effective_target &&
					    current_loss <= effective_target &&
					    (!has_validation || validation_loss <= (effective_target + 0.5)))
					{
						FormatGuard fmt(std::cout);
						std::cout << "\n\n[SUCCESS] Rolling loss stabilized at " << std::fixed
						          << std::setprecision(4) << rolling_loss
						          << " (Current: " << current_loss;
						if (has_validation)
						{
							std::cout << ", Val: " << validation_loss;
						}
						std::cout << ", Target <= " << effective_target
						          << "). Training successfully completed!\n";
						if (save_checkpoint(true))
						{
							std::cout << "[OK] Model checkpoint saved to "
							          << weights_path.filename().string() << "\n";
						}
						else
						{
							training_aborted = true;
						}
						break;
					}
				}
			}

			if (step >= target_steps)
			{
				const auto done_time = std::chrono::steady_clock::now();
				const double total_elapsed_s =
				    std::chrono::duration<double>(done_time - session_start_time).count();
				const double train_elapsed_s = std::max(1e-6, total_elapsed_s - validation_seconds);
				const double avg_tok_s =
				    (static_cast<double>(step) * static_cast<double>(window_stride)) /
				    train_elapsed_s;

				{
					FormatGuard fmt(std::cout);
					const bool is_tty = _isatty(_fileno(stdout)) != 0;
					std::cout << (is_tty ? "\r\033[K" : "")
					          << "  [OK] Done [================] 100% | Step " << step << "/"
					          << target_steps << " | Loss " << std::fixed << std::setprecision(4)
					          << current_loss;
					if (has_rolling_loss)
					{
						std::cout << " | Rolling " << rolling_loss;
					}
					if (first_loss && *first_loss > 0.0)
					{
						double delta_pct = (current_loss - *first_loss) / *first_loss * 100.0;
						std::cout << " (" << std::showpos << std::setprecision(1) << delta_pct
						          << "% vs 1st)" << std::noshowpos;
					}
					if (has_last_validation)
					{
						std::cout << " | Val " << std::setprecision(4) << last_validation_loss;
					}
					std::cout
					    << " | |G| " << std::setprecision(2) << last_telemetry.gradient_norm
					    << " | Dead " << std::setprecision(1)
					    << (last_telemetry.dead_fraction * 100.0) << "% | " << std::setprecision(0)
					    << avg_tok_s << " tok/s | Elapsed "
					    << format_duration(static_cast<uint64_t>(total_elapsed_s))
					    << "\n\n[OK] 100% of dataset learned: all embedded data on disk consumed.\n"
					    << "[!] Automatically saving model checkpoint...\n"
					    << std::flush;
				}

				if (save_checkpoint(true))
				{
					std::cout << "[OK] Model checkpoint saved to "
					          << weights_path.filename().string() << "\n";
				}
				else
				{
					training_aborted = true;
				}
				break;
			}
		}

		// When the RAM pool is exhausted, the offset resets to 0.
		// Refill the RAM pool from the disk ocean or cycle to the next epoch.
		if (portion.offset == 0)
		{
			if (single_pool_in_ram)
			{
				if (step < target_steps)
				{
					continue;
				}
				break;
			}
			if (optimizer.is_token_mode())
			{
				optimizer.disk_to_ram(portion);
				if (portion.ram_buffer_token_ids.size() < portion.context_window_size + 1)
				{
					if (step < target_steps && steps_per_epoch > 0)
					{
						optimizer.disk_to_ram(portion);
						if (portion.ram_buffer_token_ids.size() >= portion.context_window_size + 1)
						{
							continue;
						}
					}
					break;
				}
				continue;
			}
			if (!portion.ram_buffer_token_ids.empty())
			{
				if (step < target_steps)
				{
					continue;
				}
				break;
			}
			optimizer.disk_to_ram(portion);
			if (portion.ram_buffer_tokens.size() < portion.all_elements + portion.target_elements)
			{
				if (step < target_steps && steps_per_epoch > 0)
				{
					optimizer.disk_to_ram(portion);
					continue;
				}
				break;
			}
		}
	}

	// OUTSIDE THE LOOP (Shutdown Logic)
	if (!checkpoint_saved && !training_aborted)
	{
		if (save_checkpoint(true))
		{
			std::cout << "[OK] Model weights safely saved to: " << weights_path.filename().string()
			          << "\n";
		}
		else
		{
			return false;
		}
	}
	return !training_aborted && checkpoint_saved;
}

// After the tests, put the live brain back on its saved checkpoint, or into a
// pristine chaotic state when no usable checkpoint exists yet.
void restore_brain(AI& ai, Elements& elements, const std::filesystem::path& weights_path)
{
	std::error_code ec;
	const bool checkpoint_exists = std::filesystem::exists(weights_path, ec);
	if (checkpoint_exists)
	{
		if (ai.load_weights(weights_path.string()))
		{
			std::cout << "[OK] Live brain restored from checkpoint: "
			          << weights_path.filename().string() << "\n";
			return;
		}
		std::cerr << "[!] Checkpoint exists at " << weights_path.string()
		          << " but failed to load (corrupt, incompatible, or OOM). Resetting live brain.\n";
	}

	ai.reset_weights(elements);
	if (ai.upload_weights())
	{
		if (!checkpoint_exists)
		{
			std::cout
			    << "[OK] No checkpoint found: live brain reset to a pristine chaotic state.\n";
		}
	}
	else
	{
		std::cerr << "[!] Could not upload the reset weights to VRAM.\n";
	}
}

// embedded_path is the temporary file the tests generate; it is removed at the end.
bool execute_test_suite(const std::filesystem::path& embedded_path, bool json_logs = false)
{
#ifdef AXIOM_TEST_RUNNER
	bool all_ok = true;
	auto run_suite = [&](const char* suite_name, bool (*fn)())
	{
		if (json_logs)
		{
			std::cout << "{\"type\":\"test\",\"suite\":\"" << suite_name
			          << "\",\"status\":\"running\"}\n"
			          << std::flush;
		}
		else
		{
			std::cout << "--- " << suite_name << " AI ---\n";
		}
		const bool ok = fn();
		all_ok &= ok;
		if (json_logs)
		{
			std::cout << "{\"type\":\"test\",\"suite\":\"" << suite_name << "\",\"status\":\""
			          << (ok ? "pass" : "fail") << "\"}\n"
			          << std::flush;
		}
	};

	run_suite("test_path", test_path);
	run_suite("test_ifstream", test_ifstream);
	run_suite("test_embeddings", test_embeddings);
	run_suite("test_tokenization", test_tokenization);
	run_suite("test_optimizer", test_optimizer);
	run_suite("test_cuda_transfer", test_cuda_transfer);
	run_suite("test_transfer", test_transfer);
	run_suite("test_ai", test_ai);
	run_suite("test_inference", test_inference);
	run_suite("test_identifier", test_identifier);
	run_suite("test_decompressor", test_decompressor);

	// The tests are done with the generated embedding stream
	std::error_code cleanup_ec;
	if (std::filesystem::remove(embedded_path, cleanup_ec))
	{
		if (json_logs)
		{
			emit_json_log("ok", "Test artifact removed: " + embedded_path.filename().string());
		}
		else
		{
			std::cout << "\n[OK] Test artifact removed: " << embedded_path.filename().string()
			          << "\n";
		}
	}

	if (json_logs)
	{
		emit_json_log(
		    all_ok ? "ok" : "error",
		    all_ok ? "ALL TEST SUITES PASSED (100% GREEN)" : "ONE OR MORE TEST SUITES FAILED");
	}
	else
	{
		std::cout << "\n============================================\n";
		if (all_ok)
		{
			std::cout << "  ALL TEST SUITES PASSED (100% GREEN)       \n";
		}
		else
		{
			std::cerr << "  ONE OR MORE TEST SUITES FAILED            \n";
		}
		std::cout << "============================================\n\n";
	}

	return all_ok;
#else
	(void)embedded_path;
	const std::filesystem::path test_binary = locate_core_dir() / "test.exe";
	std::error_code ec;
	if (!std::filesystem::exists(test_binary, ec))
	{
		if (json_logs)
		{
			emit_json_log("error", "Test runner binary not found: " + test_binary.string());
		}
		else
		{
			std::cerr << "[!] Test runner binary not found: " << test_binary.string()
			          << "\n[i] Build it with 'mingw32-make test.exe' in core/.\n";
		}
		return false;
	}
	const std::string command =
	    "\"" + test_binary.string() + "\" --test" + (json_logs ? " --json-logs" : "");
	return std::system(command.c_str()) == 0;
#endif
}

// embedded_data.bin is only a bridge between the raw assets and the GPU. Once the
// session ends, the knowledge lives in the saved weights and vocabulary, so the
// bridge is deleted. Runs on every exit path; calling run() twice is harmless.
struct EmbeddedDataCleanup
{
	Optimizer& optimizer;
	Portion& portion;
	const std::filesystem::path& path;

	void run()
	{
		// Stop background prefetch and close the file handle before removal on Windows.
		optimizer.stop_prefetch();
		optimizer.close_stream();
		portion.ram_buffer_tokens.clear();
		portion.ram_buffer_token_ids.clear();
		portion.validation_token_ids.clear();
		portion.window_order.clear();
		portion.offset = 0;

		std::error_code ec;
		if (std::filesystem::remove(path, ec))
		{
			std::cout << "[OK] Temporary token ocean automatically removed: "
			          << path.filename().string() << "\n";
		}
		std::filesystem::remove(path.string() + ".staging.tmp", ec);
		std::filesystem::remove(path.string() + ".raw.tmp", ec);
	}

	~EmbeddedDataCleanup()
	{
		run();
	}
};

// Executes a full bulk training pipeline session (interactive or CLI)
bool execute_training_session(AI& ai,
                              Optimizer& optimizer,
                              Portion& portion,
                              Elements& ai_elements,
                              Parser& parser,
                              Input& input,
                              const std::filesystem::path& weights_path,
                              const std::filesystem::path& vocab_path,
                              const std::filesystem::path& embedded_path,
                              const std::filesystem::path& asset_dir,
                              const std::filesystem::path& core_dir,
                              bool developer_mode,
                              size_t max_steps,
                              bool is_interactive,
                              bool auto_archive,
                              bool auto_purge,
                              uint32_t min_frequency = config::default_min_frequency,
                              double target_stop_loss = config::default_target_stop_loss,
                              size_t epochs = config::default_training_epochs,
                              bool json_logs = false)
{
	parser.developer_mode = developer_mode;
	ai.enable_transformer = true;
	ai.release_legacy_weights();

	EmbeddedDataCleanup embedded_cleanup {optimizer, portion, embedded_path};
	const std::filesystem::path staging_path = embedded_path.string() + ".staging.tmp";
	size_t ingested_tokens = 0;

	// Continual-training safety: freeze existing vocab IDs and verify V2 checksum BEFORE tokenizing
	std::error_code ckpt_ec;
	const bool resuming_checkpoint = std::filesystem::exists(weights_path, ckpt_ec);
	uint64_t prior_vocabulary_checksum = 0ULL;
	if (resuming_checkpoint)
	{
		if (!std::filesystem::exists(vocab_path, ckpt_ec))
		{
			std::cerr << "[!] Pre-existing weights found at " << weights_path.string()
			          << " without matching vocabulary at " << vocab_path.string()
			          << ". Refusing to build a desynchronized vocabulary.\n";
			return false;
		}
		if (!parser.load_vocabulary(vocab_path, input))
		{
			std::cerr << "[!] Failed to load existing vocabulary from " << vocab_path.string()
			          << " for continual training.\n";
			return false;
		}
		prior_vocabulary_checksum = compute_vocabulary_checksum(input);
		if (!AI::verify_weight_checksum(weights_path.string(), prior_vocabulary_checksum))
		{
			std::cerr << "[!] Refusing continual training: " << weights_path.filename().string()
			          << " does not match " << vocab_path.filename().string() << ".\n";
			return false;
		}
		std::cout << "[OK] Loaded existing vocabulary (" << input.main_dictionary.size()
		          << " tokens) and verified checksum alignment with "
		          << weights_path.filename().string() << ".\n";
	}

	{
		std::error_code ec;
		if (!std::filesystem::exists(asset_dir, ec))
		{
			std::filesystem::create_directories(asset_dir, ec);
		}
		std::cout << "\n========================================================\n"
		          << "              AXIOM BULK TRAINING MODE                  \n"
		          << "========================================================\n"
		          << "Target Directory : " << asset_dir.string() << "\n\n";

		std::cout << "[..] Scanning and streaming assets directly to disk from "
		          << asset_dir.filename().string() << " (min frequency >= " << min_frequency
		          << ")...\n";
		const size_t processed = parser.bulk_tokenize_directory(asset_dir,
		                                                        input,
		                                                        0,
		                                                        min_frequency,
		                                                        staging_path,
		                                                        true,
		                                                        portion.shuffle_seed,
		                                                        &ingested_tokens,
		                                                        resuming_checkpoint);
		if (processed == 0 || ingested_tokens == 0)
		{
			std::cerr << "\n[!] No training files could be parsed from " << asset_dir.string()
			          << "\n"
			          << "[i] Instructions:\n"
			          << "    1. Place training files into the asset directory:\n"
			          << "       - Text (.txt, .md, .csv, code files)\n"
			          << "       - Images (.jpeg, .png, .bmp, .webp)\n"
			          << "       - Videos (.mp4, .mkv, .avi)\n"
			          << "       - Voice/Audio (.ogg, .wav, .mp3)\n"
			          << "       - Documents (.pdf) & 3D models (.obj, .stl, etc.)\n"
			          << "    2. Then run Bulk Training again.\n";
			return false;
		}
		std::cout << "\n[OK] Bulk ingestion complete: " << ingested_tokens
		          << " tokens streamed across " << processed << " files.\n";
	}

	// Multimodal pipeline preview: read up to first 3 token IDs directly from staging file
	std::vector<uint32_t> preview_tokens;
	{
		const size_t preview_count = std::min<size_t>(3, ingested_tokens);
		std::ifstream preview_in(staging_path, std::ios::binary);
		if (preview_in && preview_count > 0)
		{
			preview_tokens.resize(preview_count);
			preview_in.read(reinterpret_cast<char*>(preview_tokens.data()),
			                static_cast<std::streamsize>(preview_count * sizeof(uint32_t)));
			const size_t read_count = static_cast<size_t>(preview_in.gcount()) / sizeof(uint32_t);
			preview_tokens.resize(read_count);
		}
	}
	if (!preview_tokens.empty())
	{
		constexpr size_t preview_dims = 8;
		std::cout << "\n--- Multimodal Tokenization & Embedding Pipeline Preview ---\n";
		for (size_t i = 0; i < preview_tokens.size(); ++i)
		{
			const uint32_t token_id = preview_tokens[i];
			const std::string raw_item = parser.token_to_string(input, token_id);

			std::cout << "  \"" << raw_item << "\" -> token #" << token_id;
			if (token_id < ai.vocab_size && !ai.host_embeddings.empty() && ai.embedding_dim > 0)
			{
				FormatGuard fmt(std::cout);
				const size_t shown = std::min(preview_dims, ai.embedding_dim);
				std::cout << " -> [";
				for (size_t d = 0; d < shown; ++d)
				{
					std::cout << std::fixed << std::setprecision(4)
					          << ai.host_embeddings[token_id * ai.embedding_dim + d]
					          << (d + 1 < shown ? ", " : "");
				}
				if (ai.embedding_dim > shown)
				{
					std::cout << ", ... (" << ai.embedding_dim << "d)";
				}
				std::cout << "]";
			}
			else
			{
				std::cout << " -> GPU BF16/FP32 embedding (" << ai.embedding_dim << "d)";
			}
			std::cout << "\n";
		}
		std::cout << "------------------------------------------------------------\n\n"
		          << std::flush;
	}

	std::cout << "[OK] Vocabulary prepared: "
	          << (input.main_dictionary.size() + input.image_dictionary.size() +
	              input.video_dictionary.size() + input.voice_dictionary.size())
	          << " tokens mapped.\n"
	          << std::flush;

	const size_t needed_vocab = compute_active_vocabulary(input, axiom::VOCAB_SIZE);

	// Streamed stratified validation split + globally block-shuffled Train Ocean on disk
	size_t train_tokens = 0;
	if (!parser.prepare_training_ocean(staging_path,
	                                   embedded_path,
	                                   config::context_window_size,
	                                   config::ram_buffer_size,
	                                   portion.shuffle_seed,
	                                   portion.validation_token_ids,
	                                   train_tokens))
	{
		std::cerr << "[!] Failed to prepare training ocean on disk.\n";
		return false;
	}

	optimizer.set_token_mode(true);
	portion.ram_buffer_tokens.clear();
	portion.ram_buffer_token_ids.clear();
	portion.window_order.clear();
	portion.offset = 0;
	optimizer.disk_to_ram(portion);

	// Training Mode
	if (developer_mode)
	{
		std::cout << "--- Training AI ---\n" << std::flush;
	}

	std::cout << "[..] Allocating pinned memory and preparing PCIe token stream...\n" << std::flush;
	if (!portion.allocate_pinned())
	{
		std::cerr << "[!] Failed to allocate pinned host memory.\n";
		return false;
	}

	if (portion.ram_buffer_token_ids.size() < config::context_window_size + 1)
	{
		std::cerr << "[!] Not enough token data to fill one context window.\n";
		portion.free_pinned();
		return false;
	}

	// If pre-existing weights exist on disk, load them into VRAM BEFORE updating vocab.axiom
	if (resuming_checkpoint)
	{
		std::cout << "[..] Pre-existing weights found at " << weights_path.filename().string()
		          << ". Loading checkpoint...\n"
		          << std::flush;
		if (!ai.load_weights(weights_path.string(), prior_vocabulary_checksum))
		{
			std::cerr << "[!] Checkpoint load failed for " << weights_path.string()
			          << ". Aborting training to prevent overwriting existing file.\n";
			portion.free_pinned();
			return false;
		}
		if (needed_vocab > ai.vocab_size && !ai.resize_vocabulary(needed_vocab))
		{
			std::cerr << "[!] Failed to expand embedding table to " << needed_vocab << " tokens.\n";
			portion.free_pinned();
			return false;
		}
		ai.active_vocab_size = compute_active_vocabulary(input, ai.vocab_size);

		double initial_val_loss = 0.0;
		if (!portion.validation_token_ids.empty() &&
		    ai.evaluate_validation(
		        portion.validation_token_ids, portion.context_window_size, initial_val_loss) &&
		    (initial_val_loss > 16.0 || !std::isfinite(initial_val_loss)))
		{
			{
				FormatGuard fmt(std::cout);
				std::cout << "[!] Pre-existing checkpoint is diverged (Val Loss: " << std::fixed
				          << std::setprecision(4) << initial_val_loss
				          << " > 16.0). Resetting brain to fresh state...\n"
				          << std::flush;
			}
			ai.reset_weights(ai_elements);
			ai.upload_weights();
		}
	}
	else
	{
		const size_t target_vocab = std::max<size_t>(config::default_vocabulary_size, needed_vocab);
		if (!ai.resize_vocabulary(target_vocab))
		{
			std::cerr << "[!] Failed to allocate training embeddings in VRAM.\n";
			portion.free_pinned();
			return false;
		}
		ai.active_vocab_size = compute_active_vocabulary(input, ai.vocab_size);
	}

	if (!ai.ensure_training_embeddings(false /* populate_host */))
	{
		std::cerr << "[!] Failed to allocate training embeddings in VRAM.\n";
		portion.free_pinned();
		return false;
	}

	// Ensure transformer layers are allocated BEFORE printing hardware telemetry VRAM headroom
	const TransformerLayout train_layout = ai.resolve_transformer_layout();
	if (ai.layer_weights.size() != train_layout.transformer_layer_count ||
	    ai.layer_weights.empty() || ai.layer_weights[0].d_query_weights == nullptr)
	{
		if (!ai.build_transformer_block(train_layout.model_dimension,
		                                train_layout.head_count,
		                                train_layout.feedforward_dimension,
		                                train_layout.transformer_layer_count,
		                                config::transformer_random_seed))
		{
			std::cerr << "[!] Failed to allocate " << train_layout.transformer_layer_count
			          << "-layer transformer stack in VRAM.\n";
			portion.free_pinned();
			return false;
		}
	}

	ai.gradient_accumulation_steps =
	    (max_steps > 0 && max_steps < config::gradient_accumulation_default)
	        ? std::max<size_t>(1, max_steps)
	        : config::gradient_accumulation_default;
	ai.accumulation_micro_step = 0;

	ai.vocabulary_checksum = compute_vocabulary_checksum(input);

	// Here
	//

	if (!resuming_checkpoint && !parser.save_vocabulary(vocab_path, input))
	{
		std::cerr << "[!] Failed to persist vocabulary to " << vocab_path.string() << "\n";
		portion.free_pinned();
		return false;
	}

	if (!parser.save_vocabulary_JSON(config::json_vocabulary_file, config::json_folder, input))
	{
		std::cerr << "[!] Failed to save vocabulary JSON at " << config::json_folder << "\n";
		portion.free_pinned();
		return false;
	}

	// Only activate 4-slot prefetch ring when the Ocean exceeds 1 Pool (> ram_buffer_size)
	const bool is_multi_pool = (train_tokens > portion.ram_buffer_size);
	if (is_multi_pool)
	{
		optimizer.start_prefetch(portion);
	}

	EstimatedModelTelemetry estimated_telemetry {};
	CurrentHardwareSpec hardware_spec {};
	Hardware::scan(hardware_spec);
	Modeling::live_telemetry_estimator(input.main_dictionary, estimated_telemetry, hardware_spec);

	if (json_logs)
	{
		size_t asset_file_count = 0;
		uint64_t asset_total_bytes = 0;
		scan_asset_directory_summary(asset_dir, asset_file_count, asset_total_bytes);
		std::error_code ocean_ec;
		const uint64_t ocean_file_bytes =
		    static_cast<uint64_t>(std::filesystem::file_size(embedded_path, ocean_ec));
		JsonStatusPayload status {};
		status.mode = "bulk";
		status.layers = train_layout.transformer_layer_count;
		status.dim = train_layout.model_dimension;
		status.ffn_dim = train_layout.feedforward_dimension;
		status.heads = train_layout.head_count;
		status.kv_heads = train_layout.head_count;
		status.context_window = portion.context_window_size;
		status.learning_rate = optimizer.learning_rate;
		status.grad_accum = ai.gradient_accumulation_steps;
		status.stop_loss = target_stop_loss;
		status.vocab_size = input.main_dictionary.size();
		status.active_vocab = ai.active_vocab_size;
		status.asset_dir = asset_dir.filename().string() + "/";
		status.asset_files = parser.get_last_bulk_files().empty()
		                         ? asset_file_count
		                         : parser.get_last_bulk_files().size();
		status.asset_bytes = asset_total_bytes;
		status.ingested_tokens = ingested_tokens;
		status.ocean_bytes = ocean_ec ? 0ULL : ocean_file_bytes;
		status.weights_file = weights_path.filename().string();
		status.weights_exists = std::filesystem::exists(weights_path);
		status.vocab_exists = std::filesystem::exists(vocab_path);
		status.estimated_size_bytes = estimated_telemetry.e_vocab_size;
		status.estimated_parameters = estimated_telemetry.e_parameter;
		status.estimated_time_seconds = estimated_telemetry.e_time;
		emit_json_status(status);
	}
	else
	{
		print_hardware_telemetry(portion, optimizer);
		{
			FormatGuard fmt(std::cout);
			const double ram_free_gb =
			    static_cast<double>(hardware_spec.ram_free_bytes) / (1024.0 * 1024.0 * 1024.0);
			const double ram_total_gb =
			    static_cast<double>(hardware_spec.ram_total_bytes) / (1024.0 * 1024.0 * 1024.0);
			const double disk_free_gb =
			    static_cast<double>(hardware_spec.disk_free_bytes) / (1024.0 * 1024.0 * 1024.0);
			std::cout << "\n[Pre-Training Estimate (Approximate)]\n"
			          << "  Hardware Profile     : "
			          << (hardware_spec.gpu_name.empty() ? "CPU-Only" : hardware_spec.gpu_name)
			          << " | " << hardware_spec.cpu_thread_count << " CPU threads | RAM "
			          << std::fixed << std::setprecision(1) << ram_free_gb << "/" << ram_total_gb
			          << " GB free | Disk " << disk_free_gb << " GB free\n"
			          << "  Estimated Vocab Size : " << estimated_telemetry.e_vocab_size
			          << " bytes (" << std::setprecision(2)
			          << (static_cast<double>(estimated_telemetry.e_vocab_size) / 1024.0)
			          << " KB)\n"
			          << "  Estimated Parameters : " << estimated_telemetry.e_parameter << " ("
			          << std::setprecision(2)
			          << (static_cast<double>(estimated_telemetry.e_parameter) / 1e6) << "M)\n"
			          << "  Estimated Time       : ";
			if (estimated_telemetry.e_time > 0.0f)
			{
				std::cout << std::setprecision(1) << estimated_telemetry.e_time << " s\n";
			}
			else
			{
				std::cout << "TBD\n";
			}
		}
		if (is_interactive)
		{
			std::cout << "Start training with these estimates? [Y/n]: " << std::flush;
			std::string confirm_line;
			std::getline(std::cin, confirm_line);
			if (!confirm_line.empty() && (confirm_line[0] == 'n' || confirm_line[0] == 'N'))
			{
				std::cout << "[i] Training cancelled by user before start.\n";
				optimizer.stop_prefetch();
				portion.free_pinned();
				return false;
			}
		}
	}

	const bool training_ok = execute_training_loop(ai,
	                                               optimizer,
	                                               portion,
	                                               ai_elements,
	                                               parser,
	                                               input,
	                                               weights_path,
	                                               vocab_path,
	                                               max_steps,
	                                               target_stop_loss,
	                                               epochs,
	                                               json_logs);

	optimizer.stop_prefetch();
	portion.free_pinned();
	embedded_cleanup.run();

	if (!training_ok)
	{
		return false;
	}

	{
		std::cout << "\n========================================================\n"
		          << "          BULK TRAINING COMPLETED SUCCESSFULLY          \n"
		          << "========================================================\n"
		          << "[OK] Model weights safely saved to: " << weights_path.filename().string()
		          << "\n";

		const auto& bulk_files = parser.get_last_bulk_files();
		if (!bulk_files.empty() && (auto_archive || auto_purge))
		{
			if (auto_archive)
			{
				const std::filesystem::path archive_dir = asset_dir / "archive";
				std::error_code ec;
				std::filesystem::create_directories(archive_dir, ec);
				size_t archived_count = 0;
				for (const auto& fpath : bulk_files)
				{
					if (std::filesystem::exists(fpath, ec))
					{
						std::filesystem::path dest = archive_dir / fpath.filename();
						if (std::filesystem::exists(dest, ec))
						{
							std::string stem = fpath.stem().string();
							std::string ext = fpath.extension().string();
							dest =
							    archive_dir /
							    (stem + "_" +
								 std::to_string(
							         std::chrono::system_clock::now().time_since_epoch().count()) +
								 ext);
						}
						std::filesystem::rename(fpath, dest, ec);
						if (ec)
						{
							ec.clear();
							std::filesystem::copy_file(
							    fpath, dest, std::filesystem::copy_options::overwrite_existing, ec);
							if (!ec)
							{
								std::filesystem::remove(fpath, ec);
								++archived_count;
							}
						}
						else
						{
							++archived_count;
						}
					}
				}
				std::cout << "[OK] Automatically archived " << archived_count << " file(s) to "
				          << archive_dir.string() << "\n";
			}
			else if (auto_purge)
			{
				size_t purged_count = 0;
				for (const auto& fpath : bulk_files)
				{
					std::error_code ec;
					if (std::filesystem::remove(fpath, ec))
					{
						++purged_count;
					}
				}
				std::cout << "[OK] Automatically purged " << purged_count << " file(s) from "
				          << asset_dir.string() << "\n";
			}
		}
		else if (is_interactive && !bulk_files.empty())
		{
			std::cout << "\nRaw Asset Management (" << bulk_files.size() << " source file"
			          << (bulk_files.size() == 1 ? "" : "s") << " in "
			          << asset_dir.filename().string() << "/):\n"
			          << "  [1] Keep files in asset_sample/ (Default)\n"
			          << "  [2] Archive processed files to asset_sample/archive/\n"
			          << "  [3] Purge (Delete) processed files from asset_sample/\n"
			          << "> ";

			int cleanup_choice = read_choice();
			if (cleanup_choice <= 0 || cleanup_choice > 3)
			{
				cleanup_choice = 1;
			}

			if (cleanup_choice == 2)
			{
				const std::filesystem::path archive_dir = asset_dir / "archive";
				std::error_code ec;
				std::filesystem::create_directories(archive_dir, ec);
				size_t archived_count = 0;
				for (const auto& fpath : bulk_files)
				{
					if (std::filesystem::exists(fpath, ec))
					{
						std::filesystem::path dest = archive_dir / fpath.filename();
						if (std::filesystem::exists(dest, ec))
						{
							std::string stem = fpath.stem().string();
							std::string ext = fpath.extension().string();
							dest =
							    archive_dir /
							    (stem + "_" +
								 std::to_string(
							         std::chrono::system_clock::now().time_since_epoch().count()) +
								 ext);
						}
						std::filesystem::rename(fpath, dest, ec);
						if (ec)
						{
							ec.clear();
							std::filesystem::copy_file(
							    fpath, dest, std::filesystem::copy_options::overwrite_existing, ec);
							if (!ec)
							{
								std::filesystem::remove(fpath, ec);
								++archived_count;
							}
						}
						else
						{
							++archived_count;
						}
					}
				}
				std::cout << "[OK] Successfully archived " << archived_count << " file(s) to "
				          << archive_dir.string() << "\n";
			}
			else if (cleanup_choice == 3)
			{
				std::cout << "\n[!] WARNING: This will permanently delete " << bulk_files.size()
				          << " file(s) from " << asset_dir.string() << "!\n"
				          << "Are you sure you want to proceed? (y/N): ";
				char confirm = 0;
				std::string confirm_line;
				if (std::getline(std::cin, confirm_line))
				{
					strip_utf8_bom(confirm_line);
					size_t first = confirm_line.find_first_not_of(" \t\r\n");
					if (first != std::string::npos)
					{
						confirm = confirm_line[first];
					}
				}
				if (confirm == 'y' || confirm == 'Y')
				{
					size_t purged_count = 0;
					for (const auto& fpath : bulk_files)
					{
						std::error_code ec;
						if (std::filesystem::remove(fpath, ec))
						{
							++purged_count;
						}
					}
					std::cout << "[OK] Successfully purged " << purged_count
					          << " file(s) from asset_sample/.\n";
				}
				else
				{
					std::cout << "[i] Purge cancelled. Preserving all files in asset_sample/.\n";
				}
			}
			else
			{
				std::cout << "[i] Keeping all processed files in asset_sample/.\n";
			}
		}
		else
		{
			std::cout << "[i] You may now remove files from 'asset_sample',\n"
			          << "    add new training data, and run Bulk Training again\n"
			          << "    to continuously fine-tune the model.\n";
		}
		std::cout << "========================================================\n";
	}

	ai.release_training_state();
	return true;
}

namespace
{

bool parse_strict_float(const std::string& text, float& out_value)
{
	if (text.empty() || std::isspace(static_cast<unsigned char>(text[0])) != 0)
	{
		return false;
	}
	try
	{
		size_t parsed_length = 0;
		const float value = std::stof(text, &parsed_length);
		if (parsed_length != text.size() || !std::isfinite(value))
		{
			return false;
		}
		out_value = value;
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool parse_strict_double(const std::string& text, double& out_value)
{
	if (text.empty() || std::isspace(static_cast<unsigned char>(text[0])) != 0)
	{
		return false;
	}
	try
	{
		size_t parsed_length = 0;
		const double value = std::stod(text, &parsed_length);
		if (parsed_length != text.size() || !std::isfinite(value))
		{
			return false;
		}
		out_value = value;
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool parse_strict_uint64(const std::string& text, uint64_t& out_value)
{
	if (text.empty() || std::isspace(static_cast<unsigned char>(text[0])) != 0 || text[0] == '-')
	{
		return false;
	}
	try
	{
		size_t parsed_length = 0;
		const unsigned long long value = std::stoull(text, &parsed_length);
		if (parsed_length != text.size())
		{
			return false;
		}
		out_value = static_cast<uint64_t>(value);
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool parse_strict_uint32(const std::string& text, uint32_t& out_value)
{
	uint64_t parsed = 0;
	if (!parse_strict_uint64(text, parsed) ||
	    parsed > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max()))
	{
		return false;
	}
	out_value = static_cast<uint32_t>(parsed);
	return true;
}

} // namespace

// main function
int main(int argc, char* argv[])
{
	std::ios::sync_with_stdio(false);
#ifdef _WIN32
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);
#endif

	std::string primary_mode_arg;
	std::filesystem::path custom_vocab_path;
	std::filesystem::path custom_weights_path;
	std::filesystem::path custom_data_dir;
	std::filesystem::path custom_out_dir;
	float learning_rate = config::learning_rate;
	bool auto_archive = false;
	bool auto_purge = false;
	bool json_logs = false;
	bool status_only = false;
	bool test_only = false;
	bool scrub_only = false;
	bool force_cli_menu = false;
	size_t max_steps = 0;
	size_t training_epochs = config::default_training_epochs;
	uint32_t min_frequency = config::default_min_frequency;
	uint32_t random_seed = config::random_seed;
	bool custom_seed_set = false;
	double target_stop_loss = config::default_target_stop_loss;

	for (int i = 1; i < argc; ++i)
	{
		std::string a = argv[i];
		if (a == "--serve")
		{
			std::cerr << "[!] The HTTP server functionality has been decommissioned.\n";
			return 1;
		}
		if (a == "--json-logs")
		{
			json_logs = true;
			continue;
		}
		if (a == "--status")
		{
			status_only = true;
			continue;
		}
		if (a == "--test")
		{
			test_only = true;
			continue;
		}
		if (a == "--scrub")
		{
			scrub_only = true;
			continue;
		}
		if (a == "--cli")
		{
			force_cli_menu = true;
			continue;
		}
		if (a == "--help" || a == "-h")
		{
			std::cout
			    << "========================================================\n"
			    << "   PROJECT AXIOM v1.0 — Native C++23/CUDA AI Engine     \n"
			    << "========================================================\n"
			    << "Usage: app.exe [OPTION] [FLAGS]\n\n"
			    << "Execution Modes:\n"
			    << "  (no argument)       Interactive console menu\n"
			    << "  --chat              Speak directly with Axiom (Native GQA Transformer)\n"
			    << "  --use               Run interactive inference engine on a checkpoint\n"
			    << "  --bulk [N]          Bulk train on all files in asset directory (optional N steps)\n"
			    << "  --benchmark         Run hardware saturation & telemetry benchmark\n"
			    << "  --test              Run all automated test suites\n"
			    << "  --status            Emit hardware, dataset & checkpoint metadata and exit\n"
			    << "  --help, -h          Show this operator manual\n\n"
			    << "Configuration Flags:\n"
			    << "  --json-logs         Emit unbuffered NDJSON telemetry lines on stdout\n"
			    << "  --weights <path>    Specify custom neural weights checkpoint (default: weights.axiom)\n"
			    << "  --vocab <path>      Specify custom vocabulary dictionary (default: vocab.axiom)\n"
			    << "  --lr <rate>         Set optimizer learning rate (default: "
			    << config::learning_rate << ")\n"
			    << "  --epochs <N>        Set number of training epochs across corpus (default: "
			    << config::default_training_epochs << ")\n"
			    << "  --data <dir>        Set custom bulk training directory (default: asset_sample)\n"
			    << "  --min-count <N>     Set minimum token frequency threshold for bulk ingestion (default: "
			    << config::default_min_frequency << ")\n"
			    << "  --target-loss <L>   Set target stopping loss (default: "
			    << config::default_target_stop_loss << ", range: 1.5 - 3.0)\n"
			    << "  --seed <N>          Set PRNG seed for reproducible init & shuffle (default: "
			    << config::random_seed << ")\n"
			    << "  --archive           Automatically archive processed files after bulk training\n"
			    << "  --purge             Automatically purge processed files after bulk training\n\n";
			return 0;
		}
		std::string flag_value;
		bool missing_arg = false;
		auto match_flag_value = [&](std::initializer_list<const char*> names) -> bool
		{
			missing_arg = false;
			for (const char* name : names)
			{
				const std::string flag(name);
				if (a == flag)
				{
					if (i + 1 < argc)
					{
						flag_value = argv[++i];
						return true;
					}
					missing_arg = true;
					return true;
				}
				const std::string prefix = flag + "=";
				if (a.rfind(prefix, 0) == 0)
				{
					flag_value = a.substr(prefix.size());
					return true;
				}
			}
			return false;
		};

		if (match_flag_value({"--weights"}))
		{
			if (missing_arg)
			{
				std::cerr << "Error: --weights requires a file path argument.\n";
				return 1;
			}
			custom_weights_path = flag_value;
		}
		else if (match_flag_value({"--vocab"}))
		{
			if (missing_arg)
			{
				std::cerr << "Error: --vocab requires a file path argument.\n";
				return 1;
			}
			custom_vocab_path = flag_value;
		}
		else if (match_flag_value({"--lr", "--learning-rate"}))
		{
			if (missing_arg || !parse_strict_float(flag_value, learning_rate) ||
			    learning_rate <= 0.0f)
			{
				std::cerr << "Error: --lr requires a finite positive float value.\n";
				return 1;
			}
		}
		else if (match_flag_value({"--data", "--asset-dir"}))
		{
			if (missing_arg)
			{
				std::cerr << "Error: --data requires a directory path argument.\n";
				return 1;
			}
			custom_data_dir = flag_value;
		}
		else if (match_flag_value({"--out", "--output-dir"}))
		{
			if (missing_arg)
			{
				std::cerr << "Error: --out requires a directory path argument.\n";
				return 1;
			}
			custom_out_dir = flag_value;
		}
		else if (match_flag_value({"--min-count", "--min-freq", "--min-frequency"}))
		{
			if (missing_arg || !parse_strict_uint32(flag_value, min_frequency))
			{
				std::cerr << "Error: --min-count requires a non-negative integer value.\n";
				return 1;
			}
		}
		else if (match_flag_value({"--seed"}))
		{
			if (missing_arg || !parse_strict_uint32(flag_value, random_seed))
			{
				std::cerr << "Error: --seed requires a non-negative integer value.\n";
				return 1;
			}
			custom_seed_set = true;
		}
		else if (a == "--archive")
		{
			auto_archive = true;
		}
		else if (match_flag_value({"--target-loss", "--stop-loss"}))
		{
			if (missing_arg || !parse_strict_double(flag_value, target_stop_loss) ||
			    target_stop_loss <= 0.0)
			{
				std::cerr << "Error: --target-loss requires a finite positive float value.\n";
				return 1;
			}
		}
		else if (match_flag_value({"--epochs", "--epoch"}))
		{
			uint64_t parsed_epochs = 0;
			if (missing_arg || !parse_strict_uint64(flag_value, parsed_epochs))
			{
				std::cerr << "Error: --epochs requires a non-negative integer value.\n";
				return 1;
			}
			training_epochs = (parsed_epochs == 0) ? 1 : static_cast<size_t>(parsed_epochs);
		}
		else if (a == "--purge")
		{
			auto_purge = true;
		}
		else if (a == "--chat")
		{
			primary_mode_arg = "--chat";
		}
		else if (a == "--use" || a == "--benchmark")
		{
			primary_mode_arg = a;
		}
		else if (a == "--bulk" || a == "--train-bulk")
		{
			primary_mode_arg = a;
			if (i + 1 < argc && argv[i + 1][0] != '-')
			{
				uint64_t parsed_steps = 0;
				if (parse_strict_uint64(argv[i + 1], parsed_steps))
				{
					max_steps = static_cast<size_t>(parsed_steps);
					++i;
				}
			}
		}
		else
		{
			std::cerr
			    << "Unknown argument: " << a << "\n"
			    << "Usage: app.exe [--chat | --use | --bulk | --benchmark | --test | --weights <path> | --vocab <path> | --lr <rate> | --epochs <N> | --data <dir> | --min-count <N> | --target-loss <L> | --seed <N> | --archive | --purge | --help]\n";
			return 1;
		}
	}

	if (json_logs)
	{
		std::cout << std::unitbuf;
	}

	if (scrub_only)
	{
		const std::filesystem::path core_dir = locate_core_dir();
		const std::filesystem::path in_dir =
		    !custom_data_dir.empty() ? (std::filesystem::exists(custom_data_dir)
		                                    ? custom_data_dir
		                                    : (std::filesystem::exists(core_dir / custom_data_dir)
		                                           ? (core_dir / custom_data_dir)
		                                           : custom_data_dir))
		                             : (core_dir / config::asset_folder);
		const std::filesystem::path out_dir =
		    !custom_out_dir.empty() ? custom_out_dir : (core_dir / "asset_sample_clean");
		ScrubStats stats {};
		return CorpusScrubber::scrub_directory(in_dir, out_dir, stats) ? 0 : 1;
	}

	if (test_only)
	{
		const std::filesystem::path core_dir = locate_core_dir();
		ensure_runtime_directories(core_dir);
		return execute_test_suite(core_dir / config::database_folder / config::embedded_file,
		                          json_logs)
		           ? 0
				   : 1;
	}

	if (status_only)
	{
		const std::filesystem::path core_dir = locate_core_dir();
		ensure_runtime_directories(core_dir);
		const std::filesystem::path training_dir = core_dir / config::training_folder;
		std::filesystem::path resolved_weights;
		std::filesystem::path resolved_vocab;
		resolve_chat_paths(
		    core_dir, custom_weights_path, custom_vocab_path, resolved_weights, resolved_vocab);
		const std::filesystem::path asset_dir =
		    !custom_data_dir.empty() ? (std::filesystem::exists(custom_data_dir)
		                                    ? custom_data_dir
		                                    : (std::filesystem::exists(core_dir / custom_data_dir)
		                                           ? (core_dir / custom_data_dir)
		                                           : custom_data_dir))
		                             : (core_dir / config::asset_folder);
		size_t asset_file_count = 0;
		uint64_t asset_total_bytes = 0;
		scan_asset_directory_summary(asset_dir, asset_file_count, asset_total_bytes);

		std::error_code ec;
		const bool w_exists = std::filesystem::exists(resolved_weights, ec);
		ec.clear();
		const bool v_exists = std::filesystem::exists(resolved_vocab, ec);
		ec.clear();
		const std::filesystem::path embedded_path =
		    core_dir / config::database_folder / config::embedded_file;
		const uint64_t ocean_bytes =
		    std::filesystem::exists(embedded_path, ec)
		        ? static_cast<uint64_t>(std::filesystem::file_size(embedded_path, ec))
		        : 0ULL;

		JsonStatusPayload status {};
		status.mode = "idle";
		status.layers = config::training_layer_count;
		status.dim = config::token_dim;
		status.ffn_dim = axiom::FFN_DIM;
		status.heads = axiom::NUM_HEADS;
		status.kv_heads = axiom::NUM_HEADS;
		status.context_window = config::context_window_size;
		status.learning_rate = learning_rate;
		status.grad_accum = config::gradient_accumulation_default;
		status.stop_loss = target_stop_loss;
		status.asset_dir = asset_dir.filename().string() + "/";
		status.asset_files = asset_file_count;
		status.asset_bytes = asset_total_bytes;
		status.ocean_bytes = ocean_bytes;
		status.weights_file = w_exists ? resolved_weights.filename().string()
		                               : (training_dir / config::weights_file).filename().string();
		status.weights_exists = w_exists;
		status.vocab_exists = v_exists;
		if (v_exists)
		{
			Parser probe_parser(false, embedded_path, {asset_dir});
			Input probe_input;
			if (probe_parser.load_vocabulary(resolved_vocab, probe_input))
			{
				status.vocab_size = probe_input.main_dictionary.size();
				status.active_vocab = compute_active_vocabulary(probe_input, axiom::VOCAB_SIZE);

				EstimatedModelTelemetry estimated_telemetry {};
				CurrentHardwareSpec hardware_spec {};
				Hardware::scan(hardware_spec);

				if (Modeling::live_telemetry_estimator(
				        probe_input.main_dictionary, estimated_telemetry, hardware_spec))
				{
					status.estimated_size_bytes = estimated_telemetry.e_vocab_size;
					status.estimated_parameters = estimated_telemetry.e_parameter;
					status.estimated_time_seconds = estimated_telemetry.e_time;
				}
			}
		}
		emit_json_status(status);
		return 0;
	}

	const bool is_interactive = primary_mode_arg.empty() && custom_vocab_path.empty() &&
	                            custom_weights_path.empty() && custom_data_dir.empty();

#ifdef _WIN32
	const char* ui_managed_env = std::getenv("AXIOM_UI_MANAGED");
	const bool launched_by_ui = (ui_managed_env != nullptr && ui_managed_env[0] != '\0');
	if (argc == 1 && is_interactive && !force_cli_menu && !launched_by_ui &&
	    _isatty(_fileno(stdin)))
	{
		const std::filesystem::path core_dir_probe = locate_core_dir();
		const std::filesystem::path repo_root = core_dir_probe.parent_path();
		std::error_code ui_ec;
		const std::vector<std::filesystem::path> ui_exe_candidates = {
		    repo_root / "ui" / "release" / "win-unpacked" / "Axiom.exe",
		    repo_root / "Axiom.exe",
		    repo_root / "ui" / "release" / "Axiom.exe",
		    core_dir_probe / "Axiom.exe"};
		for (const auto& ui_exe : ui_exe_candidates)
		{
			if (std::filesystem::exists(ui_exe, ui_ec))
			{
				STARTUPINFOW si {};
				si.cb = sizeof(si);
				PROCESS_INFORMATION pi {};
				std::wstring cmd = L"\"" + ui_exe.wstring() + L"\"";
				if (CreateProcessW(nullptr,
				                   cmd.data(),
				                   nullptr,
				                   nullptr,
				                   FALSE,
				                   DETACHED_PROCESS,
				                   nullptr,
				                   ui_exe.parent_path().wstring().c_str(),
				                   &si,
				                   &pi))
				{
					CloseHandle(pi.hThread);
					CloseHandle(pi.hProcess);
					return 0;
				}
			}
			ui_ec.clear();
		}

		const std::filesystem::path launcher_js =
		    repo_root / "ui" / "backend" / "launch_desktop.js";
		const std::filesystem::path electron_exe =
		    repo_root / "ui" / "node_modules" / "electron" / "dist" / "electron.exe";
		if (std::filesystem::exists(launcher_js, ui_ec) &&
		    std::filesystem::exists(electron_exe, ui_ec))
		{
			STARTUPINFOW si {};
			si.cb = sizeof(si);
			PROCESS_INFORMATION pi {};
			std::wstring cmd = L"node \"" + launcher_js.wstring() + L"\"";
			if (CreateProcessW(nullptr,
			                   cmd.data(),
			                   nullptr,
			                   nullptr,
			                   FALSE,
			                   CREATE_NO_WINDOW | DETACHED_PROCESS,
			                   nullptr,
			                   (repo_root / "ui").wstring().c_str(),
			                   &si,
			                   &pi))
			{
				CloseHandle(pi.hThread);
				CloseHandle(pi.hProcess);
				return 0;
			}
		}
	}
#endif

	AppMode mode = AppMode::BulkTrain;
	bool developer_mode = false;

	if (primary_mode_arg == "--chat")
	{
		mode = AppMode::Chat;
		developer_mode = true;
	}
	else if (primary_mode_arg == "--use")
	{
		mode = AppMode::Use;
		developer_mode = true;
	}
	else if (primary_mode_arg == "--benchmark")
	{
		mode = AppMode::Benchmark;
		developer_mode = true;
	}
	else if (primary_mode_arg == "--bulk" || primary_mode_arg == "--train-bulk")
	{
		mode = AppMode::BulkTrain;
		developer_mode = false;
	}
	else if (!custom_weights_path.empty() && custom_data_dir.empty())
	{
		mode = AppMode::Chat;
		developer_mode = true;
	}

	// Everything below is configured here and handed down to the backend
	const std::filesystem::path core_dir = locate_core_dir();
	const std::filesystem::path embedded_path =
	    core_dir / config::database_folder / config::embedded_file;

	ensure_runtime_directories(core_dir);
	const std::filesystem::path training_dir = core_dir / config::training_folder;

	// 1. LLM Model Paths (resolved dynamically for Chat)
	std::filesystem::path llm_weights_path;
	std::filesystem::path llm_vocab_path;
	resolve_chat_paths(
	    core_dir, custom_weights_path, custom_vocab_path, llm_weights_path, llm_vocab_path);

	// 2. Training Paths (strictly used by Training sessions and Perceptron)
	std::filesystem::path training_weights_path = training_dir / config::weights_file;
	std::filesystem::path training_vocab_path = training_dir / config::vocab_file;
	if (!custom_weights_path.empty())
	{
		training_weights_path = custom_weights_path;
	}
	if (!custom_vocab_path.empty())
	{
		training_vocab_path = custom_vocab_path;
	}

	const std::filesystem::path asset_dir =
	    !custom_data_dir.empty() ? (std::filesystem::exists(custom_data_dir)
	                                    ? custom_data_dir
	                                    : (std::filesystem::exists(core_dir / custom_data_dir)
	                                           ? (core_dir / custom_data_dir)
	                                           : custom_data_dir))
	                             : (core_dir / config::asset_folder);

	std::vector<std::filesystem::path> asset_dirs = {asset_dir};
	const std::filesystem::path sandbox_dir = core_dir / "test_sandbox_assets";
	if (std::filesystem::exists(sandbox_dir))
	{
		asset_dirs.push_back(sandbox_dir);
	}
	const std::filesystem::path training_data_dir = core_dir / "training_data" / "Data";
	if (std::filesystem::exists(training_data_dir))
	{
		asset_dirs.push_back(training_data_dir);
	}

	Parser parser(developer_mode, embedded_path, asset_dirs);
	Input input;

	// Instantiate the required objects for the AI
	Portion portion(config::ram_buffer_size, config::token_dim, config::context_window_size);
	portion.seed_shuffle(random_seed);
	Optimizer optimizer(embedded_path, learning_rate);
	Elements ai_elements;
	// Defer legacy flat weights (24 GiB at S=1024, D=2048) and training embeddings (4.06 GiB)
	// until a mode explicitly requires them.
	constexpr bool allocate_legacy_flat = false;
	constexpr bool allocate_embeddings = false;
	AI ai(portion.all_elements,
	      portion.target_elements,
	      config::weight_min,
	      config::weight_max,
	      ai_elements,
	      allocate_legacy_flat,
	      allocate_embeddings);
	if (custom_seed_set)
	{
		ai.random_seed = random_seed;
		ai.reset_weights(ai_elements);
	}

	if (!ai.upload_weights())
	{
		std::cerr << "[!] Failed to upload the AI weights to VRAM.\n";
		if (is_interactive)
		{
			pause_exit();
		}
		return 1;
	}

	if (!is_interactive)
	{
		if (mode == AppMode::Chat)
		{
			start_chat_engine(ai, parser, input, llm_weights_path, llm_vocab_path, json_logs);
			return 0;
		}

		if (mode == AppMode::Use)
		{
			start_inference_engine(ai, parser, input, llm_weights_path, llm_vocab_path);
			return 0;
		}

		if (mode == AppMode::Test)
		{
			const bool tests_ok = execute_test_suite(embedded_path, json_logs);
			restore_brain(ai, ai_elements, training_weights_path);
			return tests_ok ? 0 : 1;
		}

		if (mode == AppMode::Benchmark)
		{
			benchmark_hardware_throughput(ai, parser, input, json_logs);
			return 0;
		}
		if (mode == AppMode::BulkTrain)
		{
			const bool ok = execute_training_session(ai,
			                                         optimizer,
			                                         portion,
			                                         ai_elements,
			                                         parser,
			                                         input,
			                                         training_weights_path,
			                                         training_vocab_path,
			                                         embedded_path,
			                                         asset_dir,
			                                         core_dir,
			                                         developer_mode,
			                                         max_steps,
			                                         false,
			                                         auto_archive,
			                                         auto_purge,
			                                         min_frequency,
			                                         target_stop_loss,
			                                         training_epochs,
			                                         json_logs);
			return ok ? 0 : 1;
		}
		return 0;
	}

	// Interactive Menu Loop (shared session_input preserves trained vocab across modes)
	Input session_input;
	while (true)
	{
		AppMode selected_mode = collect_user_input();

		if (selected_mode == AppMode::Exit)
		{
			break;
		}

		if (selected_mode == AppMode::Chat)
		{
			resolve_chat_paths(
			    core_dir, custom_weights_path, custom_vocab_path, llm_weights_path, llm_vocab_path);
			start_chat_engine(ai, parser, session_input, llm_weights_path, llm_vocab_path);
			pause_menu();
			continue;
		}

		if (selected_mode == AppMode::Test)
		{
			ai.free_training_layers();
			ai.release_training_embeddings();
			ai.release_legacy_weights();
			execute_test_suite(embedded_path);
			restore_brain(ai, ai_elements, training_weights_path);
			pause_menu();
			continue;
		}

		if (selected_mode == AppMode::Benchmark)
		{
			benchmark_hardware_throughput(ai, parser, session_input);
			pause_menu();
			continue;
		}

		if (selected_mode == AppMode::BulkTrain)
		{
			EstimatedModelTelemetry telemetry {};
			Standard_LanguageModelSize SLMS {};

			// Identify current model size tier against standard parameter thresholds
			int model_size = 0;

			if (telemetry.e_parameter <= SLMS.Standard_USLM)
			{
				model_size = 1;
			}
			else if (telemetry.e_parameter > SLMS.Standard_USLM &&
			         telemetry.e_parameter <= SLMS.Standard_SLM)
			{
				model_size = 2;
			}
			else if (telemetry.e_parameter > SLMS.Standard_SLM &&
			         telemetry.e_parameter <= SLMS.Standard_MLM)
			{
				model_size = 3;
			}
			else if (telemetry.e_parameter > SLMS.Standard_MLM &&
			         telemetry.e_parameter <= SLMS.Standard_LLM)
			{
				model_size = 4;
			}
			else if (telemetry.e_parameter > SLMS.Standard_LLM)
			{
				model_size = 5;
			}

			ModelClassification raw_classification = ModelClassification::USLM;
			std::string_view raw_suffix = "USLM";

			switch (model_size)
			{
				case 1:
					raw_classification = ModelClassification::USLM;
					raw_suffix = "USLM";
					break;
				case 2:
					raw_classification = ModelClassification::SLM;
					raw_suffix = "SLM";
					break;
				case 3:
					raw_classification = ModelClassification::MLM;
					raw_suffix = "MLM";
					break;
				case 4:
					raw_classification = ModelClassification::LLM;
					raw_suffix = "LLM";
					break;
				case 5:
					raw_classification = ModelClassification::ULLM;
					raw_suffix = "ULLM";
					break;
				default:
					raw_classification = ModelClassification::USLM;
					raw_suffix = "USLM";
					std::cout << "Default: Ultra Small Language Model (recommended for testing)\n";
					break;
			}

			const ModelClassification model_classification = raw_classification;
			const std::string_view suffix_size = raw_suffix;
			(void)model_classification;

			const std::filesystem::path suffixed_weights_path =
			    training_weights_path.parent_path() /
			    (training_weights_path.stem().string() + "_" + std::string(suffix_size) +
			     training_weights_path.extension().string());

			execute_training_session(ai,
			                         optimizer,
			                         portion,
			                         ai_elements,
			                         parser,
			                         session_input,
			                         suffixed_weights_path,
			                         training_vocab_path,
			                         embedded_path,
			                         asset_dir,
			                         core_dir,
			                         false,
			                         max_steps,
			                         true,
			                         auto_archive,
			                         auto_purge,
			                         min_frequency,
			                         target_stop_loss,
			                         training_epochs);
			pause_menu();
			continue;
		}
	}

	return 0;
}
