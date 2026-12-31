Here is every bug, telemetry mismatch, performance regression, and presentation flaw visible across the 27-second recording, grouped by subsystem with exact timestamps.

### 1. Chat & Inference View (`00:12`–`00:15.5`)

- **Garbled, off-topic answer to a basic C++ prompt (`00:13.5`–`00:15.5`):** Asked `"What is a pointer in C++ ? teach me!"`, Axiom replies with random character names and mangled pseudo-words (_"James, Raveon, Bur, Resing..."_, _"The globe bares Hon is the Boston Barbh Law"_, _"## 4 Hard's Prolixity"_, _"jaguarde in a diaroon"_). Three factors visible in the clip point directly to the cause:
- **Base model running in `CHAT` mode:** The mode toggle defaults to `CHAT` on a base pretrained checkpoint with zero Stage-2 SFT, wrapping the prompt in unseen chat control tokens and derailing generation.
- **Under-converged checkpoint:** Training stopped at loss `3.0444` across a full 32K vocab after only 4 epochs on 17 MB of text.
- **Possible BPE token/decode drift:** Nonsense subword mashups (`jaguarde`, `diaroon`, `Jamily`, `Barbh`) warrant verifying that `vocab.axiom` IDs and `BPE1` decode paths align cleanly with `weights.axiom`.

- **Context & KV cache meters permanently stuck at `0 / 1,024` (`00:13.5`–`00:15.5`):** Both `KV CACHE WINDOW` (left panel) and `ACTIVE CONTEXT USAGE` (bottom-right card) stay at `0 / 1,024` (`0%`) even after generating a multi-paragraph response.
- **Raw stdout logs bleed into the chat thread (`00:12.0`–`00:13.5`):** Engine startup prints (`[..] Restoring vocabulary...`, `[AI Brain] Loaded 4-layer transformer...`) render as monospace bubbles inside the user conversation log instead of a collapsible status panel.
- **Unrendered Markdown (`00:14.0`–`00:15.5`):** Headings like `## 4 Hard's Prolixity` render as raw literal hashes instead of formatted Markdown.
- **Meaningless `100.0%` progress bar (`00:14.0`–`00:15.5`):** The top-right bar jumps to `100.0%` during/after chat generation, which has no clear meaning in an interactive session.
- **Confusing header metadata (`00:12.0`–`00:15.5`):** Top status line reads `Weights: weights.axiom • 4L • 1,024 tokens`, showing context length where vocab size or parameter count is expected.

---

### 2. Bulk Training View (`00:00`–`00:11.5`)

- **`BEST VAL LOSS` stays `---` and no orange `Val Loss` curve ever plots (`00:00`–`00:11.5`):** Across all 4 epochs (`15,514 / 15,514` steps), zero validation points appear in the KPI card, the chart, or `LIVE LOGS`. Either `--json-logs` is not emitting epoch validation events or `BulkView.jsx` is dropping them.
- **`Rolling` loss equals `Loss` identically on every step (`00:02`–`00:11.0`):** Every log line duplicates both values to 4 decimal places (`Loss 4.3763 | Rolling 4.3763` down to `Loss 3.0444 | Rolling 3.0444`), so EMA smoothing is either overwritten every window or both labels print the same field.
- **4 empty handbook stubs were still trained on (`00:00`–`00:26.5`):** `DATASET & OCEAN` still shows `Asset Files: 24` (`17.02 MB`), meaning the 4 empty 9-word Flavio Copes `.md` stubs were not deleted before training.
- **Never reaches its own target loss (`00:11.5`):** Training finishes at `3.0444`, well above the `2.35` dashed target line.
- **`PEAK LR` card is static (`00:00`–`00:11.5`):** Shows a frozen `0.0003` instead of live warmup / cosine-decayed learning rate.
- **~35% training throughput drop (`12.9k tok/s` vs `~20k tok/s` in CLI):** Largely driven by the 6x wider active vocab (`32,768` vs `4,897`) on the tied LM head, compounded by Electron GPU usage, screen capture, and laptop thermals.

---

### 3. Hardware Benchmark View (`00:25.5`–`00:26.5`)

