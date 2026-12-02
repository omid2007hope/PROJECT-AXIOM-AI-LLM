<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# `core/include/tensor.hpp`

[View Source](../../../core/include/tensor.hpp) | **Lines:** `675` | **Language / Standard:** `C++23` (Header) | **Subsystem:** Tensor Storage, Strided Views, Dispatch Metadata & Reverse-Mode Autograd

> Updated as of 2nd December 2026.

---

## 1. Purpose & Architectural Role

- **What it is:** A header-only tensor runtime, dispatch bitset, reference-counted CPU/CUDA storage wrapper, and dynamic reverse-mode computational tape (`AutogradTape` + `Tensor` + ATen-style differentiable operations).
- **What it does:** Represents multi-dimensional `Float32` and `BFloat16` tensors on `DeviceType::CPU` or `DeviceType::CUDA`; creates zero-copy reshaped views (`create_view`) and arbitrary axis-swapped strided views (`transpose_matrix`); computes strided linear-to-physical offsets; executes host/device transfers; records differentiable operations onto a thread-safe singleton tape (`AutogradTape`); and propagates reverse-mode gradients through `tensor_matmul`, `tensor_add`, and `tensor_scale`.
- **How it works:** `Tensor` acts as a lightweight copyable value handle wrapping `std::shared_ptr<TensorImplementation>` and a `requires_grad` flag. `TensorImplementation` inherits `std::enable_shared_from_this<TensorImplementation>` so non-owning views (`owns_memory = false`) retain a `storage_owner` pointer keeping the underlying host (`new char[]`) or CUDA (`allocate_device_memory`) buffer alive after parent `Tensor` handles go out of scope. Forward ops validate device/shape constraints, pull logical values in row-major order via `read_float_values()`, execute math on host, materialize outputs via `Tensor::create_from_vector`, and push backward closures onto `AutogradTape` when recording is active.
- **Why it exists:** Supplies a clean, standalone ATen-style tensor and reverse-mode autograd substrate with zero external ML framework dependencies (`PyTorch`/`libtorch`), used for unit-verifying zero-copy strided views, non-contiguous transposition parity, and analytical reverse-mode gradient accumulation (`core/test/test_ai.cpp`).

---

## 2. Dependencies & Includes

- **Include Guard:** `TENSOR_HPP` (`#ifndef TENSOR_HPP` / `#define TENSOR_HPP` / `#endif // TENSOR_HPP`)
- **System / Standard Headers:**
  - `<algorithm>` — `std::min`, `std::copy`, `std::fill`, `std::swap`
  - `<cmath>` — included standard math header
  - `<cstddef>` — `size_t`, `std::ptrdiff_t`
  - `<cstdint>` — `uint8_t`, `uint16_t`, `uint32_t`
  - `<functional>` — `std::function<void()>` for `TapeNode::backward_closure`
  - `<memory>` — `std::shared_ptr`, `std::make_shared`, `std::enable_shared_from_this`
  - `<mutex>` — `std::mutex`, `std::lock_guard` in `AutogradTape`
  - `<numeric>` — included numeric algorithms header
  - `<stdexcept>` — `std::runtime_error`
  - `<string>` — `std::string`
  - `<vector>` — `std::vector`
- **Project / CUDA C-ABI Headers:**
  - `"../src/CUDA/util/memory_allocation.cuh"` ([memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh)) — provides `allocate_device_memory`, `free_device_memory`, `upload_device_buffer`, and `download_device_buffer`.
  - `"config.hpp"` ([config.hpp](../../../core/include/config.hpp)) — included project configuration header.

---

## 3. Constants, Macros, Types & Data Structures

### Include Guard Macro

| Macro | Purpose | Scope |
| :--- | :--- | :--- |
| `TENSOR_HPP` | Prevents multiple inclusion of `core/include/tensor.hpp`. | File-wide (`lines 14–15`, `675`) |

