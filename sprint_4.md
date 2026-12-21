# Sprint 4 — Clean Base Pretrain → Stage-2 SFT Instruction Tuning (`SFT-02..04`)

> **Prerequisite:** `SFT-01` (atomic `[0..7]` chat control tokens + `AxiomTokenizer` + `AXVOCAB3`) is already **DONE** in `HEAD` (`3409bc11`). Complete Sprints 1–3 before running Stage-1 pretraining so you don't bake polluted data or wrong geometry into a multi-hour checkpoint.
> **Exit Gate:** Stage-1 Base Val Loss `< 2.10` (gap `< 0.25`) | Stage-2 SFT Val Loss `< 1.20` | `--eval` passes: explains C/C++ pointers clearly, writes compilable `"Hello, World!"` C++ code, answers `"2+2="` → `"4"`, and stops cleanly on `<|im_end|>`.

---

## 1. Stage 1 — Clean Base Pretraining (Knowledge & Syntax First)

### Why Separate Base vs. SFT?
Pretraining on `50M–150M+` clean tokens teaches the `12L × D=1024` GQA model C++/CUDA/CS knowledge, code structure, and English fluency. **Do not judge the base model on Q&A formatting**—judge it by **validation perplexity (`Val Loss < 2.10`)** and clean continuation quality.

### What & How
1. Lock your `AXVOCAB3` vocabulary by running `--bulk` on your purified Sprint-2 corpus (`core/asset_sample/text/`):
   ```powershell
   .\core\app.exe --bulk --epochs 3 --lr 3e-4 --weight-decay 0.1 --seed 1337
   ```
2. Monitor `Train Loss`, `Val Loss` (256 windows), and `Rolling` (fixed in Sprint 3).
3. Keep `weights_best.axiom` + `vocab.axiom` as your frozen Stage-1 Base checkpoint (copy/archive it as `weights_base.axiom` before starting Stage-2 SFT).

### Mentoring Tips & Pitfalls
- **Never regenerate `vocab.axiom` during SFT!** Stage-2 SFT **must** load the Stage-1 `vocab.axiom` with `preserve_vocabulary = true` and verify the exact `AXVOCAB3` checksum—otherwise every embedding row ID shifts and destroys the pretrained weights.

---

## 2. Per-Token Loss Masking (`d_loss_mask`) in CUDA Cross-Entropy (`SFT-02`)

### Why Naive SFT Without a Mask Fails
Without `d_loss_mask`, `compute_ce_tile_kernel` computes loss on user questions and system prompts, wasting capacity teaching the model to imitate user prompts and skewing gradients away from short, direct answers.

### Where
- `core/src/CUDA/kernel/backward_pass.cu:86–120, 192–199, 304–470` (`is_ignored_target`, `resolve_target_token`, `count_valid_targets`, `compute_ce_tile_kernel`, `evaluate_ce_tile_kernel`)
- `core/src/CUDA/util/gpu_types.cuh` (add `uint8_t* d_loss_mask[2]` to `GpuPortion`)
- `core/src/training.cpp:109–115, 594` (upload `d_loss_mask` alongside `d_token_ids`, pass to training & validation kernels)
- `core/include/optimizer.hpp:290–315` & `core/util/optimizer.cpp` (carry host `loss_mask` parallel to `context_token_ids`)

### What & How
1. **Add nullable `const uint8_t* __restrict__ loss_mask` to CUDA kernels:**
   - When `loss_mask == nullptr` (Stage-1 Pretraining), behavior is 100% unchanged with zero overhead.
   - Add device helper:
     ```cpp
     __device__ __forceinline__ bool is_masked_out(size_t global_s, const uint8_t* loss_mask) {
         return loss_mask != nullptr && loss_mask[global_s] == 0U;
     }
     ```
2. **CRITICAL — Nail the Off-by-One Target Alignment (`t + 1`):**
   - Look at `resolve_target_token` (`backward_pass.cu:192–199`): thread block `global_s` sits on **input** `token_ids[global_s]` and predicts **target** `token_ids[global_s + 1]`.
   - Therefore, `loss_mask[global_s]` **must be `1` when `token_ids[global_s + 1]` is an assistant token or the assistant's closing `<|im_end|>`/`<|end_of_turn|>`!**
   - Concrete trace:
     `[... user_tok, <|im_end|>, \n, <|im_start|>, <|assistance|>, \n, first_ans, ..., last_ans, <|im_end|>]`
     - Input `<|assistance|>` predicting `\n` → `mask = 0`
     - Input `\n` predicting `first_ans` → **`mask = 1`** (supervises first answer token!)
     - Input `last_ans` predicting `<|im_end|>` → **`mask = 1`** (supervises stop token so the model learns to stop!)
     - Input `<|im_end|>` predicting next `\n`/`<|im_start|>` → `mask = 0`
