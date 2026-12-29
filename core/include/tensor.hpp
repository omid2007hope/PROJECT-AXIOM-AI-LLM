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

#ifndef TENSOR_HPP
#define TENSOR_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

#include "../src/CUDA/util/memory_allocation.cuh"
#include "config.hpp"

// Supported hardware devices and numeric representations
enum class DeviceType : uint8_t
{
	CPU = 0,
	CUDA = 1
};
enum class DataType : uint8_t
{
	Float32 = 0,
	BFloat16 = 1
};

// Dispatch routing key flags
enum class DispatchKey : uint32_t
{
	CPU = 1 << 0,
	CUDA = 1 << 1,
	Autograd = 1 << 2
};

// Bitset representing active dispatch keys
class DispatchKeySet
{
public:
	constexpr DispatchKeySet() : mask(0) {}
	constexpr explicit DispatchKeySet(DispatchKey key) : mask(static_cast<uint32_t>(key)) {}
	constexpr explicit DispatchKeySet(uint32_t initial_mask) : mask(initial_mask) {}

	bool has_key(DispatchKey key) const
	{
		return (mask & static_cast<uint32_t>(key)) != 0;
	}

	DispatchKeySet add_key(DispatchKey key) const
	{
		return DispatchKeySet(mask | static_cast<uint32_t>(key));
	}

	DispatchKeySet remove_key(DispatchKey key) const
	{
		return DispatchKeySet(mask & ~static_cast<uint32_t>(key));
	}

	uint32_t raw_mask() const
	{
		return mask;
	}

private:
	uint32_t mask = 0;
};

inline size_t compute_strided_offset(size_t linear_index,
                                     const std::vector<size_t>& dimensions,
                                     const std::vector<size_t>& tensor_strides)
{
	if (dimensions.empty() || dimensions.size() != tensor_strides.size())
	{
		return linear_index;
	}
	size_t offset = 0;
	for (int d = static_cast<int>(dimensions.size()) - 1; d >= 0; --d)
	{
		const size_t extent = dimensions[static_cast<size_t>(d)];
		if (extent == 0)
		{
			return 0;
		}
		const size_t coord = linear_index % extent;
		linear_index /= extent;
		offset += coord * tensor_strides[static_cast<size_t>(d)];
	}
	return offset;
}

// Reference-counted storage implementation containing shape, stride, and device pointer
class TensorImplementation : public std::enable_shared_from_this<TensorImplementation>
{
public:
	std::vector<size_t> shape;
	std::vector<size_t> strides;
	size_t total_elements = 0;
	DeviceType device = DeviceType::CPU;
	DataType data_type = DataType::Float32;
	void* data_pointer = nullptr;
	bool owns_memory = true;
	std::shared_ptr<TensorImplementation> storage_owner;
	std::shared_ptr<TensorImplementation> gradient;

	TensorImplementation(const TensorImplementation&) = delete;
	TensorImplementation& operator=(const TensorImplementation&) = delete;

	TensorImplementation(std::vector<size_t> dims,
	                     DeviceType dev = DeviceType::CPU,
	                     DataType dtype = DataType::Float32)
	    : shape(std::move(dims)), device(dev), data_type(dtype), owns_memory(true)
	{
		compute_strides();
		allocate_storage();
	}

	// Non-owning view constructor (zero-copy strided view retaining storage owner)
	TensorImplementation(std::vector<size_t> dims,
	                     std::vector<size_t> custom_strides,
	                     void* shared_data,
	                     DeviceType dev,
	                     DataType dtype,
	                     std::shared_ptr<TensorImplementation> owner = nullptr)
	    : shape(std::move(dims)),
	      strides(std::move(custom_strides)),
	      device(dev),
	      data_type(dtype),
	      data_pointer(shared_data),
	      owns_memory(false),
	      storage_owner(std::move(owner))
	{
		total_elements = 1;
		for (size_t d : shape)
		{
			total_elements *= d;
		}
	}