### Enumerations (lines 34–38)

- **`enum class DeviceType : uint8_t`** (line 34):
  - `CPU = 0` — Host memory backing (`new char[]`).
  - `CUDA = 1` — Device memory backing (`allocate_device_memory` / `free_device_memory`).
- **`enum class DataType : uint8_t`** (line 35):
  - `Float32 = 0` — 32-bit IEEE float (`sizeof(float)` bytes/element).
  - `BFloat16 = 1` — 16-bit brain floating-point storage (`sizeof(uint16_t)` bytes/element).
- **`enum class DispatchKey : uint32_t`** (line 38):
  - `CPU = 1 << 0` (`1`)
  - `CUDA = 1 << 1` (`2`)
  - `Autograd = 1 << 2` (`4`)

### `class DispatchKeySet` (lines 41–65)

Immutable bitset representing active `DispatchKey` routing flags.

| Member | Visibility | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- |
| `mask` | `private` | `uint32_t` | `0` | Bitwise combination of active `DispatchKey` flags. |

### `class TensorImplementation` (lines 87–291)

Inherits `public std::enable_shared_from_this<TensorImplementation>`. Holds buffer ownership, shape/stride metadata, view retention, and attached gradient storage.

| Member | Visibility | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- |
| `shape` | `public` | `std::vector<size_t>` | `{}` | Dimension extents. |
| `strides` | `public` | `std::vector<size_t>` | `{}` | Element-count strides per axis. |
| `total_elements` | `public` | `size_t` | `0` | Product of `shape` dimensions (`1` when `shape` is empty in constructor). |
| `device` | `public` | `DeviceType` | `DeviceType::CPU` | Residency device of `data_pointer`. |
| `data_type` | `public` | `DataType` | `DataType::Float32` | Element storage precision. |
| `data_pointer` | `public` | `void*` | `nullptr` | Raw host or CUDA device pointer. |
| `owns_memory` | `public` | `bool` | `true` | `true` if this instance frees `data_pointer` in its destructor; `false` for non-owning views. |
| `storage_owner` | `public` | `std::shared_ptr<TensorImplementation>` | `nullptr` | Root owning storage retained by views/transposes to prevent use-after-free. |
| `gradient` | `public` | `std::shared_ptr<TensorImplementation>` | `nullptr` | Accumulated reverse-mode gradient storage (`Float32`). |

### `struct TapeNode` (lines 297–300)

Node appended to `AutogradTape` for each differentiable operation.

| Member | Type | Description |
| :--- | :--- | :--- |
| `operation_name` | `std::string` | Diagnostic operation name (`"tensor_matmul"`, `"tensor_add"`, `"tensor_scale"`). |
| `backward_closure` | `std::function<void()>` | Captured reverse-mode callback computing input gradients from output `.grad()`. |

### `class AutogradTape` (lines 303–353)

Process-wide reverse-mode dynamic computational tape singleton.

| Member | Visibility | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- |
| `tape_mutex` | `private` | `mutable std::mutex` | — | Synchronizes access to `recording_active` and `node_history`. |
| `recording_active` | `private` | `bool` | `false` | Controls whether `record_tape_node` retains incoming operations. |
| `node_history` | `private` | `std::vector<TapeNode>` | `{}` | Ordered log of recorded forward operations. |

### `class Tensor` (lines 356–475)

Copyable value-type handle referencing a `TensorImplementation` (forward-declared at line 294).

| Member | Visibility | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- |
| `implementation` | `public` | `std::shared_ptr<TensorImplementation>` | `nullptr` | Shared pointer to underlying tensor state and storage. |
| `requires_grad` | `public` | `bool` | `false` | Enables gradient accumulation and autograd tape recording for this handle. |

---

## 4. Functions, Methods & Kernels Reference

> Note: This header defines all classes and free ATen dispatcher functions inline; it contains no CUDA device kernels.

### `DispatchKeySet` Methods (lines 43–61)