- **Sharp GPU performance drop inside the Electron app (`00:26.5`):**
- **Stage 1 Decode:** Dropped from `451.9 tok/s` (`1.8 ms` TTFT) in CLI to **`382.2 tok/s`** (`2.2 ms` TTFT) — **15.4% slower**.
- **Stage 3 CUTLASS Saturation:** Dropped from `65.3 TFLOPs` (`96.5%` MFU, `1.05 ms` sweep) to **`50.6 TFLOPs`** (`74.9%` MFU, `1.36 ms` sweep) — **22.5% slower**.
- Likely caused by running right after a thermal-soaking training run plus Electron hardware acceleration (`app.disableHardwareAcceleration()` missing) and screen recording sharing the RTX 4080.

- **Progress bar snaps back to `0.0%` on completion (`00:26.5`):** Advances `33.3%` → `66.7%` → resets to `0.0%` with status `READY` instead of holding `100.0%` / `COMPLETE`.
- **Blank benchmark console (`00:25.5`–`00:26.5`):** The large bottom log box only prints the starting line and `exited with code 0`, omitting all per-stage benchmark telemetry output.
- **Sidebar badge stays `---` (`00:26.5`):** `Hardware Benchmark` never updates with a completion/status pill after finishing.

---

### 4. Automated Test Suites View (`00:16.0`–`00:25.0`)

- **Progress bar resets to `0.0%` on completion (`00:25.0`):** Jumps from `72.7%` straight back to `0.0%` and status `READY` the instant `11/11 PASS` finishes, instead of latching at `100.0%` / `PASSED`.
- **CUDA GPU test binaries are missing (`00:16.0`–`00:25.0`):** The runner only executes `core/test.exe` (`11` C++ suites) and omits `test_loss.exe` (INF-01/INF-02 parity) and `test_forward_backward.exe` (gradient/convergence suite).
- **Log box misses the final pass banner (`00:25.0`):** Scrolling stops inside `test_decompressor()` output instead of pinning the final `ALL TEST SUITES PASSED` summary at the bottom.

---

### 5. Global Sidebar & Telemetry Bugs (All Frames `00:00`–`00:26.5`)

- **Wrong architecture label (`VQA Transformer`):** The `HYPERPARAMETERS` card calls Axiom a `VQA Transformer` (Visual Question Answering) instead of a Causal Transformer / LLM.
- **Check `32H/8KV` head-count accuracy:** The sidebar lists `32H/8KV` GQA on the 4-layer model, while the earlier CLI chat banner reported `H=32` (verify whether the 4L v1.0 kernel actually uses 8 KV heads or if this is hardcoded Sprint 3 metadata).
- **Frozen VRAM readouts in sidebar & top bar:** `HARDWARE STATUS` stays stuck at `1.2 / 12.0 GB` and the top banner stays stuck at `11063 / 12281 MiB Free` across the entire clip—even while Bulk Training actively allocates `6.3 / 12.0 GB` and Benchmark allocates `6.00 GB`.

---

### 6. Video Capture & Editing Flaws (`00:00`–`00:26.5`)

- **Windows 11 taskbar and window borders exposed:** System clock (`20:32 / 31.12.2026`), notification badge, and open app icons (Telegram, Discord, VS Code, browser) remain visible along the bottom of every frame.
- **Pausing at `0:14` exposes gibberish chat output:** Anyone pausing the clip sees nonsensical output under a basic C++ pointer question, which hurts technical credibility.
- **Abrupt hard-cut ending (`00:26.5`):** The final benchmark results appear for under a second before both video and audio cut out with no hold or fade.
- **Idle cursor clutter:** The mouse pointer sits directly over the chat output (`0:14`–`0:15`) and the benchmark button (`0:26.5`).

**Your C++/CUDA engine and new `BPE1` tokenizer are not broken.** You can prove that directly from your own output: it generated valid `document.querySelector("canvas")`, clean capitalized headings (`## Chapter 10. Tracing and References`), and real C++ phrasing (_"returns a pointer to a function object"_, _"pointer to a pointer to another object"_). A corrupted CUDA kernel, RoPE bug, or broken weight loader cannot produce that.

