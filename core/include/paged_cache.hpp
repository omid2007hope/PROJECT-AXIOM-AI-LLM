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

#ifndef PAGED_CACHE_HPP
#define PAGED_CACHE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "config.hpp"

// Logical sequence state mapping to physical VRAM blocks
struct SequenceContext
{
	int sequence_id = 0;
	size_t sequence_length = 0;
	std::vector<int> block_table; // Maps logical block index to physical block ID
};

// Manages physical block allocation, reference counting, and Copy-On-Write
class PagedBlockManager
{
public:
	explicit PagedBlockManager(size_t total_blocks = config::cache_block_count,
	                           size_t block_size = config::cache_block_tokens)
	    : total_blocks_count_(total_blocks),
	      block_token_capacity_(block_size),
	      reference_counts_(total_blocks, 0)
	{
		free_block_indices_.reserve(total_blocks);
		for (int i = static_cast<int>(total_blocks) - 1; i >= 0; --i)
		{
			free_block_indices_.push_back(i);
		}
	}

	int allocate_physical_block()
	{
		if (free_block_indices_.empty())
		{
			return -1; // Out of physical blocks
		}
		int block_id = free_block_indices_.back();
		free_block_indices_.pop_back();
		reference_counts_[block_id] = 1;
		return block_id;
	}

	void retain_physical_block(int block_id)
	{
		if (block_id >= 0 && static_cast<size_t>(block_id) < total_blocks_count_)
		{
			reference_counts_[block_id]++;
		}
	}

	void release_physical_block(int block_id)
	{
		if (block_id >= 0 && static_cast<size_t>(block_id) < total_blocks_count_)
		{
			if (reference_counts_[block_id] > 0)
			{
				reference_counts_[block_id]--;
				if (reference_counts_[block_id] == 0)
				{
					free_block_indices_.push_back(block_id);
				}
			}
		}
	}

	int get_reference_count(int block_id) const
	{
		if (block_id >= 0 && static_cast<size_t>(block_id) < total_blocks_count_)
		{
			return reference_counts_[block_id];
		}
		return 0;
	}

	size_t get_free_count() const
	{
		return free_block_indices_.size();
	}

	size_t get_used_count() const
	{
		return total_blocks_count_ - free_block_indices_.size();
	}

	size_t get_total_blocks() const
	{
		return total_blocks_count_;
	}

	size_t get_block_size() const
	{
		return block_token_capacity_;
	}

	void reset()
	{
		free_block_indices_.clear();
		for (int i = static_cast<int>(total_blocks_count_) - 1; i >= 0; --i)
		{
			free_block_indices_.push_back(i);
		}
		std::fill(reference_counts_.begin(), reference_counts_.end(), 0);
	}

private:
	size_t total_blocks_count_;
	size_t block_token_capacity_;
	std::vector<int> free_block_indices_;
	std::vector<int> reference_counts_;
};

#endif // PAGED_CACHE_HPP