1. **`constexpr DispatchKeySet()`** (line 43) — Initializes `mask` to `0`.
2. **`constexpr explicit DispatchKeySet(DispatchKey key)`** (line 44) — Initializes `mask` to `static_cast<uint32_t>(key)`.
3. **`constexpr explicit DispatchKeySet(uint32_t initial_mask)`** (line 45) — Initializes `mask` directly from `initial_mask`.
4. **`bool has_key(DispatchKey key) const`** (lines 47–49) — Returns `(mask & static_cast<uint32_t>(key)) != 0`.
5. **`DispatchKeySet add_key(DispatchKey key) const`** (lines 51–53) — Returns a new `DispatchKeySet` with `key`'s bit set (`mask` bitwise-OR `static_cast<uint32_t>(key)`).
6. **`DispatchKeySet remove_key(DispatchKey key) const`** (lines 55–57) — Returns a new `DispatchKeySet` with `key`'s bit cleared (`mask & ~static_cast<uint32_t>(key)`).
7. **`uint32_t raw_mask() const`** (lines 59–61) — Returns `mask` as `uint32_t`.

### Strided Offset Helper (lines 67–84)

8. **`inline size_t compute_strided_offset(size_t linear_index, const std::vector<size_t>& dimensions, const std::vector<size_t>& tensor_strides)`** (lines 67–84)
   - **Parameters:** `linear_index` (row-major logical element index), `dimensions` (`shape`), `tensor_strides` (`strides`).
   - **Returns:** `size_t` physical element offset in the backing buffer.
   - **Control Flow & Guards:**
     - If `dimensions.empty() || dimensions.size() != tensor_strides.size()`, returns `linear_index` directly.
     - Iterates axes backwards (`d = size() - 1` down to `0`): if `dimensions[d] == 0`, returns `0` immediately (avoiding modulo-by-zero); otherwise extracts `coord = linear_index % extent`, updates `linear_index /= extent`, and accumulates `offset += coord * tensor_strides[d]`.

### `TensorImplementation` Methods (lines 99–290)

9. **Deleted Copy Operations (`lines 99–100`):** `TensorImplementation(const TensorImplementation&) = delete;` and `TensorImplementation& operator=(const TensorImplementation&) = delete;` prevent duplicating raw `data_pointer` ownership.
10. **`TensorImplementation(std::vector<size_t> dims, DeviceType dev = DeviceType::CPU, DataType dtype = DataType::Float32)`** (lines 102–108)
    - Owning constructor: moves `dims` into `shape`, sets `device`, `data_type`, `owns_memory(true)`, then runs `compute_strides()` and `allocate_storage()`.
11. **`TensorImplementation(std::vector<size_t> dims, std::vector<size_t> custom_strides, void* shared_data, DeviceType dev, DataType dtype, std::shared_ptr<TensorImplementation> owner = nullptr)`** (lines 111–128)
    - Non-owning view constructor: moves `dims` and `custom_strides`, sets `data_pointer(shared_data)`, `owns_memory(false)`, retains `storage_owner(std::move(owner))`, and sets `total_elements` to the product of `shape` extents.
12. **`~TensorImplementation()`** (lines 130–139)
    - If `owns_memory && data_pointer`: deletes `static_cast<char*>(data_pointer)` on `DeviceType::CPU` or calls `free_device_memory(data_pointer)` on `DeviceType::CUDA`, then clears `data_pointer = nullptr`.
13. **`float* data_as_float()`** (lines 141–149)
    - Throws `std::runtime_error("Tensor data_as_float requires Float32 storage")` if `data_type != DataType::Float32`.
    - Throws `std::runtime_error("Cannot dereference CUDA tensor pointer on host")` if `device != DeviceType::CPU`.
    - Returns `static_cast<float*>(data_pointer)`.
14. **`const float* data_as_float() const`** (lines 151–159)
    - Const overload enforcing the exact same `Float32` and `CPU` guards.
