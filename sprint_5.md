# Sprint 5 & 6 — Test Integrity, MCP Security & Frontend (`TST-01..03`, `MCP-01`, `UI-01`)

> **Goal:** Make the test suite trustworthy (zero `NaN` false-greens, zero `1.68 GB` disk churn, full coverage of GQA/KV/SFT/C-ABI), close critical security vulnerabilities in `We_Know/` & MCP servers, and repair the broken `ui/frontend` build.
> **Exit Gate:** `run_test.ps1` and `make test` run all 3 binaries cleanly | Synthetic `NaN` fails every suite | `make test` writes `0` bytes to `core/database/` | SSRF/traversal/password-exfil tests pass | `npm ci && npm run build && npm run lint` succeeds in `ui/frontend/`.

---

## 1. Fix Test Runner & Eliminate False-Green / Repo-Mutating Tests (`TST-01`, `TST-02`, `TST-03`)

### Why This Matters
Right now, `600/600 PASS` hides real risks: `run_test.ps1` doesn't run Axiom tests at all, `make test` compiles `test_forward_backward.exe` without running it, `NaN` GPU outputs silently pass `std::abs(NaN - ref) > tol`, and every test run overwrites `840 MB × 2 = 1.68 GB` in production `core/database/embedded_data.bin`.

### Where
- `core/test/run_test.ps1` & `core/Makefile:119–121`
- `core/test/test_ai.cpp:364–403`, `test_cuda_transfer.cpp`, `test_transfer.cpp`
- `core/test/test_tokenization.cpp`, `test_embeddings.cpp:183–186`, `test_decompressor.cpp:89–154, 556–569`
- `core/test/CUDA/isolation/test_forward_backward.cu` & `core/test/CUDA/test_loss.cu`

### What & How
1. **Wire all 3 test binaries (`TST-01`):**
   - In `core/Makefile:119–121`, add `./$(TEST_FORWARD_BACKWARD_ISOLATION_TARGET)` under `test:`.
   - Rewrite `core/test/run_test.ps1` to execute `.\test.exe --test`, `.\test_loss.exe`, and `.\test_forward_backward.exe`, aborting with non-zero exit code if any `$LASTEXITCODE -ne 0`.
2. **Kill `NaN`-blind assertions (`TST-02`):**
   - Search `core/test/` for `std::max(0.0f, ...)` and `std::abs(...) > tol` checks; wrap every float comparison with `std::isfinite(val)` **first** so any `NaN`/`Inf` immediately fails the test.
3. **Make tests hermetic & fast (`TST-02`):**
   - In `test_tokenization.cpp` and `test_embeddings.cpp`, point output paths to an RAII `std::filesystem::temp_directory_path() / "axiom_test_..."` directory (cleaned up on scope exit) using tiny 100-token fixtures instead of writing `1.68 GB` to `core/database/embedded_data.bin`.
   - In `test_ai.cpp:364–403`, reload `TXF3`/`TXF4` into a **brand-new `AI` instance** (fresh VRAM) and verify all RMSNorm scales and matrices—not just index `[0]` on the same object.
   - In `test_decompressor.cpp`, replace misaligned `*reinterpret_cast<uint32_t*>` with `std::memcpy`, bounds-check `pixels.size() >= 3`, and test a real DEFLATE-compressed ZIP/DOCX fixture.
   - In `test_forward_backward.cu`, remove `const_cast` UB and 6 GB static pre-`main` VRAM allocs; use local RAII and verify all 11 parameter groups `<= 10%` rel error. Fix the double-RMSNorm reference bug in `test_loss.cu` and add CE backward gradient verification.
