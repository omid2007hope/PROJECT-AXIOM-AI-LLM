# `cuda_utils.cuh`

- **Path:** `core/src/CUDA/util/cuda_utils.cuh`
- **Role:** Minimal CUDA error-checking helper and macro.

## Contents
- `cuda_check(cudaError_t err, const char* file, int line)`: logs `cudaGetErrorString(err)` to `stderr` with file/line on failure; returns `bool`.
- `CUDA_CHECK(call)`: macro forwarding `__FILE__` and `__LINE__` to `cuda_check`.