15. **`size_t backing_element_span() const`** (lines 161–175)
    - If `storage_owner` is non-null, recurses into `storage_owner->backing_element_span()`.
    - Returns `total_elements` if `total_elements == 0 || shape.empty()`.
    - Otherwise computes `1 + sum_d ((shape[d] - 1) * strides[d])` (the inclusive span of elements required to cover the largest reachable strided offset).
16. **`std::vector<float> read_float_values() const`** (lines 177–201)
    - Throws `std::runtime_error("Tensor read_float_values requires Float32 storage")` if `data_type != DataType::Float32`.
    - Returns zero-initialized `std::vector<float>(total_elements, 0.0f)` if `total_elements == 0 || !data_pointer`.
    - On `DeviceType::CPU`: reads `raw[compute_strided_offset(i, shape, strides)]` for `i in [0, total_elements)`.
    - On `DeviceType::CUDA`: computes `span = backing_element_span()`, downloads `span * sizeof(float)` bytes into `host_backing` via `download_device_buffer(...)` (throwing `std::runtime_error("Failed to download CUDA tensor to host")` on failure), and unpacks logical values via `compute_strided_offset`.
17. **`void write_contiguous_values(const std::vector<float>& values)`** (lines 203–217)
    - Throws `std::runtime_error("Tensor write_contiguous_values requires Float32 storage")` if `data_type != DataType::Float32`.
    - Returns early if `total_elements == 0 || !data_pointer`.
    - Copies `count = std::min(values.size(), total_elements)` elements via `std::copy` on `CPU`, or uploads `count * sizeof(float)` bytes via `upload_device_buffer` on `CUDA` (throwing `std::runtime_error("Failed to upload host values to CUDA tensor")` on failure).
18. **`std::shared_ptr<TensorImplementation> create_view(const std::vector<size_t>& new_shape)`** (lines 219–239)
    - Computes `view_elements` product; returns `nullptr` if `view_elements != total_elements`.
    - Checks row-major contiguity (`strides[d] == strides[d + 1] * shape[d + 1]` for all `d` with `d + 1 < shape.size()`); throws `std::runtime_error("create_view requires contiguous tensor storage")` if non-contiguous.
    - Computes row-major `new_strides` from `new_shape`, resolves `root_owner = storage_owner ? storage_owner : shared_from_this()`, and constructs a non-owning `std::shared_ptr<TensorImplementation>`.
19. **`std::shared_ptr<TensorImplementation> transpose_matrix(size_t dim0, size_t dim1)`** (lines 241–253)
    - Returns `nullptr` if `dim0 >= shape.size() || dim1 >= shape.size()`.
    - Copies `shape` and `strides`, swaps entries at `dim0` and `dim1` in both vectors, resolves `root_owner = storage_owner ? storage_owner : shared_from_this()`, and constructs a non-owning `std::shared_ptr<TensorImplementation>`.
20. **`private: void compute_strides()`** (lines 256–268)
    - Computes `total_elements` as product of `shape`, resizes `strides` to `shape.size()` filled with `1`, sets `strides.back() = 1` when `!shape.empty()`, and fills `strides[i] = strides[i + 1] * shape[i + 1]` for `i = shape.size() - 2` down to `0`.
21. **`private: void allocate_storage()`** (lines 270–290)
    - Selects `element_size = (data_type == DataType::Float32) ? sizeof(float) : sizeof(uint16_t)` and computes `total_bytes = total_elements * element_size`.
    - If `total_bytes == 0`, sets `data_pointer = nullptr` and returns.
    - For `DeviceType::CPU`: allocates `new char[total_bytes]` and zero-fills with `std::fill`.
    - For `DeviceType::CUDA`: allocates `allocate_device_memory(total_bytes)` and, if non-null, uploads a `total_bytes`-sized zero vector via `upload_device_buffer`.

### `AutogradTape` Methods (lines 305–347)

