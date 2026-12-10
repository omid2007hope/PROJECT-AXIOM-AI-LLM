======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit

> 4

========================================================
AXIOM BULK TRAINING MODE
========================================================
Target Directory : C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\asset_sample

[..] Scanning and streaming assets directly to disk from asset_sample (min frequency >= 3)...

[+] Discovered 25 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\asset_sample:
[+] Byte-Level BPE (min merge count >= 3): 16384 active tokens (16128 merges, 0 <UNK>)
[OK] Ingesting assets [========================] 100.0% (25/25 files | 10484371 tokens | 25 <EOS> delimiters)

[OK] Bulk ingestion complete: 10484371 tokens streamed across 25 files.

--- Multimodal Tokenization & Embedding Pipeline Preview ---
"##" -> token #1121 -> GPU BF16/FP32 embedding (2048d)
" University" -> token #4792 -> GPU BF16/FP32 embedding (2048d)
" Physics" -> token #7041 -> GPU BF16/FP32 embedding (2048d)

---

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
[RAM] Process Usage : 173.93 MB
[RAM] System Avail : 7.57 GB / 15.63 GB
[GPU] Context Window: 4.00 KB Token IDs (-> 4096.00 KB VRAM gather)
[GPU] VRAM Available: 7253.00 MB / 12281.50 MB
[DSK] Disk Free : 91.34 GB
========================================================

Beginning training session (36860 steps across 4 epoch(s) to 100% completion)...
Controls:
[S] Save current model weights to weights.axiom
[R] Reset AI brain to chaotic state
[Q] Save and quit training loop

[Epoch 1/4] Step 9215/36860 | Loss 3.6804 | Rolling 7.7224 | Val 3.9016 | |G| 0.75 | Dead 0.0% | 16756 tok/s (9m 24s)
[Epoch 2/4] Step 18430/36860 | Loss 3.0327 | Rolling 6.0098 | Val 3.2878 | |G| 0.78 | Dead 0.1% | 17088 tok/s (18m 27s)
[Epoch 3/4] Step 27645/36860 | Loss 2.6270 | Rolling 4.7699 | Val 3.0392 | |G| 0.66 | Dead 0.1% | 17200 tok/s (27m 30s)
[OK] Done [================] 100% | Step 36860/36860 | Loss 2.3453 | Rolling 3.8846 (-76.2% vs 1st) | Val 2.9800 | |G| 0.70 | Dead 0.1% | 17254 tok/s | Elapsed 36m 33s

[OK] 100% of dataset learned: all embedded data on disk consumed.
[!] Automatically saving model checkpoint...
[AI Brain] Saved 0 weights, 0 biases, 67108864 embeddings, and 218103808 transformer weights (4 layers) to C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\training\weights.axiom
[OK] Serialized 16384 text tokens to vocab.axiom
[OK] Model checkpoint saved to weights.axiom
[OK] Temporary token ocean automatically removed: embedded_data.bin

========================================================
BULK TRAINING COMPLETED SUCCESSFULLY
========================================================
[OK] Model weights safely saved to: weights.axiom

Raw Asset Management (25 source files in asset_sample/):
[1] Keep files in asset_sample/ (Default)
[2] Archive processed files to asset_sample/archive/
[3] Purge (Delete) processed files from asset_sample/

> 1

# [i] Keeping all processed files in asset_sample/.

Press Enter to return to main menu...

======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit

> 3

========================================================
AXIOM HARDWARE BENCHMARK & KERNEL SATURATION
========================================================
Hardware Device : NVIDIA GeForce RTX 4080 Laptop GPU
Architecture : sm_89 (Ada Lovelace)
Memory Bus : 192-bit | Peak Bandwidth: 432.0 GB/s
Compute Engine : 67.7 Peak Dense BF16 TFLOPs
VRAM Footprint : 5825 MB Free / 12281 MB Total

---

[STAGE 1/3] Micro-Dispatch Latency & Decode Throughput Profile
[..] Warming up Tensor Cores (10 forward passes)...
[..] Executing 100 Hardware-Timed KV-Cached Decode Steps (4-Layer Transformer + Readout + Tied LM Head, D=2048, FFN=6144, V=32768)...

┌────────────────────────────────────────────────────────────────────────┐
│ PROJECT AXIOM v1.0 • INFERENCE DISPATCH LATENCY [sm_89] │
├────────────────────────────────────────────────────────────────────────┤
│ 1. PREFILL LATENCY (TTFT) : 6.6 ms │
│ 2. DECODE THROUGHPUT : 255.5 tok/s ( 3.91 ms/tok) │
│ 3. MEMORY BUS SATURATION : 145.7 GB/s ( 33.7% of Peak) │
│ 4. COMPUTE EFFICIENCY (MFU): 0.2% MFU (Tensor Core Saturation) │
└────────────────────────────────────────────────────────────────────────┘

---

[STAGE 2/3] High-Capacity VRAM Allocation & Memory Bus Saturation
[..] Querying dynamic GPU memory constraints & safety margin...
[OK] Dynamically allocated 3.69 GB synthetic tensors in VRAM (leaving 2.00 GB free VRAM headroom)
[OK] Vectorized GDDR6 memory streaming bandwidth: 263.5 GB/s (61.0% of physical bus)
[OK] 100% GPU memory copy integrity verified; VRAM cleanly deallocated.

---

[STAGE 3/3] Tensor Core Saturation Sweep (NVIDIA GeForce RTX 4080 Laptop GPU)
Configuration: M=2048, N=4096, K=4096 (68.7 GFLOPs/sweep)
[..] Locking GPU into P0 Boost Clock and executing 1,000 sustained sweeps...

┌────────────────────────────────────────────────────────────────────────┐
│ PROJECT AXIOM v1.0 • HARDWARE BENCHMARK & SATURATION [sm_89] │
├────────────────────────────────────────────────────────────────────────┤
│ 1. SUSTAINED COMPUTE POWER : 62.0 TFLOPs (BF16 Dense Tensor Cores) │
│ 2. COMPUTE EFFICIENCY (MFU): 91.6% MFU (Peak Saturation / Optimal) │
│ 3. MEMORY BUS SATURATION : 263.5 GB/s ( 61.0% of Peak) │
│ 4. VRAM STRESS ALLOCATION : 3.69 GB (2.00 GB Safe OS Headroom) │
│ 5. FUSED EVT SWEEP TIME : 1.11 ms (Steady-State Clock Locked)│
│ 6. HARDWARE STABILITY : 100.0% Pass (Steady Boost Clock) │
└────────────────────────────────────────────────────────────────────────┘

Press Enter to return to main menu...

======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit

> 1
> [..] Restoring vocabulary from: vocab.axiom...
> [OK] Loaded 16384 vocabulary tokens from vocab.axiom
> [..] Loading trained Axiom weights from: weights.axiom...
> [AI Brain] Loaded 4-layer transformer attention & SwiGLU weights from checkpoint.

# [AI Brain] Successfully loaded weights and embeddings from C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\training\weights.axiom and synced to GPU.

       PROJECT AXIOM — Ada Lovelace sm_89 Trained Transformer Brain

========================================================================
Model Architecture : Multi-Layer Causal Transformer (4 layers, D=2048, FFN=6144, H=32)
Weights Checkpoint : weights.axiom (218120192 transformer + 67110912 tied embedding params)
Context Window : 1024 tokens (4194304 bytes BF16)
Compute Hardware : CUTLASS v4.8.0 Tensor Cores (sm_89) + GPU Argmax
Vocabulary Size : 16384 tokens mapped (active bound: 17160)

---

## Commands: 'exit' to quit | 'clear' to reset context | 'temp <val>' for sampling

You ❯ what is a pointer in C/C++?

Axiom ❯ "David D.h"

### #include "File D.h"

### #include "Linux for #include "File C.h"

The C++ standard library provides two C++ mechanisms:

• The C++ standard library offers facilities for expressing the C++ standard library, but it provides a few standard facilities for defining them. • The C++ standard library defines a set of facilities for representing the standard library and implementation of C++ in C++11. This chapter describes the #include template arguments. They are described in detail in §5.2.5.

### 1.1.3 The C++ Standard Library

The C++ standard library defines a variety of facilities for defining and using them. These are primarily useful when you have a variety of facilities to represent a particular set of features. In particular, the standard library provides a convenient way of specifying an interface. For example, the C++ standard library provides the C standard library facilities provided by the C++ standard library and ISO C++ standard library, and many standard-library components that can be used for a variety of C++.

### 1.2.4 C++11

Chapter 1

C++11 features, C++14 features, and #include only for built-in types that are defined in a few standard-library facilities. These are the most widely used and useful abstractions that support the C++11 standard library.

This chapter presents the C++11 standard-library facilities and their use of different features. In particular, we use the ''C++ language'' as the standard library: libraries, and libraries, libraries, libraries, and libraries. These libraries are organized in the C++ standard library and library:

[1] Prefer libraries to templates and classes to support their own facilities. [2] Use facilities that are not part of a C++ standard library. The standard library defines the standard library's facilities for built-in types. This chapter describes how templates and other uses of the library are important for understanding how those features can be used. In particular, they are often called the C++ standard library facilities.

### 1.2.4 Enumerations

