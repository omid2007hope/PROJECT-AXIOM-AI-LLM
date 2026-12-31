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
#include <cstdio>
#include <cuda_runtime.h>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "caching_allocator.cuh"
#include "cuda_utils.cuh"

static void check_cuda_teardown(cudaError_t err, const char* op)
{
	if (err != cudaSuccess && err != cudaErrorCudartUnloading)
	{
		cudaGetLastError();
		std::fprintf(stderr, "[CachingAllocator] %s failed: %s\n", op, cudaGetErrorString(err));
	}
}

struct MemoryBlock
{
	uint8_t* address = nullptr;
	size_t size = 0;
	bool is_free = true;
	bool event_pending = false;
	cudaEvent_t release_event = nullptr;
	cudaStream_t release_stream = nullptr;
	MemoryBlock* previous_block = nullptr;
	MemoryBlock* next_block = nullptr;

	~MemoryBlock()
	{
		if (release_event != nullptr)
		{
			check_cuda_teardown(cudaEventDestroy(release_event), "cudaEventDestroy");
			release_event = nullptr;
		}
	}
};

class CachingAllocator
{
private:
	uint8_t* arena_base = nullptr;
	size_t arena_size = 0;
	size_t allocated_bytes = 0;
	std::vector<std::unique_ptr<MemoryBlock>> block_list;
	std::vector<MemoryBlock*> newly_ready_;
	std::unordered_map<void*, size_t> fallback_blocks;
	std::mutex allocator_mutex;

	static constexpr size_t DEFAULT_ARENA_SIZE = 64 * 1024 * 1024; // 64 MB VRAM Arena
	static constexpr size_t MEMORY_ALIGNMENT = 256;                // 256-byte Tensor Core alignment
	static constexpr size_t MIN_SPLIT_SIZE = 256;

	void erase_owned_block(MemoryBlock* target)
	{
		auto it = std::find_if(block_list.begin(),
		                       block_list.end(),
		                       [target](const std::unique_ptr<MemoryBlock>& entry)
		                       { return entry.get() == target; });
		if (it != block_list.end())
		{
			block_list.erase(it);
		}
	}

	bool contains_block(const MemoryBlock* target) const
	{
		return std::any_of(block_list.begin(),
		                   block_list.end(),
		                   [target](const std::unique_ptr<MemoryBlock>& entry)
		                   { return entry.get() == target; });
	}

	void coalesce_free_neighbors(MemoryBlock* block)
	{
		if (!block || !block->is_free || block->event_pending)
			return;

		while (block->next_block != nullptr && block->next_block->is_free &&
		       !block->next_block->event_pending)
		{
			MemoryBlock* next = block->next_block;
			block->size += next->size;
			block->next_block = next->next_block;
			if (next->next_block != nullptr)
			{
				next->next_block->previous_block = block;
			}
			erase_owned_block(next);
		}

		while (block->previous_block != nullptr && block->previous_block->is_free &&
		       !block->previous_block->event_pending)
		{
			MemoryBlock* prev = block->previous_block;
			prev->size += block->size;
			prev->next_block = block->next_block;
			if (block->next_block != nullptr)
			{
				block->next_block->previous_block = prev;
			}
			erase_owned_block(block);
			block = prev;
		}
	}

	void reclaim_completed_blocks()
	{
		newly_ready_.clear();
		for (const std::unique_ptr<MemoryBlock>& block : block_list)
		{
			if (block->is_free && block->event_pending && block->release_event != nullptr)
			{
				cudaError_t status = cudaEventQuery(block->release_event);
				if (status == cudaSuccess)
				{
					block->event_pending = false;
					block->release_stream = nullptr;
					newly_ready_.push_back(block.get());
				}
				else if (status != cudaErrorNotReady)
				{
					cudaGetLastError();
					block->event_pending = false;
					block->release_stream = nullptr;
					newly_ready_.push_back(block.get());
				}
			}
		}
		for (MemoryBlock* ready : newly_ready_)
		{
			if (contains_block(ready))
			{
				coalesce_free_neighbors(ready);
			}
		}
	}

