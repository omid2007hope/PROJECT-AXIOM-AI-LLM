# Project Axiom — v1.0.0 Recovery & Release Plan

**Audit Baseline:** `HEAD` `6ac888b2` (`docs: rewrite README.md as of 29 December 2026`) + 2 uncommitted modified files (`core/src/CUDA/kernel/forward_pass.cu`, `tools/format-all.ps1`).  
**Strategic Verdict:** Hard freeze on the desktop UI, OSINT/Specter integrations, and any external pitching (FFG partners, Austrian AI Hub contacts, Hacker News, or apprenticeships) until `v1.0.0` compiles cleanly from `HEAD`, passes real GPU tests, and sheds the vendored repo bloat.

---

## 1. Critical Findings (Why External Review Would Fail Today)

1. **`HEAD` Does Not Compile:**
   - `core/src/CUDA/kernel/forward_pass.cu:L2228–L2236` (`flash_attention_forward`) contains raw pasted markdown/clang-format text inside the kernel body.
   - `core/src/CUDA/kernel/forward_pass.cu:L3110–L3125` (`transformer_forward_block_chat`) has an undeclared identifier typo (`!alue_caches[i]` instead of `!value_caches[i]`), an empty loop body, a missing `return` statement, `int` truncation on `attn_scale = 1 / sqrtf(head_dim)` (truncates `0.125f` → `0`), and `int` instead of `size_t` for `cache_offset` / `slice_bytes`.
2. **Massive Vendored Bloat:**
   - `core/src/` contains **39** real engine files, while `core/third_party/` tracks **35,172** files—including full vendored copies of `cherry-studio` and `open-webui` under `core/third_party/ui/`, OpenOSINT `.mp4`/`.png` media, `core/__pycache__/test_harness.cpython-312.pyc`, and stray test media.
3. **Test & Documentation Drift:**
   - `core/Makefile:L119–L121` builds `test_forward_backward.exe` but never executes it.
   - `core/test/CUDA/test_loss.cu:L95–L120` passes Domain A using `simulate_step_loss_kernel` (hardcoded `2.302585f`) instead of running the real forward/loss kernel.
   - `core/test/CUDA/isolation/test_forward_backward.cu:L46–L119` duplicates `gpu_types.cuh` structs manually instead of including the real header.
   - `README.md` references `AXVOCAB3` (code uses `AXVK`) and mixes three conflicting model geometries, while root `CMakeLists.txt` is a license gate that builds zero targets.

---

## 2. Phase 1 — Make `v1` Compile, Match Numerically, and Actually Chat

> **Rule:** Touch nothing outside `core/` until every checkbox below is green.

### 2.1 Clear Compile Blockers (`forward_pass.cu` & `rope.cu`)
- [ ] Inspect and remove the pasted markdown prose inside `flash_attention_forward` (`core/src/CUDA/kernel/forward_pass.cu:L2228–L2236`).
- [ ] Revert unrelated tab/space formatting churn in `forward_pass.cu` so the diff is scoped strictly to `INF-01`.
- [ ] Fix `transformer_forward_block_chat` (`core/src/CUDA/kernel/forward_pass.cu:L3110–L3125`):
  - Fix `!alue_caches[i]` → `!value_caches[i]`.
  - Fix `const int attn_scale = 1 / sqrtf(head_dim);` → `const float attn_scale = 1.0f / sqrtf(static_cast<float>(head_dim));`.
  - Change `cache_offset` and `slice_bytes` from `int` to `size_t`.
  - Add a batched `base_position = start_pos` RoPE wrapper in `rope.cuh` / `rope.cu`.
  - Complete the layer loop, last-row LM head projection, and `return true;`.

### 2.2 Fix Chat Runtime & Double-Prefill Bugs
- [ ] Remove the redundant `step_trained_transformer` loop in `core/src/interface.cpp:L742–L753` (keep only `cached_prefix_tokens.push_back` after `step_chat_transformer`), and fix the misleading `"Training"` comment on `L747`.
- [ ] Change `step >= 4` → `step >= 1` in `core/src/interface.cpp:L460,L776,L838` so 1-token answers (e.g., `"4<EOS>"`) can terminate cleanly.
- [ ] Replace the `12,288`-character history trim in `core/src/main.cpp:L774–L783` with token-count trimming bounded by `context_window_size` (`1024`).

### 2.3 Build & Numerical Parity Verification
- [ ] Build `app.exe`, `axiom_core.dll`, `test.exe`, `test_loss.exe`, and `test_forward_backward.exe` via `core/Makefile` (`AXIOM_ACCEPT_LICENSE=ON`).
- [ ] Patch `core/Makefile:L119` so `make test` actually executes `test_forward_backward.exe`.
- [ ] Add a numerical parity test verifying that `transformer_forward_block_chat(tokens, 0, N)` matches sequential `forward_trained_step` within BF16 tolerance.

---

## 3. Phase 2 — Credibility Scrub (Before Showing Anyone Externally)

- [ ] **Strip vendored bloat:** Untrack `core/third_party/ui/` (`cherry-studio`, `open-webui`), `core/third_party/osint/` media, `core/__pycache__/`, and stray `.jpeg`/`.mp4` assets. Keep only required C++/CUDA headers (e.g., CUTLASS) as minimal pinned drops or git submodules.
- [ ] **Fix test integrity:**
  - Replace `simulate_step_loss_kernel` in `core/test/CUDA/test_loss.cu` with a real forward + cross-entropy verification.
  - Refactor `core/test/CUDA/isolation/test_forward_backward.cu` to include `gpu_types.cuh` directly instead of duplicating structs.
- [ ] **Sync docs & build entrypoints to ground truth:**
  - Update `README.md` to use `AXVK` (remove `AXVOCAB3`), document the exact tested model geometry + commit hash alongside every benchmark, and remove conflicting architecture specs.
  - Either wire root `CMakeLists.txt` to build real targets or remove it so `core/Makefile` is clearly the single build entrypoint.
- [ ] **Tag `v1.0.0`** on the clean, compiling, test-verified commit.

---

## 4. Post-`v1.0.0` Roadmap & Positioning

### Safe Parallel / Next-Up Work (After Phase 1 Compiles)
- **Desktop UI (`axiom_desktop_ui_architecture.md`):** Wire the Electron/Tauri `stdin`/`stdout` NDJSON bridge to the newly compiled `app.exe` / `axiom_core.dll`.

### Deferred to `v1.1` / `v2.0`
- Split-K FlashDecoding & warp-vectorized `M=1` BF16 GEMV (`INF-02`).
- SFT prompt-loss masking (`d_loss_mask` aligned to `t + 1`) and Stage-2 instruction tuning (`SFT-01..04`).
- Architecture rebalance to `12L × D=1024, FFN=3072, 16Q/4KV (4:1 GQA)` (`sprint_3.md`).
- OSINT / Project Specter MCP integrations (`We_Know/`, `core/third_party/osint/`).

### Career & Ecosystem Leverage (Austria / AI Hub)
- While direct solo FFG applications (e.g., *Towards AI Hub Austria*) require eligible institutional/business entities and work-authorization status, a clean, ~40-file bare-metal C++23/CUDA repo that compiles in one command and passes real GPU tests is a high-signal technical portfolio artifact for Austrian IT apprenticeships (*Lehre*), university labs, and SME partners once status permits.