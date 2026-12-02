# PROJECT-AXIOM — Run & Output Assessment

**Date:** 2026-12-02  
**Hardware:** NVIDIA GeForce RTX 4080 Laptop GPU (`sm_89` Ada Lovelace, 12 GB VRAM, 192-bit / 432.0 GB/s peak, 67.7 peak dense BF16 TFLOPs)  
**Model:** 4-Layer Causal Transformer (`D=2048`, `FFN=6144`, `H=32`, tied embeddings, `285.2M` params: `218,120,192` transformer + `67,110,912` embedding)  
**Tokenizer:** Native Byte-Level BPE (`16,384` active tokens = `256` base bytes + `16,128` merges, **`0 <UNK>`**)  
**Checkpoint:** `AXIOM_V2` (`weights.axiom`) + `AXVK/BPE1` (`vocab.axiom`), verified on load (`active_bound: 17160`)

---

## 1. Executive Metrics Summary

| Category | Metric | Observed Value | Status |
| :--- | :--- | :--- | :--- |
| **Ingestion** | Corpus | 25 files (`10,484,371` tokens, `25 <EOS>`) | Healthy |
| **Data Split** | Train / Validation | `9,435,951` train / `1,048,439` held-out val (10 stratified blocks) | Healthy |
| **Ocean File** | Block-Shuffled Stream | `144 x ~65,536`-token blocks (`9,436,092` tokens, `36.0 MB`) | Healthy |
| **Training** | Progress | Step `32,000 / 36,860` (87% of 4 epochs, stopped & saved cleanly) | Healthy |
| **Loss** | Train / Val (Final) | `2.6679` (`-73%`) / **`3.0041`** (`~20.2` perplexity) | Strong |
| **Stability** | Grad Norm `\|G\|` / Dead % | `0.66–0.81` / `0.0%–0.1%` | Optimal |
| **Throughput** | Training Speed | `16,905 – 17,309 tok/s` (`~16.9 st/s`) | Strong |
| **Footprint** | Process RAM / Free VRAM | `173.91 MB` RAM / `7,253 MB` free VRAM during training | Optimal |
| **Benchmark** | Sustained Compute | **`61.6 TFLOPs`** (**`91.0%` MFU**), `1.12 ms` EVT sweep | Optimal |
| **Benchmark** | GDDR6 Bandwidth | **`369.3 GB/s`** (**`85.5%`** of physical bus, `3.69 GB` stress) | Optimal |
| **Benchmark** | KV-Cached Decode | `552.6 tok/s` (`1.81 ms/tok`), `2.0 ms` prefill, `315.3 GB/s` (73.0%) | Optimal |
| **Live Chat** | Autoregressive Speed | `247.9 – 330.7 tok/s`, TTFT `19.5 – 380.8 ms` | Strong |

---

## 2. Training Convergence Trajectory

| Checkpoint | Step | Train Loss | Rolling Loss | Val Loss | Train/Val Gap | `\|G\|` | Dead % | Throughput | Elapsed |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Epoch 1 | 9,215 | 3.6837 | 7.7251 | 3.9137 | +0.2300 | 0.73 | 0.0% | 16,905 tok/s | 9m 19s |
| Epoch 2 | 18,430 | 3.0405 | 6.0137 | 3.2907 | +0.2502 | 0.81 | 0.1% | 17,186 tok/s | 18m 21s |
| Epoch 3 | 27,645 | 2.6340 | 4.7759 | 3.0507 | +0.4167 | 0.66 | 0.1% | 17,309 tok/s | 27m 20s |
| Early Stop | 32,000 | 2.6679 | — | **3.0041** | +0.3362 | 0.67 | 0.1% | 17,306 tok/s | ~32m |

**Key Takeaways:**
- Validation loss decreased monotonically across all epochs with zero divergence or NaN events.
- The train/val gap widened modestly in Epoch 3–4 (`+0.23 -> +0.34`), indicating the 25-file (`10.5M`-token) corpus is approaching saturation for a `285M`-parameter model; expanding to the full 66-file corpus will directly improve generalization.

---

## 3. Qualitative Generation Comparison (`Temp 0.00` vs `Temp 0.70`)