	bool initialize_arena(size_t request_size)
	{
		if (arena_base != nullptr)
		{
			return true;
		}

		size_t target_size =
		    (request_size > DEFAULT_ARENA_SIZE) ? request_size : DEFAULT_ARENA_SIZE;
		cudaError_t err = cudaMalloc(&arena_base, target_size);
		if (err != cudaSuccess)
		{
			cudaGetLastError();
			// Fallback to smaller 16 MB arena if GPU VRAM is heavily constrained
			target_size = 16 * 1024 * 1024;
			err = cudaMalloc(&arena_base, target_size);
			if (err != cudaSuccess)
			{
				cudaGetLastError();
				arena_base = nullptr;
				arena_size = 0;
				return false;
			}
		}

		arena_size = target_size;
		auto root = std::make_unique<MemoryBlock>();
		root->address = arena_base;
		root->size = arena_size;
		root->is_free = true;
		root->previous_block = nullptr;
		root->next_block = nullptr;
		block_list.push_back(std::move(root));
		return true;
	}

	static bool is_capturing_stream(cudaStream_t stream)
	{
		if (!stream)
			return false;
		cudaStreamCaptureStatus status = cudaStreamCaptureStatusNone;
		if (cudaStreamIsCapturing(stream, &status) != cudaSuccess)
		{
			cudaGetLastError();
			return false;
		}
		return status != cudaStreamCaptureStatusNone;
	}

public:
	CachingAllocator() = default;
	CachingAllocator(const CachingAllocator&) = delete;
	CachingAllocator& operator=(const CachingAllocator&) = delete;
	CachingAllocator(CachingAllocator&&) = delete;
	CachingAllocator& operator=(CachingAllocator&&) = delete;

	~CachingAllocator()
	{
		purge();
	}