4. **Add new regression tests (`TST-03`):**
   - Batched prefill vs. sequential `step_trained_transformer` logit parity + 3-turn KV prefix reuse.
   - RoPE context clamping + `step >= 1` `<EOS>`/`<|im_end|>` stop behavior (`"4<|im_end|>"`).
   - `d_loss_mask` zero-gradient on prompt positions + convergence on assistant positions.
   - 4:1 GQA gradient parity & 4× smaller KV cache.
   - `axiom_c_api.cpp` lifecycle (valid load, bad checksum rejection, rollback on failure, UTF-8 paths).
   - `gen_corpus.py` pytest suite verifying `0` `### #include`, `0` `char∗p`, `0` `\r\n` doubling.

### Mentoring Tips & Pitfalls
- **Prove your assertions work by breaking them once:** Temporarily force one output float to `NAN` and verify the test actually fails. Also run `git status` after `make test`—it must remain 100% clean.

---

## 2. Harden `We_Know/` Orchestrator & MCP Security (`MCP-01`)

### Where
- `We_Know/orchestrator.py:134–187, 225–255` & `We_Know/requirements.txt`
- `core/tools/mcp/Specter_MCP.py`, `Browser_Live_MCP.py`, `Browser_Sandbox_MCP.py`

### What & How
1. **Path traversal on `anchor_id` (`orchestrator.py:225–255`):**
   - Validate `re.fullmatch(r"[A-Za-z0-9_-]{1,64}", anchor_id)` AND assert `target_path.resolve().is_relative_to(base_dir.resolve())` before any file read/write.
2. **SSRF protection across orchestrator & all 3 MCP servers:**
   - Add a shared `validate_outbound_url(url)` helper: allow only `http`/`https`, resolve DNS to IP(s), and reject `ip.is_private`, `ip.is_loopback`, `ip.is_link_local` (blocks `127.0.0.1`, `169.254.169.254` metadata, RFC1918 LANs), `ip.is_multicast`, and `ip.is_reserved`.
3. **Browser MCP privacy & prompt-injection defense:**
   - Strip `input[type="password"]`, `input[autocomplete*="cc-"]`, and hidden/zero-opacity DOM nodes before returning page text/DOM snapshots to the LLM.
4. **Fix `Specter_MCP.py` & `orchestrator.py` reliability:**
   - Preserve `entity_type` in `record_findings` (don't overwrite with `"unknown"`), cap ZIP extraction total bytes/entry count, fix no-op `upscale_evidence_image()` (`L134–187`), avoid `asyncio.run(close())` across different event loops, and add missing `mcp`/`pypdf` to `We_Know/requirements.txt`.

---

## 3. Repair `ui/frontend` Build & Repo Polish (`UI-01`, remaining `BLD-02`)

### Where
- `ui/frontend/package.json:7–31`
- `ui/frontend/src/index.css:1`, `ui/frontend/src/App.css:1`, `ui/frontend/index.html`
- `.githooks/pre-commit`, `.clang-format`, `core/.clang-format`, `CMakeLists.txt`, `README.md`

### What & How
1. **Fix `ui/frontend/package.json` (`UI-01`):**
   - Delete the 3 erroneous `"license": "SEE LICENSE IN LICENSE"` lines inside `scripts`, `dependencies`, and `devDependencies` (keep **only** the top-level `"license"` at line 2).
2. **Fix invalid CSS comments (`UI-01`):**
   - Replace `// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0` on line 1 of `index.css` and `App.css` with `/* SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0 */`.
   - Ensure `<!doctype html>` is the very first line of `ui/frontend/index.html`.
3. **Repo polish (`BLD-02`):**
   - Update `.githooks/pre-commit` to inspect staged blobs (`git show :$file`) with `-z` handling and `chmod +x`.
   - Unify root `.clang-format` and `core/.clang-format` (`Standard: c++23`) and sync `README.md` to current CLI flags and architecture.

### How to Verify Sprint 5 & 6
```powershell
.\core\test\run_test.ps1
git status   # Must be clean after tests (0 bytes written to core/database/)
Set-Location ui\frontend; npm ci; npm run build; npm run lint
```