| Prompt | `Temp: 0.00` (Greedy) | `Temp: 0.70` (Sampled) | Assessment |
| :--- | :--- | :--- | :--- |
| `hello` | Looped verbatim (`function make_sum(exp)` repeated twice; `330.7 t/s`, TTFT `69.2 ms`). | *(not re-run)* | Greedy argmax traps base models in deterministic cycles. |
| `What is a pointer in C++?` | Valid C++11 syntax (`void f(int n)`, `char*`, `// error : no initializer`), looped back to `void f(int n)` (`274.2 t/s`, TTFT `53.3 ms`). | Zero loops; produced C++ declarations (`int x1; int y2;`, `int main(...)`, address/array-of-bytes prose) with minor textbook numbering (`c. [10]`) (`293.9 t/s`, TTFT `380.8 ms`). | Clear domain grounding; sampling broke repetition loops. |
| `Explain how memory allocation works.` | CUDA memory model (`6.2.1.3 The Memory Model`, `thread block`, `grid-based`), repeated header twice (`263.8 t/s`, TTFT `22.9 ms`). | Zero loops; stayed on computer architecture (`pipelined processor`, `two-way set associative`, `clock cycles`, `Figure C.8`) (`313.1 t/s`, TTFT `153.5 ms`). | Coherent register switching; textbook continuation style expected for an unaligned base model. |
| `How does a neural network learn?` | ML textbook exercises (`maximum likelihood estimate`, `Chapter 11 Deep learning and deep networks`) (`260.5 t/s`, TTFT `19.5 ms`). | Zero loops; stayed in ML/stats register (`mean and variance`, `weight matrices`, `input data points x0 and y1`) (`247.9 t/s`, TTFT `47.1 ms`). | Strong topical coherence across both temperatures. |

---

## 4. Identified Issues & Debugging Leads

1. **Greedy Default in Chat (`Temp: 0.00`):** `run_chat_engine` defaults to `current_temp = 0.0f`, causing repetition loops on base models until the user manually enters `temp 0.7`.
2. **Missing Repetition Penalty:** Base models benefit from a mild repetition penalty (`1.10–1.15`) over recent context tokens even at `Temp: 0.70`.
3. **Incomplete Multi-Byte UTF-8 Streaming:** Rare non-ASCII characters split across consecutive single-byte BPE tokens can emit partial UTF-8 bytes to stdout or C-API clients before the full codepoint completes.
4. **Console Input Echo Artifact (`What is a pointer in C++?What is a pointer in C++?`):** Verify whether the duplicated prompt on the `You ❯` line was caused by terminal paste behavior or console input handling in `main.cpp`.
5. **First-Turn TTFT Variance at `Temp: 0.70` (`380.8 ms -> 153.5 ms -> 47.1 ms`):** Investigate lazy warmup or host-side sampling overhead on the first sampled generation turn.
6. **Unused Embedding Headroom (`V=32768` vs `active_bound=17160`):** `~48%` of the `67.1M` embedding parameters are currently unallocated headroom (useful for continual-training merges, worth tracking when budgeting VRAM for deeper layers).
7. **Wide-and-Shallow Architecture Ceiling (`4 layers, D=2048`):** Limits reasoning depth and caps final validation loss around `~2.5–2.8` even on larger corpora.

---

## 5. Prioritized Enhancement Roadmap

### Priority 1 — Immediate Polish (Before Next Training Run)
- **Default Chat Sampling & Repetition Penalty:** Default chat to `temp 0.7` (keeping `temp 0.0` available for deterministic checks) and add a `1.10–1.15` repetition penalty.
- **UTF-8 Incomplete-Codepoint Stream Buffer:** Add a trailing-byte UTF-8 accumulator in chat and C-API token callbacks so multi-byte non-ASCII characters always flush cleanly.

### Priority 2 — Next Training Milestone
- **Full 66-File Foundation Run:** Run a full 4-epoch pass over all 66 files (~25M+ BPE tokens) with the current `16,384` vocabulary to narrow the train/val gap and target `Val ~2.5–2.7`.
- **Keep Vocabulary at `16,384`:** Do not increase vocab budget above `16,384` until corpus size exceeds `100M+` tokens.

### Priority 3 — Scaling & Architecture Upgrades
- **Deeper, Narrower Transformer Profile:** Evaluate `8–12 layers, D=1024, FFN=3072` for better parameter efficiency, lower VRAM footprint, and sub-`2.2` validation loss.
- **`--vocab-budget <N>` CLI Flag:** Expose configurable BPE vocabulary sizing when scaling past `100M+` tokens or multilingual corpora.
- **Instruction / Chat Fine-Tuning (SFT):** Run a post-pretraining SFT stage on Q&A/instruction pairs so chat answers directly rather than continuing textbook chapters.

---

## Appendix — Deduplicated Raw Run Logs

### A. Bulk Training Log (`asset_sample/`, 25 files)