	void* allocate(size_t bytes, cudaStream_t stream)
	{
		if (bytes == 0)
		{
			return nullptr;
		}

		const bool capturing = is_capturing_stream(stream);
		size_t aligned_bytes = (bytes + MEMORY_ALIGNMENT - 1) & ~(MEMORY_ALIGNMENT - 1);
		std::lock_guard<std::mutex> lock(allocator_mutex);

		if (arena_base == nullptr && !capturing)
		{
			initialize_arena(aligned_bytes);
		}

		if (arena_base != nullptr)
		{
			if (!capturing)
			{
				reclaim_completed_blocks();
			}

			MemoryBlock* best_fit = nullptr;
			// Pass 1: Prefer blocks whose release event has already completed on GPU
			for (const std::unique_ptr<MemoryBlock>& block : block_list)
			{
				if (block->is_free && !block->event_pending && block->size >= aligned_bytes)
				{
					if (!best_fit || block->size < best_fit->size)
					{
						best_fit = block.get();
						if (best_fit->size == aligned_bytes)
						{
							break;
						}
					}
				}
			}

			// Pass 2: Reuse a stream-deferred block by ordering stream after release_event
			if (best_fit == nullptr)
			{
				for (const std::unique_ptr<MemoryBlock>& block : block_list)
				{
					if (block->is_free && block->event_pending && block->size >= aligned_bytes)
					{
						if (!best_fit || block->size < best_fit->size)
						{
							best_fit = block.get();
							if (best_fit->size == aligned_bytes)
							{
								break;
							}
						}
					}
				}
			}

			if (best_fit != nullptr)
			{
				const bool had_pending = best_fit->event_pending;
				const cudaStream_t pending_stream = best_fit->release_stream;
				if (had_pending && best_fit->release_event != nullptr)
				{
					if (best_fit->release_stream != stream)
					{
						cudaError_t wait_err =
						    cudaStreamWaitEvent(stream, best_fit->release_event, 0);
						if (wait_err != cudaSuccess)
						{
							cudaGetLastError();
							std::fprintf(
							    stderr,
							    "[CachingAllocator] cudaStreamWaitEvent failed: %s\n",
							    cudaGetErrorString(wait_err));
							return nullptr;
						}
					}
					best_fit->event_pending = false;
					best_fit->release_stream = nullptr;
				}

				if (best_fit->size >= aligned_bytes + MIN_SPLIT_SIZE)
				{
					auto remaining_block = std::make_unique<MemoryBlock>();
					remaining_block->address = best_fit->address + aligned_bytes;
					remaining_block->size = best_fit->size - aligned_bytes;
					remaining_block->is_free = true;
					remaining_block->previous_block = best_fit;
					remaining_block->next_block = best_fit->next_block;

					if (had_pending)
					{
						if (cudaEventCreateWithFlags(&remaining_block->release_event,
						                             cudaEventDisableTiming) == cudaSuccess &&
						    cudaEventRecord(remaining_block->release_event, pending_stream) ==
						        cudaSuccess)
						{
							remaining_block->event_pending = true;
							remaining_block->release_stream = pending_stream;
						}
					}

					if (best_fit->next_block != nullptr)
					{
						best_fit->next_block->previous_block = remaining_block.get();
					}
					best_fit->next_block = remaining_block.get();
					best_fit->size = aligned_bytes;
					block_list.push_back(std::move(remaining_block));
				}

				best_fit->is_free = false;
				allocated_bytes += best_fit->size;
				return best_fit->address;
			}
		}

		// Fallback to stream-ordered asynchronous memory pool or standard cudaMalloc
		void* async_ptr = nullptr;
		cudaError_t err = cudaMallocAsync(&async_ptr, aligned_bytes, stream);
		if (err == cudaSuccess)
		{
			fallback_blocks[async_ptr] = aligned_bytes;
			allocated_bytes += aligned_bytes;
			return async_ptr;
		}
		cudaGetLastError();

		err = cudaMalloc(&async_ptr, aligned_bytes);
		if (err == cudaSuccess)
		{
			fallback_blocks[async_ptr] = aligned_bytes;
			allocated_bytes += aligned_bytes;
			static bool fallback_warned = false;
			if (!fallback_warned)
			{
				fallback_warned = true;
				std::fprintf(
				    stderr,
				    "[CachingAllocator] Arena exhausted (%zu / %zu bytes); fell back to cudaMalloc(%zu).\n",
				    allocated_bytes,
				    arena_size,
				    aligned_bytes);
			}
			return async_ptr;
		}
		cudaGetLastError();

		return nullptr;
	}

