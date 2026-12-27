# `backward_pass.cuh`

- **Path:** `core/src/CUDA/kernel/backward_pass.cuh`
- **Role:** `extern "C" CUDA_API` declarations for backward passes, embedding scatter, loss evaluation, attention/SwiGLU backward, and global AdamW.

## Exported Functions
- `backward_pass`: linear-only backward (no embeddings).
- `backward_pass_with_embeddings`: optional tied-embedding CE loss, scatter, deferred/accumulated updates, and `gradient_scale`.
- `backward_scatter_embeddings`: scatters `d_dx` into embedding rows (optional AdamW or accumulate-only).
- `evaluate_sequence_loss`: mean cross-entropy loss across `sequence_length` without weight updates.
- `fused_causal_backward`: causal MHA backward producing `grad_query`, `grad_key`, `grad_value`.
- `swiglu_backward`: declared here, implemented in `swiglu.cu`.
- `transformer_backward_block`: Pre-Norm transformer block backward with optional gradient accumulation and `advance_step`.
- `apply_global_adamw`: global L2-clipped AdamW across embeddings and all transformer layers.

## Includes
- `../util/gpu_types.cuh`.