22. **`static AutogradTape& get_instance()`** (lines 305–308) — Returns Meyers singleton `AutogradTape&`.
23. **`bool is_active() const`** (lines 310–313) — Locks `tape_mutex` and returns `recording_active`.
24. **`void set_active(bool active)`** (lines 315–319) — Locks `tape_mutex`, assigns `recording_active = active`, and calls `node_history.clear()`.
25. **`void record_tape_node(TapeNode node)`** (lines 321–326) — Locks `tape_mutex`; if `recording_active`, pushes `std::move(node)` into `node_history`.
26. **`void execute_backward_pass()`** (lines 328–342) — Locks `tape_mutex`; returns early if `node_history.empty()`; swaps `node_history` into local `pending_nodes` so the mutex is released before executing callbacks; iterates `pending_nodes` in reverse order (`size - 1` down to `0`) and invokes each non-empty `backward_closure()`.
27. **`void clear_tape()`** (lines 344–347) — Locks `tape_mutex` and calls `node_history.clear()`.

### `Tensor` Handle Methods (lines 361–474)

28. **`Tensor() = default`** (line 361) — Default constructor creating an empty `Tensor` (`implementation = nullptr`, `requires_grad = false`).
29. **`explicit Tensor(std::shared_ptr<TensorImplementation> impl, bool req_grad = false)`** (lines 363–364) — Wraps `impl` and sets `requires_grad`.
30. **`std::shared_ptr<TensorImplementation> grad() const`** (lines 366–368) — Returns `implementation ? implementation->gradient : nullptr`.
31. **`void set_gradient(const Tensor& g) const`** (lines 370–374) — Assigns `implementation->gradient = g.implementation` when both `implementation` and `g.implementation` are non-null.
32. **`static Tensor create_tensor(std::vector<size_t> shape, DeviceType dev = DeviceType::CPU, bool req_grad = false)`** (lines 376–381) — Constructs zero-initialized `Float32` storage on `dev` wrapped in a `Tensor`.
33. **`static Tensor create_from_vector(const std::vector<float>& values, std::vector<size_t> shape, DeviceType dev = DeviceType::CPU, bool req_grad = false)`** (lines 383–403) — Allocates a `CPU` `TensorImplementation`, copies `std::min(values.size(), impl->total_elements)` floats if `!values.empty() && impl->data_as_float()`, and if `dev == DeviceType::CUDA`, allocates a `CUDA` `TensorImplementation` and uploads `impl->total_elements * sizeof(float)` bytes via `upload_device_buffer` before returning it.
34. **`const std::vector<size_t>& shape() const`** (lines 405–407) — Returns `implementation->shape` (assumes `implementation != nullptr`).
35. **`const std::vector<size_t>& strides() const`** (lines 409–411) — Returns `implementation->strides` (assumes `implementation != nullptr`).
36. **`size_t num_elements() const`** (lines 413–415) — Returns `implementation ? implementation->total_elements : 0`.
37. **`DeviceType device() const`** (lines 417–419) — Returns `implementation ? implementation->device : DeviceType::CPU`.
38. **`float* data_ptr()`** (lines 421–423) — Returns `implementation ? implementation->data_as_float() : nullptr`.
39. **`const float* data_ptr() const`** (lines 425–427) — Const overload returning `implementation ? implementation->data_as_float() : nullptr`.
40. **`Tensor create_view(const std::vector<size_t>& new_shape) const`** (lines 429–434) — Returns `Tensor()` if `!implementation`; otherwise calls `implementation->create_view(new_shape)` and wraps it with `requires_grad`.
41. **`Tensor transpose_matrix(size_t dim0, size_t dim1) const`** (lines 436–441) — Returns `Tensor()` if `!implementation`; otherwise calls `implementation->transpose_matrix(dim0, dim1)` and wraps it with `requires_grad`.
42. **`void accumulate_gradient(const Tensor& incoming_grad) const`** (lines 443–462)
    - Returns immediately if `!requires_grad || !incoming_grad.implementation || !implementation`.
    - Throws `std::runtime_error("accumulate_gradient element count mismatch")` if `incoming_grad.num_elements() != num_elements()`.
    - Lazily allocates `implementation->gradient` on `device()` as `DataType::Float32` if null.
    - Reads `incoming_values` and `current_values` via `read_float_values()`, sums elementwise (`current_values[i] += incoming_values[i]`), and persists via `implementation->gradient->write_contiguous_values(current_values)`.
