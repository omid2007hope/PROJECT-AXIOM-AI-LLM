# `gpu_kernel.cuh`

- **Path:** `core/src/CUDA/util/gpu_kernel.cuh`
- **Role:** Minimal 1D launch-grid helper struct.

## Contents
- `struct Grid`: holds `thread` (256), `block` (`ceil(output_dim / 256)`), and `index` (0).
