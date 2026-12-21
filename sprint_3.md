Sprint 3 — Rebalance Architecture & Harden Training (MDL-01..04, TRN-01..08, CUDA-02..07)

Shift from wide/shallow 4L × D=2048 (512:1, 47.6% dead vocab rows) to 12L × D=1024, FFN=3072, 16Q/4KV (4:1 GQA) with zero dead embedding rows.
Fix training math/reliability: rolling_loss EMA lag, document-level 256-window validation, per-epoch phase jitter, --seed wiring, crash-atomic + best-val checkpoints, weight_decay = 0.1f, and RMSNorm/allocator CUDA fixes.