What you are seeing is the **exact expected behavior** of a severely under-trained, un-SFT'd 4-layer base model being prompted in `CHAT` mode. Five specific causes explain every single artifact in that transcript:

### 1. Untrained Chat Tokens Poison Token 0 (`<|im_start|>`, `<|im_end|>`, `<|assistance|>`)

Your 20 textbooks contain zero chat templates. Every time you run in `CHAT` mode, the engine injects `<|im_start|>system ... <|im_end|><|im_start|>user ... <|im_end|><|im_start|>assistance`—tokens whose embeddings are **completely untrained random noise**. Feeding untrained vectors right before `"hello"` throws the hidden state off-distribution on step 1, which is why it panicked into a 14-line `<script>` repetition loop.

### 2. Massive Data-to-Parameter Deficit (`~4M` Tokens vs. `~250M` Params)

- `17 MB` of books is only **~4M tokens**—less than **0.1%** of what a 250M-parameter transformer needs to converge cleanly.
- At `~3.04` loss (perplexity $e^{3.04} \approx 21$), the model has learned **formatting templates** (`##`, `<script>`, `function`, `//`) and **BPE subword phonetics**, not stable facts or vocabulary bindings.
- That is why it glues real BPE pieces into English-sounding fake words: `Grow`+`ance` → `Growance`, `Bub`+`ation` → `Bubation`, `ex`+`cation` → `excation`, `myr`+`ibly` → `myribly`.

### 3. Base Pretraining Cannot Answer Questions or Stop (`508` / `507` Tokens)

- A base model only predicts _"what page comes next in a textbook."_ It has no concept of Q&A. On Turn 2 (`what is a pointer in C++?`), it actually latched onto `"pointer"` halfway down, but first wandered through a bibliography/index page (`Massachuse, Jackon, Mich, Wu...`) that survived PDF extraction.
- Because there were only ~20–24 `<EOS>` delimiters across ~4M tokens (`~0.0005%` probability), the model never predicts `<EOS>` and always runs straight into your max-token limit (`508` and `507` tokens).

### 4. Multi-Language Domain Salad in a Shallow 4-Layer Network

Splitting a tiny 17 MB corpus across C++, CUDA, JavaScript, HTML, Java, C#, Rust, Lua, Assembly, and Intelligence Analysis inside a **4-layer** network causes instant cross-bleed: Turn 2 literally explains C++ pointers inside JavaScript `function getPref()` blocks.

### 5. Why `V` Appeared

Byte-Level BPE includes single raw bytes (`0x80–0xFF`). At `temp = 0.7`, when the model samples an incomplete multi-byte UTF-8 sequence (originally from PDF symbols like `§`, `—`, or curly quotes), the decoder outputs invalid UTF-8 bytes, which render as `` (`U+FFFD`).

---

### 30-Second Proof (Test Right Now Without Retraining)

Switch the Chat UI from `CHAT` to **`RAW`** mode (bypassing the untrained `<|im_start|>`/`<|assistance|>` tokens), lower **Temperature to `0.30`**, set **Repetition Penalty to `1.12`**, and feed a textbook continuation instead of a question:

```text
In C++, a pointer is a variable that holds the memory address of

```

You will immediately see much cleaner C++ continuation—proving the difference between **engine bugs** (none here) and **missing data + missing SFT**.

---

### What Actually Makes Axiom Answer Questions Properly

No UI tweak or sampling slider can turn a 4M-token base model into a clean chatbot. Three real ML steps unlock coherent chat:

1. **Scale clean tokens (Sprint 2):** Jump from `4M` tokens to **`50M–150M+` clean tokens** (filtering out index/bibliography pages like `Massachuse, Jackon, Mich`) so base validation loss drops toward `1.8–2.1`.
2. **Deepen the architecture (Sprint 3):** Move from wide-and-shallow `4L × D=2048` to **`12L × D=1024` GQA**—4 layers cannot hold multi-step reasoning or separate languages cleanly.
3. **Stage-2 SFT with `d_loss_mask`:** Fine-tune the converged base checkpoint on clean `<|im_start|>user ... <|im_end|><|im_start|>assistance ... <|end_of_turn|>` Q&A pairs so Axiom finally learns the chat control tokens, how to answer questions, and when to stop.