C++ is an area that is not part of any type in C++, but also provides the same language facilities. The standard library provides a ''C with Classes'' (§5.3.
── [TTFT: 111.0 ms | Speed: 285.9 t/s | Generated: 512 tokens | Temp: 0.70] ──

You ❯ Give me a code which prints hello worl

Axiom ❯ "The C++ standard library has the same support for all C++11 features. The C++ standard library provides a ''C with Classes'' implementation (§6.2, Chapter 14). A ''C with Classes'' is the standard library for C++98. However, it has the standard library facilities and classes. In particular, it provides a separate class and its facilities to allow users to use them without their own classes. The ISO C++ standard library offers the standard-library facilities and libraries supporting their own facilities. A #include "C++ was the first to provide a set of language features (e.g., a set of requirements for a language or a set of fundamental types).

### 1.3.4 Syntactic Types

The standard library provides type-safe classes and classes that are not directly implemented in code. This chapter introduces the standard library facilities, but also provides the basic language facilities supporting classes. The ISO C++ standard library offers ''the standard library'' for C++'s abstraction mechanisms, such as C++ (§12.2.4), C++ (§13.1.3), and C++'s support for C++'s support for C++'s support for C++.

### 1.3.4 Classes

The C++ standard library provides a set of fundamental types, such as the standard library:

• A type that is used to represent the most part of a program (a range, +, etc.) • A type that is used to represent a set of types and its elements • A type that can be used to represent a set of types (§3.2.3, §6.3.4) • A type that is used to represent a set of types (§3.2.1, §11.3.2, §10.3) • A type that can be used for different types (§3.2.3, §11.4) • A type that can be used to represent the type of an object • A type that can be used to represent the type of an object

• A type that can be used to represent a type, such as int, unsigned int, long, or long. • A type that can be used to represent a type, such as int, long, long, and long. • A type that can be used to represent a type that can be used to represent
── [TTFT: 1875.1 ms | Speed: 157.6 t/s | Generated: 512 tokens | Temp: 0.70] ──

You ❯ 2+2=

Axiom ❯ #include "Names of types or functions.'' A type that can be used to represent a type with the same type as its argument. For example:

class X { public:

// definition:

X(const X& a); void f(int); };

The definitions are defined in <type , and +=. The type is defined in <type , so that the argument type is used to represent the type of the types it holds. The result of an argument cannot be used to represent a type that can be used for the type of a template:

X& operator<<(const X& a)

// error : X(a,b)

// OK

The type is used to represent an int when its argument is used as an argument to represent the value of an int

A type used in the same way as an argument for a type (§4.2). For example:

// type

• A type that can be used for a type or a type (§3.3) • A void (§3.3.3) • A type is a nonmember function that type and function. • A type can be a type called type (§4.2, §16.2.3, §17.4). • An array is defined by a constructor:

### void f() {

// function = a type };

### int main() {

// definition

int x = void f(int& x)

// type }

// type };

A class X is defined to be a type that is the same type that has been declared types and (§12.2.1, but not defined in a header <c> function<typename C++ = // <X> <stddef int main() and <std::initializer_binary type and template arguments (§1.4, §16.3.2, §17.3.1 and ...

§3.3.2, §23.2, §1.3, + and (§3.3). • A template template<typename...>, const in C++, +, and <cstd::initializer_bindices (§iso.1) template arguments are defined in the
── [TTFT: 4705.1 ms | Speed: 110.2 t/s | Generated: 512 tokens | Temp: 0.70] ──

You ❯

======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit

> 2
> --- test_path AI ---

=== Path Resolution Test Suite ===
PASS [Core directory exists]
PASS [Core is valid directory]
PASS [asset_sample folder exists]
PASS [models folder exists]
PASS [training folder exists]
=== Path Resolution Test Suite: 5 passed, 0 failed ===
--- test_ifstream AI ---

=== Binary Asset Stream Test Suite ===
PASS [Photo.jpeg opened successfully]
PASS [Photo.jpeg file size > 0 bytes]
PASS [Video.mp4 opened successfully]
PASS [Video.mp4 file size > 0 bytes]
PASS [Voice.ogg opened successfully]
PASS [Voice.ogg file size > 0 bytes]
=== Binary Asset Stream Test Suite: 6 passed, 0 failed ===
--- test_embeddings AI ---

=== Embedding Test Suite ===

[1] Tokenization
[OK] Ingested Photo.jpeg (127.5 KB) -> 130513 tokens mapped
[OK] Ingested Video.mp4 (12.1 KB) -> 12424 tokens mapped
[OK] Ingested Voice.ogg (60.8 KB) -> 62254 tokens mapped
PASS [tokenized_data non-empty]
PASS [return value == input.tokenized_data]: 205212
PASS [main_dictionary populated]
PASS [image IDs < video IDs (no overlap)]
PASS [video IDs < voice IDs (no overlap)]
PASS [media IDs < main text IDs (no overlap)]

[2] Embedding size
PASS [streamed large embedding dataset without OOM]: 0

=== Embedded Data Test Result ===
Successfully generated 420274176 elements! (streamed to disk)
First 1000: 0.0178223 -0.020752 -0.0202637 -0.0184326 -0.0106812 0.0108643 -0.00292969 0.00933838 -0.0120239 0.00811768 -0.00439453 -0.00133514 -0.0180664 -0.00154877 -0.00662231 0.0153809 -0.00512695 -0.0153198 0.0174561 -0.00411987 -0.0161133 -0.00337219 0.00756836 0.0132446 0.0111694 -0.0219727 0.0152588 -0.0167236 0.00524902 0.00704956 0.00296021 -0.00130463 -0.00662231 0.0168457 0.00159454 0.010376 0.015564 -0.0153809 -0.0130005 -0.020874 0.0164795 0.0200195 -0.00014782 0.0216064 0.00927734 -0.00230408 0.00750732 -0.0172119 0.0179443 0.00463867 -0.0162354 -0.00952148 -0.00927734 -0.0139771 0.0116577 0.0202637 0.0142212 0.0130005 0.0109253 0.00622559 -0.0187988 -0.0167236 -0.0213623 0.000831604 0.0161133 -0.00408936 -0.00720215 0.00778198 -0.0163574 -0.0151367 -0.012085 0.00230408 -0.0133667 -0.00346375 0.012207 0.0158691 0.0115356 0.00262451 0.00332642 -0.0220947 0.00842285 0.00671387 0.0159912 0.0170898 -0.0123901 0.015625 -0.00476074 -0.0045166 0.0117188 -0.00854492 -0.00927734 -0.0134277 0.0159912 -0.00331116 -0.00540161 -0.00726318 -0.000318527 -0.0146484 -0.00897217 0.0131226 -0.0088501 -0.0113525 0.00534058 0.00817871 0.0137329 0.0124512 -0.00494385 -0.0142822 -0.0184326 0.0177002 -0.00479126 0.00616455 0.00610352 0.0107422 0.0172119 -0.0020752 0.0090332 0.00732422 -0.00878906 0.00360107 -0.0170898 0.00439453 0.0130615 0.0153809 -0.0137329 0.00224304 -0.0157471 -0.0136719 0.0133057 0.0212402 0.0145874 -0.00582886 0.0128784 0.0212402 -0.00424194 0.012207 -0.00674438 0.00497437 -0.00445557 -0.0147705 -0.0219727 -0.0218506 0.00631714 -0.00038147 -0.0194092 -0.0112305 0.0211182 0.00653076 -0.0101318 -0.00811768 -0.0128174 0.00811768 0.0195312 -0.0111084 0.003479 -0.0205078 0.0218506 0.00634766 0.00265503 0.0141602 0.0213623 -0.019043 -0.000606537 0.0108643 -0.0186768 -0.0116577 0.0174561 -0.0201416 0.0158691 -0.00340271 -0.00860596 -0.0187988 0.0167236 -0.0137329 0.0101318 -0.00518799 -0.0134888 0.0178223 0.0168457 -9.72748e-05 -0.000553131 0.000225067 0.0220947 -0.0106201 0.00970459 -0.0196533 0.0213623 -0.0055542 -0.0220947 0.000511169 0.00891113 0.0147705 -0.0102539 -0.0213623 -0.00866699 -0.0155029 0.0130615 0.00958252 0.020752 0.0112305 0.0166016 0.0125732 0.00558472 0.019043 0.0158691 -0.00976562 0.0202637 0.00337219 0.00994873 0.0203857 0.00476074 0.0120239 0.00650024 0.010376 0.0114746 -0.000282288 -0.00267029 -0.019165 0.0122681 0.0151367 0.0195312 0.0129395 0.000827789 0.00897217 -0.0142822 -0.00585938 0.0062561 -0.00485229 -0.0136108 0.0185547 -0.00787354 0.0112305 -0.0108032 -0.015564 0.00933838 -0.00842285 -0.00576782 -0.00198364 0.000587463 0.00994873 0.00390625 0.0111084 -0.00180054 0.0181885 -0.00363159 -0.0140991 -0.0145264 -0.0025177 0.0203857 -0.00022316 0.00946045 -0.00527954 -0.00909424 0.00683594 0.0167236 -0.0112915 -0.0153198 0.00933838 0.00708008 0.0175781 -0.0213623 -0.0106812 0.00177002 -0.00946045 -0.00933838 0.010498 -0.0184326 -0.0206299 -0.0166016 -0.015625 0.0169678 0.0180664 -0.00549316 0.00778198 0.0114746 0.0119019 0.0112915 -0.00300598 0.00466919 -0.0100708 -0.00113678 0.0143433 -0.0115967 0.00891113 0.00866699 -0.0206299 0.00537109 0.00384521 -0.00698853 -0.0142822 -0.00860596 0.0128174 -0.00732422 -0.0150146 0.0189209 -0.000389099 -0.012207 -0.0164795 0.0123291 -0.0112915 0.00286865 -0.0135498 0.0131836 -0.00976562 -0.00485229 -0.0018158 -0.0057373 0.0177002 0.0213623 0.0174561 -0.0109253 -0.0157471 0.0019455 0.0072937 -0.0186768 0.010376 -0.00646973 0.00613403 -0.0180664 -0.0137329 0.00107574 -0.0157471 -0.0167236 0.0127563 0.0140991 0.00570679 -0.0119629 0.0175781 -0.0154419 -0.0157471 0.00500488 0.00384521 -0.0201416 0.00159454 0.000142097 0.0162354 -0.0200195 0.0118408 -0.00793457 -0.0159912 -0.0127563 0.0203857 -0.0209961 0.00396729 0.0117798 0.0067749 -0.0192871 0.0212402 -0.00750732 -0.00799561 0.0098877 -0.00717163 -0.0090332 0.00921631 -0.0125732 -0.00518799 0.0168457 -0.0127563 0.0197754 0.0158691 -0.0174561 -0.00714111 -0.00408936 -0.00346375 -0.00241089 -0.0113525 0.00292969 0.00334167 0.00296021 -0.015625 -0.0195312 -0.0140991 -0.0175781 0.00314331 -0.017334 -0.0149536 -0.00686646 -0.00686646 0.00424194 -0.000434875 -0.00836182 -0.0192871 -0.0186768 0.0178223 0.0217285 -0.0126953 0.00357056 -0.000671387 0.0187988 -0.0114746 -0.000339508 -0.00408936 0.0217285 -0.0174561 -0.0214844 0.0136108 0.00817871 -0.00534058 -0.00595093 -0.0111084 -0.0130005 0.020752 0.0214844 -0.0157471 0.00112152 0.0124512 -0.00209045 0.000968933 0.00778198 -0.00334167 -0.00119019 0.0170898 0.00430298 -0.0167236 0.0184326 0.0195312 -0.0172119 0.00378418 -0.000156403 -0.00698853 0.020752 0.0178223 0.0163574 0.013855 -0.00762939 -0.0206299 -0.010437 -0.0172119 -0.019043 3.21865e-05 -0.00668335 -0.00479126 0.0126343 -0.00224304 0.0205078 -0.00595093 0.00512695 -0.00393677 -0.00360107 -0.0179443 0.00933838 -0.0216064 0.0162354 -0.00270081 0.0174561 0.00473022 -0.00527954 0.0172119 0.00479126 0.0162354 -0.0110474 0.00280762 -0.00196838 0.0144653 0.0153809 -0.0186768 0.0166016 -0.0194092 -0.00817871 0.0153809 0.0157471 -0.00476074 0.0217285 -0.00101471 -0.0219727 0.00964355 0.0109253 0.019043 0.0142212 -0.00778198 -0.0195312 0.0178223 -0.00933838 -0.00866699 0.0169678 -0.00897217 0.0133667 0.00518799 0.00933838 -0.0101318 0.0148926 -0.0211182 -0.00848389 0.0131836 -0.0100708 -0.0115967 0.0119629 0.0148926 -0.0220947 -0.0111084 -0.00415039 -0.0189209 0.0130005 0.00726318 -0.00105286 0.00124359 -0.0202637 0.00662231 0.00915527 0.0111694 -0.0111084 0.0203857 -0.0195312 -0.00144958 0.00762939 0.0175781 -0.0111084 0.00466919 -0.00588989 -0.00662231 -0.00382996 -0.00509644 -0.00631714 0.012207 -0.0185547 0.00610352 -0.00540161 -0.0184326 0.0180664 0.00704956 -9.53674e-05 0.0194092 0.00341797 0.00823975 0.0102539 0.019165 -0.0197754 -0.0192871 -0.00485229 0.00588989 0.00982666 -0.0200195 -0.0203857 0.0130615 0.0212402 -0.017334 -0.0123291 0.00113678 0.0147705 -0.0195312 -0.0209961 0.0117798 0.000915527 0.0201416 0.0123291 0.00561523 -0.0155029 0.0177002 -0.00082016 0.000282288 -0.0117188 0.0078125 -0.00769043 0.0147095 0.0139771 0.0143433 0.00799561 0.00933838 0.0181885 -0.00309753 -0.0179443 0.0114136 0.000212669 0.0163574 0.0078125 -0.00891113 0.00631714 0.00265503 0.0202637 -0.0130615 -0.00521851 -0.0130005 0.00653076 -0.0123901 0.00349426 0.0153809 -0.00915527 0.0123291 -0.000659943 0.0169678 -0.0122681 0.0126343 0.000385284 -0.0145874 0.00811768 0.010498 0.0213623 -0.0139771 0.00218201 0.0133667 -0.0126343 -0.0209961 -0.0128174 -0.019043 -0.0111084 -0.0102539 -0.0198975 -0.00668335 -0.00909424 0.000808716 0.00436401 0.00466919 0.0151978 -0.00363159 -0.00512695 0.00320435 -0.0149536 0.019043 -0.00891113 0.00123596 0.00192261 0.020752 0.0142822 -0.012146 0.0129395 -0.00476074 0.00842285 -0.0187988 0.0106812 0.00521851 0.0166016 0.00262451 0.0197754 -0.00793457 0.00610352 -0.0180664 0.0174561 -0.00314331 0.00735474 -0.00254822 0.0194092 0.0154419 0.00769043 -0.00497437 0.0174561 -0.0217285 -0.017334 0.0172119 0.015564 -0.0214844 -0.00285339 -0.0196533 -0.00695801 -0.0158691 -0.000553131 0.0172119 0.00683594 -0.000492096 -0.00289917 -0.020874 0.0183105 -0.0201416 0.00628662 -0.0102539 0.0134277 0.00418091 -0.0111084 0.00848389 -0.0078125 0.0131226 -0.00430298 -0.0209961 -0.0170898 0.0181885 -0.0196533 -0.0062561 0.0133057 -0.0151978 -0.0137939 0.0201416 -0.00823975 -0.0019989 -0.010437 0.0153809 0.0203857 0.0131226 -0.0214844 -0.0055542 -0.00424194 0.00460815 0.0183105 0.00184631 0.0123901 0.00387573 -0.000261307 0.00367737 -0.0197754 0.0137329 -5.72205e-06 0.00469971 0.0161133 0.00680542 0.0158691 -0.0209961 -0.00170135 -0.0150757 -0.0090332 -0.0170898 -0.00285339 0.00299072 0.00799561 0.00909424 -0.0155029 -0.013855 -0.00744629 0.00872803 0.00695801 0.0153198 -0.012146 0.0168457 -0.000686646 0.00209045 0.0161133 0.0140381 0.0146484 -0.00192261 0.00909424 -0.0109253 0.0181885 -0.00340271 -0.0195312 0.0198975 0.0130615 -0.0164795 -0.000823975 0.0196533 0.0174561 0.0186768 0.00769043 -0.0125732 -0.00714111 -0.0071106 -0.0112915 0.00958252 0.020874 0.00772095 -0.00897217 0.0175781 0.00147247 -0.00915527 0.0115967 -0.0209961 0.0214844 0.00341797 -0.00909424 -0.0177002 -0.019165 -0.0148315 0.0108643 0.00567627 -0.0178223 -0.00769043 0.00341797 0.0218506 0.00878906 0.00878906 0.0175781 0.010437 -0.0115356 -0.0194092 0.00164032 -0.0125732 -0.00436401 -0.0164795 -0.0170898 0.00231934 -0.0189209 -0.00469971 0.000602722 0.00296021 0.00650024 -0.00233459 -0.00349426 0.00598145 -0.019165 0.0209961 0.00915527 -0.00289917 -0.020752 0.0122681 0.00939941 -0.0161133 -0.000155449 0.0200195 0.00236511 0.00552368 -0.0174561 0.00177765 0.0100098 0.00939941 0.00411987 -0.019165 0.0218506 -0.00323486 -0.0157471 -0.0158691 0.0088501 -0.00172424 -0.020874 0.0147095 -0.0166016 0.017334 -0.0174561 -0.00463867 -0.0133057 0.0180664 -0.00506592 0.00317383 -0.0027771 -0.0142822 -0.0140991 0.000530243 0.013916 0.0123901 0.013916 -0.0194092 -0.0206299 0.0128174 0.000347137 -0.00273132 -0.012207 -0.0189209 -0.0145264 -0.00482178 -0.0134888 0.0201416 0.0169678 0.0129395 -0.0128174 0.00463867 0.019043 -0.0133057 0.0209961 -0.000679016 0.0078125 0.015564 0.0114136 0.00927734 0.00457764 -0.0109863 -0.00257874 0.0128174 -0.020752 -0.0123291 -0.0178223 0.00588989 -0.0117798 -0.0194092 0.0110474 -0.00156403 -0.0130615 -0.0174561 -0.0166016 0.00964355 0.0112305 -0.0164795 0.00549316 0.0126343 0.00805664 -0.0151367 -0.0136108 -0.0166016 -0.010498 0.0153198 -0.0102539 -0.0132446 -0.0071106 -0.0185547 -0.0169678 0.0137939 -0.0178223 0.0158691 -0.0197754 0.0170898 0.000984192 0.00360107 -0.0062561 -0.00549316 0.0112915 -0.0175781 0.015625 0.0019989 0.00393677 -0.0169678 -0.0200195 -0.0148926 0.0185547 -0.0212402 -0.00183868 0.00598145 0.0201416 0.00558472 0.0169678 0.00616455 0.013916 0.00744629 0.0220947 0.00418091 0.00457764 -0.00970459 -0.00376892 -0.0112305 -0.0145264 -0.0147705 -0.0196533 0.0158691 -0.00482178 0.0114746 0.0185547 -0.0032959 0.00216675 0.0101318 0.0140381 -0.00759888 -0.00366211 -0.00579834 0.0218506 -0.017334 -0.012207 -0.0144653 0.012085 0.0072937 0.019165 0.0134888 -0.00305176 -0.0120239 -0.00375366 0.00267029 -0.0136108 0.0109863 -0.00454712 0.00109863 7.77245e-05 0.0147705 0.0218506 -0.0164795 0.00222778 -0.0162354 -0.00105286 0.0113525 -0.0134888 -0.0219727 0.00692749 0.0167236 0.0011673 0.0186768 -0.000717163 -0.0201416 0.0157471 0.0218506 0.00927734 -0.0195312 0.00119019 -0.0159912 -0.0072937 0.010498 0.0168457 0.0153198 0.000499725 -0.0107422 0.0043335 0.0209961 -0.0100708 0.00386047 -0.0125122 -0.00494385 0.0103149 0.015625 0.0145874 0.0172119 0.0133057 -0.00811768 -0.00842285 0.0032959 0.010498 -0.00328064 -0.00830078 0.0071106 -0.00479126 0.000835419 -0.0123291 0.00769043 0.015625 -0.0169678 -0.0198975 -0.00741577 0.0065918 0.00314331 0.0196533 0.00191498 -0.000476837 -0.0205078 0.0126343 0.0114136 -0.013855 -0.0103149 0.0116577 0.0177002 -0.00128174 0.0144043

[3] Embedding table
PASS [embedding_table entries <= unique token count]
PASS [embedding_table non-empty]
PASS [every embedding vector has token_dim elements]

[4] BF16 value range
PASS [all BF16 values within [-1/sqrt(D), +1/sqrt(D)] init bound]
PASS [at least one non-zero embedding value]

[5] BF16 type size
PASS [sizeof(bfloat16_t) == 2 bytes]: 2

[6] Disk output
PASS [database/embedded_data.bin exists]
PASS [file size == embedded.size * sizeof(bfloat16_t)]: 840548352

[7] Idempotency
PASS [second run produces identical non-empty tokens]
PASS [second run produces same non-empty embedding size]
PASS [deterministic: same embedding values on re-run]

=== Embedding Test Suite: 18 passed, 0 failed ===
--- test_tokenization AI ---

=== Tokenization & Modality Test Suite ===
[OK] Ingested Photo.jpeg (127.5 KB) -> 130513 tokens mapped
[OK] Ingested Video.mp4 (12.1 KB) -> 12424 tokens mapped
[OK] Ingested Voice.ogg (60.8 KB) -> 62254 tokens mapped
PASS [Tokenized stream is non-empty]
PASS [Parser output matches input.tokenized_data]: 205212
PASS [Main vocabulary populated]
PASS [Image vocabulary populated]
PASS [Video vocabulary populated]
PASS [Voice vocabulary populated]
PASS [Embedded output matches tokens * token_dim]
PASS [Embedding lookup table is populated]

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_assets:
[+] Byte-Level BPE (min merge count >= 2): 257 active tokens (1 merges, 0 <UNK>)
[OK] Ingesting assets [========================] 100.0% (4/4 files | 205232 tokens | 4 <EOS> delimiters)
PASS [bulk_tokenize_directory processes files in test_sandbox_assets]
PASS [bulk_tokenize_directory produces non-empty token stream]
PASS [bulk_tokenize_directory populates image namespace]
PASS [bulk_tokenize_directory populates video namespace]
PASS [bulk_tokenize_directory populates voice namespace]
PASS [bulk_parser tracks all processed bulk files]: 4

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_assets:
[+] Byte-Level BPE (min merge count >= 2): 257 active tokens (1 merges, 0 <UNK>)
[OK] Ingesting assets [========================] 100.0% (4/4 files | 205232 tokens | 4 <EOS> delimiters)
PASS [bulk_tokenize_directory strictly ignores archive folder]: 4
[!] Invalid or non-existent asset directory: "non_existent_folder_xyz"
PASS [bulk_tokenize_directory safely returns 0 on missing dir]: 0
[OK] Serialized 17 text tokens to test_serialization.vocab
PASS [parser.save_vocabulary() succeeds]
PASS [Serialized vocabulary file exists on disk]
[OK] Loaded 17 vocabulary tokens from test_serialization.vocab
PASS [parser.load_vocabulary() succeeds]
PASS [Loaded main_dictionary size matches original]: 17
PASS [reverse_main_dictionary populated with all tokens]: 17
PASS [Every token and reverse mapping restored bit-for-bit]
PASS [Embedding table automatically reconstructed on load]: 17
[!] Fatal: Invalid magic bytes in vocab file: test_corrupt.vocab (expected 'AXVK')
PASS [load_vocabulary() rejects invalid magic bytes]
[!] Fatal: Invalid magic bytes in vocab file: test_trunc.vocab (expected 'AXVK')
PASS [load_vocabulary() rejects truncated file header]
[!] Failed to open vocabulary file: non_existent_vocab_file.axiom
PASS [load_vocabulary() fails cleanly on missing file]
[i] Preserving existing vocabulary at test_serialization.vocab (no text tokens in current dataset).
PASS [save_vocabulary() with empty input returns true without error]
PASS [save_vocabulary() preserves existing file size on empty dictionary]: 207
[i] Vocabulary file test_zero.vocab contains 0 text tokens; preserving initialized vocabulary.
PASS [load_vocabulary() succeeds on 0-token file]
PASS [load_vocabulary() preserves in-memory dictionary on 0-token file]: 1

[+] Phase 1.3: Native Byte-Level BPE & Zero-<UNK> Invariants

[+] Discovered 1 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_freq:
[+] Byte-Level BPE (min merge count >= 3): 269 active tokens (13 merges, 0 <UNK>)
[OK] frequency_corpus.txt (139 B) -> Text: 85 tokens mapped
PASS [bulk_tokenize_directory processed BPE corpus]: 1
PASS [bulk_tokenize_directory enables native byte-level BPE]
PASS [BPE vocabulary includes 256 base bytes plus learned merges]
PASS [BPE learned frequent subword merges (count >= 3)]
PASS [All 256 base bytes mapped at [TEXT_START_ID..TEXT_START_ID+255]]
PASS [All BPE token IDs strictly in [TEXT_START_ID, TEXT_MAX_ID]]
PASS [Native byte-level BPE emits 0 <UNK> tokens across rare/inflected/UTF-8 text]: 0
PASS [Byte-level BPE corpus decode matches original UTF-8 text byte-for-byte]
PASS [tokenize_for_inference encodes unseen rare/UTF-8 text with 0 <UNK>]
PASS [tokenize_for_inference keeps BPE vocabulary read-only]: 269
PASS [tokenize_for_inference + decode_byte_tokens roundtrips unseen UTF-8 losslessly]
PASS [compute_vocabulary_checksum returns non-zero 64-bit hash]
[OK] Serialized 269 text tokens to test_bpe_roundtrip.vocab
PASS [save_vocabulary() persists BPE1 merge table cleanly]
[OK] Loaded 269 vocabulary tokens from test_bpe_roundtrip.vocab
PASS [load_vocabulary() restores BPE1 vocabulary cleanly]
PASS [Loaded BPE vocabulary enables byte_pair_enabled]
PASS [Loaded BPE merge table count matches original]: 13
PASS [Vocabulary checksum is bit-for-bit identical after save/load roundtrip]: 3369061248075734020
PASS [Restored BPE tokenizer produces identical token IDs]

[+] Discovered 1 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_freq:
[OK] frequency_corpus.txt (139 B) -> Text: 16 tokens mapped
PASS [Capacity boundary: preserved dictionary never exceeds TEXT_MAX_ID]

[+] Discovered 1 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_continual:
[+] Byte-Level BPE (min merge count >= 2): 265 active tokens (9 merges, 0 <UNK>)
[OK] doc_a.txt (34 B) -> Text: 8 tokens mapped

[+] Discovered 2 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_continual:
[+] Byte-Level BPE (min merge count >= 2): 271 active tokens (15 merges, 0 <UNK>)
[OK] doc_a.txt (34 B) -> Text: 7 tokens mapped
[OK] doc_b.txt (48 B) -> Text: 9 tokens mapped
PASS [preserve_vocabulary keeps every existing BPE token ID immutable]
PASS [preserve_vocabulary keeps existing BPE merge ranks immutable]
PASS [preserve_vocabulary appends new merges and updates vocabulary checksum]
PASS [Continual BPE encodes old + new + unseen terms losslessly with 0 <UNK>]

[+] Streaming Ingestion & Block-Shuffled Ocean Pipeline

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\test_sandbox_stream:
[+] Byte-Level BPE (min merge count >= 2): 310 active tokens (54 merges, 0 <UNK>)
[OK] doc_1.txt (255.5 KB) -> Text: 84000 tokens mapped
[OK] doc_2.txt (255.5 KB) -> Text: 84000 tokens mapped
[OK] doc_3.txt (255.5 KB) -> Text: 84000 tokens mapped
[OK] doc_0.txt (255.5 KB) -> Text: 84000 tokens mapped
PASS [Streaming ingestion processed 4 files]: 4
PASS [Streaming ingestion avoids buffering tokens in input.tokenized_data]
PASS [Streaming ingestion wrote > 140k tokens directly to disk]
PASS [Staging file size matches exact streamed token count (4 B/token)]: 1344016
[OK] Stratified validation split (10 blocks): 302414 train tokens | 33609 held-out validation tokens.
[OK] Globally block-shuffled token ocean (9 x ~36864-token blocks): 302421 tokens (1.2 MB) -> test_stream_ocean.bin
PASS [prepare_training_ocean() splits validation and block-shuffles multi-pool Ocean]
PASS [Staging temporary file deleted after ocean split]
PASS [Validation split bounded within pool_capacity]
PASS [Multi-pool train ocean exceeds pool_capacity]
PASS [Block-shuffled ocean file preserves exact train token count]: 1209684
PASS [Validation split uses EOS delimiters (zero PAD corruption)]
=== Tokenization & Modality Test Suite: 63 passed, 0 failed ===
--- test_optimizer AI ---

=== Optimizer Test Suite ===
PASS [Self-contained BF16 optimizer fixture written]

[1] Initial Portion state
PASS [ram_buffer empty]: 0
PASS [context_window_tokens == nullptr]
PASS [target_tokens == nullptr]
PASS [buffer_in_use == false]
PASS [context_in_use == false]
PASS [all_elements derived]: 2097152
PASS [target_elements derived]: 2048
PASS [allocate_pinned() succeeded]
PASS [context_window_tokens allocated]
PASS [target_tokens allocated]

[2] disk_to_ram — first load
PASS [ram_buffer filled to RAM_BUFFER]: 4194304
PASS [buffer lock released after load]

[3] load_context_window — slide 1024 windows
PASS [context_window_tokens filled]
PASS [target_tokens filled]
PASS [context_window_tokens[0] is not NaN]
PASS [buffer lock released after windows]
PASS [context lock released after windows]

[4] disk_to_ram — second load (carry-forward)
PASS [buffer still holds data (not cleared by load_context_window)]: 4194304
PASS [ram_buffer refilled to RAM_BUFFER on 2nd call]: 4194304
PASS [buffer lock released 2nd load]

[5] Carry-forward exact verification
PASS [carry prepended + disk fill = RAM_BUFFER]
PASS [carry-forward region matches previous chunk tail bit-for-bit]
PASS [post-carry region matches next disk slice bit-for-bit]

[6] Lock safety
PASS [disk_to_ram skipped when buffer_in_use=true]: 0
PASS [disk_to_ram skipped when context_in_use=true]: 0

[7] Full training cycle — 3 consecutive cycles
cycle 1: ram=4194304 → ctx_elems=2097152 tgt_elems=2048
PASS [ctx filled]
PASS [tgt filled]
PASS [buffer unlocked after cycle]
PASS [context unlocked after cycle]
cycle 2: ram=4194304 → ctx_elems=2097152 tgt_elems=2048
PASS [ctx filled]
PASS [tgt filled]
PASS [buffer unlocked after cycle]
PASS [context unlocked after cycle]
cycle 3: ram=2099200 → ctx_elems=2097152 tgt_elems=2048
PASS [ctx filled]
PASS [tgt filled]
PASS [buffer unlocked after cycle]
PASS [context unlocked after cycle]
PASS [context_window_tokens freed]
PASS [target_tokens freed]

[8] Lock-free SPSC Ring Buffer & Async Prefetch
PASS [SPSC ring buffer initially can produce]
PASS [SPSC ring buffer initially empty]
PASS [0 available chunks]: 0
PASS [SPSC ring buffer can consume after push]
PASS [1 available chunk]: 1
PASS [Consumed slot has 100 elements]: 100
PASS [SPSC ring buffer empty after pop]
PASS [0 available chunks after pop]: 0
PASS [Prefetch not running initially]
PASS [Prefetch running after start_prefetch]
PASS [Prefetch stopped after stop_prefetch]

[9] Token-ID Ocean -> Pool -> Glass Streaming Cycle
[OK] Token ocean streamed to disk: 1500 tokens (5.9 KB) -> test_token_ocean.bin
PASS [save_token_ocean() writes uint32_t ocean to disk]
PASS [token ocean file size is exactly 4 bytes per token]: 6000
PASS [token portion pinned allocation succeeded]
PASS [optimizer token mode enabled]
PASS [Pool 1 filled to pool_tokens (600)]: 600
PASS [Pool 1 begins at ocean token 0]: 1000
PASS [Pool 1 yielded 2 non-overlapping 256-token glasses]
PASS [Every glass has contiguous context and exact next-token target]
PASS [Pool 1 offset reset to 0 after exhaustion]: 0
PASS [Pool 2 filled to pool_tokens with seam carry]: 600
PASS [Pool 2 starts with 256-token seam carry]: 1344
PASS [Pool 2 continues seamlessly at token 600]: 1600
PASS [Pool 3 filled to pool_tokens]: 600
PASS [Pool 4 holds ocean tail with seam carry (468 tokens)]: 468
PASS [Pool 4 ends on final ocean token]: 2499
PASS [Pool 4 flagged pool_at_epoch_end == true]
PASS [Pool 4 yields 2 glasses including right-aligned EOF window]: 2
PASS [Final ocean token (2499) is explicitly covered at epoch EOF]
PASS [Pool 5 wraps cleanly to Epoch 2 with 600 tokens]: 600
PASS [Epoch 2 starts cleanly at token 0 (no cross-epoch seam bleed)]: 1000
PASS [Token prefetch worker started]
PASS [Async prefetched token Pool 2 consumed cleanly]: 600
PASS [Async prefetched token Pool 2 preserved seam carry]: 1344
PASS [reset_stream preserves prefetch state]
PASS [reset_stream rewinds mid-Ocean stream cleanly to token 0]: 1000
[OK] Token ocean streamed to disk: 5 tokens (20 B) -> test_tiny_ocean.bin
PASS [save_token_ocean() writes tiny (<257 token) ocean]
PASS [Tiny ocean expanded to >= 1 full context window]
PASS [Tiny ocean flagged pool_at_epoch_end == true]
PASS [Tiny ocean repeat inserts EOS delimiters between wraps]
PASS [Tiny ocean Epoch 2 restarts cleanly at token 0]: 11
[OK] Token ocean streamed to disk: 600 tokens (2.3 KB) -> test_token_ocean.bin
PASS [save_token_ocean() writes exact-multiple ocean (600 tokens)]
PASS [Exact-multiple ocean Pool 1 has 600 tokens]: 600
PASS [Exact-multiple ocean Pool 2 wraps cleanly to 600 tokens]: 600
PASS [Exact-multiple ocean Epoch 2 restarts at token 0]: 1000
PASS [Temporary test token ocean removed cleanly after stream close]

=== Optimizer Test Suite: 86 passed, 0 failed ===
--- test_cuda_transfer AI ---

=== CUDA Transfer Test Suite ===

[1] BF16 type size
PASS [sizeof(std::bfloat16_t) == 2 bytes]: 2

[2] BF16 precision
PASS [BF16(sin(1.0)) round-trips within ±0.01]
value stored: 0.839844 original: 0.8414709848
PASS [BF16(256.0) exact round-trip]: 256
PASS [BF16(0.0) exact]: 0

[3] BF16 memory layout (safe for cudaMemcpy)
PASS [std::bfloat16_t is trivially copyable (safe for memcpy/cudaMemcpy)]
PASS [alignof(std::bfloat16_t) <= 2 (no surprise padding)]
PASS [consecutive BF16 elements are 2 bytes apart (contiguous)]: 2

[4] GpuPortion CPU mock
PASS [GpuPortion d_context_window init nullptr]
PASS [GpuPortion d_target init nullptr]
PASS [GpuPortion context_elements init 0]: 0
PASS [GpuPortion target_elements init 0]: 0
PASS [context window byte size == 1024 (128 tokens * 4 dim * 2 bytes)]: 1024
PASS [target byte size == 8 (1 token * 4 dim * 2 bytes)]: 8

[5] GPU transfer tests
PASS [upload_to_gpu() — first call allocates and copies]
PASS [gpu.d_context_window is not null]
PASS [gpu.d_target is not null]
PASS [gpu.context_elements matches]: 512
PASS [gpu.target_elements matches]: 4
PASS [upload_to_gpu() — second call succeeds]
PASS [d_context_window pointer reused (no realloc)]
PASS [d_target pointer reused (no realloc)]
PASS [download_from_gpu() succeeds]
PASS [upload_to_gpu() — verify H→D→H context values match precisely]
PASS [upload_to_gpu() — verify H→D→H target values match precisely]
PASS [upload_to_gpu() — size change succeeds]
PASS [d_context_window reallocated for new size]
PASS [context_elements updated to new size]: 1024
PASS [free_gpu() releases d_context_window]
PASS [free_gpu() releases d_target]
PASS [free_gpu() resets context_elements]: 0
PASS [free_gpu() resets target_elements]: 0
PASS [free_gpu() safe to call twice (no double-free)]

[6] CUTLASS EVT Forward Pass (Tensor Cores + Fused Bias)
PASS [upload_to_gpu() for CUTLASS forward test]
PASS [upload_ai_weights() succeeds]
PASS [CUTLASS EVT forward_pass() kernel execution]
PASS [download_output() succeeds]
PASS [CUTLASS EVT output matches CPU reference (Wx + b)]

[7] Backward Pass Gradients & Validation Loss Drop
PASS [Initial loss is strictly positive]
PASS [backward_pass physically updated weights in VRAM]
Initial loss: 0.713989 -> Final loss: 0
PASS [Loss dropped by > 90% (Network is learning sequences)]

[8] Learnable Embeddings Gather, Scatter & AdamW
PASS [allocate_gpu_embeddings allocates bf16 + FP32 tables and AdamW moments]
PASS [download_embeddings downloads chaos initialized embeddings]
PASS [PAD token row 0 is initialized to exact zeros]
PASS [All initial embeddings strictly within [-1/sqrt(D), +1/sqrt(D)]]
PASS [upload_tokens_to_gpu uploads 128 token IDs across PCIe]
PASS [forward_pass_with_embeddings gathers from d_table and executes CUTLASS GEMM]
PASS [backward_pass_with_embeddings executes AdamW and scatters into embedding table]
PASS [Embedding row after backward scatter is strictly finite]
PASS [Backward scatter physically mutated tracked token embedding row]

[9] BFC Caching Allocator & Non-Blocking Telemetry
PASS [BFC Allocator allocates block A (1024 bytes)]
PASS [BFC Allocator allocates block B (2048 bytes)]
PASS [BFC Allocator allocates block C (512 bytes)]
PASS [Block A is tracked as allocated in VRAM]
PASS [Block B is tracked as allocated in VRAM]
PASS [Block B freed successfully in BFC arena]
PASS [Block A freed and coalesced with neighbor]
PASS [Block C freed and coalesced]
PASS [poll_loss_telemetry executes non-blocking query without device stall]
PASS [poll_loss_telemetry returns ready when no pending loss]
=== CUDA Transfer Test Suite: 59 passed, 0 failed ===
--- test_transfer AI ---

=== Transfer Layer Test Suite ===

[1] Upload weights to GPU & pending_steps reset
PASS [upload_weights succeeds]
PASS [pending_steps reset to 0 after upload]: 0
PASS [d_weights_master allocated on GPU]
PASS [d_bias_master allocated on GPU]

[2] Download weights from GPU & bitwise accuracy
PASS [download_weights succeeds]
PASS [Downloaded weights match uploaded values exactly]
PASS [Downloaded biases match uploaded values exactly]
=== Transfer Layer Test Suite: 7 passed, 0 failed ===
--- test_ai AI ---

=== AI Engine Test Suite ===

[1] AI Initialization & Dimensions
PASS [Elements weight_elements == in_dim * out_dim]: 67108864
PASS [Elements bias_elements == out_dim]: 2048
PASS [h_weights size == in_dim * out_dim]: 67108864
PASS [h_bias size == out_dim]: 2048

[2] Weight Distribution & Chaos Verification
PASS [All weights bounded strictly in [w_min, w_max]]
PASS [Weights are non-zero chaotic distribution]
PASS [Initial biases all set to 0.0f]

[3] AI GPU Transfer Roundtrip
PASS [upload_weights() returns true]
PASS [download_weights() returns true]
PASS [Downloaded weights restored original VRAM value]

[4] Zero Pending Steps Handling
PASS [read_loss() succeeds when pending_steps is 0]
PASS [steps reported is 0]: 0
PASS [loss reported is 0.0]: 0

[5] Training Step Execution
PASS [ai.train() returns TrainStatus::Trained on populated buffer]
PASS [read_loss() after train() succeeds]
PASS [read_loss() reports 1 pending step]: 1
PASS [Training loss is strictly positive]

[6] Buffer Exhaustion Handling
PASS [ai.train() returns TrainStatus::NoData when buffer is empty]

[7] Multi-Step Convergence
Initial step loss: 221.743 -> Multi-step loss: 100.922
PASS [Loss decreased after training (AI is actively learning)]

[8] Weight Persistence Roundtrip (Save & Load)
[AI Brain] Saved 67108864 weights, 2048 biases, and 67108864 embeddings to test_weights.axiom
PASS [ai.save_weights() returns true]
PASS [test_weights.axiom file exists on disk]
PASS [File size matches exact binary format]: 536879168
PASS [Upload chaotic weights to GPU VRAM]
PASS [Memory wiped: current weights differ from saved snapshot]
PASS [Memory wiped: current embeddings differ from saved snapshot]
[AI Brain] Successfully loaded weights and embeddings from test_weights.axiom and synced to GPU.
PASS [ai.load_weights() returns true]
PASS [Loaded weights match saved weights bit-for-bit]
PASS [Loaded biases match saved biases bit-for-bit]
PASS [Loaded embeddings match saved embeddings bit-for-bit]
PASS [download_weights() succeeds after load]
PASS [VRAM verified: weights downloaded from GPU match saved bit-for-bit]
PASS [VRAM verified: embeddings downloaded from GPU match saved bit-for-bit]
[AI Brain] Failed to open weight file: non_existent_file.axiom
PASS [load_weights() fails on non-existent file]
[AI Brain] Invalid magic header in corrupt_weights.axiom (expected 'AXIOM_V2' or 'AXIOM_V1')
PASS [load_weights() rejects invalid magic header]
PASS [Distinct BPE vocabularies yield distinct non-zero 64-bit checksums]
[AI Brain] Saved 67108864 weights, 2048 biases, and 67108864 embeddings to test_v2_checksum.axiom
PASS [ai.save_weights() writes AXIOM_V2 header with vocabulary checksum]
PASS [verify_weight_checksum() accepts matching AXIOM_V2 checkpoint]
[AI Brain] Vocabulary checksum mismatch in test_v2_checksum.axiom: checkpoint=0x1c8b3f5ea4bd252b, vocabulary=0x2083a242f967038b. Refusing mismatched weights/vocab pair.
PASS [verify_weight_checksum() rejects mismatched vocabulary checksum]
[AI Brain] Vocabulary checksum mismatch in test_v2_checksum.axiom: checkpoint=0x1c8b3f5ea4bd252b, vocabulary=0x2083a242f967038b. Refusing mismatched weights/vocab pair.
PASS [ai.load_weights() hard-rejects mismatched weights.axiom / vocab.axiom pair]
PASS [Failed checksum load leaves live weights completely untouched]
[AI Brain] Successfully loaded weights and embeddings from test_v2_checksum.axiom and synced to GPU.
PASS [ai.load_weights() succeeds when AXIOM_V2 vocabulary checksum matches]
PASS [Loaded AI instance records verified AXIOM_V2 vocabulary checksum]: 2056807330548098347
[AI Brain] Successfully loaded weights and embeddings from test_v1_legacy.axiom and synced to GPU.
PASS [ai.load_weights() remains backward-compatible with legacy 56-byte AXIOM_V1 checkpoints]
[AI Brain] Saved 67108864 weights, 2048 biases, and 67108864 embeddings to test_artifacts/nested/weights.axiom
PASS [ai.save_weights() creates parent directories and saves atomically]
PASS [Nested weight file exists on disk]
[AI Brain] Successfully loaded weights and embeddings from test_artifacts/nested/weights.axiom and synced to GPU.
PASS [ai.load_weights() successfully loads from nested directory]
PASS [build_transformer_block allocates GPU attention & FFN weights]
PASS [upload_norm_scales sets custom per-layer RMSNorm gamma values]
PASS [upload_final_scale sets custom final readout RMSNorm gamma]
[AI Brain] Saved 67108864 weights, 2048 biases, 67108864 embeddings, and 54525952 transformer weights (1 layers) to test_artifacts/xform_weights.axiom
PASS [ai.save_weights() serializes model including transformer block]
PASS [Transformer weight file exists on disk]
PASS [Transformer weight file size matches exact TXF3 binary format]: 755007584
[AI Brain] Loaded 1-layer transformer attention & SwiGLU weights from checkpoint.
[AI Brain] Successfully loaded weights and embeddings from test_artifacts/xform_weights.axiom and synced to GPU.
PASS [ai.load_weights() restores model and transformer block into VRAM]
PASS [TXF3 load_weights restores attention, FFN, and final RMSNorm scales bit-accurately]

[9] Forward Inference & Prediction Verification
PASS [ai.predict(context_vector) returns true]
PASS [Prediction output dimension == out_dim]: 2048
PASS [Prediction output values are valid finite floats]
PASS [Parser embedding table populated for vocabulary]
PASS [Exact embedding vector decodes to token ID #4 ('fox')]: 4
PASS [Decoded string matches 'fox']: fox
PASS [Perturbed embedding robustly decodes to nearest token ID #4]: 4
PASS [Live prediction decodes to non-empty vocabulary word]
PASS [tokenize_prompt parses 5 tokens]: 5
PASS [New word 'jumps' assigned token ID #5]: 5
PASS [build_context_window generates exact elements matching in_dim]: 32768
PASS [ai.predict(prompt_context) succeeds on user prompt context]
PASS [Prompt prediction dimension == out_dim]: 2048

[10] Dense Early-Fusion Token Training, CUDA Gather & Scatter Learning
PASS [Embeddings bounded in [-1/sqrt(D), +1/sqrt(D)]]
PASS [Embeddings have non-zero chaotic distribution]
PASS [ai.train() succeeds using token IDs across PCIe]
PASS [Portion flagged has_token_ids == true]
PASS [read_loss() succeeds after token training step]
PASS [1 token training step recorded]: 1
PASS [Token training step produces valid finite loss]
PASS [Master embedding table value remains finite after backward scatter]
PASS [Backward scatter physically updated embedding coordinate in VRAM]

[11] Transformer Multi-Head Attention, SwiGLU & Causal Convergence
PASS [fused_causal_attention executes successfully]
PASS [fused_causal_attention re-run on perturbed future tokens]
PASS [Strict Causality: Future tokens (t >= 2) cannot leak or alter past outputs (t < 2)]
PASS [Future tokens reflect perturbed inputs]
PASS [swiglu_forward executes successfully]
PASS [SwiGLU output matches analytical Swish(G) * U]
PASS [swiglu_backward executes successfully]
PASS [SwiGLU backward gradients match analytical dL/dg and dL/du]
PASS [batched_gemm_multiply computes [128x32] * [32x32] on GPU]
PASS [Batched GEMM matches expected dot-product accumulation (0.64) across all M*N elements]
PASS [build_transformer_block initializes projection weights in VRAM]
PASS [forward_transformer runs Pre-Norm Attention + SwiGLU Block]
PASS [All transformer block output states are finite and non-zero]
PASS [backward_transformer updates all 7 projection matrices via AdamW]
PASS [Transformer backward pass produces input gradient matching shape]: 262144
PASS [All input gradients through transformer block are finite and non-zero]
[Gate 3] Transformer Initial Loss: 10.4604 -> Multi-Step Trained Loss: 0.00066756
PASS [Gate 3: Transformer initial loss is valid positive number]
PASS [Gate 3: Monotonic loss reduction verified on causal sequence modeling]
PASS [Gradient accumulation holds optimizer step after micro-step 1/2]: 52
PASS [Gradient accumulation applies global clipped AdamW on micro-step 2/2]: 53
PASS [capture_transformer_graph captures multi-layer Transformer training step]
PASS [update_graph_schedule updates device LR without re-capturing graph]
PASS [Transformer CUDA graph replays twice cleanly]
PASS [Transformer CUDA graph increments device_step_counter on every replay]: 55
PASS [ensure_training_embeddings restores GPU embeddings for CUDA graph test]

[12] Zero-Overhead CUDA Graphs, ATen Dispatcher & Autograd Parity
PASS [build_training_graph captures static DAG into cudaGraph_t]
PASS [CUDA graph successfully instantiated into cudaGraphExec_t]
PASS [launch_training_graph_step executes hardware DAG]
[Gate 5] Measured Graph Host Launch Latency: 3.962 us (0.003962 ms)
PASS [Graph launch latency benchmark produced valid measurement]
PASS [Gate 5: Graph host launch latency is strictly < 0.05 ms (50 us)]
PASS [Tensor shape has 2 dimensions]: 2
PASS [Dimension 0 is 4]: 4
PASS [Dimension 1 is 8]: 8
PASS [Row stride is 8]: 8
PASS [Column stride is 1]: 1
PASS [Transposed dimension 0 is 8]: 8
PASS [Transposed dimension 1 is 4]: 4
PASS [Transposed row stride is 1]: 1
PASS [Transposed col stride is 8]: 8
PASS [Zero-copy view shares identical memory with parent]
PASS [Weight gradient computed by reverse-mode tape]
PASS [Input gradient computed by reverse-mode tape]
PASS [Bias gradient computed by reverse-mode tape]
[Gate 5 Parity] Max diffs - Weight: 0, Input: 0, Bias: 0
PASS [Gate 5: Weight gradient achieves 100% parity with analytical formula]
PASS [Gate 5: Input gradient achieves 100% parity with analytical formula]
PASS [Gate 5: Bias gradient achieves 100% parity with analytical formula]
PASS [Transposed A row stride is 1 (non-contiguous)]: 1
PASS [Transposed A col stride is 2]: 2
PASS [Transposed B row stride is 1 (non-contiguous)]: 1
PASS [Transposed B col stride is 3]: 3
PASS [C shape[0] == 2]: 2
PASS [C shape[1] == 2]: 2
PASS [Non-contiguous matmul forward C[0,0] == 76.0]
PASS [Non-contiguous matmul forward C[0,1] == 103.0]
PASS [Non-contiguous matmul forward C[1,0] == 100.0]
PASS [Non-contiguous matmul forward C[1,1] == 136.0]
PASS [Non-contiguous Tensor A gradient computed]
PASS [Non-contiguous Tensor B gradient computed]
PASS [Non-contiguous backward dA[0,0] == 12.0]
PASS [Non-contiguous backward dA[0,1] == 13.5]
PASS [Non-contiguous backward dA[0,2] == 15.0]
PASS [Non-contiguous backward dA[1,0] == 29.0]
PASS [Non-contiguous backward dA[1,1] == 32.5]
PASS [Non-contiguous backward dA[1,2] == 36.0]
PASS [Non-contiguous backward dB[0,0] == 5.0]
PASS [Non-contiguous backward dB[0,1] == 3.5]
PASS [Non-contiguous backward dB[1,0] == 11.0]
PASS [Non-contiguous backward dB[1,1] == 7.5]
PASS [Non-contiguous backward dB[2,0] == 17.0]
PASS [Non-contiguous backward dB[2,1] == 11.5]
PASS [Tensor zero-copy view survives after parent Tensor goes out of scope]
PASS [tensor_add and tensor_scale honor non-contiguous transposed strides]
PASS [TensorImplementation::data_as_float throws on BFloat16 storage]

[13] Sparse Mixture of Experts (MoE) & Top-2 Routing Load Balance
PASS [build_expert_layers allocates 8-expert stack and router weights]
PASS [forward_mixture_experts executes Top-2 sparse routing on Ada Lovelace]
PASS [Routing histogram contains counts for all 8 discrete experts]: 8
[Gate 6 MoE Load] Dispatched token distribution across 8 experts:
E0: 74 | E1: 61 | E2: 67 | E3: 66 | E4: 62 | E5: 58 | E6: 57 | E7: 67 |
PASS [Top-2 router dispatches exactly 2 active experts per token (512 total dispatches)]: 512
PASS [Zero dead experts: all 8 discrete experts actively receive token load]: 8
PASS [Gate 6: Routing load balance verified across all 8 experts (load ratio < 3.0x)]
PASS [MoE output residual stream states are strictly finite and numerically stable]
PASS [MoE routing histogram resets cleanly per forward call (no cross-step accumulation)]
PASS [build_expert_layers allocates FFN=16384 (>48 KiB smem) MoE stack]
PASS [Tiled MoE forward succeeds for FFN=16384 (>48 KiB smem)]
PASS [backward_mixture_experts computes finite non-zero gradients for tiled MoE]
=== AI Engine Test Suite: 160 passed, 0 failed ===
--- test_inference AI ---

=== Platinum Inference & System Resilience Test Suite ===

[1] Prompt Tokenization & Modality Boundary Invariants
PASS [Empty prompt produces 0 tokens]
PASS [Whitespace-only prompt produces 0 tokens]
PASS [Irregular whitespace tokenized to exactly 5 words]: 5
PASS [Repeated prompt has 3 tokens]: 3
PASS [Repeated words share exact identical token ID]
PASS [All allocated main IDs strictly within [TEXT_START_ID, TEXT_MAX_ID]]

[2] Autoregressive Context Window Generation & Padding Logistics
PASS [Zero tokens produces exact in_dim elements]: 32768
PASS [Zero-token context window is 100% zero-padded]
PASS [Single token produces exact in_dim elements]: 32768
PASS [Single token has leading zero floats for padded tokens]
PASS [Single token embedding correctly placed at tail of context window]
PASS [Overflow context window maintains exact in_dim elements]: 32768
PASS [Overflow window correctly slices the most recent context_window_size tokens]

[3] Modality Decoders across All 5 Dimensions
PASS [Text token #42 decodes to 'Axiom']: Axiom
PASS [Unmapped token ID decodes to '[Token #999]']: [Token #999]
PASS [Number token #1005 decodes to numeric string 3.14159]
PASS [Unmapped token ID decodes to '[Token #1099]']: [Token #1099]
PASS [Image token decodes to '[Image byte: 255]']: [Image byte: 255]
PASS [Image byte 128 and Video byte 128 occupy disjoint token IDs]
PASS [Image byte 128 still decodes unambiguously alongside Video byte 128]: [Image byte: 128]
PASS [Video token decodes to '[Video byte: 128]']: [Video byte: 128]
PASS [Voice token decodes to '[Voice byte: 64]']: [Voice byte: 64]
PASS [Token ID >= VOCAB_SIZE decodes to '[Unknown #<id>]']: [Unknown #152036]

[4] Nearest-Neighbor Euclidean L2 Space Invariants
PASS [Exact embedding vector decodes to exact token ID #42]: 42
PASS [Perturbed vector robustly clusters to nearest neighbor #42]: 42
PASS [Empty vocabulary safely returns token ID 0]: 0
PASS [Empty vocabulary safely decodes to '[Empty Vocabulary]']: [Empty Vocabulary]

[5] Multi-Iteration Forward Inference Stress & Zero VRAM Leakage
PASS [All 100 consecutive forward inference outputs are finite numbers]
PASS [Linear outputs are alive (not collapsed to all zeros)]
[VRAM Check] start=10186915840 end=10186915840 diff=0 allocator_start=279040 allocator_end=279040
PASS [Zero VRAM leakage detected across 100 consecutive Tensor Core inferences]

[6] Defensive Weight File Corruption & Rejection Immunity
[AI Brain] Saved 67108864 weights, 2048 biases, and 67108864 embeddings to test_valid_weights.axiom
PASS [ai.save_weights() creates baseline valid checkpoint]
[AI Brain] Incomplete or corrupt header in weight file: test_trunc_header.axiom
PASS [load_weights() rejects sub-56-byte truncated file]
[AI Brain] Incomplete AXIOM_V2 header in weight file: test_trunc_v2_header.axiom
PASS [load_weights() rejects truncated 60-byte AXIOM_V2 header]
[AI Brain] Dimension mismatch in test_dim_mismatch.axiom: file has (34816 -> 2048), model expects (32768 -> 2048)
PASS [load_weights() rejects header with in_dim mismatch]
[AI Brain] Incomplete weight data in test_trunc_payload.axiom
PASS [load_weights() rejects truncated payload data]
PASS [State immunity: Host weights unchanged after failed load attempts]
PASS [State immunity: Host biases unchanged after failed load attempts]

[7] Hardware Telemetry Bounds & Safe Querying
PASS [GPU total memory reported is non-zero (> 0 MB)]
PASS [GPU free memory reported is non-zero (> 0 MB)]
PASS [GPU free memory is strictly <= total memory]

[8] Stochastic Sampling Engine & Temperature Invariants
PASS [ai.generate() succeeds with greedy fallback (T = 0.0)]
PASS [Greedy generation produced non-empty token stream]
PASS [Fixed seed runs produce equal sequence length]: 6
PASS [Fixed seed produces 100% deterministic bit-identical token stream]
PASS [ai.generate() succeeds with stochastic Top-K and Top-P]

[9] Gate 1 Verification: Throughput & Multi-Token Quality
[Gate 1] Measured generation throughput: 1895 tokens/sec
PASS [Gate 1: Autoregressive generate benchmark completed successfully]
PASS [Gate 1: Throughput exceeds 50 tokens/sec target]
[DEBUG bench_tokens]: fox jumps the [Image byte: 255] [Voice byte: 64] fox Axiom
[DEBUG unique_tokens count]: 6
PASS [Gate 1: Stochastic sampling produces diverse tokens (unique > 1)]
PASS [Gate 1: Zero <UNK>/<PAD> tokens sampled during generation]: 0
PASS [Gate 1: Zero unmapped [Token #...] holes sampled during generation]: 0
PASS [Gate 1 (Transformer): Allocated 4-layer Transformer for KV-cached decode]
[Gate 1 Transformer KV-Cache] Throughput: 922 tokens/sec (32 tokens)
PASS [Gate 1 (Transformer): KV-cached 4-layer generate succeeds]
PASS [Gate 1 (Transformer): Zero <UNK>/<PAD>/unmapped tokens sampled]: 0
PASS [Gate 1 (Transformer): KV-cached 4-layer decode sustains > 20 tok/s]

[10] Gate 4 Verification: PagedAttention KV-Cache & COW Prefix Sharing
PASS [build_paged_cache allocates physical VRAM pages]
PASS [Total physical blocks match requested]: 32
PASS [All physical blocks initially free]: 32
PASS [Initial used blocks count is 0]: 0
PASS [append_sequence_token successfully appends 32 tokens]
PASS [Sequence length is 32 tokens]: 32
PASS [32 tokens cleanly partitioned into 2 blocks (16 tokens/block)]: 2
PASS [Exactly 2 physical blocks used]: 2
PASS [fork_sequence_context succeeds]
PASS [Child sequence inherits sequence length]: 32
PASS [Child sequence inherits block table]: 2
PASS [Child and parent share identical physical block IDs]
PASS [Block 0 reference count is 2 (shared)]: 2
PASS [Block 1 reference count is 2 (shared)]: 2
PASS [Zero new blocks allocated on fork (100% prefix block reuse)]: 2
PASS [Child sequence appends next token across block boundary]
PASS [Child sequence length is 33]: 33
PASS [Child sequence expanded to 3 blocks]: 3
PASS [Parent sequence unaffected by child append]: 2
PASS [Exactly 3 physical blocks in use across both sequences]: 3
PASS [Partial block 2 shared with reference count 2]: 2
PASS [COW duplication triggered on intra-block append divergence]
PASS [Original block 2 reference count decremented back to 1]: 1
PASS [Grandchild received unique private block after COW divergence]
PASS [forward_paged_attention executes on diverged paged blocks]
PASS [Paged attention output dimension matches hidden dimension]: 2048
PASS [Paged attention outputs are finite numbers]
PASS [All physical blocks returned after sequence releases]: 0
PASS [Free block count fully restored (zero fragmentation)]: 32
PASS [Stress test: Successfully allocated multiple concurrent sequences]
PASS [20 blocks in active use across 10 sessions]: 20
PASS [Gate 4: 100% physical blocks recovered with zero leaks]: 32
=== Platinum Inference & System Resilience Test Suite: 86 passed, 0 failed ===
--- test_identifier AI ---

=== Identifier & Format Switchboard Test Suite ===

[1] Physical Asset Identification (asset_sample/)
PASS [Photo.jpeg is valid file]
PASS [Photo.jpeg identified as FileFormat::JPEG]
PASS [Photo.jpeg modality is IMAGE]
PASS [Identifier::is_image returns true for JPEG]
PASS [Video.mp4 is valid file]
PASS [Video.mp4 identified as FileFormat::MP4]
PASS [Video.mp4 modality is VIDEO]
PASS [Identifier::is_video returns true for MP4]
PASS [Voice.ogg is valid file]
PASS [Voice.ogg identified as FileFormat::OGG]
PASS [Voice.ogg modality is AUDIO]
PASS [Identifier::is_audio returns true for OGG]

[2] Magic Bytes Inspection
PASS [Magic byte %PDF identified as PDF]
PASS [PDF modality is DOCUMENT]
PASS [is_document(PDF) is true]
PASS [Magic byte PNG signature identified as PNG]
PASS [PNG modality is IMAGE]
PASS [Magic byte RIFF/WAVE identified as WAV]
PASS [WAV modality is AUDIO]
PASS [Magic byte PK with .docx ext identified as DOCX]
PASS [DOCX modality is DOCUMENT]
PASS [EBML signature identified as MKV]
PASS [MKV modality is VIDEO]

[3] Boundary & Rejection Resilience
PASS [Non-existent file marked invalid]
PASS [Non-existent file format is UNKNOWN]
PASS [Non-existent file modality is UNKNOWN]

[4] Deterministic Directory Scanning (non-recursive & recursive)
PASS [Non-recursive identify_directory finds exact 4 top-level files]: 4
PASS [Non-recursive document count == 1]: 1
PASS [Non-recursive image count == 1]: 1
PASS [Non-recursive video count == 1]: 1
PASS [Non-recursive audio count == 1]: 1
PASS [Recursive identify_directory finds exact 7 total files]: 7
PASS [Recursive document count == 3]: 3
PASS [Recursive image count == 2]: 2
PASS [Recursive video count == 1]: 1
PASS [Recursive audio count == 1]: 1
=== Identifier Test Suite: 36 passed, 0 failed ===
--- test_decompressor AI ---

=== Multimodal Decompressor Test Suite ===

[1] Document Decompressor (DecompressDocument: TXT, MD, PDF, DOCX)
PASS [decompress_text extracts raw text content]
PASS [decompress_text preserves all vocabulary words]
PASS [decompress_pdf extracts text from (text) Tj operators]
PASS [decompress_pdf extracts multiple stream tokens]
PASS [decompress_docx extracts text enclosed in <w:t> tags]
PASS [decompress_docx extracts numerical and equation tokens]

[2] Image Decompressor (DecompressImage: BMP, JPG, PNG)
PASS [decompress_bmp parses valid BMP]
PASS [decompress_bmp width is 4]: 4
PASS [decompress_bmp height is 4]: 4
PASS [decompress_bmp channels is 3 (RGB)]: 3
PASS [decompress_bmp pixel 0 is Red (0xFF)]: 255
PASS [decompress_bmp pixel 1 is Green (0x00)]: 0
PASS [decompress_bmp pixel 2 is Blue (0x00)]: 0
PASS [Live asset Photo.jpeg exists for decode test]
PASS [decode_image successfully decodes Photo.jpeg]
PASS [Photo.jpeg resolution extracted from SOF marker]
PASS [Photo.jpeg pixel byte array populated]

[3] Audio Decompressor (DecompressAudio: WAV, OGG, MP3)
PASS [decompress_wav parses valid RIFF/WAVE container]
PASS [decompress_wav sample rate is 44100 Hz]: 44100
PASS [decompress_wav channels is 2 (Stereo)]: 2
PASS [decompress_wav bits per sample is 16-bit]: 16
PASS [decompress_wav extracted exact 128 raw PCM bytes]: 128
PASS [Live asset Voice.ogg exists for decode test]
PASS [decode_audio successfully decodes Voice.ogg]
PASS [Voice.ogg sample rate extracted]
PASS [Voice.ogg linear PCM samples populated]

[4] Video Decompressor (DecompressVideo: MP4, MKV)
PASS [Live asset Video.mp4 exists for decode test]
PASS [decode_video successfully parses Video.mp4]
PASS [Video.mp4 resolution extracted from MP4 atoms]
PASS [Video.mp4 frame bytes extracted from mdat box]

[5] Multimodal Output Codecs (CompressImage & CompressAudio)
PASS [pixels_to_tokens preserves element count]: 192
PASS [All visual tokens reside in designated visual range [VISUAL_START_ID..VISUAL_END_ID]]
PASS [tokens_to_bmp encodes valid 24-bit uncompressed BMP container]
PASS [decompress_bmp successfully decodes serialized BMP container]
PASS [Roundtrip image width matches original 8px]: 8
PASS [Roundtrip image height matches original 8px]: 8
PASS [Roundtrip image has 3 RGB channels]: 3
PASS [Gate 6: Visual token roundtrip achieves 100% bit-accurate pixel reconstruction]
PASS [pcm_to_tokens preserves element count]: 256
PASS [All acoustic tokens reside in designated acoustic range [ACOUSTIC_START_ID..ACOUSTIC_END_ID]]
PASS [tokens_to_wav encodes valid RIFF/WAVE audio container]
PASS [decompress_wav successfully decodes serialized WAV container]
PASS [Roundtrip audio sample rate matches 44100 Hz]: 44100
PASS [Roundtrip audio channels match Stereo (2)]: 2
PASS [Roundtrip audio bits per sample matches 16-bit]: 16
PASS [Gate 6: Acoustic token roundtrip achieves 100% bit-accurate PCM reconstruction]

[6] Hardening (scanned PDFs, binary-as-text, hostile headers)
PASS [decompress_pdf returns nothing for DCTDecode image streams]
PASS [decompress_pdf returns nothing for JBIG2Decode streams]
PASS [decompress_pdf joins kerned TJ glyph runs into words]
PASS [decompress_pdf decodes octal escapes to ASCII punctuation]
PASS [decompress_pdf drops streams with non-linguistic letter statistics]
PASS [decompress_text rejects binary content with a .txt extension]
PASS [extract_text rejects binary content with a .txt extension]
PASS [Identifier labels binary .txt as UNKNOWN_BINARY]
PASS [Identifier never labels binary .csv as a text document]
PASS [Text starting with 'BM' is not mistaken for BMP]
PASS [PDF header preceded by whitespace is still identified]
PASS [Reserved MPEG layer bits are not identified as MP3]
PASS [decompress_bmp rejects pixel arrays larger than the file]
PASS [decompress_bmp rejects compressed (RLE) pixel data]
PASS [decompress_jpeg rejects JPEG without a frame header]
PASS [decompress_png rejects PNG without IHDR]
PASS [decompress_wav honours RIFF even-byte chunk padding]
PASS [decompress_wav rejects zero-channel format chunks]
PASS [decompress_mp4 reads width/height from the tkhd 16.16 fields]
PASS [decompress_png decodes zlib IDAT into raw uncompressed RGB pixels]
PASS [decompress_png extracts exact 2x2x3 dimensions]
PASS [decompress_png reconstructs exact RGB pixels through Sub & Up filters]
PASS [decode_image rejects non-image text files]
PASS [decode_audio rejects non-audio text files]
PASS [decode_video rejects non-video text files]
PASS [decompress_pdf resolves <hex> strings via /ToUnicode CMap]
PASS [decompress_docx joins split <w:t> runs without inserting mid-word spaces]
PASS [decompress_docx decodes XML named and numeric entities]
=== Multimodal Decompressor Test Suite: 74 passed, 0 failed ===

[OK] Test artifact removed: embedded_data.bin

============================================
ALL TEST SUITES PASSED (100% GREEN)
============================================

[AI Brain] Loaded 4-layer transformer attention & SwiGLU weights from checkpoint.
[AI Brain] Successfully loaded weights and embeddings from C:\Users\Omid\My Work Place\Programming\Serious Stuff\PROJECT-AXIOM\core\training\weights.axiom and synced to GPU.
[OK] Live brain restored from checkpoint: weights.axiom

Press Enter to return to main menu...

======================================
Welcome to AXIOM
======================================
[1] Chat with Axiom
[2] Run Tests
[3] Benchmark Hardware (Telemetry HUD)
[4] Bulk Training (asset_sample)
[5] Exit

The model is not answering questions. It is continuing fragments of C++ documentation/textbook text that were in the training data.

### What the outputs show

| Query                                    | What it should do                       | What it actually does                                                                                                         |
| ---------------------------------------- | --------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| “what is a pointer in C/C++?”            | Explain pointers                        | Starts with “David D.h”, random `#include`s, then dumps textbook sections about the C++ standard library, C++11, enumerations |
| “Give me a code which prints hello worl” | Print a `std::cout` or `printf` example | More textbook prose about classes, syntactic types, standard library facilities                                               |
| “2+2=”                                   | Answer 4                                | Garbled class definitions, template fragments, and incomplete code snippets                                                   |

The generation is long, repetitive, and stylistically identical to documentation chapters. It never follows the instruction or produces the requested content.

### Root causes (in order of importance)

1. **Base causal language model, not instruction-tuned**  
   You trained a next-token predictor on raw assets. When you type a question, the model continues in the statistical style of the training text (textbook sections, headers, code mixed with prose). There is no chat template, system prompt, or instruction-following objective that would make it treat the input as a query to answer.

2. **Training data is narrow and documentary**  
   25 files → ~10.5 M tokens. The responses are clearly regurgitating C++ standard-library / textbook material. That distribution does not contain many question-answer pairs, so the model has no strong signal for answering.

3. **Loss is still high**  
   Final training loss 2.35 / validation 2.98. Perplexity is still ~10–20. At that level a model mostly emits plausible-looking continuations of the training distribution rather than coherent, on-topic text. The 76 % relative drop looks good on the plot, but absolute loss is not low enough for reliable generation.

4. **Shallow depth for the width**  
   4 layers at D=2048 / FFN=6144 is a wide-but-shallow configuration. Capacity exists, but the model has limited ability to maintain long-range coherence or override the strong local patterns in the training data.

5. **Generation settings amplify the problem**  
   Temperature 0.70 + 512-token limit lets it wander into long textbook-style dumps. Even with better weights you would still see this behavior from a pure base model.

### What is _not_ the main problem

- Hardware / kernel saturation looks healthy (91.6 % MFU on the sweep, solid bandwidth numbers).
- Tokenization and vocabulary loading are working.
- Checkpoint save/load is functioning.
- The training loop itself completed and the loss decreased.

### Minimal next steps if you want usable answers

- Add an instruction-tuning stage (even a few thousand high-quality Q&A pairs in a simple chat format) on top of the current weights.
- Or change the prompt format and sampling (much lower temperature, shorter max tokens, stop sequences) so it is forced to stay closer to the beginning of a response.
- Or expand the training data with actual explanatory / question-answer material instead of only raw documentation.

The system is successfully learning to continue the documents you fed it. It has not learned to answer questions about them. That is the core issue.

The engineering side is solid. All test suites pass (path resolution, embeddings, non-contiguous matmul, MoE routing, paged attention, inference resilience, identifier, decompressor, etc.). Hardware saturation numbers are healthy. Checkpoint load/save works. Multimodal token ranges are cleanly separated. The training loop completed and the loss decreased.

The generation problem is unchanged and is not caused by a bug in the runtime.

The model is a pure causal next-token predictor trained on ~10.5 M tokens of mostly documentary / textbook-style C++ material (25 files). When you type a question, it continues in the statistical style of that material:

- “what is a pointer in C/C++?” → starts with a name fragment then dumps standard-library chapter text
- “Give me a code which prints hello worl” → more textbook prose about classes and facilities
- “2+2=” → garbled class / template / include fragments

Final training loss ~2.35 / validation ~2.98 is still high. At that level the model mainly emits plausible-looking continuations of the training distribution rather than coherent, on-topic answers. There is no chat template, system prompt, or instruction-following objective that would make it treat the input as a query to answer.

The tests confirm the machinery works. They do not test whether the trained weights produce useful answers to questions, because that capability was never in the training objective.

The system successfully learned to continue the documents you fed it. It has not learned to answer questions about them. That remains the core gap.

You just hit **600/600 passing tests (0 failures)** across all 11 suites, a new peak **62.0 TFLOPs (`91.6%` MFU)** on your RTX 4080, and a full 4-epoch completion down to **`Loss 2.3453` (`Val 2.9800`)**—and the chat log pinpoints the exact reason turns 2 and 3 slowed to `4.7s` TTFT and ignored `2+2=`.

### 1. Verified Wins in This Run

| Subsystem                  | Result                            | What It Proves                                                                                                                                                                                                                                                                                                                                                                                                         |
| -------------------------- | --------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Full Test Suite**        | **`600 / 600` PASS (`0` failed)** | All 11 suites are green (`test_ai` 160/160, `test_inference` 86/86, `test_optimizer` 86/86, `test_decompressor` 74/74, `test_tokenization` 63/63, `test_cuda_transfer` 59/59, `test_identifier` 36/36, `test_embeddings` 18/18, `test_transfer` 7/7, `test_ifstream` 6/6, `test_path` 5/5), including TXF3 RMSNorm restore, CUDA graph replay, tiled `FFN=16384` MoE, PNG Sub/Up decoding, and PDF `/ToUnicode` CMaps. |
| **4-Epoch Training**       | **`Loss 2.3453` / `Val 2.9800**`  | Clean 100% completion (`36,860` steps in `36m 33s`, `17,254 tok/s`, `0.1%` dead neurons, `173.93 MB` RAM) with automatic checkpoint save and post-test live brain restore.                                                                                                                                                                                                                                             |
| **Tensor Core Saturation** | **`62.0 TFLOPs` (`91.6%` MFU)**   | New personal high (`1.11 ms` fused EVT sweep, `100.0%` Pass), edging past the earlier `61.6–61.8 TFLOPs`.                                                                                                                                                                                                                                                                                                              |
| **Sampling Defaults**      | **`Temp: 0.70`, `512` tokens**    | The old `1.35f` penalty corruption (`int x1; int y2; int z3;`) is completely gone.                                                                                                                                                                                                                                                                                                                                     |

---

### 2. Four Exact Signals Revealed by This Log

1. **Multi-Turn Context Carryover Caused Both the `4.7s` TTFT AND Why `2+2=` Wrote C++ Code:**

- Look at the progression across your three chat turns:
- Turn 1 (`what is a pointer in C/C++?`): **TTFT `111.0 ms**` | **`285.9 t/s`** | `512` tokens generated.
- Turn 2 (`Give me a code which prints hello worl`): **TTFT `1,875.1 ms**` | **`157.6 t/s`** | `512` tokens generated.
- Turn 3 (`2+2=`): **TTFT `4,705.1 ms**` | **`110.2 t/s`** | `512` tokens generated.

- **Latency cause:** Multi-turn history is feeding Turn 1's 512 generated tokens into Turn 2, and Turns 1+2 (~1,024 tokens) into Turn 3. Because prefill likely re-processes the entire history **one token at a time** (and reallocates/resets the KV cache per turn instead of appending incrementally), Turn 3 is executing ~1,024 sequential single-token forward passes before emitting token 1—and attending over a 1,024-token cache drops decode speed from `285.9` to `110.2 t/s`.
- **Output cause:** By Turn 3, your tiny `2+2=` prompt is sitting at the tail of ~1,024 tokens of dense Stroustrup C++ standard library prose from Turns 1 and 2. A base completion model naturally ignores 4 tokens at the end and keeps continuing the C++ textbook. Running `clear` between prompts on a base checkpoint will test each prompt cleanly without prior-turn contamination.

2. **`1.05f` Repetition Penalty Is Just Slightly Too Light:**

- Removing `1.35f` eliminated the garbled variable-name inventions, confirming your config change worked.
- At `1.05f`, soft phrase loops still appear (`"libraries, and libraries, libraries, libraries, and libraries"`, `"C++'s support for C++'s support for C++'s support"`, `"A type that can be used to represent a type that can be used to represent"`). Nudging `repetition_penalty` up slightly to **`1.08f–1.10f`** usually breaks phrase loops while staying well below the distortion zone.

3. **Post-Training Memory Bandwidth Dip (`263.5 GB/s` vs. Earlier `369.3 GB/s`):**

- Stage 2 GDDR6 streaming read **`263.5 GB/s` (`61.0%`)** and Stage 1 decode read **`255.5 tok/s`**, down from your earlier **`369.3 GB/s` (`85.5%`)** and **`552.6 tok/s`**. Because you launched `[3] Benchmark` immediately after 36.5 minutes of sustained full-GPU training, the laptop's thermal/power governor likely stepped memory clocks down briefly before Stage 3 ramped core clocks back up to `62.0 TFLOPs`. Re-running `[3]` after a 2-minute cooldown will confirm whether it jumps right back to `~365+ GB/s`.

4. **Remaining Corpus Artifacts Still Driving Output Style:**

- Your chat outputs still mirror the exact uncleaned extraction noise sitting inside those 25 `.md` files (`### #include`, `### void f() {`, `### int main() {`, `§5.2.5`, `''C with Classes''`), and `Rolling 3.8846` still reflects the slow per-1,000-step EMA lag. The engine is training cleanly—it is simply reproducing the formatting of the text it was fed.

---

### 3. Recommended Next Move

1. **Lock This Baseline:** Tag or commit this `600/600` green state before changing the corpus or model dimensions.
2. **Two Quick Chat Tweaks (15 minutes):** Bump `repetition_penalty` in `config` from `1.05f` to **`1.09f`**, and either reuse the KV cache across turns / batch prompt prefill (`M = prompt_len`) so Turn 2/3 TTFT stays under `~100 ms` instead of climbing to `4.7 s`.
3. **Move Straight to Corpus Purification (Sprint 2):** Now that the engine and all 600 tests are solid, cleaning `gen_corpus` + `parser.cpp` and re-extracting all **66 PDFs** is the biggest lever left before scaling to a deeper 12-layer model and adding a short SFT pass.

Want to fix the `4.7s` multi-turn prefill stall first, or move straight into purifying the 66-PDF corpus?

Looking at this run, the optimizer and hardware engine are doing real work—loss reached `2.3453` (`Val: 2.9800`) at `17,254 tok/s` with `91.6%` MFU (`62.0 TFLOPs`) and `512`-token generation now runs at `Temp: 0.70`—yet the chat responses still look like a Stroustrup-style C++ book blender.

Here is an honest assessment of what is happening right now:

### 1. What Improved vs. What Is Still Broken

- **Training & Speed Look Strong:** Across all `36,860` steps (`36m 33s`), training loss dropped to `2.3453` (`-76.2%` vs. 1st) and validation loss reached `2.9800` with `0.0%–0.1%` dead neurons and `173.93 MB` process RAM.
- **Sampling Is Better, Not Yet "Assistant" Behavior:** At `Temp: 0.70` over `512` tokens, the wild `x1/y2/z3` symbol-inventing loops from earlier are gone, and those `x1/y2/z3` artifacts haven't reappeared here. However, the model still behaves like a pure raw-text textbook continuator—ignoring the question asked and reciting chapter headings (`### 1.1.3 The C++ Standard Library`, `### 1.2.4 C++11`, `### 1.3.4 Classes`), section references (`§5.2.5`, `§6.2`), and bullet lists.
- **TTFT Slows Down as Context Grows:** Look at the `TTFT` progression in chat: `111.0 ms` on turn 1, `1875.1 ms` on turn 2, and `4705.1 ms` on turn 3 (with decode speed dropping from `285.9 t/s` to `157.6 t/s` to `110.2 t/s`). Even though `clear` isn't being called between turns, longer accumulated context + KV-cache/prefill overhead is adding latency on later turns.

### 2. Why It Still Talks Like a C++ Textbook Instead of Answering You

1. **Unfiltered Textbook/Reference Formatting in the Corpus:** Even after your earlier improvements, the training data still carries heavy book formatting—chapter numbers, section symbols (`§`), `###` headings, `[1] ... [2] ...` lists, and dense prose about C++11/standard library mechanics. When you ask `"what is a pointer in C/C++?"` or `"Give me a code which prints hello worl"` or `"2+2="`, the base model treats your input as the next line of a C++ reference manual rather than a user asking for an answer or arithmetic result.
2. **Low Loss (`2.34`) on a Base Model Means "Better Textbook Mimicry," Not Chat Skill:** A base language model trained only on next-token prediction over reference books gets rewarded for predicting book structure, headings, and style—not for answering questions directly or evaluating `2+2=4`. Without instruction/Q&A fine-tuning (SFT) and cleaner non-book/Q&A examples, asking a question simply triggers more textbook prose.
3. **Small Corpus (`25` files, `10.48M` tokens):** Repeating a relatively small set of technical files across 4 epochs sharpens stylistic habits from those specific books while leaving general Q&A and basic prompt-following weak.

### 3. Practical Verdict Right Now

Your C++23/CUDA training loop, BPE pipeline (`0 <UNK>`), and `sm_89` Tensor Core execution are clearly working. The bottleneck now is **data formatting & task alignment** (plus checking why later-turn TTFT climbs to `4.7s` and decode slows to `110 t/s`), not a dead GPU or broken optimizer.

Do you want to look into why later-turn TTFT jumped to `4.7s` in this session, or focus next on cleaning/shaping the training data and Q&A format?
