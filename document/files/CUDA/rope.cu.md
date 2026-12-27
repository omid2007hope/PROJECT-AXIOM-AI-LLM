# `rope.cu`

- **Path:** `core/src/CUDA/kernel/rope.cu`
- **Role:** In-place Rotary Position Embedding (RoPE) kernels for BF16 forward and FP32 inverse backward on Q/K tensors.

## Key Implementation Details
- Single templated kernel `rope_rotate_kernel<ScalarT, Sign>` handles both forward (`__nv_bfloat16`, `Sign=+1`) and inverse backward (`float`, `Sign=-1`).
- Computes `angle = pos / pow(rope_theta, 2 * pair_idx / head_dim)` and rotates pairs `(i, i + head_dim/2)` via `__sincosf`.
- Validates `head_dim >= 2 && (head_dim & 1) == 0`.

## Functions
- **Helpers:** `load_scalar` / `store_scalar` overloads for `__nv_bfloat16` and `float`.
- **Kernel:** `rope_rotate_kernel<ScalarT, Sign>`.
- **Exported API:**
  - `launch_rope_inplace_bf16`: forward BF16 RoPE with optional per-token `d_pos`.
  - `rotate_single_position`: forward BF16 RoPE for 1 token at `token_position` (`forward_pass.cu`).
  - `launch_rope_sequence`: forward BF16 RoPE for positions `0..num_tokens-1` (`forward_pass.cu`).
  - `launch_rope_backward`: inverse FP32 RoPE on Q/K grads (`backward_pass.cu`).