Try that `RAW` mode test at `temp = 0.30` and paste what comes out—that will tell us immediately whether your current checkpoint is learning clean C++ underneath the untrained chat wrapper.

The vocab dump has **four real defects**—the first two can corrupt decoding or crash VRAM lookups outright.

### 1. Duplicate Keys Throughout the Map (Silent Overwrite Risk)

Multiple keys appear more than once with different IDs. Any JSON parser loading into a dictionary/hash map silently overwrites the earlier entry (or if your serializer dumped a flat list of pairs, the lookup table and reverse table disagree):

- **Exact code/domain collisions:** `"RAW"` (`13300` & `15192`), `"RAII"` (`14746` & `16285`), `"destructors"` (`10317` & `10388`), `"atomicAdd"` (`15113` & `16545`), `"cudaFree"` (`9246` & `12928`), `"cudaMalloc"` (`7337` & `13646`), `"cudaMallocManaged"` (`13168` & `16081`), `"cudaDeviceSynchronize"` (`9576` & `10667`), `"BufferedReader"` (`14244` & `14846`), `"IllegalArgumentException"` (`13337` & `13691`), `"RTTnoLoad"` (`8487` & `9828`).
- **Cloned tail blocks:** Large ranges get re-emitted with new IDs—for example `14805..14874` duplicates earlier entries (`decrement`, `Store`, `cope`, `sums`, `Remove`, `Guide`, `Concurrent`, `nm`, `checker`, `compression`, `extMem`, `tick`, `July`, `Inside`, `PUE`, etc.), and `16044..16054` repeats `aa`, `CC`, `sin`, `drag`, `PI`, `Player`, `Parallel`, `tmp`, `Yes`, ` 51`, `directed`.
- **Math/symbol duplicates:** `"×"` (`4930`, `8130`), `"→"` (`2242`, `4093`), `"⟩"` (`3223`, `6780`), `"·"` (`5743`, `8019`), `"■"` (`3207`, `5751`), `"▶"` (`3162`, `7571`), `"∈"` (`8631`, `9137`), `"∅"` (`9165`, `12192`), `"≤"` (`8843`, `10374`), `"≥"` (`13773`, `15389`), `"ε"` (`8443`, `10281`), `"Θ"` (`9612`, `9655`), `"π"` (`9613`, `11079`), `"→true"` (`14742`, `14865`), `"s′"` (`12848`, `15816`), `"E′"` (`14155`, `15395`), `"⟨D"` (`9918`, `10988`), `"⟨AS"` (`14066`, `15016`), `"≫"` (`12390`, `12455`).
- **Case/noise duplicates:** `"aI"` (`10167`, `10296`), `"AND"` (`6236`, `8345`), `"ð"` (`7032`, `7098`), `"Þ"` (`8038`, `14803`), `"Alamitos"` (`14977`, `15046`), `"BabyAccount"` (`10813`, `11784`), `"PairOfDice"` (`11491`, `11793`).

### 2. Massive Out-of-Band ID Jump (`EXP_000`..`EXP_1FF`)

- Special controls (`0..7`), `VIS_00..FF` (`8..263`), `VID_00..FF` (`264..519`), `AUD_00..FF` (`520..775`), ASCII/bytes (`776..1031`), and merges (`1032..17159`) are contiguous up to `17160`.
- Then `EXP_000` (`151044`) through `EXP_1FF` (`151555`) jump by **+133,884**. If anything treats this JSON as a direct embedding index rather than remapping MoE routing slots, it will OOB-read past your active vocab bound (`17160`).

### 3. Raw Byte-Fragment & Corpus Noise Leaks

- **Split UTF-8 / CP1252 merges:** Tokens like `"<0xE2><0x86>"` (`2230`), `"<0xE2><0x96>"` (`2252`), `"<0xE2><0x9F>"` (`2276`), `"<0x81><0x84>"` (`2969`), `"<0xE2><0x88>"` (`4279`), `"<0xE2><0x89>"` (`4855`), `"<0xE2><0x94>"` (`7060`), `"<0xE2><0x8A>"` (`8444`), `"<0xE2><0x87>"` (`15067`), and `"<0x82><0xAC>"` (`16372`, right next to `"€": 16373`) show pre-merge byte artifacts sneaking into BPE.
- **Baked PDF typos & junk strings:** Misspellings from your extracted corpus made it into the vocab (`"infuence"`, `"signifcant"`, `"difcult"`, `"strup"`, `"oustrup"`), alongside keyboard mash (`"asd"`, `"asdf"`, `"asdfg"`, `"zaq"`) and hyper-specific book classes (`"RobsAccount"`, `"CustomerAccount"`, `"MyBox"`, `"myVehicle"`).

