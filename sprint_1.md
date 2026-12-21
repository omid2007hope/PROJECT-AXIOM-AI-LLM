Sprint 1 — Fix Chat Runtime & Inference Speed (INF-01..08, CUDA-01)

Kill the 4.7s TTFT & 110 t/s collapse: Add KV prefix caching + batched prompt prefill (M = uncached_len) and rewrite cached_attention_step (Split-K FlashDecoding + uint4 loads) + M=1 GEMV.
Fix chat behavior bugs: Wire atomic <|im_start|>/<|im_end|> prompts in main.cpp:740, trim history by token count (staying inside the 1,024-token RoPE horizon), lift step_index >= 4 → step_index >= 1 in interface.cpp:462 so 1-token answers ("4") can stop, add stop sequences, and nudge repetition_penalty to 1.09f.
Stop wasting 6.45 GB VRAM: Skip allocating FP32 AdamW states during [1] Chat and release training state after bulk training finishes.