	~TensorImplementation()
	{
		if (owns_memory && data_pointer)
		{
			if (device == DeviceType::CPU)
			{
				delete[] static_cast<char*>(data_pointer);
			}
			else if (device == DeviceType::CUDA)
			{
				free_device_memory(data_pointer);
			}
			data_pointer = nullptr;
		}
	}

	float* data_as_float()
	{
		if (data_type != DataType::Float32)
		{
			throw std::runtime_error("Tensor data_as_float requires Float32 storage");
		}
		if (device != DeviceType::CPU)
		{
			throw std::runtime_error("Cannot dereference CUDA tensor pointer on host");
		}
		return static_cast<float*>(data_pointer);
	}

	const float* data_as_float() const
	{
		if (data_type != DataType::Float32)
		{
			throw std::runtime_error("Tensor data_as_float requires Float32 storage");
		}
		if (device != DeviceType::CPU)
		{
			throw std::runtime_error("Cannot dereference CUDA tensor pointer on host");
		}
		return static_cast<const float*>(data_pointer);
	}

	size_t backing_element_span() const
	{
		if (storage_owner)
		{
			return storage_owner->backing_element_span();
		}
		if (total_elements == 0 || shape.empty())
		{
			return total_elements;
		}
		size_t max_offset = 0;
		for (size_t d = 0; d < shape.size(); ++d)
		{
			if (shape[d] > 0)
			{
				max_offset += (shape[d] - 1) * strides[d];
			}
		}
		return max_offset + 1;
	}

	std::vector<float> read_float_values() const
	{
		if (data_type != DataType::Float32)
		{
			throw std::runtime_error("Tensor read_float_values requires Float32 storage");
		}
		std::vector<float> logical_values(total_elements, 0.0f);
		if (total_elements == 0 || !data_pointer)
		{
			return logical_values;
		}
		if (device == DeviceType::CPU)
		{
			const float* raw = static_cast<const float*>(data_pointer);
			for (size_t i = 0; i < total_elements; ++i)
			{
				logical_values[i] = raw[compute_strided_offset(i, shape, strides)];
			}
			return logical_values;
		}
		const size_t span = backing_element_span();
		std::vector<float> host_backing(span, 0.0f);
		if (!download_device_buffer(host_backing.data(), data_pointer, span * sizeof(float)))
		{
			throw std::runtime_error("Failed to download CUDA tensor to host");
		}
		for (size_t i = 0; i < total_elements; ++i)
		{
			logical_values[i] = host_backing[compute_strided_offset(i, shape, strides)];
		}
		return logical_values;
	}

	void write_contiguous_values(const std::vector<float>& values)
	{
		if (data_type != DataType::Float32)
		{
			throw std::runtime_error("Tensor write_contiguous_values requires Float32 storage");
		}
		if (total_elements == 0 || !data_pointer)
		{
			return;
		}
		const size_t count = std::min(values.size(), total_elements);
		if (device == DeviceType::CPU)
		{
			std::copy(values.begin(),
			          values.begin() + static_cast<std::ptrdiff_t>(count),
			          static_cast<float*>(data_pointer));
		}
		else if (!upload_device_buffer(data_pointer, values.data(), count * sizeof(float)))
		{
			throw std::runtime_error("Failed to upload host values to CUDA tensor");
		}
	}

	std::shared_ptr<TensorImplementation> create_view(const std::vector<size_t>& new_shape)
	{
		size_t view_elements = 1;
		for (size_t d : new_shape)
		{
			view_elements *= d;
		}
		if (view_elements != total_elements)
		{
			return nullptr;
		}
		for (size_t d = 0; d + 1 < shape.size(); ++d)
		{
			if (strides[d] != strides[d + 1] * shape[d + 1])
			{
				throw std::runtime_error("create_view requires contiguous tensor storage");
			}
		}
		std::vector<size_t> new_strides(new_shape.size(), 1);
		for (int i = static_cast<int>(new_shape.size()) - 2; i >= 0; --i)
		{
			new_strides[i] = new_strides[i + 1] * new_shape[i + 1];
		}
		auto root_owner = storage_owner ? storage_owner : shared_from_this();
		return std::make_shared<TensorImplementation>(
		    new_shape, new_strides, data_pointer, device, data_type, std::move(root_owner));
	}