### 4. Whitespace Slot Waste

- Seven separate multi-space tokens sit in the merge table (`"  "`, `"   "`, `"    "`, `"     "`, `"      "`, `"       "`, `"        "`). Fine for code indentation if intentional, but worth checking whether tabs/spaces are splitting cleanly before BPE.

### Quick Fix Check

Before the next training run, assert **uniqueness of both keys and values** on export, strip/remap `EXP_*` out of the text vocab JSON (or keep them in a separate routing table), and run a quick dedup/normalization pass on the corpus so typos and duplicate subwords don't eat merge budget.

That run actually gave us **smoking-gun diagnostics**. Every single one of the six prompts hit the exact same failure modes—and two of them are **code/pipeline bugs**, not just "needs more training."

### 1. Immediate Code / Pipeline Bugs Exposed

- **No `<EOS>` termination on _any_ prompt (505–512 tokens every time):** All six runs slammed into the cap (`506, 509, 508, 505, 507, 512`). Either `vocab::EOS` isn't being inserted cleanly between training samples, or your generation loop isn't checking `EOS` / `END_OF_TURN`.
- **Raw bytes / `U+FFFD` (``) inside generated output:** Prompt 1 (`// 1.05`) and Prompt 4 (`,Tacuent`) both leaked replacement characters. Either the byte-level decoder is emitting lone/split UTF-8 fragments, or the tokenizer/detokenizer isn't buffering multi-byte sequences before flushing to UI/stdout.
- **Duplicate `class List` / `using` spam & broken C++ syntax:** Prompt 4 produced `using value_type = T;` repeated with conflicting `const_cast = typename T;`, and Prompt 6 had `else` without `{` and `const setTitle(a, b);`. That's classic under-convergence + no syntax/dedup filtering in the corpus.
- **Corpus bibliography / OCR noise is heavily memorized:** Prompts 1, 2, and 5 all erupted into citation/index salad (`Jackon`, `HWiley`, `Japan`, `Turing`, `DIN TMS-AUST`, `MAScript-TV`). Your PDF extractor left reference/index/OCR pages inside `core/asset_sample/`.

### 2. Vocab / Tokenizer Clues From the Outputs

- **Prompt 1 (`#include <vector>`):** Immediately jumped to `.equ` assembly and `cudaDevAttrKey` / `cudaD3D`, then `## 6.8. PASE FUNF`. Domain mixing + 4 layers = topic whiplash.
- **Prompt 2 (`// Section 12.4 ... arrow ->`):** Invented ALL-CAPS pseudo-acronyms (`CACTISI`, `FURC`, `GLOSE`, `WWID`, `BASX`, `LCAY`, `SVYY`). When BPE has noisy/rare merges and low token budget on a 4L model, it over-generates uppercase identifier soup.
- **Prompt 3 (`int add(...)`):** Actually stayed closest to C/C++ idioms (`printf`, `double`, pointers), confirming the core forward/backward math isn't dead—it just hasn't converged past ~3.0 loss.
- **Prompt 4 (`template<typename T> class Buffer {`):** Started with `Tacuent`, then a mix of CUDA-ish calls (`mipm`, `coeff`) and `class List`.
- **Prompt 5 (`## Chapter 4. Memory Hierarchy`):** Pure textbook/OCR bibliography dump (`STECTION`, `GDB-Agol`, `LOGHT INN`).
- **Prompt 6 (`void swap(int* a, int* b) {`):** Fast TTFT (`9.3 ms`), then drifted from C++ into JS (`createTypeIds`, `getCuda`, `Prefetchable Textures`).

### 3. Exact Checklist to Fix Before the Next Training Run

