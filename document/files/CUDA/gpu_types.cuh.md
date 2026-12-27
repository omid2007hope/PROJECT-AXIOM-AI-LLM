# `gpu_types.cuh`

- **Path:** `core/src/CUDA/util/gpu_types.cuh`
- **Role:** Shared C-ABI GPU structs, telemetry enum, and `CUDA_API` DLL export/import macro. Uses `void*` so CPU translation units do not need `__nv_bfloat16` or CUDA headers.

## Structs & Enums
- `GpuPortion`: double-buffered token IDs, context windows, targets, `d_dx`, streams, `compute_done` events, persistent `d_hidden_state` / `d_loss_scalar` / `h_pinned_loss` / `loss_ready_event`.
- `GpuEmbeddings`: BF16 table + FP32 master, AdamW moments (`d_m`, `d_v`), learnable readout RMSNorm `final_scale` (+ master/moments/grad), `active_vocab_size`, `temperature`.
- `GpuWeights`: legacy weights/bias (+ master/moments), 7 transformer weight matrices (`Q, K, V, O, gate, up, down`) + masters + moments + lazy FP32 grad accumulators, pre-attn/pre-FFN RMSNorm scales, and MoE router/expert weights/masters/moments/grads.
- `TelemetrySlot`: enum (`telemetry_loss=0`, `telemetry_gradient_square=1`, `telemetry_nonfinite=2`, `telemetry_dead_output=3`, `telemetry_activation_square=4`, `telemetry_slot_count=5`).
- `GpuActivations`: `d_output`, `d_loss`, `d_inv_rms`, `d_probs`, `d_pred_id`, `d_dz`, non-blocking loss telemetry, transformer intermediates (`d_query..d_feedforward_scale`), MoE routing state, and persistent backward scratchpads.
- `GpuPagedCache`: `d_key_blocks`, `d_value_blocks`, `d_block_table`, `total_blocks`, `block_size`, `hidden_dimension`, `num_heads`.
- `GpuGraphExecution`: `graph`, `graph_exec`, `stream`, `device_step_counter`, `device_learning_rate`, `is_instantiated`, `launch_latency_ms`.

## Macros
- `CUDA_API`: `__declspec(dllexport)` when `BUILDING_CUDA_DLL` is defined, else `__declspec(dllimport)`.