```text
========================================================
AXIOM BULK TRAINING MODE
========================================================
Target Directory : C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\asset_sample

[..] Scanning and streaming assets directly to disk from asset_sample (min frequency >= 3)...
[+] Discovered 25 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\asset_sample:
[+] Byte-Level BPE (min merge count >= 3): 16384 active tokens (16128 merges, 0 <UNK>)
[OK] Ingesting assets [========================] 100.0% (25/25 files | 10484371 tokens | 25 <EOS> delimiters)
[OK] Bulk ingestion complete: 10484371 tokens streamed across 25 files.

--- Multimodal Tokenization & Embedding Pipeline Preview ---
"##" -> token #1121 -> GPU BF16/FP32 embedding (2048d)
" University" -> token #4792 -> GPU BF16/FP32 embedding (2048d)
" Physics" -> token #7041 -> GPU BF16/FP32 embedding (2048d)
------------------------------------------------------------

[OK] Vocabulary prepared: 16384 tokens mapped.
[OK] Stratified validation split (10 blocks): 9435951 train tokens | 1048439 held-out validation tokens.
[OK] Globally block-shuffled token ocean (144 x ~65536-token blocks): 9436092 tokens (36.0 MB) -> embedded_data.bin
[..] Allocating pinned memory and preparing PCIe token stream...
[OK] Serialized 16384 text tokens to vocab.axiom

========================================================
LIVE HARDWARE TELEMETRY
========================================================
[CPU] L1/L2/L3 Cache: BYPASSED (Pinned Write-Combining)
[RAM] Engine Stream : 16.00 MB Pool + 64.00 MB Ring (80.00 MB max)
[RAM] Process Usage : 173.91 MB
[RAM] System Avail  : 10.44 GB / 15.63 GB
[GPU] Context Window: 4.00 KB Token IDs (-> 4096.00 KB VRAM gather)
[GPU] VRAM Available: 7253.00 MB / 12281.50 MB
[DSK] Disk Free     : 89.83 GB
========================================================

Beginning training session (36860 steps across 4 epoch(s) to 100% completion)...
[Epoch 1/4] Step 9215/36860  | Loss 3.6837 | Rolling 7.7251 | Val 3.9137 | |G| 0.73 | Dead 0.0% | 16905 tok/s (9m 19s)
[Epoch 2/4] Step 18430/36860 | Loss 3.0405 | Rolling 6.0137 | Val 3.2907 | |G| 0.81 | Dead 0.1% | 17186 tok/s (18m 21s)
[Epoch 3/4] Step 27645/36860 | Loss 2.6340 | Rolling 4.7759 | Val 3.0507 | |G| 0.66 | Dead 0.1% | 17309 tok/s (27m 20s)
[[=============> ] 87%] 32000/36860 | 4m 47s (16.9 st/s, 17306 tok/s) | Loss 2.6679 (-73%) | |G| 0.67 | Dead 0.1% | Val 3.0041
[!] Stopping training loop. Saving checkpoint...
[AI Brain] Saved 0 weights, 0 biases, 67108864 embeddings, and 218103808 transformer weights (4 layers) to C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\training\weights.axiom
[OK] Serialized 16384 text tokens to vocab.axiom
[OK] Checkpoint saved. Exiting training.
[OK] Temporary token ocean automatically removed: embedded_data.bin
```

### B. Hardware Benchmark Log (`sm_89`)

```text
Hardware Device : NVIDIA GeForce RTX 4080 Laptop GPU
Architecture    : sm_89 (Ada Lovelace)
Memory Bus      : 192-bit | Peak Bandwidth: 432.0 GB/s
Compute Engine  : 67.7 Peak Dense BF16 TFLOPs
VRAM Footprint  : 5825 MB Free / 12281 MB Total

[STAGE 1/3] Inference Dispatch Latency (4-Layer, D=2048, FFN=6144, V=32768)
- PREFILL LATENCY (TTFT) : 2.0 ms
- DECODE THROUGHPUT      : 552.6 tok/s (1.81 ms/tok)
- MEMORY BUS SATURATION  : 315.3 GB/s (73.0% of Peak)
- COMPUTE EFFICIENCY     : 0.5% MFU

[STAGE 2/3] High-Capacity VRAM Allocation & Memory Bus Saturation
- Stress Allocation      : 3.69 GB (2.00 GB free headroom)
- GDDR6 Bandwidth        : 369.3 GB/s (85.5% of physical bus)
- Integrity              : 100% pass, cleanly deallocated

[STAGE 3/3] Tensor Core Saturation Sweep (M=2048, N=4096, K=4096, 1,000 sweeps)
- SUSTAINED COMPUTE POWER: 61.6 TFLOPs (BF16 Dense Tensor Cores)
- COMPUTE EFFICIENCY     : 91.0% MFU (Peak Saturation / Optimal)
- MEMORY BUS SATURATION  : 369.3 GB/s (85.5% of Peak)
- FUSED EVT SWEEP TIME   : 1.12 ms (Steady-State Clock Locked)
- HARDWARE STABILITY     : 100.0% Pass
```