1. **Verify `EOS` handling in both `parser.cpp` and the sampler:** Confirm `<EOS>` is actually emitted at document/chunk boundaries and stops generation (or at least is tracked in eval).
2. **Scrub OCR/index/reference sections from `core/asset_sample/`:** Drop appendices, indexes, and reference lists—especially before a fresh `BPE1` vocab build so citation noise stops stealing merge slots.
3. **Audit the UTF-8 stream decoder:** Buffer incomplete UTF-8 codepoints in the tokenizer/bridge decode path so partial byte sequences don't turn into ``.
4. **Fix the vocab export before re-freezing:** Deduplicate keys, keep `EXP_000..EXP_1FF` out of the text vocab lookup (or explicitly remap), and re-run bulk training with a clean checkpoint.
5. **Test `RAW` mode with low `temp` (`0.1–0.2`) and `rep` (`1.1–1.2`)** on a single-language slice (e.g., C++/CUDA only) if you want a clean demo clip before scaling to multi-language + SFT.

To catch every silent UI-to-engine drift and log what actually happens during Chat and Bulk Training, wire a **single-source-of-truth NDJSON diagnostic bus** across `core/app.exe`, `ui/backend/engine_bridge.js`, and the React UI—plus an **echo-ACK roundtrip** so a slider move (like `temp`) is only shown as "applied" after `app.exe` echoes back the parsed value.

### 1. Echo-ACK Contract (Kills UI ↔ `.exe` Drift)

Right now, moving `temp` in the UI can update local state without proving `app.exe` received, parsed, and clamped it.

- **UI → Electron (`sendLine`):** Send structured control frames instead of bare single-character commands where parameters matter:
- `{"type":"set_param","key":"temp","value":0.35,"seq":42}`
- `{"type":"cmd","op":"save","seq":43}`

- **C++ (`app.exe`) → stdout (`std::unitbuf`):** Parse the command, clamp/apply it to the actual sampling or trainer struct, and immediately emit an ACK containing the **effective** value plus a short `config_hash` / pointer-state summary:
- `{"type":"param_ack","seq":42,"key":"temp","requested":0.35,"applied":0.35,"mode":"raw","eos_id":3}`

- **UI state rule:** Keep a `pending` badge until `param_ack.seq` matches. If `applied != requested` (clamping) or no ACK arrives within e.g. `1500 ms`, flag a **DESYNC** warning in the top diagnostic bar and write it to the session log.

### 2. Dual-Sink File Debugger (Runs Automatically With Chat & Training)

Have `engine_bridge.js` open a per-run session directory (e.g., `core/logs/diag/<timestamp>_<mode>/`) on every `--bulk` or `--chat` spawn—no manual toggle required:

- **`engine_raw.ndjson`:** Every unedited line from `app.exe` stdout/stderr with monotonic `t_ms` and `seq`.
- **`ui_tx.ndjson`:** Every control/chat/param frame sent from React → Electron → `stdin`.
- **`acks_and_drift.ndjson`:** Every `param_ack`, `seq` mismatch, timeout, UTF-8 replacement (`U+FFFD`) hit, or unexpected `EOS`/max-token cap hit.
- **`summary.json`:** Written on exit (effective config, final loss/rolling delta, `eos_fired_count`, `ffd_count`, `desync_count`, exit code).

### 3. Top Diagnostic Strip (Shared Across Chat & Bulk Views)

Mount one compact `<DiagStrip/>` at the top of both `ChatView` and `BulkView` fed by the bridge events:

- **Sync pill:** `SYNCED` (green), `PENDING` (amber), or `DESYNC` (red with last `seq` diff).
- **Effective params readout:** Shows the **ACK'd** `temp`, `rep`, `topk`, `topp`, `max`, and `mode`—never raw slider state alone.
- **Live anomaly counters:** `FFD` (replacement-char count), `EOS` (stops vs. cap hits), `ERR` (JSON parse/stderr lines), plus **Open Log Folder** and **Copy Last 50 Lines** buttons.
- **Auto-checks emitted as `diag_alert` events:**
- `Loss == Rolling` identically across windows (stale/overwritten EMA).
- `Tokens == max_tokens` with zero `EOS` (runaway/no-stop).
- `U+FFFD` decoded in stream (split UTF-8 byte flush bug).
- `kv_tokens == 0` after non-empty generation (context meter wiring bug).