	std::shared_ptr<TensorImplementation> transpose_matrix(size_t dim0, size_t dim1)
	{
		if (dim0 >= shape.size() || dim1 >= shape.size())
		{
			return nullptr;
		}
		std::vector<size_t> transposed_shape = shape;
		std::vector<size_t> transposed_strides = strides;
		std::swap(transposed_shape[dim0], transposed_shape[dim1]);
		std::swap(transposed_strides[dim0], transposed_strides[dim1]);
		auto root_owner = storage_owner ? storage_owner : shared_from_this();
		return std::make_shared<TensorImplementation>(transposed_shape,
		                                              transposed_strides,
		                                              data_pointer,
		                                              device,
		                                              data_type,
		                                              std::move(root_owner));
	}

private:
	void compute_strides()
	{
		total_elements = 1;
		for (size_t d : shape)
		{
			total_elements *= d;
		}
		strides.resize(shape.size(), 1);
		if (!shape.empty())
		{
			strides.back() = 1;
			for (int i = static_cast<int>(shape.size()) - 2; i >= 0; --i)
			{
				strides[i] = strides[i + 1] * shape[i + 1];
			}
		}
	}

	void allocate_storage()
	{
		size_t element_size = (data_type == DataType::Float32) ? sizeof(float) : sizeof(uint16_t);
		size_t total_bytes = total_elements * element_size;
		if (total_bytes == 0)
		{
			data_pointer = nullptr;
			return;
		}
		if (device == DeviceType::CPU)
		{
			data_pointer = new char[total_bytes];
			std::fill(static_cast<char*>(data_pointer),
			          static_cast<char*>(data_pointer) + total_bytes,
			          0);
		}
		else if (device == DeviceType::CUDA)
		{
			data_pointer = allocate_device_memory(total_bytes);
			if (data_pointer)
			{
				std::vector<char> zeros(total_bytes, 0);
				upload_device_buffer(data_pointer, zeros.data(), total_bytes);
			}
		}
	}
};

// Forward declaration of Tensor
class Tensor;

// Node recorded on the reverse-mode computational tape
struct TapeNode
{
	std::string operation_name;
	std::function<void()> backward_closure;
};

// Reverse-mode dynamic computational tape
class AutogradTape
{
public:
	static AutogradTape& get_instance()
	{
		static AutogradTape instance;
		return instance;
	}

	bool is_active() const
	{
		std::lock_guard<std::mutex> lock(tape_mutex);
		return recording_active;
	}

	void set_active(bool active)
	{
		std::lock_guard<std::mutex> lock(tape_mutex);
		recording_active = active;
		node_history.clear();
	}

	void record_tape_node(TapeNode node)
	{
		std::lock_guard<std::mutex> lock(tape_mutex);
		if (recording_active)
		{
			node_history.push_back(std::move(node));
		}
	}

	void execute_backward_pass()
	{
		std::vector<TapeNode> pending_nodes;
		{
			std::lock_guard<std::mutex> lock(tape_mutex);
			if (node_history.empty())
			{
				return;
			}
			pending_nodes.swap(node_history);
		}
		for (int i = static_cast<int>(pending_nodes.size()) - 1; i >= 0; --i)
		{
			if (pending_nodes[static_cast<size_t>(i)].backward_closure)
			{
				pending_nodes[static_cast<size_t>(i)].backward_closure();
			}
		}
	}

	void clear_tape()
	{
		std::lock_guard<std::mutex> lock(tape_mutex);
		node_history.clear();
	}

private:
	mutable std::mutex tape_mutex;
	bool recording_active = false;
	std::vector<TapeNode> node_history;
};

// Lightweight value-type Tensor handle
class Tensor
{
public:
	std::shared_ptr<TensorImplementation> implementation;
	bool requires_grad = false;