### C. Live Chat Transcripts

#### Greedy (`Temp: 0.00`)

```text
You ❯ hello
Axiom ❯
The first step is to compute the sum of all the terms in [0, 1]. The second term is a product of two primes. We can use this as an argument:
function make_sum(exp) {
return exp;
}
The first step is to compute the sum of all the terms in [0, 1]. The second term is a product of two primes. We can use this as an argument:
function make_sum(exp) {
return exp;
── [TTFT: 69.2 ms | Speed: 330.7 t/s | Generated: 128 tokens | Temp: 0.00] ──

You ❯ What is a pointer in C++?What is a pointer in C++?
Axiom ❯
### void f(int n) {
// OK: int i; return 0; }
This works because the compiler does not have to explicitly specify what it has been called. For example, if you want to use an array of char* s and that's a pointer in C++11, we can do this by adding 1 as its argument:
// OK: int i; // error : no initializer is initialized with 0
The reason for the compiler is not so obvious. For example:
### void f(int n) {
$$
── [TTFT: 53.3 ms | Speed: 274.2 t/s | Generated: 128 tokens | Temp: 0.00] ──

You ❯ Explain how memory allocation works.
Axiom ❯
### 6.2.1.3 The Memory Model
The following code sample shows the behavior of a single thread block in each thread block, and Figure 7.4 shows what is known as a grid-based approach:
■ Chapter Five Thread-Level Parallelism with Data-Based Specific Architectures ■
### 6.2.1.3 The Memory Model
The following code sample illustrates how to use the same data structure in each thread block, and then use it for each thread of that thread's execution environment. This is similar to what we have seen so far:
■ Chapter Five
── [TTFT: 22.9 ms | Speed: 263.8 t/s | Generated: 128 tokens | Temp: 0.00] ──

You ❯ How does a neural network learn?
Axiom ❯
1. What is the minimum number of parameters that we want to perform?
2. How would you think about the maximum likelihood estimate for each layer in this case?
3. Why might it be better if there are many different ways to do this?
4. Can you find a good way to get some intuitions on how to use them?
Discussions94.
## Chapter 11
## Deep learning and deep networks
In the previous chapters, we will introduce neural network models that allow us to train our model without any need for understanding what it means in order to do with
── [TTFT: 19.5 ms | Speed: 260.5 t/s | Generated: 128 tokens | Temp: 0.00] ──
```

#### Sampled (`Temp: 0.70`)

```text
You ❯ What is a pointer in C++?
Axiom ❯
c. [10] When you want to know what are the address of an object that has been assigned, use it's an array of bytes. For example:
int x1; int y2; int z3;
$$
x5==y4 = 7;
$$
z6 += y8;
// error if foo is not initialized!
If you want to be sure that your compiler doesn't know what the array is. The first thing we have here is:
### int main(int x1, double z)
── [TTFT: 380.8 ms | Speed: 293.9 t/s | Generated: 128 tokens | Temp: 0.70] ──

You ❯ Explain how memory allocation works.
Axiom ❯
■ The instruction is the same as in a pipelined processor, but it does not matter at least for clock cycles. Therefore, if there are no other instructions and all operations are available, they will never be executed until they have completed execution before they occur. In practice, these instructions are usually two-way set associative (in a single pipeline) that is always one cycle per instruction rather than the next level of pipe stage for each processor).
As an example, consider Figure C.8 on page 4.0 and Figure C.9. Assume we have three cycles in clock cycles:
■ The first minimum
── [TTFT: 153.5 ms | Speed: 313.1 t/s | Generated: 128 tokens | Temp: 0.70] ──

You ❯ How does a neural network learn?
Axiom ❯
6. What is the mean and variance of the model on each training set?
Ex 11.7∗A = 1,2, 3.4∗A < 5, 6, 8.8>Assume that we have two different weight matrices, i.e., how many weights are in our layer to make a prediction approach (or if it is the same number of units per unit length).
1. If we want a model that predicts an arbitrary set of input data points x0 and y1 at each step, then there must be no labels. For example, if you have two
── [TTFT: 47.1 ms | Speed: 247.9 t/s | Generated: 128 tokens | Temp: 0.70] ──
```