43. **`void backward() const`** (lines 464–474)
    - Returns early if `!implementation`.
    - If `!implementation->gradient`, creates `Float32` gradient storage matching `shape()` and `device()` and initializes all `num_elements()` entries to `1.0f` via `write_contiguous_values`.
    - Executes `AutogradTape::get_instance().execute_backward_pass()`.

### ATen Dispatcher Operations (lines 481–673)

44. **`inline Tensor tensor_matmul(const Tensor& a, const Tensor& b)`** (lines 481–569)
    - **Guards:** Throws `std::runtime_error` if `!a.implementation || !b.implementation`, `a.device() != b.device()`, `a.shape().size() != 2 || b.shape().size() != 2`, or inner dimensions mismatch (`a.shape()[1] != b.shape()[0]`).
    - **Forward:** Reads `a_vals` (`[M, K]`) and `b_vals` (`[K, N]`) via `read_float_values()` (honoring non-contiguous strides), computes `C[i, j] = sum_k A[i, k] * B[k, j]` on host, and constructs `result` via `Tensor::create_from_vector(c_vals, {M, N}, a.device(), a.requires_grad || b.requires_grad)`.
    - **Autograd Closure (`"tensor_matmul"`):** Recorded if `AutogradTape::get_instance().is_active() && (a.requires_grad || b.requires_grad)`. On backward (if `result.grad()` is non-null):
      - Reads `dL_dC` (`[M, N]`).
      - If `a.requires_grad`: computes $dA = dC \cdot B^\top$ (`[M, K]`) and invokes `a.accumulate_gradient(grad_a)`.
      - If `b.requires_grad`: computes $dB = A^\top \cdot dC$ (`[K, N]`) and invokes `b.accumulate_gradient(grad_b)`.

45. **`inline Tensor tensor_add(const Tensor& a, const Tensor& b)`** (lines 571–637)
    - **Guards:** Throws `std::runtime_error` if `!a.implementation || !b.implementation`, `a.device() != b.device()`, `a.shape().empty() || b.shape().empty()`, or `!is_broadcast_bias && a.shape() != b.shape()`.
    - **Broadcast Condition:** `is_broadcast_bias = (b.num_elements() == last_dim) && (b.shape().size() == 1 || (b.shape().size() == 2 && b.shape()[0] == 1))`, where `last_dim = a.shape().back()`.
    - **Forward:** Reads `a_vals` and `b_vals` via `read_float_values()`, computes `c_vals[i] = a_vals[i] + (is_broadcast_bias ? b_vals[i % last_dim] : b_vals[i])`, and creates `result` with `a.shape()`, `a.device()`, `a.requires_grad || b.requires_grad`.
    - **Autograd Closure (`"tensor_add"`):** Recorded if tape is active and either input requires grad. On backward (if `result.grad()` is non-null):
      - If `a.requires_grad`: passes `dL_dC` to `a.accumulate_gradient`.
      - If `b.requires_grad`: reduces `dL_dC` modulo `last_dim` (`gb_vals[i % last_dim] += dL_dC[i]`) when `is_broadcast_bias` is true, or passes `dL_dC` directly when shapes match, then calls `b.accumulate_gradient`.