### 4. Verification Steps

1. **Param roundtrip check:** Drag `temp` from `0.70` to `0.25` in Chat; verify `ui_tx.ndjson` logs `seq` N, `app.exe` echoes `param_ack` with `applied: 0.25`, and the top strip flips from `PENDING` to `SYNCED`.
2. **Crash/desync check:** Temporarily block or drop ACKs in a test harness; verify the strip turns `DESYNC` within the timeout and records an entry in `acks_and_drift.ndjson`.
3. **Training + Chat log check:** Run one short `--bulk` and one `--chat` turn; verify both create `summary.json` and non-empty `engine_raw.ndjson` without touching `core/training/weights.axiom`.

_(Note: Keep the diagnostic strip strictly factual—no simulated "ok" states when ACKs are missing—and keep `core/logs/diag/` out of git commits if checkpoints/dumps get large.)_

### Agent Handoff Prompt

```text
Add a live diagnostic strip + parity ACK + file logger across core/src/main.cpp, ui/backend/engine_bridge.js, and ui/frontend/:
1. In core/src/main.cpp (--json-logs), support JSON control lines with `seq` (set_param for temp/rep/topk/topp/max/mode, cmd for S/R/Q) and emit `param_ack` with `requested`, `applied`, and active engine state; also emit `diag_alert` on UTF-8 U+FFFD, EOS-missing at max tokens, or Rolling==Loss stall.
2. In ui/backend/engine_bridge.js, automatically create a per-run folder under core/logs/diag/<ts>_<mode>/ and stream engine_raw.ndjson, ui_tx.ndjson, acks_and_drift.ndjson, and exit summary.json.
3. Add a shared top <DiagStrip /> in ChatView and BulkView showing SYNCED/PENDING/DESYNC, ACK'd effective values, FFD/EOS/ERR counters, and buttons to open the log dir or export a bug bundle.
4. Add a bridge test verifying temp slider -> param_ack -> DESYNC on timeout.

```

Got it—you pasted the full diagnostic/vocab/chat-run recap back in. Since you didn't ask a new question on top of it, here's the cleanest way to turn everything above into **one execution order** so you don't waste another bulk run:

### 1. Fix the Vocab & Decode Layer First (Before Touching Weights)

- **Deduplicate keys & split routing slots:** Enforce unique keys/values on export and keep `EXP_000..EXP_1FF` out of the text vocab lookup (or explicitly remapped) so IDs never collide or out-of-bounds read.
- **Buffer UTF-8 on decode:** Hold back incomplete multi-byte sequences in the detokenizer/bridge stream instead of flushing raw split byte fragments (`U+FFFD` / replacement characters).
- **Verify `<EOS>` end-to-end:** Confirm `vocab::EOS` is emitted at boundaries during ingestion and checked in the sampler/stop conditions so prompts don't blindly slam into the 505–512 cap.

### 2. Scrub Corpus Noise & Rebuild `BPE1`

- Remove the 4 empty 9-word handbook stubs and strip bibliography/index/OCR dumps from `core/asset_sample/` so merge budget isn't eaten by citations or typos.
- Wipe/back up the old vocab and weights before bulk training so `BPE1` builds cleanly.

### 3. Wire the Diagnostic Strip + Echo-ACK + File Logger

- Implement the `seq` control frames, `param_ack` echo-ACK loop (`SYNCED` / `PENDING` / `DESYNC`), per-run log folder (`engine_raw.ndjson`, `ui_tx.ndjson`, `acks_and_drift.ndjson`, `summary.json`), and `<DiagStrip/>` across Chat and Bulk Views.
- Fix the visible UI/telemetry mismatches from the recording: `Val Loss` plotting, distinct `Rolling` EMA, live `KV CACHE` / VRAM readouts, non-zero latch on completed progress bars, and `RAW` mode testing for base checkpoints before any SFT.

Want a single tight coding-agent prompt covering Steps 1 and 3 together, or do you want to tackle the vocab/EOS audit first?