	Tensor() = default;

	explicit Tensor(std::shared_ptr<TensorImplementation> impl, bool req_grad = false)
	    : implementation(std::move(impl)), requires_grad(req_grad)
	{
	}

	std::shared_ptr<TensorImplementation> grad() const
	{
		return implementation ? implementation->gradient : nullptr;
	}

	void set_gradient(const Tensor& g) const
	{
		if (implementation && g.implementation)
		{
			implementation->gradient = g.implementation;
		}
	}

	static Tensor create_tensor(std::vector<size_t> shape,
	                            DeviceType dev = DeviceType::CPU,
	                            bool req_grad = false)
	{
		auto impl = std::make_shared<TensorImplementation>(std::move(shape), dev);
		return Tensor(impl, req_grad);
	}

	static Tensor create_from_vector(const std::vector<float>& values,
	                                 std::vector<size_t> shape,
	                                 DeviceType dev = DeviceType::CPU,
	                                 bool req_grad = false)
	{
		auto impl = std::make_shared<TensorImplementation>(shape, DeviceType::CPU);
		if (!values.empty() && impl->data_as_float())
		{
			const size_t copy_elements = std::min(values.size(), impl->total_elements);
			std::copy(values.begin(), values.begin() + copy_elements, impl->data_as_float());
		}
		if (dev == DeviceType::CUDA)
		{
			auto cuda_impl = std::make_shared<TensorImplementation>(shape, DeviceType::CUDA);
			upload_device_buffer(cuda_impl->data_pointer,
			                     impl->data_as_float(),
			                     impl->total_elements * sizeof(float));
			return Tensor(cuda_impl, req_grad);
		}
		return Tensor(impl, req_grad);
	}

	const std::vector<size_t>& shape() const
	{
		return implementation->shape;
	}

	const std::vector<size_t>& strides() const
	{
		return implementation->strides;
	}

	size_t num_elements() const
	{
		return implementation ? implementation->total_elements : 0;
	}

	DeviceType device() const
	{
		return implementation ? implementation->device : DeviceType::CPU;
	}

	float* data_ptr()
	{
		return implementation ? implementation->data_as_float() : nullptr;
	}

	const float* data_ptr() const
	{
		return implementation ? implementation->data_as_float() : nullptr;
	}

	Tensor create_view(const std::vector<size_t>& new_shape) const
	{
		if (!implementation)
			return Tensor();
		auto view_impl = implementation->create_view(new_shape);
		return Tensor(view_impl, requires_grad);
	}

	Tensor transpose_matrix(size_t dim0, size_t dim1) const
	{
		if (!implementation)
			return Tensor();
		auto transp_impl = implementation->transpose_matrix(dim0, dim1);
		return Tensor(transp_impl, requires_grad);
	}

	void accumulate_gradient(const Tensor& incoming_grad) const
	{
		if (!requires_grad || !incoming_grad.implementation || !implementation)
		{
			return;
		}
		if (incoming_grad.num_elements() != num_elements())
		{
			throw std::runtime_error("accumulate_gradient element count mismatch");
		}
		if (!implementation->gradient)
		{
			implementation->gradient =
			    std::make_shared<TensorImplementation>(shape(), device(), DataType::Float32);
		}
		const std::vector<float> incoming_values =
		    incoming_grad.implementation->read_float_values();
		std::vector<float> current_values = implementation->gradient->read_float_values();
		const size_t elements = num_elements();
		for (size_t i = 0; i < elements; ++i)
		{
			current_values[i] += incoming_values[i];
		}
		implementation->gradient->write_contiguous_values(current_values);
	}

	void backward() const
	{
		if (!implementation)
			return;
		if (!implementation->gradient)
		{
			implementation->gradient =
			    std::make_shared<TensorImplementation>(shape(), device(), DataType::Float32);
			std::vector<float> ones(num_elements(), 1.0f);
			implementation->gradient->write_contiguous_values(ones);
		}
		AutogradTape::get_instance().execute_backward_pass();
	}
};