	void deallocate(void* ptr, cudaStream_t stream)
	{
		if (ptr == nullptr)
		{
			return;
		}

		std::lock_guard<std::mutex> lock(allocator_mutex);

		uint8_t* byte_ptr = static_cast<uint8_t*>(ptr);
		if (arena_base != nullptr && byte_ptr >= arena_base && byte_ptr < arena_base + arena_size)
		{
			for (const std::unique_ptr<MemoryBlock>& block_owner : block_list)
			{
				MemoryBlock* block = block_owner.get();
				if (block->address == byte_ptr)
				{
					if (block->is_free)
					{
						return; // already freed
					}
					block->is_free = true;
					allocated_bytes -= block->size;

					if (is_capturing_stream(stream))
					{
						block->event_pending = false;
						block->release_stream = nullptr;
						coalesce_free_neighbors(block);
						return;
					}

					if (block->release_event == nullptr)
					{
						if (cudaEventCreateWithFlags(&block->release_event,
						                             cudaEventDisableTiming) != cudaSuccess)
						{
							cudaGetLastError();
							block->release_event = nullptr;
						}
					}

					if (block->release_event != nullptr &&
					    cudaEventRecord(block->release_event, stream) == cudaSuccess)
					{
						if (cudaEventQuery(block->release_event) == cudaSuccess)
						{
							block->event_pending = false;
							block->release_stream = nullptr;
							coalesce_free_neighbors(block);
						}
						else
						{
							block->event_pending = true;
							block->release_stream = stream;
						}
					}
					else
					{
						cudaGetLastError();
						block->event_pending = false;
						block->release_stream = nullptr;
						coalesce_free_neighbors(block);
					}
					return;
				}
			}
			std::fprintf(stderr,
			             "[CachingAllocator] Invalid free: pointer %p inside arena [%p, %p) "
			             "does not match any allocated block.\n",
			             ptr,
			             static_cast<void*>(arena_base),
			             static_cast<void*>(arena_base + arena_size));
			return;
		}

		auto fallback_it = fallback_blocks.find(ptr);
		if (fallback_it != fallback_blocks.end())
		{
			if (allocated_bytes >= fallback_it->second)
			{
				allocated_bytes -= fallback_it->second;
			}
			else
			{
				allocated_bytes = 0;
			}
			fallback_blocks.erase(fallback_it);
		}

		// Fallback deallocation through stream-ordered memory pool
		cudaError_t free_err = cudaFreeAsync(ptr, stream);
		if (free_err != cudaSuccess)
		{
			cudaGetLastError(); // Clear sticky error if pointer was not from stream pool
			check_cuda_teardown(cudaFree(ptr), "cudaFree(fallback)");
		}
	}

	void purge()
	{
		std::lock_guard<std::mutex> lock(allocator_mutex);
		newly_ready_.clear();
		block_list.clear();

		for (const auto& entry : fallback_blocks)
		{
			if (entry.first != nullptr)
			{
				check_cuda_teardown(cudaFree(entry.first), "cudaFree(fallback_purge)");
			}
		}
		fallback_blocks.clear();

		if (arena_base != nullptr)
		{
			check_cuda_teardown(cudaFree(arena_base), "cudaFree(arena)");
			arena_base = nullptr;
		}
		arena_size = 0;
		allocated_bytes = 0;
	}

	bool is_allocated(void* ptr)
	{
		std::lock_guard<std::mutex> lock(allocator_mutex);
		uint8_t* byte_ptr = static_cast<uint8_t*>(ptr);
		if (arena_base != nullptr && byte_ptr >= arena_base && byte_ptr < arena_base + arena_size)
		{
			for (const std::unique_ptr<MemoryBlock>& block : block_list)
			{
				if (block->address == byte_ptr)
				{
					return !block->is_free;
				}
			}
		}
		return fallback_blocks.find(ptr) != fallback_blocks.end();
	}

	size_t get_arena_size()
	{
		std::lock_guard<std::mutex> lock(allocator_mutex);
		return arena_size;
	}

	size_t get_allocated_vram()
	{
		std::lock_guard<std::mutex> lock(allocator_mutex);
		return allocated_bytes;
	}
};

static CachingAllocator global_caching_allocator;

extern "C" CUDA_API void* allocate_vram(size_t bytes, void* stream)
{
	return global_caching_allocator.allocate(bytes, static_cast<cudaStream_t>(stream));
}

extern "C" CUDA_API void free_vram(void* ptr, void* stream)
{
	global_caching_allocator.deallocate(ptr, static_cast<cudaStream_t>(stream));
}

extern "C" CUDA_API void purge_vram_cache()
{
	global_caching_allocator.purge();
}

extern "C" CUDA_API bool is_vram_allocated(void* ptr)
{
	return global_caching_allocator.is_allocated(ptr);
}

extern "C" CUDA_API size_t get_arena_size()
{
	return global_caching_allocator.get_arena_size();
}

extern "C" CUDA_API size_t get_allocated_vram()
{
	return global_caching_allocator.get_allocated_vram();
}