3. **Fix the denominator & skip wasted softmax work:**
   - Update `count_valid_targets` (`backward_pass.cu:304–337`) to count only positions where `!is_ignored_target(...) && !is_masked_out(k, loss_mask)`. Otherwise an 80% prompt / 20% answer window gets 5× smaller gradients!
   - Move the `is_ignored_target || is_masked_out` early exit **above** `compute_softmax_stats` (`backward_pass.cu:363`) so masked prompt rows skip the entire `vocab_size` softmax reduction for free (except when `global_s + 1 == S && pred_id_out != nullptr`).
   - Mirror the exact same `loss_mask` logic in `evaluate_ce_tile_kernel` (`backward_pass.cu:429`) and guard `valid_count == 0` windows cleanly.

### Mentoring Tips & Pitfalls
- **Unit test `d_loss_mask` before running SFT:** Create a 16-token synthetic window with `mask = [0,0,0,0,0,0,0,0, 1,1,1,1,1,1,1,1]`. Assert that `row_dz` for rows `0..7` is **exact `0.0f`** and rows `8..15` converge to `< 0.05` loss. This takes 2 minutes and prevents hours of silent SFT failure.

---

## 3. Build `--sft` Pipeline & Curated Instruction Dataset (`SFT-03`)

### Where
- `core/src/main.cpp` (CLI flags `--sft <path.jsonl>`, `--weights`, `--vocab`, `--lr 2e-5`, `--epochs 3`, plus menu `[5] SFT Instruction Tuning`)
- `core/util/parser.cpp:1020` (SFT JSONL loader + conversation packer)
- `core/tools/scripts/build_sft_dataset.py` (new script to assemble/validate the 15K–50K JSONL dataset)

### What & How
1. **Example-level conversation packing (no mid-answer cuts!):**
   - Unlike pretraining's flat 1024-stride slicing, SFT **must** keep `(prompt, answer)` pairs intact inside a 1024-token window (pad remaining tail with `PAD = 0`, which is auto-ignored, or pack whole short conversations separated by `<EOS>`).
   - Emit parallel `tokens[1025]` and `loss_mask[1024]` arrays per window, setting `loss_mask[pos - 1] = 1` strictly for assistant content tokens + closing `<|im_end|>`.
   - Mark the saved SFT checkpoint header with `is_sft_instruct = true` so `[1] Chat` automatically enables ChatML formatting.
2. **Curate a sharp 15,000–50,000 example SFT JSONL dataset:**
   - Format: `{"messages": [{"role": "system", "content": "..."}, {"role": "user", "content": "..."}, {"role": "assistant", "content": "..."}]}`.
   - Mix: (a) C / C++23 / CUDA / Systems Q&A with runnable fenced code blocks; (b) CS / Math / Algorithms concise explanations matching your pretraining books; (c) short direct-answer calibration (`2+2=` → `4`, hex/binary, short facts) so the model learns concise stopping; (d) 2–3 turn follow-ups.
   - Train with **low LR** (`2e-5` → `2e-6` cosine decay), `grad_accum = 16`, `2–3` epochs.

---

## 4. Behavioral Evaluation Harness (`SFT-04`)

### Where
- `core/tools/scripts/eval_axiom.py` (or `app.exe --eval`)

### What & How
- Run 30–50 fixed prompts deterministically (`T = 0.0` greedy + `T = 0.7`):
  - Conceptual C/C++ questions (`"what is a pointer in C++?"`)
  - Code generation (`"Give me a code which prints hello world"`) verified automatically with `g++ -fsyntax-only`
  - Short arithmetic (`"2+2="` → exact `"4"` + stop within `<= 3` tokens)
  - Multi-turn recall + Turn 1/2/3 TTFT & `tok/s` + `<|im_end|>` stop rate + distinct-3/4 n-gram loop score.

### How to Verify Sprint 4
```powershell
.\core\app.exe --sft core/training_data/sft_train.jsonl --weights core/training/weights_base.axiom --vocab core/training/vocab.axiom --lr 2e-5 --epochs 3
python core/tools/scripts/eval_axiom.py --weights core/training/weights.axiom --vocab core/training/vocab.axiom
```