// ─────────────────────────────────────────────────────────────────────────────
// ATen Dispatcher Operations
// ─────────────────────────────────────────────────────────────────────────────

inline Tensor tensor_matmul(const Tensor& a, const Tensor& b)
{
	if (!a.implementation || !b.implementation)
	{
		throw std::runtime_error("tensor_matmul requires initialized tensors");
	}
	if (a.device() != b.device())
	{
		throw std::runtime_error("tensor_matmul device mismatch");
	}
	if (a.shape().size() != 2 || b.shape().size() != 2)
	{
		throw std::runtime_error("tensor_matmul requires 2D matrices");
	}
	size_t M = a.shape()[0];
	size_t K = a.shape()[1];
	size_t K2 = b.shape()[0];
	size_t N = b.shape()[1];
	if (K != K2)
	{
		throw std::runtime_error("tensor_matmul dimension mismatch");
	}

	const std::vector<float> a_vals = a.implementation->read_float_values();
	const std::vector<float> b_vals = b.implementation->read_float_values();
	std::vector<float> c_vals(M * N, 0.0f);

	for (size_t i = 0; i < M; ++i)
	{
		for (size_t j = 0; j < N; ++j)
		{
			float sum = 0.0f;
			for (size_t k = 0; k < K; ++k)
			{
				sum += a_vals[i * K + k] * b_vals[k * N + j];
			}
			c_vals[i * N + j] = sum;
		}
	}

	Tensor result =
	    Tensor::create_from_vector(c_vals, {M, N}, a.device(), a.requires_grad || b.requires_grad);

	if (AutogradTape::get_instance().is_active() && (a.requires_grad || b.requires_grad))
	{
		TapeNode node;
		node.operation_name = "tensor_matmul";
		node.backward_closure = [a, b, result]() mutable
		{
			if (!result.grad())
				return;
			const std::vector<float> dL_dC = result.grad()->read_float_values();
			size_t M_dim = a.shape()[0];
			size_t K_dim = a.shape()[1];
			size_t N_dim = b.shape()[1];

			if (a.requires_grad)
			{
				// dA = dC * B^T -> [M, N] * [N, K] = [M, K]
				const std::vector<float> b_data = b.implementation->read_float_values();
				std::vector<float> da_vals(M_dim * K_dim, 0.0f);
				for (size_t i = 0; i < M_dim; ++i)
				{
					for (size_t k = 0; k < K_dim; ++k)
					{
						float sum = 0.0f;
						for (size_t j = 0; j < N_dim; ++j)
						{
							sum += dL_dC[i * N_dim + j] * b_data[k * N_dim + j];
						}
						da_vals[i * K_dim + k] = sum;
					}
				}
				Tensor grad_a =
				    Tensor::create_from_vector(da_vals, {M_dim, K_dim}, a.device(), false);
				a.accumulate_gradient(grad_a);
			}

			if (b.requires_grad)
			{
				// dB = A^T * dC -> [K, M] * [M, N] = [K, N]
				const std::vector<float> a_data = a.implementation->read_float_values();
				std::vector<float> db_vals(K_dim * N_dim, 0.0f);
				for (size_t k = 0; k < K_dim; ++k)
				{
					for (size_t j = 0; j < N_dim; ++j)
					{
						float sum = 0.0f;
						for (size_t i = 0; i < M_dim; ++i)
						{
							sum += a_data[i * K_dim + k] * dL_dC[i * N_dim + j];
						}
						db_vals[k * N_dim + j] = sum;
					}
				}
				Tensor grad_b =
				    Tensor::create_from_vector(db_vals, {K_dim, N_dim}, b.device(), false);
				b.accumulate_gradient(grad_b);
			}
		};
		AutogradTape::get_instance().record_tape_node(std::move(node));
	}

	return result;
}