46. **`inline Tensor tensor_scale(const Tensor& a, float factor)`** (lines 639–673)
    - **Guards:** Throws `std::runtime_error` if `!a.implementation`.
    - **Forward:** Reads `a_vals` via `read_float_values()`, multiplies each element by `factor`, and creates `result` with `a.shape()`, `a.device()`, `a.requires_grad`.
    - **Autograd Closure (`"tensor_scale"`):** Recorded if `AutogradTape::get_instance().is_active() && a.requires_grad`. On backward (if `result.grad()` is non-null), computes `ga_vals[i] = dL_dC[i] * factor` and calls `a.accumulate_gradient(grad_a)`.

---

## 5. Memory Lifecycle, Concurrency & Invariants

- **Storage & View Lifetime:**
  - Owning `TensorImplementation` objects allocate `new char[total_bytes]` (`DeviceType::CPU`) or `allocate_device_memory(total_bytes)` (`DeviceType::CUDA`, which calls `cudaMalloc` with `cudaMallocManaged` fallback in `memory_allocation.cu`), zero-initialized at creation and released deterministically in `~TensorImplementation()` when `owns_memory` is `true`.
  - Zero-byte shapes (`total_bytes == 0`) keep `data_pointer = nullptr` without allocating.
  - Non-owning views (`create_view`, `transpose_matrix`) set `owns_memory = false` and retain `storage_owner` pointing to the root owning `TensorImplementation` (resolved transitively via `storage_owner ? storage_owner : shared_from_this()`), keeping backing memory valid even after intermediate or parent `Tensor` handles expire. Because both methods call `shared_from_this()`, they require the `TensorImplementation` to already be managed by a `std::shared_ptr`.
- **Host/Device Execution Model:**
  - `data_as_float()` / `data_ptr()` forbid host dereferencing of `DeviceType::CUDA` or `DataType::BFloat16` buffers by throwing `std::runtime_error`.
  - `read_float_values()` handles arbitrary strided `CUDA` views by computing `backing_element_span()` on the root owner, downloading `span * sizeof(float)` bytes, and gathering logical elements with `compute_strided_offset`.
  - `tensor_matmul`, `tensor_add`, and `tensor_scale` perform computation on CPU vectors downloaded via `read_float_values()` and upload results back via `Tensor::create_from_vector`.
- **Autograd Tape & Concurrency:**
  - `AutogradTape` serializes `is_active()`, `set_active()`, `record_tape_node()`, `execute_backward_pass()`, and `clear_tape()` with `tape_mutex`. Calling `set_active(...)` clears `node_history`.
  - `execute_backward_pass()` swaps `node_history` into a local vector under the lock and runs closures unlocked, preventing re-entrant deadlocks while clearing the tape.
  - `Tensor` and `TensorImplementation` themselves have no internal mutexes; concurrent writes to `data_pointer` or `gradient` require external synchronization.
  - `Tensor::shape()` and `Tensor::strides()` dereference `implementation` directly and assume a non-null `implementation`.

---

## 6. Cross-References

- **Source File:** [tensor.hpp](../../../core/include/tensor.hpp)
- **CUDA Memory Allocation Backend:** [memory_allocation.cuh](../../../core/src/CUDA/util/memory_allocation.cuh), [memory_allocation.cu](../../../core/src/CUDA/util/memory_allocation.cu)
- **Configuration:** [config.hpp](../../../core/include/config.hpp)
- **Unit & Autograd Parity Tests:** [test_ai.cpp](../../../core/test/test_ai.cpp)
- **Architecture & Training Docs:** [03_MEMORY_HIERARCHY_AND_PCIE_DMA.md](../../03_MEMORY_HIERARCHY_AND_PCIE_DMA.md), [05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md](../../05_TRAINING_OPTIMIZER_AND_BACKPROPAGATION.md), [09_VERIFICATION_AND_TEST_SUITE.md](../../09_VERIFICATION_AND_TEST_SUITE.md)
- **Indexes:** [Files Index](../README.md) | [Documentation Index](../../00_INDEX.md)
