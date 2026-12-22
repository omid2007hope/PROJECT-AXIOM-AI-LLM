# Project Axiom — Native Desktop UI/UX Architecture & Bridge Specification

## 1. Core Philosophy & Stack Choice

- **Product Goal:** Double-click launch (`Axiom.exe`). No terminal commands, no manual `localhost:3000` setup, and no separate Express/REST server required for the end user.
- **No Separate Backend Server:** In a desktop app, the **host process** replaces Node.js/Express. It spawns `app.exe` directly and pipes data between the React/Tailwind UI and the C++23/CUDA executable.
- **Recommended Shell:**
  - **Electron (Fastest path, zero new languages):** Reuses your React/Tailwind/HTML directly with JavaScript/TypeScript in the main process (`child_process.spawn`). Higher bundle size (~60–150+ MB) and RAM overhead.
  - **Tauri v2 (Leanest binary):** Reuses the exact same React/Tailwind/HTML over Windows WebView2 (~5–15 MB installer), with a small Rust host bridge.
  - *Best approach:* Build the frontend cleanly against a single thin bridge interface (`start`, `sendLine`, `stop`, `onEvent`) so the UI code stays identical regardless of whether Electron or Tauri hosts it.

---

## 2. How the UI Connects to `main.cpp` (Mental Model)

Instead of HTTP request/response APIs, communication uses **OS pipes (`stdin` / `stdout`)** with line-delimited JSON (NDJSON):

```text
[ React / Tailwind UI (Renderer) ]
   ▲   │
   │   │ IPC (contextBridge / invoke)
   │   ▼
[ Desktop Host Process (Electron Main or Tauri) ]
   ▲   │
   │   │ OS Pipe: stdin (commands) / stdout (JSON lines)
   │   ▼
[ core/app.exe (C++23 / CUDA Engine) ]
```

### Data Flow
- **C++ → UI (`stdout`):** `app.exe` prints one JSON object per line when launched with `--json-logs` (flushed immediately via `std::cout << std::unitbuf;` or `fflush(stdout);` so pipes never buffer-stall).
- **UI → C++ (`stdin`):** Clicking buttons (`[S] Save`, `[R] Reset`, `[Q] Quit`) or submitting a chat prompt writes one command line straight to `app.exe`'s `stdin`.
- **Process Isolation:** Keeping training/inference inside `app.exe` ensures a UI glitch never corrupts or crashes a long GPU training run.

### Alternative Bridges (For Reference / Future)
1. **Shared Memory / Memory-Mapped File:** Useful later if streaming very high-frequency telemetry structs without text parsing.
2. **C-ABI DLL (`axiom_core.dll`):** Useful for tight synchronous inference calls, though keeping training in a separate spawned process is safer.

---

## 3. Minimal Protocol Specification (`--json-logs`)

### `stdout` Events (Engine → UI)
```json
{"type":"status","mode":"bulk","device":"RTX 4080 Laptop GPU","arch":"sm_89","vram_free_mb":10240,"vram_total_mb":12281}
{"type":"step","step":1420,"max_steps":3000,"loss":2.1432,"val_loss":2.2450,"grad_norm":0.70,"dead_pct":0.1,"tok_s":17254,"lr":0.000125}
{"type":"log","level":"info","text":"[OK] Serialized 16384 text tokens to vocab.axiom"}
{"type":"chat_token","text":"A pointer","ttft_ms":42.1,"tok_s":285.9}
{"type":"chat_done","tokens":128,"reason":"im_end"}
{"type":"bench","stage":3,"tflops":62.0,"mfu":91.6,"bw_gbs":369.3}
{"type":"test","suite":"test_ai","passed":160,"failed":0}
{"type":"exit","code":0}
```

### `stdin` Commands (UI → Engine)
```text
S\n                          # Save checkpoint (weights.axiom & vocab.axiom)
R\n                          # Reset model weights
Q\n                          # Save and quit training loop
<user prompt text>\n         # Chat prompt (in --chat mode)
clear\n                      # Clear KV cache & conversation history
temp 0.70\n                  # Adjust sampling temperature
rep 1.09\n                   # Adjust repetition penalty
```

---

## 4. Mapping Your HTML Reference to Components

Reuse the existing visual design from `axiom_orchestrator_dashboard.html` (`#090e17` canvas, `.glass-panel` cards, `#38bdf8` cyan accents, striped progress bar) split into clean, low-effort modules:

| Component | Responsibility | Source Data |
|---|---|---|
| `HeaderBar` | Brand card, live `sm_89` status pill, active session label, progress bar | `status`, `step`, `exit` |
| `Sidebar` | 4-mode navigation (`Bulk`, `Chat`, `Benchmark`, `Tests`), dataset/ocean stats, hyperparameters, GPU specs | Real checkpoint/hardware `status` (replace hardcoded RTX 4090 / 32L / 4096 placeholders) |
| `BulkView` | SVG loss curve (Train vs. Val), live stdout terminal, `[S]`/`[R]`/`[Q]` controls, 3 KPI cards | `step`, `log` |
| `ChatView` | Sampling sliders (`Temp`, `Top-K`, `Top-P`, `Max Tokens`), KV cache usage bar, streaming chat window | `chat_token`, `chat_done`, `status` |
| `BenchmarkView` | 3-stage saturation sweep results, stability & thermal bars, re-run trigger | `bench`, `log` |
| `TestsView` | 11/11 test suite pass/fail grid | `test` |

---

## 5. Thin Host Bridge Contract (Renderer ↔ Host)

Expose only **4 functions** to the React frontend (via `preload.js` in Electron or `invoke` commands in Tauri):

```ts
export interface AxiomBridge {
  start(mode: '--bulk' | '--chat' | '--benchmark' | '--test', args?: string[]): Promise<void>;
  sendLine(text: string): Promise<void>;
  stop(): Promise<void>;
  onEvent(callback: (event: AxiomEvent) => void): () => void;
}
```

### Electron Main-Process Spawn Pattern (Reference)
```js
const { spawn } = require('child_process');
let proc = null;

function startAxiom(mode, extraArgs = [], onLine) {
  if (proc) proc.kill();
  proc = spawn(appExePath, [mode, '--json-logs', ...extraArgs], { cwd: coreDir });

  let buffer = '';
  proc.stdout.on('data', (chunk) => {
    buffer += chunk.toString('utf8');
    const lines = buffer.split(/\r?\n/);
    buffer = lines.pop() ?? ''; // keep incomplete trailing line
    for (const line of lines) {
      if (line.trim()) onLine(line);
    }
  });
}
```

---

## 6. UI/UX Execution Checklist

1. **Fix `ui/frontend/package.json` & CSS** (remove misplaced `"license"` fields inside `scripts`/`dependencies`/`devDependencies` and convert `//` comments in CSS to `/* ... */`).
2. **Add unbuffered `--json-logs` output in `core/src/main.cpp`** (`std::cout << std::unitbuf;` + structured JSON lines for `status`, `step`, `chat_token`, `bench`, `test`).
3. **Wire the desktop host (`Electron` or `Tauri`)** with the 4-method `AxiomBridge` wrapping `child_process.spawn` (`stdin`/`stdout` pipes).
4. **Port `axiom_orchestrator_dashboard.html` into React/Tailwind views**, replacing the `setInterval` simulation with `bridge.onEvent(...)`.
5. **Replace all placeholder hardware/model text** (RTX 4090 / 24 GB / 32L / 4096) with live values emitted by `app.exe`.
6. **Package for double-click launch** (`Axiom.exe` bundling the UI + `core/app.exe` + required DLLs).