inline Tensor tensor_add(const Tensor& a, const Tensor& b)
{
	if (!a.implementation || !b.implementation)
	{
		throw std::runtime_error("tensor_add requires initialized tensors");
	}
	if (a.device() != b.device())
	{
		throw std::runtime_error("tensor_add device mismatch");
	}
	if (a.shape().empty() || b.shape().empty())
	{
		throw std::runtime_error("tensor_add requires non-empty shapes");
	}
	size_t elements = a.num_elements();
	size_t last_dim = a.shape().back();
	bool is_broadcast_bias =
	    (b.num_elements() == last_dim) &&
	    (b.shape().size() == 1 || (b.shape().size() == 2 && b.shape()[0] == 1));
	if (!is_broadcast_bias && a.shape() != b.shape())
	{
		throw std::runtime_error("tensor_add dimension mismatch");
	}

	const std::vector<float> a_vals = a.implementation->read_float_values();
	const std::vector<float> b_vals = b.implementation->read_float_values();
	std::vector<float> c_vals(elements, 0.0f);

	for (size_t i = 0; i < elements; ++i)
	{
		float b_val = is_broadcast_bias ? b_vals[i % last_dim] : b_vals[i];
		c_vals[i] = a_vals[i] + b_val;
	}

	Tensor result = Tensor::create_from_vector(
	    c_vals, a.shape(), a.device(), a.requires_grad || b.requires_grad);

	if (AutogradTape::get_instance().is_active() && (a.requires_grad || b.requires_grad))
	{
		TapeNode node;
		node.operation_name = "tensor_add";
		node.backward_closure = [a, b, result, is_broadcast_bias, last_dim]() mutable
		{
			if (!result.grad())
				return;
			const std::vector<float> dL_dC = result.grad()->read_float_values();

			if (a.requires_grad)
			{
				Tensor grad_a = Tensor::create_from_vector(dL_dC, a.shape(), a.device(), false);
				a.accumulate_gradient(grad_a);
			}

			if (b.requires_grad)
			{
				if (is_broadcast_bias)
				{
					std::vector<float> gb_vals(last_dim, 0.0f);
					size_t total = result.num_elements();
					for (size_t i = 0; i < total; ++i)
					{
						gb_vals[i % last_dim] += dL_dC[i];
					}
					Tensor grad_b =
					    Tensor::create_from_vector(gb_vals, b.shape(), b.device(), false);
					b.accumulate_gradient(grad_b);
				}
				else
				{
					Tensor grad_b = Tensor::create_from_vector(dL_dC, b.shape(), b.device(), false);
					b.accumulate_gradient(grad_b);
				}
			}
		};
		AutogradTape::get_instance().record_tape_node(std::move(node));
	}

	return result;
}

inline Tensor tensor_scale(const Tensor& a, float factor)
{
	if (!a.implementation)
	{
		throw std::runtime_error("tensor_scale requires initialized tensor");
	}
	const std::vector<float> a_vals = a.implementation->read_float_values();
	size_t total = a.num_elements();
	std::vector<float> c_vals(total, 0.0f);

	for (size_t i = 0; i < total; ++i)
	{
		c_vals[i] = a_vals[i] * factor;
	}

	Tensor result = Tensor::create_from_vector(c_vals, a.shape(), a.device(), a.requires_grad);

	if (AutogradTape::get_instance().is_active() && a.requires_grad)
	{
		TapeNode node;
		node.operation_name = "tensor_scale";
		node.backward_closure = [a, result, factor]() mutable
		{
			if (!result.grad())
				return;
			const std::vector<float> dL_dC = result.grad()->read_float_values();
			size_t total_elements = a.num_elements();
			std::vector<float> ga_vals(total_elements, 0.0f);
			for (size_t i = 0; i < total_elements; ++i)
			{
				ga_vals[i] = dL_dC[i] * factor;
			}
			Tensor grad_a = Tensor::create_from_vector(ga_vals, a.shape(), a.device(), false);
			a.accumulate_gradient(grad_a);
		};
		AutogradTape::get_instance().record_tape_node(std::move(node));
	}

	return result;
}

#endif // TENSOR_HPP
