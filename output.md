# 1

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
Target Directory : C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\asset_sample

[..] Scanning and streaming assets directly to disk from asset_sample (min frequency >= 3)...

[+] Discovered 25 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\asset_sample:
[+] Frequency Filter (count >= 3): 54209 terms admitted into vocabulary (125325 sub-threshold/overflow mapped to <UNK>)
[OK] Ingesting assets [========================] 100.0% (25/25 files | 6126505 tokens | 25 <EOS> delimiters)

[OK] Bulk ingestion complete: 6126505 tokens streamed across 25 files.

--- Multimodal Tokenization & Embedding Pipeline Preview ---
"university" -> token #1176 -> GPU BF16/FP32 embedding (2048d)
"physics" -> token #1074 -> GPU BF16/FP32 embedding (2048d)
"volume" -> token #657 -> GPU BF16/FP32 embedding (2048d)

---

[OK] Serialized 54209 text tokens to vocab.axiom
[OK] Vocabulary prepared: 54209 tokens mapped.
[OK] Stratified validation split (10 blocks): 5513865 train tokens | 612659 held-out validation tokens.
[OK] Globally block-shuffled token ocean (84 x 65536-token blocks): 5513865 tokens (21.0 MB) -> embedded_data.bin
[..] Allocating pinned memory and preparing PCIe token stream...

========================================================
LIVE HARDWARE TELEMETRY
========================================================
[CPU] L1/L2/L3 Cache: BYPASSED (Pinned Write-Combining)
[RAM] Engine Stream : 16.00 MB Pool + 64.00 MB Ring (80.00 MB max)
[RAM] Process Usage : 165.97 MB
[RAM] System Avail : 9.87 GB / 15.63 GB
[GPU] Context Window: 4.00 KB Token IDs (-> 4096.00 KB VRAM gather)
[GPU] VRAM Available: 6905.00 MB / 12281.50 MB
[DSK] Disk Free : 109.07 GB
========================================================

Beginning training session (21540 steps across 4 epoch(s) to 100% completion)...
Controls:
[S] Save current model weights to weights.axiom
[R] Reset AI brain to chaotic state
[Q] Save and quit training loop

[OK] Done [================] 100% | Step 21540/21540 | Loss: 4.8687 (-56.0% vs 1st)

[OK] 100% of dataset learned: all embedded data on disk consumed.
[!] Automatically saving model checkpoint...
[AI Brain] Saved 0 weights, 0 biases, 311164928 embeddings, and 218103808 transformer weights (4 layers) to training\weights.axiom
[OK] Serialized 54209 text tokens to vocab.axiom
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

>

---

---

---

========================================================
AXIOM HARDWARE BENCHMARK & KERNEL SATURATION
========================================================
Hardware Device : NVIDIA GeForce RTX 4080 Laptop GPU
Architecture : sm_89 (Ada Lovelace)
Memory Bus : 192-bit | Peak Bandwidth: 432.0 GB/s
Compute Engine : 67.7 Peak Dense BF16 TFLOPs
VRAM Footprint : 11063 MB Free / 12281 MB Total

---

[STAGE 1/3] Micro-Dispatch Latency & Decode Throughput Profile
[..] Warming up Tensor Cores (10 forward passes)...
[..] Executing 100 Hardware-Timed Tensor Core Inferences (1-Layer Transformer, S=1, D=2048, FFN=6144)...

┌────────────────────────────────────────────────────────────────────────┐
│ PROJECT AXIOM v1.0 • INFERENCE DISPATCH LATENCY [sm_89] │
├────────────────────────────────────────────────────────────────────────┤
│ 1. PREFILL LATENCY (TTFT) : 8.1 ms │
│ 2. DECODE THROUGHPUT : 2215.2 tok/s ( 0.45 ms/tok) │
│ 3. MEMORY BUS SATURATION : 241.6 GB/s ( 55.9% of Peak) │
│ 4. COMPUTE EFFICIENCY (MFU): 0.4% MFU (Tensor Core Saturation) │
└────────────────────────────────────────────────────────────────────────┘

---

[STAGE 2/3] High-Capacity VRAM Allocation & Memory Bus Saturation
[..] Querying dynamic GPU memory constraints & safety margin...
[OK] Dynamically allocated 6.00 GB synthetic tensors in VRAM (leaving 2.00 GB OS safety headroom)
[OK] Vectorized GDDR6 memory streaming bandwidth: 366.0 GB/s (84.7% of physical bus)
[OK] 100% memory integrity verified; VRAM cleanly deallocated.

---

[STAGE 3/3] Ada Lovelace Tensor Core Saturation Sweep
Configuration: M=2048, N=4096, K=4096 (68.7 GFLOPs/sweep)
[..] Saturating all 58 Streaming Multiprocessors across 2,048 thread blocks...
[..] Locking GPU into P0 Boost Clock and executing 1,000 sustained sweeps...

┌────────────────────────────────────────────────────────────────────────┐
│ PROJECT AXIOM v1.0 • HARDWARE BENCHMARK & SATURATION [sm_89] │
├────────────────────────────────────────────────────────────────────────┤
│ 1. SUSTAINED COMPUTE POWER : 61.8 TFLOPs (BF16 Dense Tensor Cores) │
│ 2. COMPUTE EFFICIENCY (MFU): 91.2% MFU (Peak Saturation / Optimal) │
│ 3. MEMORY BUS SATURATION : 366.0 GB/s ( 84.7% of Peak) │
│ 4. VRAM STRESS ALLOCATION : 6.00 GB (2.00 GB Safe OS Headroom) │
│ 5. FUSED EVT SWEEP TIME : 1.11 ms (Steady-State Clock Locked)│
│ 6. HARDWARE STABILITY : 100.0% Pass (Locked Boost Frequency) │
└────────────────────────────────────────────────────────────────────────┘

Press Enter to return to main menu...

---

---

---

Press Enter to return to main menu...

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
FAIL [models folder exists]
PASS [training folder exists]
=== Path Resolution Test Suite: 4 passed, 1 failed ===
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
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Photo.jpeg"
[OK] Ingested Photo.jpeg (127.5 KB) -> 130513 tokens mapped
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Video.mp4"
[OK] Ingested Video.mp4 (7.7 MB) -> 8096817 tokens mapped
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Voice.ogg"
[OK] Ingested Voice.ogg (60.8 KB) -> 62254 tokens mapped
PASS [tokenized_data non-empty]
PASS [return value == input.tokenized_data]: 8289605
PASS [main_dictionary populated]
PASS [main IDs < image IDs (no overlap)]

[2] Embedding size
[OK] Continuous embeddings synthesized: 8289605 tokens (31.62 GB) streamed to disk.
PASS [streamed large embedding dataset without OOM]: 0

=== Embedded Data Test Result ===
Successfully generated 16977111040 elements! (streamed to disk)
First 1000: 0.00805664 0.0114136 -0.0218506 0.0179443 -5.48363e-05 -0.00299072 -0.00415039 0.00686646 0.00418091 -0.0172119 0.0119629 -0.0140381 0.00224304 0.00546265 -0.00939941 -0.00836182 0.0133667 0.0157471 0.00176239 0.00141144 -0.015625 0.0137939 -0.013855 -0.0114746 -0.0072937 -0.0133057 0.0162354 0.0145264 0.00396729 -0.00735474 0.0168457 -0.0202637 0.000450134 -0.00582886 -0.0152588 0.0200195 -0.00439453 -0.0217285 -0.00866699 -0.0194092 0.0124512 0.0162354 0.0155029 -0.00184631 -0.00509644 0.00805664 -0.0164795 -0.00759888 0.0192871 -0.0107422 0.00579834 0.00747681 -0.0144043 -0.0206299 -0.0159912 -0.0158691 0.000341415 0.00842285 -0.0117798 0.00524902 0.000961304 -0.020752 -0.0205078 0.0218506 0.0145874 -0.00958252 0.0162354 0.00656128 0.00643921 -0.0123901 -0.000136375 -0.0110474 -0.0105591 -0.0109863 0.00363159 -0.00512695 -0.000278473 -0.0174561 -0.010376 0.0183105 0.0185547 -0.0162354 0.00836182 0.00366211 0.0043335 0.000892639 0.0189209 0.00460815 0.0172119 -0.00320435 -0.0203857 -0.00209045 -0.0209961 -0.00506592 -0.0167236 0.0209961 -0.00564575 -0.0166016 0.00245667 -0.0128784 0.0166016 0.0153809 -0.0140991 -0.0194092 0.0195312 0.00866699 -0.020874 0.00527954 -0.00227356 -0.00112915 0.0219727 0.0203857 -0.00174713 0.00765991 -0.020874 0.019043 -0.0177002 -0.00631714 0.00558472 -0.0184326 0.0213623 -0.0203857 0.020752 0.0125732 0.00466919 0.0106201 -0.00386047 0.010376 0.00393677 -0.0206299 0.00570679 0.0113525 0.000473022 -0.020752 0.00256348 0.0200195 0.0220947 -0.00424194 -0.00726318 -0.00524902 -0.0140991 0.00442505 0.0158691 0.0145264 0.0184326 0.0150146 -0.0116577 0.0198975 -0.0148926 0.00958252 -0.000448227 0.017334 -0.0147705 0.0205078 -0.00363159 -0.0185547 -0.0216064 -0.0216064 0.0142822 0.020752 -0.0139771 0.00872803 -0.0202637 0.000218391 -0.0189209 -0.0162354 -0.0196533 -0.0110474 0.0109863 0.00219727 -0.0090332 0.0124512 -0.0184326 0.000667572 0.0167236 -0.0192871 0.0130005 0.0142822 0.0183105 -0.0131226 0.000434875 0.003479 -0.0158691 -0.00445557 0.0125122 -0.0110474 0.0166016 0.0140991 0.0192871 -0.0140991 0.0157471 -0.0203857 -0.0162354 -0.0192871 0.00445557 -0.0195312 0.0158691 0.0148315 -0.0108032 -0.0194092 0.0065918 0.0123291 -0.00653076 -0.00265503 -0.0169678 -0.0101929 0.00860596 -0.00242615 0.0140381 -0.00107574 -0.0186768 -0.00156403 -0.00738525 0.0100708 0.0185547 0.0078125 0.00793457 -0.00854492 -0.0187988 0.00201416 0.00872803 0.0111084 0.0150146 0.00946045 0.00135803 -0.0181885 -0.0098877 0.0128174 -0.00811768 -0.00309753 0.0072937 0.0213623 -0.00454712 -0.0218506 0.0202637 0.0198975 0.00708008 0.00811768 -0.0194092 0.00640869 -0.020874 0.015564 -2.45571e-05 0.00149536 0.00195312 -0.017334 -0.0185547 -0.00787354 0.00369263 0.00958252 -0.0122681 -0.00527954 0.00939941 0.0144653 0.0162354 -0.00646973 0.0216064 0.019043 0.0218506 0.0211182 0.0209961 -0.00488281 0.0078125 0.0140381 0.0116577 0.00393677 -0.00427246 -0.00100708 0.00332642 -0.0117798 -0.0112305 -0.0120239 -0.00546265 -0.0195312 -0.0101929 -0.0212402 -0.019043 0.0202637 0.00137329 -0.0022583 -0.0127563 -0.00552368 0.00854492 -0.0166016 0.010376 0.00866699 0.020752 -0.00367737 0.0187988 -0.0116577 -0.0088501 -0.00488281 -0.0184326 -0.00184631 0.0065918 0.00390625 0.0157471 0.0144043 0.00756836 0.0123901 -0.0123291 -0.00144958 -0.0142822 0.0195312 -0.0211182 -0.0214844 0.0187988 0.0219727 -0.00994873 0.00102997 0.0180664 -0.00350952 0.0189209 0.0045166 0.000495911 -0.00982666 -0.0143433 -0.013855 0.00939941 0.0214844 0.0159912 0.0218506 -0.013916 -0.020752 -0.00909424 0.00494385 -0.000261307 -0.00485229 -4.24385e-05 0.000518799 0.013855 -0.0206299 -0.00448608 0.0157471 0.00866699 -0.00222778 0.00952148 -0.00402832 -0.00267029 0.0161133 -0.00445557 -0.0025177 -0.00744629 0.00141907 -0.0106201 0.0164795 -0.00305176 0.000310898 -0.0211182 0.0134888 -0.0184326 -0.00311279 0.0142212 -0.00366211 0.0197754 -0.00187683 0.00610352 0.00315857 0.0130005 -0.0205078 0.0166016 0.0196533 0.00552368 0.00512695 0.0212402 -0.0196533 0.0163574 0.0179443 -0.00640869 -0.00631714 -0.00714111 0.00558472 0.00117493 0.000394821 -0.00640869 -0.00515747 0.00598145 0.0198975 0.00147247 0.0159912 0.00579834 -0.00799561 0.012146 -0.000576019 -0.0019989 0.00866699 0.000743866 -0.0129395 0.00494385 0.0142822 0.0120239 -0.0185547 0.00982666 -0.020752 0.015564 -0.00448608 -0.00848389 0.015625 -0.00686646 -0.00753784 -0.0195312 0.0151367 0.0159912 0.00485229 -0.0168457 -0.0112305 -0.00741577 0.0181885 0.00909424 -0.0159912 0.012085 0.0147095 -0.00762939 -0.00390625 -0.0169678 -0.0114136 0.0162354 -0.0155029 -0.00753784 -0.00271606 -0.00315857 0.017334 -0.012207 0.0050354 -0.0169678 0.0072937 0.00448608 -0.00358582 -0.00976562 0.0217285 0.0142822 -0.0105591 0.0147705 0.00509644 0.0144653 0.0178223 -0.0213623 -0.00570679 0.00927734 -0.0209961 -0.0174561 -0.00540161 0.0179443 0.020752 0.0143433 -0.0109863 0.013855 0.0203857 -0.015625 0.00128937 0.0200195 0.00692749 6.86646e-05 0.0209961 -0.0144653 -0.0179443 0.00167084 -0.0037384 0.00698853 -0.00735474 -0.00543213 0.00558472 0.017334 -0.0214844 0.0118408 0.00457764 0.00836182 0.0111694 -0.0185547 0.0172119 0.0136108 0.0175781 -0.00982666 0.0118408 0.0205078 0.00567627 -0.010376 -0.000364304 -0.0115967 0.00302124 -0.00126648 0.0172119 -0.0125122 -0.0175781 -0.00370789 0.0129395 0.00460815 0.00854492 -0.00622559 7.67708e-05 0.019165 -0.00604248 -0.0106812 -0.00527954 -0.0123901 0.0113525 -0.0179443 0.0209961 0.0150146 0.012207 -0.00494385 0.0110474 0.0105591 -0.0137939 -0.00256348 0.0106812 -0.00448608 0.0100098 0.00204468 -0.012207 0.0105591 0.00704956 0.00631714 -0.00195312 -0.00296021 -0.00546265 -0.00209045 -0.0178223 -0.0142822 -0.0162354 0.0127563 0.00552368 -0.00717163 0.00933838 -0.0106812 0.0130615 -0.000541687 -0.000789642 -0.0108643 -0.0166016 -0.0168457 -0.00170898 0.0187988 0.017334 -0.00354004 0.00343323 0.020752 0.0137939 -0.00680542 0.000396729 0.0110474 0.00830078 -0.00430298 0.0111084 0.0148926 -0.000938416 0.0119019 -0.00732422 -0.00466919 0.00994873 0.00570679 0.00305176 0.00546265 -0.0194092 -0.00619507 0.0107422 -0.00689697 -0.0202637 -0.0116577 -0.0162354 -0.0148926 0.0174561 -0.0212402 -0.0220947 0.0167236 -0.0101929 0.0153809 -0.00994873 -0.0201416 -0.017334 0.0115356 0.00570679 -0.0214844 0.0186768 -0.00735474 0.0151367 -0.000778198 -0.0167236 -0.00315857 -0.00350952 -0.0142212 0.00860596 -0.00848389 0.00708008 0.0218506 -0.00674438 -0.00192261 -0.00866699 -0.00561523 -0.0181885 -0.00309753 0.0174561 -0.0187988 -0.00799561 -2.47955e-05 -0.00866699 0.0032959 -0.00717163 -0.0212402 0.0147705 0.00689697 -0.0180664 -0.0197754 0.020874 -0.0220947 0.00576782 -0.00866699 -0.0148926 -0.0197754 -0.00656128 0.00463867 0.00227356 0.0211182 -0.00958252 0.0130005 0.0167236 0.00231934 0.0185547 0.0178223 0.000713348 0.0203857 0.0170898 0.00531006 -0.00787354 -0.00976562 0.0142212 0.00933838 0.00215149 -0.00150299 -0.00744629 0.0071106 0.00205994 0.0174561 -0.0125122 -0.0168457 -0.0169678 0.00224304 0.00933838 -0.0164795 0.013916 0.0175781 0.0144043 -0.012207 0.0212402 -0.00162506 -0.00148773 -0.00476074 0.00787354 0.0217285 0.0101318 -0.0218506 0.00527954 -0.0212402 -0.0178223 -0.00982666 0.0108032 -0.00323486 -0.0166016 0.00479126 -0.0117798 0.00860596 0.0172119 -0.0216064 -0.0158691 0.0147095 0.0195312 0.0114136 -0.0151978 -0.0201416 -0.0113525 -0.0151978 0.000766754 0.00775146 -0.0131226 0.0155029 0.0168457 -0.00106049 -0.0196533 0.0202637 0.0220947 -0.00267029 0.0187988 0.00285339 0.0197754 -0.0217285 -0.00341797 -0.0161133 0.0120239 -0.0118408 0.0114746 -0.0152588 0.0140991 0.0214844 0.0140991 -0.00823975 -0.0114746 -0.0180664 0.000835419 0.020874 -0.0123901 0.0195312 -0.00509644 -0.0200195 0.0189209 -0.0134888 -0.0205078 0.0211182 -0.00485229 0.0174561 0.003479 -0.0115967 0.00714111 0.0149536 0.010498 -0.00323486 -0.0150146 -0.00405884 -0.0220947 0.00756836 -0.0164795 0.0117798 0.000163078 0.00750732 0.0203857 0.0218506 -0.0181885 -0.020874 0.00842285 -0.00415039 0.0109253 0.0100098 -0.0197754 -0.0185547 -0.000238419 0.0180664 -0.0032959 0.00421143 0.0217285 -0.0205078 -0.00811768 -0.0124512 -0.00762939 -0.00799561 0.0150146 0.0181885 0.0201416 0.00408936 -0.0200195 0.0151978 -0.00364685 -0.0101318 -0.00318909 -0.00823975 -0.00662231 0.00576782 0.0100098 0.0158691 -0.0101318 -0.015564 -0.000249863 -0.0132446 -0.00933838 0.0128174 0.0141602 0.00320435 -0.0133667 0.0157471 -0.0153198 0.0101929 0.0100098 0.0103149 0.0117798 0.0090332 -0.0179443 -0.00662231 0.00187683 0.013855 0.0109863 -0.00933838 0.00369263 0.0162354 0.00488281 -0.00747681 0.00741577 0.0202637 0.0181885 -0.00610352 -0.0174561 -0.00939941 -0.00976562 0.0192871 0.00479126 -0.0164795 0.000473022 0.00263977 -0.000778198 0.00665283 0.0162354 0.00488281 -0.0107422 -0.00872803 0.0136108 0.0140991 0.000694275 -0.0103149 0.00500488 0.0202637 0.00927734 0.0174561 -0.00263977 -0.0198975 0.0113525 -0.00349426 -0.0143433 -0.00646973 -0.00494385 0.0159912 -0.0202637 -0.0192871 -0.000482559 0.015564 0.0162354 0.00317383 -0.0112915 -0.0187988 -0.0174561 -0.000263214 0.00964355 0.00836182 0.020752 -0.00119781 0.00970459 -0.0148315 -0.000816345 0.0131226 -0.0213623 -0.019165 0.0102539 -0.00457764 0.00343323 0.0144043 0.0123291 0.00430298 0.00205994 -0.00222778 0.0174561 -0.00726318 -0.0140381 -0.0194092 -0.0115967 -0.00567627 0.019165 -0.0117188 0.0116577 -0.0211182 -0.0038147 0.00952148 0.0158691 -0.00379944 0.0071106 -0.0196533 0.00312805 -0.0110474 -0.0189209 -0.0194092 0.017334 0.000253677 -0.00411987 0.00151825 0.0166016 -0.00631714 0.0100098 0.00094986 0.0158691 0.0123901 0.0162354 0.010437 -0.00494385 0.0139771 -0.0179443 0.0117798 -0.0126343 0.00695801 0.00454712 -0.0140381 0.00179291 -0.0180664 -0.0195312 0.00701904 0.00402832 0.0131226 0.0181885 -0.0135498 0.00689697 -0.0140991 -0.0130005 0.010376 -0.0161133 0.00283813 0.0192871 0.0214844 0.00291443 -0.00616455 -0.0111694 0.0090332 -0.0144043 -0.0181885 0.0192871 0.00515747 -0.00680542 -0.0212402 0.0197754 -0.00946045 -0.0202637 0.00521851 -0.00328064 0.0187988 -0.0109863 0.0142822 0.0110474 -0.0169678 0.00976562 -0.013916 0.0119019 -0.00958252 -0.0142212 -0.0178223 0.0148315 -0.0140991 0.00239563 0.00178528 -0.0139771 0.00137329 -0.0157471 0.0218506 0.0130615 0.00628662 -0.00665283 -0.00285339 0.00964355 -0.00144196 0.0214844 0.00448608 0.0032959 0.0133057 0.0134277 0.0100098 0.00183868 -0.0110474 -0.00946045 0.0184326 -0.0189209 -0.0162354 0.012085 -0.0212402 -0.0130615 0.00424194 0.010437 0.00756836 0.0170898 0.0205078 0.0152588 0.00488281 -0.0130615 0.0220947 -0.000923157 -0.0169678 -0.0202637 0.020874 0.00476074 -0.0101929 -0.00610352 0.0164795 -0.0197754 -0.00921631 -0.00805664 0.00041008 -0.00148773 -0.0143433 0.00411987 -0.0122681 -0.0153198 0.00421143 -0.0126343 0.000488281 -0.0220947 0.00108337 -0.0115356 0.00732422 -0.00411987 0.00527954 0.0175781 -0.00402832 -0.0123291 0.0202637 0.0185547 0.0142212 -0.00069046 0.0211182 0.00521851

[3] Embedding table
PASS [embedding_table entries <= unique token count]
PASS [embedding_table non-empty]
PASS [every embedding vector has token_dim elements]

[4] BF16 value range
PASS [all BF16 values in [-1.5, 1.5] (sin-based init)]
PASS [at least one non-zero embedding value]

[5] BF16 type size
PASS [sizeof(bfloat16_t) == 2 bytes]: 2

[6] Disk output
PASS [database/embedded_data.bin exists]
PASS [file size == embedded.size * sizeof(bfloat16_t)]: 33954222080

[7] Idempotency
PASS [second run produces identical non-empty tokens]
PASS [second run produces same non-empty embedding size]
PASS [deterministic: same embedding values on re-run]

=== Embedding Test Suite: 16 passed, 0 failed ===
--- test_tokenization AI ---

=== Tokenization & Modality Test Suite ===
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Photo.jpeg"
[OK] Ingested Photo.jpeg (127.5 KB) -> 130513 tokens mapped
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Video.mp4"
[OK] Ingested Video.mp4 (7.7 MB) -> 8096817 tokens mapped
Found in
"C:\\Users\\Omid\\My Work Place\\Programming\\PROJECT-AXIOM\\core\\test_sandbox_assets\\Voice.ogg"
[OK] Ingested Voice.ogg (60.8 KB) -> 62254 tokens mapped
PASS [Tokenized stream is non-empty]
PASS [Parser output matches input.tokenized_data]: 8289605
PASS [Main vocabulary populated]
PASS [Image vocabulary populated]
PASS [Video vocabulary populated]
PASS [Voice vocabulary populated]
[OK] Continuous embeddings synthesized: 8289605 tokens (31.62 GB) streamed to disk.
PASS [Embedded output matches tokens * token_dim]
PASS [Embedding lookup table is populated]

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\test_sandbox_assets:
[OK] Ingesting assets [========================] 100.0% (4/4 files | 8289593 tokens | 4 <EOS> delimiters)
PASS [bulk_tokenize_directory processes files in test_sandbox_assets]
PASS [bulk_tokenize_directory produces non-empty token stream]
PASS [bulk_tokenize_directory populates image namespace]
PASS [bulk_tokenize_directory populates video namespace]
PASS [bulk_tokenize_directory populates voice namespace]
PASS [bulk_parser tracks all processed bulk files]: 4

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\test_sandbox_assets:
[OK] Ingesting assets [========================] 100.0% (4/4 files | 8289593 tokens | 4 <EOS> delimiters)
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

[+] Phase 1.3: Vocabulary Bounding & Frequency Filtering Invariants

[+] Discovered 1 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\test_sandbox_freq:
[+] Frequency Filter (count >= 3): 2 terms admitted into vocabulary (2 sub-threshold/overflow mapped to <UNK>)
[OK] frequency_corpus.txt (86 B) -> Text: 11 tokens mapped
PASS [bulk_tokenize_directory processed frequency corpus]: 1
PASS [Frequent word 'common' (count 5) admitted into vocabulary]
PASS [Frequent word 'frequent' (count 3) admitted into vocabulary]
PASS [Rare word 'rare' (count 2) rejected from vocabulary]
PASS [Singleton word 'singleton' (count 1) rejected from vocabulary]
PASS ['common' token ID in text partition [4, 64511]]
PASS ['frequent' token ID in text partition [4, 64511]]
PASS [Sub-threshold words (2 'rare' + 1 'singleton') safely mapped to <UNK> (ID 1)]: 3

[+] Discovered 1 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\test_sandbox_freq:
[OK] frequency_corpus.txt (86 B) -> Text: 11 tokens mapped
PASS [Capacity boundary: Tokens safely map to <UNK> when dictionary partition reaches capacity]

[+] Streaming Ingestion & Block-Shuffled Ocean Pipeline

[+] Discovered 4 asset file(s) in C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core\test_sandbox_stream:
[OK] doc_1.txt (255.5 KB) -> Text: 36000 tokens mapped
[OK] doc_2.txt (255.5 KB) -> Text: 36000 tokens mapped
[OK] doc_3.txt (255.5 KB) -> Text: 36000 tokens mapped
[OK] doc_0.txt (255.5 KB) -> Text: 36000 tokens mapped
PASS [Streaming ingestion processed 4 files]: 4
PASS [Streaming ingestion avoids buffering tokens in input.tokenized_data]
PASS [Streaming ingestion wrote > 140k tokens directly to disk]
PASS [Staging file size matches exact streamed token count (4 B/token)]: 576016
[OK] Stratified validation split (10 blocks): 129614 train tokens | 14409 held-out validation tokens.
[OK] Globally block-shuffled token ocean (1 x 65536-token blocks): 129614 tokens (506.3 KB) -> test_stream_ocean.bin
PASS [prepare_training_ocean() splits validation and block-shuffles multi-pool Ocean]
PASS [Staging temporary file deleted after ocean split]
PASS [Validation split bounded within pool_capacity]
PASS [Multi-pool train ocean exceeds pool_capacity]
PASS [Block-shuffled ocean file preserves exact train token count]: 518456
PASS [Validation split uses EOS delimiters (zero PAD corruption)]
=== Tokenization & Modality Test Suite: 49 passed, 0 failed ===
--- test_optimizer AI ---

=== Optimizer Test Suite ===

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

[5] Carry-forward sanity
PASS [carry prepended + disk fill = RAM_BUFFER]
PASS [carry-forward region contains non-zero values]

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
cycle 3: ram=4194304 → ctx_elems=2097152 tgt_elems=2048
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

=== Optimizer Test Suite: 84 passed, 0 failed ===
--- test_cuda_transfer AI ---

=== CUDA Transfer Test Suite ===

[1] BF16 type size
PASS [sizeof(std::bfloat16_t) == 2 bytes]: 2

[2] BF16 precision
PASS [BF16(sin(1.0)) round-trips within ±0.01]
value stored: 0.8 original: 0.8414709848
PASS [BF16(256.0) exact round-trip]: 256.0
PASS [BF16(0.0) exact]: 0.0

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
Initial loss: 0.7 -> Final loss: 0.0
PASS [Loss dropped by > 90% (Network is learning sequences)]

[8] Learnable Embeddings Gather, Scatter & AdamW
PASS [allocate_gpu_embeddings allocates bf16 + FP32 tables and AdamW moments]
PASS [download_embeddings downloads chaos initialized embeddings]
PASS [Initial embeddings strictly within [-1/sqrt(D), +1/sqrt(D)]]
PASS [upload_tokens_to_gpu uploads 128 token IDs across PCIe]
PASS [forward_pass_with_embeddings gathers from d_table and executes CUTLASS GEMM]
PASS [backward_pass_with_embeddings executes AdamW and scatters into embedding table]
PASS [Embedding after backward scatter is finite]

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
=== CUDA Transfer Test Suite: 57 passed, 0 failed ===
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
PASS [loss reported is 0.0]: 0.0

[5] Training Step Execution
PASS [ai.train() returns TrainStatus::Trained on populated buffer]
PASS [read_loss() after train() succeeds]
PASS [read_loss() reports 1 pending step]: 1
PASS [Training loss is strictly positive]

[6] Buffer Exhaustion Handling
PASS [ai.train() returns TrainStatus::NoData when buffer is empty]

[7] Multi-Step Convergence
Initial step loss: 221.7 -> Multi-step loss: 100.9
PASS [Loss decreased after training (AI is actively learning)]

[8] Weight Persistence Roundtrip (Save & Load)
[AI Brain] Saved 67108864 weights, 2048 biases, and 311164928 embeddings to test_weights.axiom
PASS [ai.save_weights() returns true]
PASS [test_weights.axiom file exists on disk]
PASS [File size matches exact binary format]: 1513103416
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
[AI Brain] Invalid magic header in corrupt_weights.axiom (expected 'AXIOM_V1')
PASS [load_weights() rejects invalid magic header]
[AI Brain] Saved 67108864 weights, 2048 biases, and 311164928 embeddings to test_artifacts/nested/weights.axiom
PASS [ai.save_weights() creates parent directories and saves atomically]
PASS [Nested weight file exists on disk]
[AI Brain] Successfully loaded weights and embeddings from test_artifacts/nested/weights.axiom and synced to GPU.
PASS [ai.load_weights() successfully loads from nested directory]
PASS [build_transformer_block allocates GPU attention & FFN weights]
[AI Brain] Saved 67108864 weights, 2048 biases, 311164928 embeddings, and 54525952 transformer weights (1 layers) to test_artifacts/xform_weights.axiom
PASS [ai.save_weights() serializes model including transformer block]
PASS [Transformer weight file exists on disk]
PASS [Transformer weight file size matches exact extended binary format]: 1731207248
[AI Brain] Loaded 1-layer transformer attention & SwiGLU weights from checkpoint.
[AI Brain] Successfully loaded weights and embeddings from test_artifacts/xform_weights.axiom and synced to GPU.
PASS [ai.load_weights() restores model and transformer block into VRAM]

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
PASS [SwiGLU backward gradients are strictly finite numbers]
PASS [batched_gemm_multiply computes [128x32] \* [32x32] on GPU]
PASS [Batched GEMM matches expected dot-product accumulation (0.64)]
PASS [build_transformer_block initializes projection weights in VRAM]
PASS [forward_transformer runs Pre-Norm Attention + SwiGLU Block]
PASS [Transformer block output states are finite]
PASS [backward_transformer updates all 7 projection matrices via AdamW]
PASS [Transformer backward pass produces input gradient matching shape]: 262144
PASS [Input gradient through transformer block is strictly finite]
[Gate 3] Transformer Initial Loss: 12.0 -> Multi-Step Trained Loss: 0.2
PASS [Gate 3: Transformer initial loss is valid positive number]
PASS [Gate 3: Monotonic loss reduction verified on causal sequence modeling]
PASS [ensure_training_embeddings restores GPU embeddings for CUDA graph test]

[12] Zero-Overhead CUDA Graphs, ATen Dispatcher & Autograd Parity
PASS [build_training_graph captures static DAG into cudaGraph_t]
PASS [CUDA graph successfully instantiated into cudaGraphExec_t]
PASS [launch_training_graph_step executes hardware DAG]
[Gate 5] Measured Graph Host Launch Latency: 4.0 us (0.0 ms)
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
[Gate 5 Parity] Max diffs - Weight: 0.0, Input: 0.0, Bias: 0.0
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
=== AI Engine Test Suite: 135 passed, 0 failed ===
--- test_inference AI ---

=== Platinum Inference & System Resilience Test Suite ===

[1] Prompt Tokenization & Modality Boundary Invariants
PASS [Empty prompt produces 0 tokens]
PASS [Whitespace-only prompt produces 0 tokens]
PASS [Irregular whitespace tokenized to exactly 5 words]: 5
PASS [Repeated prompt has 3 tokens]: 3
PASS [Repeated words share exact identical token ID]
PASS [All allocated main IDs strictly within [4, 64,511]]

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
[VRAM Check] start=6766460928 end=6766460928 diff=0 allocator_used=755712
PASS [Zero VRAM leakage detected across 100 consecutive Tensor Core inferences]

[6] Defensive Weight File Corruption & Rejection Immunity
[AI Brain] Saved 67108864 weights, 2048 biases, and 311164928 embeddings to test_valid_weights.axiom
PASS [ai.save_weights() creates baseline valid checkpoint]
[AI Brain] Incomplete or corrupt header in weight file: test_trunc_header.axiom
PASS [load_weights() rejects sub-56-byte truncated file]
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
[Gate 1] Measured generation throughput: 333 tokens/sec
PASS [Gate 1: Autoregressive generate benchmark completed successfully]
PASS [Gate 1: Throughput exceeds 50 tokens/sec target]
[DEBUG bench_tokens]: [Token #34314] [Token #57452] [Token #62623] [Token #31383] [Token #145110] [Token #75642] [Token #21301] [Token #145208] [Token #33661] [Token #59741] [Token #148677] [Token #59277] [Token #23418] [Token #103659] [Token #22994] [Token #118853] [Token #21689] [Token #132773] [Token #25961] [Token #70780] [Token #114401] [Token #38628] [Token #15716] [Token #7245] [Token #19694] [Token #42703] [Token #43747] [Token #74952] [Token #50159] [Token #146548] [Token #24506] [Token #83308] [Token #118111] [Token #7466] [Token #20953] [Token #22009] [Token #79527] [Token #79616] [Token #119985] [Token #112340] [Token #132645] [Token #51152] [Token #34553] [Token #613] [Token #11473] [Token #144564] [Token #146596] [Token #91897] [Token #122836] [Token #35676]
[DEBUG unique_tokens count]: 50
PASS [Gate 1: Stochastic sampling produces diverse tokens (unique > 1)]
PASS [Gate 1: No <UNK> saturation during generation (not 100% UNK)]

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
=== Platinum Inference & System Resilience Test Suite: 78 passed, 0 failed ===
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

[4] Directory Scanning (multimodal asset directories)
PASS [identify_directory finds files across asset directories]
PASS [identify_directory indexed at least 70 assets]
FAIL [Documents count >= 70]
PASS [Image count >= 1]
PASS [Video count >= 1]
PASS [Audio count >= 1]
=== Identifier Test Suite: 31 passed, 1 failed ===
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
PASS [All visual tokens reside in designated visual range [64512..64767]]
PASS [tokens_to_bmp encodes valid 24-bit uncompressed BMP container]
PASS [decompress_bmp successfully decodes serialized BMP container]
PASS [Roundtrip image width matches original 8px]: 8
PASS [Roundtrip image height matches original 8px]: 8
PASS [Roundtrip image has 3 RGB channels]: 3
PASS [Gate 6: Visual token roundtrip achieves 100% bit-accurate pixel reconstruction]
PASS [pcm_to_tokens preserves element count]: 256
PASS [All acoustic tokens reside in designated acoustic range [64768..65023]]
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
=== Multimodal Decompressor Test Suite: 65 passed, 0 failed ===

[OK] Test artifact removed: embedded_data.bin

============================================
ONE OR MORE TEST SUITES FAILED
============================================

[OK] No checkpoint found: live brain reset to a pristine chaotic state.

Press Enter to return to main menu...

---

---

---

[ISOLATION] Profile=0 | mode=TRANSFORMER_BLOCK | steps=3000 | vocab=151936 | seq=1024 | emb_dim=2048 | heads=32 | ffn=6144 | in_dim=2097152  
[VRAM] Free: 5975 MiB / Total: 12281 MiB
[step 1] live loss: 12.113412 | grad_l2=4.615212 | pred_id=0 | dead_out=1.000000 | nonfinite=0.000000
[step 100] live loss: 0.256340 | grad_l2=2.768535 | pred_id=0 | dead_out=26.000000 | nonfinite=0.000000
[step 200] live loss: 0.000194 | grad_l2=0.000812 | pred_id=0 | dead_out=47.000000 | nonfinite=0.000000
[step 300] live loss: 0.000127 | grad_l2=0.000432 | pred_id=0 | dead_out=33.000000 | nonfinite=0.000000
[step 400] live loss: 0.000094 | grad_l2=0.000288 | pred_id=0 | dead_out=5.000000 | nonfinite=0.000000
[step 500] live loss: 0.000075 | grad_l2=0.000213 | pred_id=0 | dead_out=28.000000 | nonfinite=0.000000
[step 600] live loss: 0.000062 | grad_l2=0.000167 | pred_id=0 | dead_out=20.000000 | nonfinite=0.000000
[step 700] live loss: 0.000052 | grad_l2=0.000136 | pred_id=0 | dead_out=30.000000 | nonfinite=0.000000
[step 800] live loss: 0.000045 | grad_l2=0.000113 | pred_id=0 | dead_out=31.000000 | nonfinite=0.000000
[step 900] live loss: 0.000040 | grad_l2=0.000097 | pred_id=0 | dead_out=24.000000 | nonfinite=0.000000
[step 1000] live loss: 0.000035 | grad_l2=0.000084 | pred_id=0 | dead_out=19.000000 | nonfinite=0.000000
[CHECKPOINT 1000] live loss: 0.000035 (delta=-12.113377) (OK)
[step 1100] live loss: 0.000031 | grad_l2=0.000074 | pred_id=0 | dead_out=42.000000 | nonfinite=0.000000
[step 1200] live loss: 0.000028 | grad_l2=0.000065 | pred_id=0 | dead_out=20.000000 | nonfinite=0.000000
[step 1300] live loss: 0.000026 | grad_l2=0.000058 | pred_id=0 | dead_out=17.000000 | nonfinite=0.000000
[step 1400] live loss: 0.000023 | grad_l2=0.000053 | pred_id=0 | dead_out=18.000000 | nonfinite=0.000000
[step 1500] live loss: 0.000022 | grad_l2=0.000048 | pred_id=0 | dead_out=16.000000 | nonfinite=0.000000
[step 1600] live loss: 0.000020 | grad_l2=0.000044 | pred_id=0 | dead_out=13.000000 | nonfinite=0.000000
[step 1700] live loss: 0.000018 | grad_l2=0.000040 | pred_id=0 | dead_out=11.000000 | nonfinite=0.000000
[step 1800] live loss: 0.000017 | grad_l2=0.000037 | pred_id=0 | dead_out=19.000000 | nonfinite=0.000000
[step 1900] live loss: 0.000016 | grad_l2=0.000034 | pred_id=0 | dead_out=34.000000 | nonfinite=0.000000
[step 2000] live loss: 0.000015 | grad_l2=0.000031 | pred_id=0 | dead_out=47.000000 | nonfinite=0.000000
[CHECKPOINT 2000] live loss: 0.000015 (delta=-0.000020) (OK)
[step 2100] live loss: 0.000014 | grad_l2=0.000029 | pred_id=0 | dead_out=42.000000 | nonfinite=0.000000
[step 2200] live loss: 0.000013 | grad_l2=0.000027 | pred_id=0 | dead_out=39.000000 | nonfinite=0.000000
[step 2300] live loss: 0.000012 | grad_l2=0.000025 | pred_id=0 | dead_out=35.000000 | nonfinite=0.000000
[step 2400] live loss: 0.000012 | grad_l2=0.000024 | pred_id=0 | dead_out=17.000000 | nonfinite=0.000000
[step 2500] live loss: 0.000011 | grad_l2=0.000022 | pred_id=0 | dead_out=31.000000 | nonfinite=0.000000
[step 2600] live loss: 0.000010 | grad_l2=0.000021 | pred_id=0 | dead_out=26.000000 | nonfinite=0.000000
[step 2700] live loss: 0.000010 | grad_l2=0.000019 | pred_id=0 | dead_out=18.000000 | nonfinite=0.000000
[step 2800] live loss: 0.000009 | grad_l2=0.000018 | pred_id=0 | dead_out=13.000000 | nonfinite=0.000000
[step 2900] live loss: 0.000009 | grad_l2=0.000017 | pred_id=0 | dead_out=17.000000 | nonfinite=0.000000
[step 3000] live loss: 0.000008 | grad_l2=0.000016 | pred_id=0 | dead_out=8.000000 | nonfinite=0.000000
[CHECKPOINT 3000] live loss: 0.000008 (delta=-0.000007) (OK)

--- 1000-Step Live Loss Summary ---
step 1 | loss: 12.113412
step 1000 | loss: 0.000035
step 2000 | loss: 0.000015
step 3000 | loss: 0.000008
[PASS GREEN] Closed-loop forward/backward converged (12.113412 -> 0.000008) into sweet spot <= 3.000000 without anomalies.

---

---

---

========================================
Running CUDA Kernel Loss & Gradient Tests
========================================
[Test] Two-Domain Differential Loss Verification
[PASS] Domain A (Compute Kernel): Raw loss valid (2.30258)
[PASS] Domain B (Pipeline Plumbing): Slot propagated successfully (2.30258)
[PASS] Differential Check: Identity holds (|loss[0] - current_loss| < 1e-6)
[PASS] Pipeline Invariant: d_loss successfully reset to 0 in VRAM
[Test] SwiGLU Backward Gradient Range
[PASS] Gate Gradient Tensor (all 256 elements in range [0.369981, 0.369981])
[PASS] Up Gradient Tensor (all 256 elements in range [0.31123, 0.31123])
[Test] Multi-Step Telemetry Accumulation & Reduction
[PASS] Accumulated Loss Sum (4 steps): 9.21034
[PASS] Mean Loss Reduction: 2.30258 matches per-step target (2.30258)
[PASS] Non-finite Count: 0 is within bounds

---

Summary: 3 Passed, 0 Failed
PS C:\Users\Omid\My Work Place\Programming\PROJECT-AXIOM\core>

Ran list PROJECT-AXIOM core source files
Ran list PROJECT-AXIOM src files
Analyzed config.hpp:L1-250
Analyzed test_forward_backward.cu:L1-250
Analyzed test_forward_backward.cu:L700-1044
Analyzed training.cpp:L1-500
Analyzed main.cpp:L1-350
Analyzed test_forward_backward.cu:L250-700
Analyzed main.cpp:L1200-1700
Analyzed main.cpp:L1701-2287
Analyzed forward_pass.cu:L1-650
Analyzed backward_pass.cu:L1-750
Analyzed ai.cpp:L1-350
Ran locate CUDA kernel entry points
Analyzed test_path.cpp:L1-46
Analyzed test_identifier.cpp:L1-192
Analyzed forward_pass.cu:L757-1047
Analyzed forward_pass.cu:L2015-2247
Analyzed backward_pass.cu:L1125-1462
Analyzed backward_pass.cu:L2495-2750
Ran find load_weights definition
Analyzed training.cpp:L500-657
Analyzed ai.cpp:L430-560
Analyzed backward_pass.cu:L850-1124
Analyzed main.cpp:L1080-1200
Analyzed ai.cpp:L560-700
Ran check subsystem wiring in src/

Honestly? This is **legitimately strong bare-metal systems engineering**, paired with a few real ML/pipeline bottlenecks and subtle bugs hiding behind green tests.

Here is an honest breakdown from both the logs and the underlying code.

---

### 1. What Is Genuinely Impressive

- **Hardware numbers are physically sound and near hardware ceiling:**
  - **61.8 TFLOPs (91.2% MFU)** sustained across 1,000 sweeps on an RTX 4080 Laptop (`sm_89`), using the honest Ada FP32-accumulate BF16 peak (`67.7 TFLOPs`), not an inflated sparse/FP16-acc spec.
  - **366.0 GB/s (84.7% of 432 GB/s GDDR6 bus)** in Stage 2 and **241.6 GB/s** in Stage 1 (`109.05 MB / 0.451 ms = 241.6 GB/s` — arithmetic checks out to the decimal, and `0.4% MFU` accurately reflects that `S=1` decode is strictly memory-bandwidth bound).
- **Real end-to-end Transformer math in raw C++23 + CUDA/CUTLASS:**
  - Not a toy MLP: [training.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/training.cpp#L141-L196) runs a 4-layer Pre-Norm Transformer (`D=2048, FFN=6144, H=32`) with RoPE (+ backward), FlashAttention-style causal attention (+ backward), SwiGLU (+ backward), sequence-parallel cross-entropy over tied embeddings, and a unified FP32-master AdamW step.
  - The isolation run (`12.1134 -> 0.000008` with `0` non-finites) is a solid single-batch overfit proof that your forward/backward chain and gradients are wired cleanly.
  - Bulk training dropping from `~11.06` (`≈ ln(54,209)`) to **`4.8687`** (`PPL ≈ 130`) on real documents is genuine learning.
- **Systems hygiene:** Zero VRAM leaks across 100 consecutive inferences (`diff=0`), atomic checkpoint saves with NaN/Inf rejection, pinned memory + SPSC prefetch ring, and defensive parser hardening tests.

---

### 2. Real Blind Spots & Bugs Found (Verified in Code)

1. **Held-out validation loss is computed, then erased on the final line:**
   - [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1309-L1364) overwrites every live progress line (`| Val X.XXXX | |G| ... | tok/s`) with `\r\033[K`, and the final `[OK] Done` line omits `last_validation_loss` and `tok/s`.
   - With **529M total params** (`311M` embedding + `218M` transformer) trained for 4 epochs on only **5.51M tokens** (~0.017 tokens/param — ~1,000× below Chinchilla ratio), you **cannot tell from this log** whether `4.8687` is generalizing or memorizing.

2. **Word-level tokenizer + `<UNK>` loss distortion:**
   - `125,325` unique terms collapsed to `<UNK>` (ID 1). In [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L344), cross-entropy ignores `<PAD>` (0) but **trains on `<UNK>` (1)**. That incentivizes predicting `<UNK>` and artificially depresses train loss without improving real language modeling.

3. **Batch size = 1 sequence (1,024 tokens/step) & no global grad-norm clipping:**
   - `22.05M` token-views / `21,540` steps = **1,024 tokens per AdamW update** (no gradient accumulation). Standard pretraining needs `32K–256K` tokens/step to stabilize variance.
   - [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L921-L936) uses per-element gradient clamping (`[-100, 100]`) and hard weight clamping (`[-2.0, 2.0]`) instead of global L2 norm clipping (`max_norm = 1.0`), and [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L527-L586) uses parameterless RMSNorm (no learnable `gamma`).

4. **~95 GB of SSD write wear every time you run Option `[2] Run Tests`:**
   - `test_sandbox_assets/Video.mp4` (7.7 MB) expands into `8,096,817` byte-tokens → `31.62 GB` written to `embedded_data.bin` **three times** (`test_embeddings` × 2 for idempotency + `test_tokenization` × 1).

5. **`pred_id=0` on all 3,000 isolation steps is dead telemetry:**
   - In [test_forward_backward.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/isolation/test_forward_backward.cu#L698-L699), `compute_output_probs` is `false` in `TRANSFORMER_BLOCK` mode, so `softmax_argmax_kernel` never runs and `d_pred_id` stays at its initial `0`.

6. **VRAM/Disk waste from oversized embedding table (59% of model):**
   - `active_vocab_size` smartly restricts GEMMs/AdamW compute to ~54k active tokens, **but** allocations and checkpoints still pay for all `151,936` rows (`~4.35 GB` VRAM across BF16 + FP32 master + `m`/`v`, and `1.24 GB` on disk), leaving ~97k rows unused during text training.

7. **Two brittle test failures + unwired showcase subsystems:**
   - [test_path.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_path.cpp#L30-L35) fails because `models/` isn't auto-created (unlike `training/`).
   - [test_identifier.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_identifier.cpp#L185) hardcodes `doc_count >= 70` against live mutable asset folders.
   - **MoE** ([ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L901)), **CUDA Graphs** ([cuda_graph.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/cuda_graph.cpp#L20)), and **PagedAttention** ([paged_cache.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/paged_cache.cpp#L22)) are unit-tested but not yet wired into bulk training or chat inference.
   - **Benchmark Stage 1 caveat:** `2215 tok/s` is 1 layer with no LM head (`109 MB/tok`). Adding 4 layers + the `622 MB` tied LM head brings memory traffic to `~1.06 GB/tok` (~330–345 tok/s ceiling, which matches your Gate 1 `333 tok/s`).

8. **Raw byte-level multimodal tokenization won't scale to real media:**
   - `1 byte = 1 token` turns a 7.7 MB MP4 into `8.1M` tokens — bigger than your entire 25-file text corpus — while a `1024`-token window only sees `1 KB` (~18×18 RGB pixels or ~11 ms of audio).

---

### 3. Highest-Leverage Next Moves (In Priority Order)

1. **Surface validation loss & throughput** on the `[OK] Done` line (and log train vs. val per epoch) so you can see real generalization.
2. **Add gradient accumulation** (e.g., 16–32 micro-batches = `16K–32K` tokens/step) + **global L2 grad-norm clipping** + **learnable RMSNorm `gamma`**.
3. **Replace word-level tokenization with BPE** (eliminates the 125k `<UNK>` collapse and unlocks your Qwen-compatible vocab layout).
4. **Fix the 95 GB test SSD burn** (use a tiny ~10–20 KB MP4 fixture in `test_sandbox_assets`) and fix the 2 failing tests (`models/` dir + fixture-based `test_identifier`).
5. **Match model scale to data scale** (e.g., `D=512–768`, `V=16k–32k` for a 5–50M token corpus, or scale corpus to 100M+ tokens for the 529M config).

Want me to jump in and fix any of these (e.g., the 2 failing tests + 95 GB test write issue + printing validation loss on completion, or gradient accumulation)?

Analyzed output.md:L1-800
Analyzed output.md:L680-1134
Ran list Project Axiom source files
Ran list core source and test files
Ran inspect core directories and asset files
Ran list core include, src, test, util files
Ran count assets and inspect sandbox files
Analyzed config.hpp:L1-332
Analyzed ai.hpp:L1-282
Analyzed parser.hpp:L1-433
Analyzed optimizer.hpp:L1-376
Analyzed test_path.cpp:L1-46
Analyzed test_identifier.cpp:L1-192
Analyzed shared_params.h:L1-96
Analyzed main.cpp:L1-800
Analyzed training.cpp:L1-657
Analyzed parser.cpp:L1-800
Analyzed optimizer.cpp:L1-384
Analyzed main.cpp:L801-1600
Analyzed main.cpp:L1601-2287
Analyzed parser.cpp:L801-1600
Analyzed ai.cpp:L1-800
Analyzed ai.cpp:L801-1600
Analyzed identifier.cpp:L1-434
Analyzed telemetry.hpp:L1-356
Analyzed compress_image.hpp:L1-43
Analyzed compress_audio.hpp:L1-45
Analyzed ai.cpp:L1601-1632
Analyzed interface.cpp:L1-367
Analyzed compress_image.cpp:L1-123
Analyzed compress_audio.cpp:L1-109
Analyzed telemetry.cu:L1-118
Analyzed memory_allocation.cu:L1-646
Ran list CUDA files with line counts
Analyzed test_forward_backward.cu:L1-800
Analyzed test_forward_backward.cu:L801-1044
Analyzed test_loss.cu:L1-335
Analyzed forward_pass.cu:L1-750
Analyzed forward_pass.cu:L751-1500
Analyzed forward_pass.cu:L1501-2100
Analyzed caching_allocator.cu:L1-290
Analyzed upload.cu:L1-428
Analyzed download.cu:L1-268
Analyzed forward_pass.cu:L2101-2247
Analyzed backward_pass.cu:L1-750
Analyzed backward_pass.cu:L751-1500
Analyzed backward_pass.cu:L1501-2250
Analyzed backward_pass.cu:L2251-2750
Analyzed moe_router.cu:L1-349
Analyzed rope.cu:L1-140
Analyzed swiglu.cu:L1-126
Analyzed rmsnorm.cu:L1-116
Analyzed paged_gqa.cu:L1-445
Analyzed cuda_graph_capture.cu:L1-150
Analyzed test_embeddings.cpp:L1-226
Analyzed test_tokenization.cpp:L1-267
Analyzed test_optimizer.cpp:L1-369
Analyzed test_inference.cpp:L1-792
Analyzed test_ai.cpp:L1-800
Analyzed test_ai.cpp:L801-1035
Analyzed test_decompressor.cpp:L1-486
Analyzed test_header.hpp:L1-117
Analyzed cuda_graph.cpp:L1-65
Analyzed paged_cache.cpp:L1-159
Ran check directory counts and asset layout
Analyzed test_cuda_transfer.cpp:L1-514
Analyzed test_transfer.cpp:L1-89
Analyzed test_ifstream.cpp:L1-48
Analyzed transfer.cpp:L1-68
Analyzed axiom_c_api.cpp:L1-113
Analyzed tensor.hpp:L1-539
Analyzed Makefile:L1-110
Analyzed parser.cpp:L1600-1621
Analyzed decompress_document.cpp:L1-633
Analyzed decompress_image.cpp:L1-272
Analyzed decompress_audio.cpp:L1-211
Analyzed decompress_video.cpp:L1-160
Analyzed output.md:L780-1045
Analyzed output.md:L1-260
Analyzed output.md:L261-780
Analyzed test_path.cpp:L1-46
Analyzed test_identifier.cpp:L140-192
Analyzed output.md:L1045-1134
Analyzed test_inference.cpp:L335-575
Analyzed interface.cpp:L200-367
Analyzed main.cpp:L1240-1455
Analyzed parser.cpp:L595-630
Analyzed main.cpp:L2095-2287
Analyzed ai.cpp:L625-735
Analyzed test_inference.cpp:L200-315
Analyzed ai.cpp:L500-630
Analyzed test_inference.cpp:L1-90
Analyzed ai.cpp:L425-505
Analyzed main.cpp:L480-565
Analyzed parser.cpp:L1215-1310
Analyzed main.cpp:L425-485
Analyzed main.cpp:L895-1010
Analyzed main.cpp:L1555-1740
Analyzed caching_allocator.cu:L125-230

Completed a read-only forensic review of [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md) and the full `PROJECT-AXIOM/core` C++23/CUDA codebase. Zero files were modified.

---

## 1. Component Breakdown

- **What:** `PROJECT-AXIOM/core` — a custom C++23 + CUDA/CUTLASS multimodal language/media engine (`app.exe`, `test.exe`, `cuda_transfer.dll`, `axiom_core.dll`, `test_loss.exe`, `test_forward_backward.exe`).
- **Does:** Ingests text/PDF/DOCX/image/audio/video assets into token oceans, trains a 4-layer causal Pre-Norm Transformer (`D=2048, FFN=6144, H=32, V=151,936`, ~529M params) with BF16 Tensor Cores + FP32-master AdamW, runs hardware benchmarks, and serves autoregressive Chat inference (external GQA mmap or trained checkpoints).
- **How:** CPU tokenization/streaming (`Parser`, `Optimizer` SPSC prefetch ring) feeds token-ID windows over PCIe into custom CUDA/CUTLASS kernels (`forward_pass.cu`, `backward_pass.cu`) backed by a BFC VRAM arena (`caching_allocator.cu`), with standalone unit-tested subsystems (`moe_router.cu`, `paged_gqa.cu`, `cuda_graph_capture.cu`, `tensor.hpp`).
- **Why:** Provides an end-to-end, dependency-minimal bare-metal AI training/inference runtime and diagnostic verification harness on Ada Lovelace (`sm_89`).

---

## 2. Findings

### Part A — Anomalies & Problem Indicators Observed in [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md)

| #   | Indicator in `output.md`                                                                                                                                                                                                          | Exact Lines                                                                                                                                                                                 | What It Signals                                                                                                                                                             |
| --- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1   | **`FAIL [models folder exists]`**                                                                                                                                                                                                 | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L176)                                                                                               | `models/` is never auto-created and path resolution depends on CWD.                                                                                                         |
| 2   | **`FAIL [Documents count >= 70]`** (while total assets >= 70 passed)                                                                                                                                                              | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L871-L872)                                                                                          | Non-recursive scan skips subdirectories (`asset_sample/text/`, `pdfs/*/`), yielding only 67 docs (`66` root PDFs + `sample.txt`).                                           |
| 3   | **`[OK] No checkpoint found: live brain reset...`** right after tests                                                                                                                                                             | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L965)                                                                                               | `restore_brain()` collapses missing-file and failed-load into one message, and cannot reset transformer-only models.                                                        |
| 4   | **`[OK] Done ... Loss: 4.8687 (-56.0% vs 1st)`** lacks validation loss, grad norm, dead %, and tok/s                                                                                                                              | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L58)                                                                                                | Held-out validation (`612,659` tokens) was overwritten by `\r\033[K`; impossible to tell generalization vs. memorization (529M params on 5.51M tokens = `0.017 tok/param`). |
| 5   | **125,325 unique terms mapped to `<UNK>`** (vs. 54,209 kept)                                                                                                                                                                      | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L22)                                                                                                | Word-level tokenizer discards ~70% of unique terms; cross-entropy still trains on `<UNK>` (ID 1).                                                                           |
| 6   | **All floats suddenly truncated to 1 decimal place** after line 261 (`value stored: 0.8`, `0.7 -> 0.0`, `12.0 -> 0.2`, `4.0 us (0.0 ms)`, `Max diffs: 0.0`)                                                                       | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L456-L683)                                                                                          | Unguarded `std::fixed << std::setprecision(1)` leaked into global `std::cout` during `bulk_tokenize_directory`.                                                             |
| 7   | **50/50 generated tokens are unmapped IDs** (`[Token #34314]`, `[Token #145110]`, `[Token #148677]`, ...)                                                                                                                         | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L794)                                                                                               | `AI::generate()` samples across all `1..151,039` unmapped holes once any media token exists; Gate 1 `PASS` is a false positive.                                             |
| 8   | **31.62 GB streamed to disk twice** from a 7.7 MB MP4 (`8,096,817` tokens)                                                                                                                                                        | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L199-L256)                                                                                          | Raw `1 byte = 1 token` media encoding + ~69.5 GB total SSD write wear per test run.                                                                                         |
| 9   | **Raw debug noise** (`Found in\n"C:\\...\\Photo.jpeg"`) in test output                                                                                                                                                            | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L194-L248)                                                                                          | Leftover debug `std::cout` in `parser.hpp`.                                                                                                                                 |
| 10  | **`pred_id=0` on all 3,000 steps** & **`dead_out=47.000000`** oscillating                                                                                                                                                         | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L977-L1009)                                                                                         | `d_pred_id` is never computed in `TRANSFORMER_BLOCK` mode; `dead_out` is an unnormalized 100-step raw count out of `204,800` scalars (`0.023%`).                            |
| 11  | **Benchmark contradictions:** `6.00 GB` allocated out of `11,063 MB` free yet prints `leaving 2.00 GB OS safety headroom`; `2215 tok/s` is 1-layer `S=1` with no LM head; claims `100% memory integrity verified` & `100.0% Pass` | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L107-L148)                                                                                          | Hardcoded cap (`3 GB × 2`), no readback verification, hardcoded RTX 4080 constants, and unmeasured clock stability.                                                         |
| 12  | **VRAM telemetry & leak anomalies:** Bulk banner shows `6905 MB` free before 4-layer allocation; `test_inference` ends with `allocator_used=755712` (`755 KB`) still held                                                         | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L48), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L763) | Telemetry printed before building the 4-layer stack; leak assertion passes unconditionally when `allocator_used < 1 MB`.                                                    |
| 13  | **`1 x 65536-token blocks` shuffled** in streaming test                                                                                                                                                                           | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L326)                                                                                               | `std::shuffle` on 1 block is a no-op and the remaining `64,078`-token tail is never shuffled.                                                                               |
| 14  | **Stale token-range & init assertions** (`[4, 64511]`, `[64512..64767]`, `[64768..65023]`, `[-1.5, 1.5] (sin-based init)`, `expected 'AXIOM_V1'`)                                                                                 | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L222-L929)                                                                                          | Labels/bounds never updated after expanding `VOCAB_SIZE` to `151,936` and switching to chaos init.                                                                          |
| 15  | **`test_loss.exe` SwiGLU prints constant min==max** (`[0.369981, 0.369981]`, `[0.31123, 0.31123]`) and identical `2.30258` (`ln(10)`)                                                                                             | [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L1029-L1038)                                                                                        | Tests 1 & 3 invoke a dummy `atomicAdd` kernel (not production CE loss); Test 2 feeds uniform constants and checks only `[-10, 10]`.                                         |

> **Corrections to inaccurate claims in the pasted notes at [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L1074-L1134):**
>
> - **SSD wear is ~69.5 GB, not ~95 GB:** `test_embeddings` `[7] Idempotency` runs on a tiny 9-word slice, not `Video.mp4`. Actual writes per test run: `31.62 GB × 2` (`test_embeddings` + `test_tokenization`) + `~6.26 GB` of `.axiom` checkpoint writes (`test_ai` × 3 + `test_inference` × 1).
> - **Gate 1 (`333 tok/s` at [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L791)) did NOT benchmark a 4-layer Transformer:** [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L50-L58) runs a legacy 16-token **flat linear layer (`[32768 -> 2048]`)** with zero transformer layers, bottlenecked by `download_probabilities` + CPU `std::partial_sort` over `151,040` floats every step.
> - **Unwired/missed critical bugs:** The pasted notes missed the BFC stream Use-After-Free, `Tensor` view UAF + CUDA host deref, `std::cout` precision leak, unmapped-ID generation garbage, image/video ID collision, fake media decompressors, continual-training vocab/weight desync, and `Makefile` ignored link failures detailed below.

---

### Part B — Complete Codebase Problem Registry

#### 1. Explicit Test Failures, Paths & Checkpoint Lifecycle

1. **[HIGH] Missing `models/` folder (`test_path` FAIL) & CWD-dependent checkpoint paths**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L62), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L176)
   - **Location:** [test_path.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_path.cpp#L30-L35), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L2112-L2118)
   - **Cause:** `main.cpp:2114` auto-creates `training_dir` (`training`) but never creates `models_dir` (`models`), which does not exist anywhere on disk. Furthermore, `training_dir` (`main.cpp:2112`) and `models_dir` (`main.cpp:2117`) are resolved relative to process CWD instead of `core_dir` (unlike `embedded_path` at `main.cpp:2108-2109` and `asset_dir` at `main.cpp:2176`), causing checkpoints to scatter depending on launch directory.
   - **Solution:** Anchor `training_dir` and `models_dir` to `core_dir` (or repo root consistently), auto-create `models_dir` at startup (or track `models/.gitkeep`), and align `test_path.cpp` to the canonical resolved root.

2. **[HIGH] `test_identifier` FAIL (`Documents count >= 70`) from non-recursive scan & brittle hardcoded count**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L871-L872)
   - **Location:** [test_identifier.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_identifier.cpp#L152-L185)
   - **Cause:** `Identifier::identify_directory(..., false)` is invoked **non-recursively** (`lines 152, 156, 161, 166`), skipping all 25 `.md` files in `core/asset_sample/text/` and all 28 PDFs in `core/pdfs/{Foundation,Programming,Useless}/`, leaving only 66 root PDFs + `sample.txt` = `67 < 70`. Hardcoding `>= 70` against live user directories also breaks whenever corpus files are archived/purged.
   - **Solution:** Build a self-contained deterministic temporary fixture directory in `test_identifier.cpp` with known counts per modality (and explicitly test both `recursive = false` and `recursive = true`).

3. **[HIGH] `restore_brain()` masks checkpoint load errors as `"No checkpoint found"` and leaves transformer-only brains empty**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L965)
   - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1430-L1443), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L2198-L2201)
   - **Cause:** `if (exists(weights_path) && ai.load_weights(...))` merges missing-file and failed-load into one fallback branch that unconditionally prints `[OK] No checkpoint found`. Because `ai` is constructed with `allocate_legacy_flat = false, allocate_embeddings = false`, `ai.reset_weights()` + `ai.upload_weights()` does not reallocate/reset transformer layers (`layer_weights` remains empty).
   - **Solution:** Separate `exists()` check from `load_weights()` (logging explicit load failure on corruption/OOM) and ensure reset semantics match the active transformer architecture.

4. **[HIGH] Interactive `[1] Chat` after `[4] Bulk Training` uses stale startup paths & empty `Input`**
   - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L2120-L2158), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L2244-L2282)
   - **Cause:** `llm_weights_path` and `llm_vocab_path` are resolved once at startup before the menu loop. Running `[4] Bulk Training` creates `training/weights.axiom` and `training/vocab.axiom` using `session_input`, but subsequently selecting `[1] Chat` passes the stale startup `llm_weights_path` (still pointing at non-existent `models/axiom_7b.axiom`) and the empty startup `input`.
   - **Solution:** Re-resolve candidate weight/vocab paths dynamically inside `run_chat_engine()` (or on each menu dispatch) and pass `session_input` consistently.

5. **[CRITICAL] Continual Bulk Training silently desynchronizes `vocab.axiom` from pre-existing `weights.axiom`**
   - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1561-L1563), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1625), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1672-L1697), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L747-L800)
   - **Cause:** `execute_training_session()` builds a fresh frequency-sorted vocabulary from scratch (`line 1561`), **immediately overwrites `vocab.axiom` at `line 1625`**, and only _afterward_ loads pre-existing `weights.axiom` at `line 1672`. The loaded embedding rows still correspond to the _old_ token-ID mapping, silently corrupting continual training.
   - **Solution:** When resuming from an existing `weights.axiom`, load and freeze existing `vocab.axiom` IDs before tokenizing (appending new words only to unused IDs, or rejecting vocab-hash mismatch via a vocab checksum stored in `AxiomWeightHeader`).

6. **[MEDIUM] Ignored checkpoint/vocab save return values & overwritten `std::error_code` on fallback copy**
   - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1175-L1179), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1342-L1346), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1369-L1373), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1420-L1423), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1729), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L1214-L1222), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L1418-L1426)
   - **Cause:** Every training save path ignores the `bool` returned by `ai.save_weights()` and `parser.save_vocabulary()`, unconditionally printing `[OK] Model checkpoint saved` even on disk-full or NaN rejection. In `parser.cpp:1214-1222` and `1421-1425`, `remove(..., ec)` overwrites `ec` from `copy_file(..., ec)`, masking copy failures.
   - **Solution:** Check both save booleans before logging success or setting `checkpoint_saved = true`, and check `copy_ec` immediately after `copy_file()` using a separate `std::error_code`.

---

#### 2. Training Pipeline, ML Math & Convergence Issues

7. **[HIGH] Final training summary erases held-out validation loss, grad norm, dead fraction & throughput**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L58)
   - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1309-L1330), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1352-L1375)
   - **Cause:** Live status lines (`| Val X.XXXX | |G| ... | Dead ... | tok/s`) are cleared with `\r\033[K` at `line 1355`, and the completion line omits `last_validation_loss`, `telemetry.gradient_norm`, `telemetry.dead_fraction`, throughput, and wall-clock time.
   - **Solution:** Print final `val_loss`, `rolling_loss`, `|G|`, `dead%`, average `tok/s`, and elapsed duration on `[OK] Done`, and emit a persistent newline summary at every epoch boundary.

8. **[CRITICAL] Word-level `<UNK>` collapse (125,325 terms), cross-entropy training on `<UNK>`, and softmax mass leak to `<PAD>`**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L22)
   - **Location:** [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L746-L809), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L222-L242), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L344-L349), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L426), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L604), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L667)
   - **Cause:** (a) Whitespace word-splitting + `min_frequency >= 3` maps `125,325` rare/inflected words to `vocab::UNK` (ID 1). (b) `compute_cross_entropy_and_dz_kernel` (`backward_pass.cu:344`) and `evaluate_sequence_ce_kernel` (`backward_pass.cu:426`) mask `target_tok_id == 0` (`<PAD>`) but **compute loss and gradients on `target_tok_id == 1` (`<UNK>`)**, incentivizing `<UNK>` prediction and artificially depressing loss. (c) `compute_softmax_stats` (`backward_pass.cu:225-242`) and `softmax_argmax_kernel` (`forward_pass.cu:667`) include index `0` (`<PAD>`) in the softmax denominator and argmax scan.
   - **Solution:** Mask `target_tok_id == vocab::UNK` in CE/validation kernels (or better: switch training tokenization to byte-level BPE to eliminate `<UNK>` completely), and exclude `<PAD>` (logit `-inf` or start loop at `v = 1`) from softmax/argmax.

9. **[HIGH] Batch size = 1 (1,024 tok/step), no gradient accumulation, no global L2 clipping, silent elementwise clamps & `beta2=0.999`**
   - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L52), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L58)
   - **Location:** [training.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/training.cpp#L142-L196), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L509), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L701), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L921-L936), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L991), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2436-L2464), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2562)
   - **Cause:** Every single 1,024-token window immediately runs AdamW (`22.05M / 21,540 = 1,024` tok/update). Instead of global L2 norm clipping (`max_norm = 1.0`), gradients are distorted directionally by silent per-element clamps at `[-10, 10]` (`backward_pass.cu:509, 701, 2436-2464`) and `[-100, 100]` (`line 921`), weights are hard-clamped to `[-2.0, 2.0]` (`line 936`), and `beta2 = 0.999f` (`lines 991, 2562`) slows variance adaptation on noisy small batches.
   - **Solution:** Separate gradient accumulation (`grad_accum_steps = 16–32` -> `16K–32K` tok/step) from the optimizer step, compute global L2 grad norm across all parameters to scale gradients uniformly (removing elementwise `±10` / `[-2, 2]` clamps), and tune `beta2 = 0.95f`.

10. **[HIGH] Parameterless RMSNorm in training & architectural mismatch with GQA Chat inference**
    - **Location:** [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L527-L586), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L2100-L2106), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L2179-L2185), [ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L1311-L1381)
    - **Cause:** `normalize_tokens_out` (`forward_pass.cu:527-586`) has no learnable `gamma` scale parameters and training uses 1:1 MHA without QKV biases or final RMSNorm `gamma`, whereas GQA inference (`ai.cpp:1311, 1363, 1381`) requires learnable `d_input_layernorm`, `d_post_attn_layernorm`, `d_final_norm_weight_`, QKV biases, and 4:1 GQA — forcing trained checkpoints onto a slow non-KV-cached legacy generation path.
    - **Solution:** Add learnable FP32 `gamma` vectors (initialized to `1.0f`, updated with zero weight decay) to training RMSNorm forward/backward and checkpoint serialization, and unify training/inference architecture so trained checkpoints execute via KV-cached `forward_transformer_step`.

11. **[MEDIUM] BF16 quantization of logits, in-place logit gradients, and all backward upstream GEMM gradients**
    - **Location:** [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L380-L409), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L1220-L1255), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2606-L2714)
    - **Cause:** `d_seq_logits` (`[S × V]`) is stored in BF16 (only 7 mantissa bits) before softmax and overwritten in-place with `dz = (p - y)/S` in BF16 (`~1e-6` values suffer ~0.8% rounding noise per element), and every backward sub-block downcasts FP32 upstream gradients to BF16 before GEMMs.
    - **Solution:** Compute/store `d_seq_logits` in FP32 (or chunked tiled FP32 cross-entropy over `S` to keep VRAM bounded) and retain FP32 for small-magnitude gradient reductions where precision matters.

12. **[HIGH] Oversized `151,936`-row embedding allocation wastes 4.35 GB VRAM / 1.24 GB disk + empty-hole explosion on media**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L48), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L62)
    - **Location:** [shared_params.h](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/shared_params.h#L25), [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L187-L218), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L82-L111), [training.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/training.cpp#L271-L282)
    - **Cause:** Always allocates and serializes all `151,936 × 2048 = 311,164,928` embedding params (`~4.35 GB` VRAM across BF16+FP32+`m`+`v`, `1.24 GB` on disk) even when only 54,209 tokens exist. Worse, `compute_active_vocabulary()` (`parser.hpp:93-104`) jumps `active_vocab_size` from `54,216` to `151,040` the instant any single image/video/audio file is present, forcing dense GEMMs/AdamW across ~96,000 unmapped empty text rows.
    - **Solution:** Size embedding allocations dynamically to the actual model vocabulary (e.g., `16k–32k` for small corpora) and pack media byte IDs immediately above special tokens (e.g., IDs `4..515`) rather than at `150,528+`.

13. **[MEDIUM] Missing `recency_weight` in legacy backward scatter + unbounded divergence loop & partial checkpoint reset**
    - **Location:** [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L318-L320), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L784-L808), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1258-L1268), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1682-L1696)
    - **Cause:** (a) `gather_embeddings_kernel` scales forward embeddings by `lag^(-3/4)`, but `backward_scatter_embeddings_kernel` omits that chain-rule factor (`181×` gradient mismatch at `lag=1024`). (b) `main.cpp:1258-1268` resets `step = 0` on persistent divergence with no retry cap (potential infinite loop). (c) `main.cpp:1694-1695` calls `ai.reset_weights()` when a loaded checkpoint has `val_loss > 16.0`, which does not reinitialize `layer_weights`.
    - **Solution:** Multiply `backward_scatter_embeddings_kernel` gradients by `recency_weight`, cap divergence resets (e.g., max 3 with LR halving before aborting), and rebuild/re-seed `layer_weights` + embeddings on diverged-checkpoint reset.

---

#### 3. CUDA Memory, Concurrency & Kernel Defects

14. **[CRITICAL] BFC `CachingAllocator::deallocate()` ignores `cudaStream_t` -> Use-After-Free in `fused_causal_backward`**
    - **Location:** [caching_allocator.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/caching_allocator.cu#L133-L152), [caching_allocator.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/caching_allocator.cu#L158-L215), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2343), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2388-L2423)
    - **Cause:** `CachingAllocator::deallocate(ptr, stream)` immediately marks arena blocks `is_free = true` and coalesces them on the host without recording/waiting on a `cudaEvent_t` for `stream`. `fused_causal_backward` allocates `d_stats` (`d_lse`/`d_delta`), launches asynchronous kernels using it, and immediately calls `free_vram(d_stats, s)` before the GPU finishes — allowing the next `allocate_vram()` to overwrite live kernel scratchpad memory. Additionally, fallback allocations (`cudaMallocAsync`/`cudaMalloc` at `lines 134-152`) are excluded from `allocated_bytes` and `is_allocated()`.
    - **Solution:** Record a stream event on `deallocate(ptr, stream)` and defer returning blocks to the free list until `cudaEventQuery` completes (or wait on the event before reuse), or use persistent pre-allocated `d_stats` in `GpuTransformerActivations`. Track fallback allocations in a map so `get_allocated_vram()` / `is_vram_allocated()` stay accurate.

15. **[MEDIUM] `cudaHostAllocWriteCombined` used for D2H telemetry readbacks (CPU stall penalty)**
    - **Location:** [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L405-L414), [download.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/gpu/download.cu#L67), [download.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/gpu/download.cu#L91-L99), [download.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/gpu/download.cu#L131-L151)
    - **Cause:** `pinned_alloc()` always passes `cudaHostAllocWriteCombined`, which disables CPU caching. `download_telemetry()` and `poll_loss_telemetry()` use it for `h_pinned_loss` (D2H) and then read it on the CPU, incurring heavy uncached PCIe/memory read stalls.
    - **Solution:** Add a separate `pinned_alloc_readback()` (using `cudaHostAllocDefault` / `cudaHostAllocPortable`) for all D2H buffers, keeping write-combined strictly for H2D-only streaming buffers.

16. **[HIGH] Async H2D DMA from stack-local variables in `AI::forward_transformer_step`**
    - **Location:** [ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L1294-L1297), [ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L1452-L1457), [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L484-L490)
    - **Cause:** `u_token_id` and `s_token_pos` are stack locals passed to `upload_device_buffer_async(..., compute_stream_)` during the unsynchronized prefill loop (`ai.cpp:1452-1457`), risking stack-lifetime UB (or forcing implicit CUDA driver synchronization on pageable memory).
    - **Solution:** Pass `token_id` and `token_pos` directly as scalar kernel parameters (eliminating the H2D DMA completely) or stage them in persistent pinned host memory.

17. **[HIGH] Broken MoE kernel & integration (48 KiB smem wall, OOB on resize, non-reset histogram, in-place mutation, no backward pass)**
    - **Location:** [moe_router.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/moe_router.cu#L223-L245), [moe_router.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/moe_router.cu#L288-L289), [moe_router.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/moe_router.cu#L305-L318), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L2188-L2199), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2500-L2750)
    - **Cause:** (a) Dynamic shared memory is `2 * FFN * 4` bytes = `49,152 B` (48 KiB exact default cap at `FFN=6144`; any larger FFN fails launch without `cudaFuncSetAttribute`). (b) Scratch buffers (`d_top_experts`, `d_top_weights`, `d_expert_histogram`) are allocated once and never reallocated if `sequence_length` or `num_experts` increases -> GPU OOB writes; `d_expert_histogram` is never zeroed on subsequent calls. (c) `forward_pass.cu:2189` passes `d_normalized_feedforward` into `forward_mixture_experts`, which adds it in-place as a residual (`moe_router.cu:307-317`), and `transformer_backward_block` has zero MoE backward implementation.
    - **Solution:** Track allocated MoE scratch capacities and reallocate on growth, `cudaMemsetAsync` the histogram each call, tile FFN shared memory (or opt into extended smem via `cudaFuncSetAttribute`), separate residual input/output buffers, and implement MoE router + expert backward kernels before enabling `use_moe`.

18. **[HIGH] CUDA Graph capture covers only legacy flat linear layer and freezes AdamW `step_count` & `learning_rate`**
    - **Location:** [cuda_graph_capture.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/cuda_graph_capture.cu#L46-L77), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L889-L901), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L1146), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L1381), [cuda_graph.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/cuda_graph.cpp#L20-L48)
    - **Cause:** Never captures the Transformer stack, and bakes CPU-computed AdamW bias-correction scalars (`inverse_bias_one`/`inverse_bias_two` at capture step 2) and scalar `learning_rate` directly into the static graph kernel arguments — freezing step count and LR schedule across every replay.
    - **Solution:** Move `step_count` and `learning_rate` into device-side scalar pointers read by kernels inside the graph, and capture the actual Transformer forward/backward DAG.

19. **[HIGH] PagedAttention bugs: broken causal bound, VRAM leaks on OOM, unvalidated buffer reuse & sequence ID collision**
    - **Location:** [paged_gqa.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/paged_gqa.cu#L177-L188), [paged_gqa.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/paged_gqa.cu#L294-L303), [paged_gqa.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/paged_gqa.cu#L397-L398), [paged_cache.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/paged_cache.cpp#L46), [paged_cache.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/paged_cache.cpp#L82-L90), [paged_cache.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/paged_cache.cpp#L122-L125)
    - **Cause:** (a) `paged_gqa.cu:177` computes `max_attend_j = (query_length == 1) ? (context_length - 1) : q_idx`, which is wrong for chunked prefill (`1 < query_length < context_length`, should be `(context_length - query_length) + q_idx`) and OOB when `query_length > context_length`. (b) `allocate_paged_cache:294-303` leaks earlier buffers if a subsequent `cudaMalloc` fails. (c) `paged_cache.cpp:122-125` reuses `gpu_activations.d_query`/`d_attention_output` without validating allocated byte capacity. (d) `paged_cache.cpp:46` assigns `child.sequence_id = parent.sequence_id + 1` (collides on multiple forks). (e) `paged_cache.cpp:82,90` ignore copy return values and pass pageable `std::vector` pointers to async upload.
    - **Solution:** Fix causal index formula with bounds guard, add rollback cleanup on OOM, allocate/verify dedicated paged attention buffers, use a monotonic atomic sequence ID generator, and check all CUDA transfer errors.

20. **[MEDIUM] Partial VRAM leaks on OOM, non-atomic `load_weights` mutation & 32-bit kernel index overflow**
    - **Location:** [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L28), [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L259-L278), [memory_allocation.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/util/memory_allocation.cu#L580-L594), [ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L652-L751), [upload.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/gpu/upload.cu#L172), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L310), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L650), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L1221), [swiglu.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/swiglu.cu#L25)
    - **Cause:** `allocate_transformer_weights:580-594` returns `false` without freeing already-allocated matrices if a later allocation fails; `free_gpu_embeddings:259-278` leaves stale `vocab_size`/`embedding_dim`; `ai.cpp:652-751` mutates live host weights/embeddings before later fallible transformer allocations/uploads; 5 kernels compute `blockIdx.x * blockDim.x + threadIdx.x` in 32-bit `unsigned int` before widening to `size_t` (overflows above `2^32` elements).
    - **Solution:** Call `free_transformer_weights()` on failure, zero metadata in `free_gpu_embeddings()`, stage all GPU allocations before committing host state in `load_weights()`, and cast `static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x`.

21. **[MEDIUM] Silent no-op `#if __CUDA_ARCH__ >= 800` in WMMA attention kernels**
    - **Location:** [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L1797), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L1975), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L1878), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2125), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L2358)
    - **Cause:** If compiled for `< sm_80`, WMMA attention forward/backward kernels compile to empty bodies while host wrappers launch them and return `true`.
    - **Solution:** Add `#else` static_assert / `#error` (or runtime compute-capability check returning `false`) when `__CUDA_ARCH__ < 800`.

22. **[CRITICAL] `Tensor` / Autograd (`tensor.hpp`): dangling-pointer UAF in views/transposes, host deref of CUDA pointers, stride-blind ops & double-free copyability**
    - **Location:** [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L67-L149), [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L191-L231), [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L329-L346), [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L377-L386), [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L468-L471), [tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L514-L516)
    - **Cause:** (a) `create_view()` and `transpose_matrix()` store raw `data_pointer` with `owns_memory = false` **without retaining a `std::shared_ptr<TensorImplementation>` to the storage owner** -> instant Use-After-Free if the parent tensor dies first. (b) `tensor_matmul`, `tensor_add`, `tensor_scale`, `accumulate_gradient`, and `backward()` directly dereference `data_ptr()` in CPU loops even when `device == DeviceType::CUDA` -> immediate segfault. (c) `tensor_add`, `tensor_scale`, and `accumulate_gradient` ignore `strides` (corrupting transposed views). (d) `TensorImplementation` has defaulted copy ctor/assignment (double-free risk), `data_as_float()` ignores `DataType::BFloat16`, and `AutogradTape` is an unsynchronized global singleton that leaks closures if `backward()` is skipped.
    - **Solution:** Retain `std::shared_ptr<TensorImplementation> storage_owner` in views, delete copy operations on `TensorImplementation`, guard `device == DeviceType::CPU` (or dispatch CUDA kernels), honor strides in all elementwise ops, and validate `data_type`.

---

#### 4. Inference, Tokenizer, Modality & Decompressor Bugs

23. **[CRITICAL] `AI::generate()` (trained path) samples unmapped vocab holes (50/50 garbage), has broken Top-P, replaces early `<EOS>` with `<UNK>` & runs `O(S^2)` without KV cache**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L794)
    - **Location:** [interface.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/interface.cpp#L214-L365) (specifically `L244-L277`, `L299-L320`, `L348-L354`, `L362-L363`), [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L220-L244)
    - **Cause:** (a) Adding 1 image/video/voice entry sets `active_vocab_size = 151,040`; `interface.cpp:248,269` iterates `id = 1..151,039` without checking whether `id` exists in the vocabulary, so all 50 generated tokens in `output.md:794` are unmapped garbage IDs (`[Token #145110]`, etc.). (b) Top-P (`lines 299-309`) accumulates unnormalized probabilities _after_ Top-K truncation and repetition penalty (if Top-K sums < 0.9, Top-P never truncates). (c) Recreates `std::random_device` + `std::mt19937_64` on every token (`lines 318-320`). (d) Converts `<EOS>` at `step < 4` into `<UNK>` (`lines 348-350`) instead of masking `<EOS>` before sampling. (e) Recomputes the full `1024`-token window from scratch on every generated token (`lines 227, 362-363`).
    - **Solution:** Filter candidate logits/probabilities to mapped vocabulary IDs (and mask `<PAD>`/`<UNK>` and `<EOS>` when `step < min_tokens`), re-normalize Top-K probabilities _before_ applying Top-P nucleus cutoff, hoist RNG outside the loop, and route trained Transformer generation through a KV-cached decode path.

24. **[HIGH] Image and Video vocabularies share identical token IDs `[150528..150783]`**
    - **Location:** [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L76-L77), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L195-L202), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L459-L468)
    - **Cause:** Both `image_dictionary` and `video_dictionary` map byte `b` to `VISUAL_START_ID + b` (`150528..150783`). `token_to_string()` checks `video_dictionary` before `image_dictionary`, so once any video is ingested, every image token decodes as `[Video byte: ...]`.
    - **Solution:** Assign disjoint ID partitions (or modality-prefix delimiters `<IMG>` / `<VID>` around shared visual codebook tokens) and keep `token_to_string` unambiguous.

25. **[HIGH] Raw byte-level media tokenization (`1 byte = 1 token`) cannot scale & causes ~69.5 GB SSD test burn**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L199-L256)
    - **Location:** [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L946-L1003), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L262-L322), [test_embeddings.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_embeddings.cpp#L80), [test_tokenization.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_tokenization.cpp#L36)
    - **Cause:** `Video.mp4` (7.7 MB) expands into `8,096,817` byte-tokens (larger than the entire 25-file text corpus), while a 1024-token window sees only 1 KB of compressed container bytes. Both `test_embeddings` and `test_tokenization` materialize `8,289,605 × 2048 × 2 B = 31.62 GB` to `embedded_data.bin` (`63.24 GB` + `~6.26 GB` checkpoints = `~69.5 GB` per test run).
    - **Solution:** Replace `test_sandbox_assets/Video.mp4` with a tiny synthetic ~10–20 KB MP4 fixture (and delete/skip legacy FP16-expanded `embedded_data.bin` streaming tests once token-ID oceans are standard). Architecturally, move media ingestion to patch/frame/audio-codec tokenizers rather than raw compressed bytes.

26. **[HIGH] Media "decompressors" do NOT decode JPEG/PNG/WEBP/OGG/MP3/MP4/MKV + unaligned UB + PDF/DOCX extraction gaps**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L898-L917)
    - **Location:** [decompress_image.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_image.cpp#L35-L47), [decompress_image.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_image.cpp#L192-L271), [decompress_audio.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_audio.cpp#L144-L210), [decompress_video.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_video.cpp#L108-L159), [decompress_document.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_document.cpp#L65), [decompress_document.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_document.cpp#L289-L325), [decompress_document.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_document.cpp#L465-L504), [decompress_document.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/decompressor/decompress_document.cpp#L538-L604), [axiom_c_api.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/axiom_c_api.cpp#L46-L58)
    - **Cause:** (a) `decompress_jpeg/png/webp` copy raw compressed file bytes into `img.pixels` (`decompress_webp` leaves `width=height=0`); `decompress_ogg/mp3` copy compressed Vorbis/Opus/MP3 bitstreams (plus headers) into `audio.pcm_bytes` (breaking `axiom_c_api.cpp:50` duration calculation by ~10× and falsifying `output.md:911`); `decompress_mp4/mkv` copy raw compressed `mdat`/file bytes into `raw_frames` and compute `frame_count` as if uncompressed RGB24. (b) Unaligned `reinterpret_cast<uint32_t*>` at `decompress_image.cpp:35` (offset 10) and `decompress_audio.cpp:144` is C++ UB. (c) `decode_image/audio/video` `default:` branches fall through to JPEG/OGG/MP4 instead of failing cleanly. (d) `decompress_pdf` ignores `/Length` (scanning for literal `"endstream"`), drops PDF hex strings `<...> Tj` and `/ToUnicode` CMaps; `decompress_docx` stops ZIP scan at any `"PK"` inside compressed data, skips XML entity decoding (`&amp;`, etc.), and splits mid-word styled `<w:t>` runs with extra spaces.
    - **Solution:** Either integrate lightweight decoders (`stb_image`, `stb_vorbis`/`dr_mp3`, `ffmpeg`/libav, `pdfium`/MuPDF) or explicitly rename/flag raw-bitstream containers so callers never treat compressed bytes as RGB/PCM. Replace unaligned casts with `std::memcpy`, return invalid structs in `default:`, and parse PDF `/Length` + ZIP central directory + XML entities.

27. **[MEDIUM] Global `std::cout` `setprecision(1)` leak + leftover debug print**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L194-L248), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L456-L683)
    - **Location:** [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L611-L613), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L833), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L256)
    - **Cause:** `print_ingestion_progress()` (`parser.cpp:611-613`) sets `std::fixed << std::setprecision(1)` directly on `std::cout` without saving/restoring stream flags, corrupting every subsequent floating-point printout across the process (`0.8414` -> `0.8`, `4.0 us (0.0 ms)`, `Max diffs: 0.0`). `main.cpp:833` similarly leaks `setprecision(4)`. `parser.hpp:256` unconditionally prints `Found in\n<path>`.
    - **Solution:** Wrap `parser.cpp:611` and `main.cpp:833` in a scoped RAII `FormatGuard` (like `main.cpp` already uses elsewhere) and remove the debug print at `parser.hpp:256`.

28. **[MEDIUM] Parser & Ocean pipeline defects (dict growth, double decompression, shuffling, reload state, chat token ID conflict)**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L326)
    - **Location:** [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L187-L191), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L276), [parser.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/parser.hpp#L313), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L747-L772), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L1242-L1289), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L1502-L1539), [config.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/config.hpp#L251-L253)
    - **Cause:** (a) `parser.hpp:187-191` inserts every overflow word into `main_dictionary` mapped to `vocab::UNK` -> unbounded RAM growth. (b) `parser.hpp:276,313` reads `input.tokenized_data.size()` instead of `active_token_count(input)`. (c) `parser.cpp:747-772` clears dictionaries without clearing `embedding_table`/`decode_*` and decompresses every PDF/DOCX twice (pass 1 frequency count + pass 2 tokenization). (d) `prepare_training_ocean` (`parser.cpp:1242-1289`) does zero shuffling when `train_count < 2 * 65536` (`output.md:326`), leaves the trailing remainder unshuffled, and inserts no `<EOS>` across spliced block boundaries. (e) `load_vocabulary` (`parser.cpp:1502-1508`) fails to reset `next_text_id` or clear `embedding_table`/`decode_*`. (f) `init_reserved_vocabulary` (`parser.cpp:1515-1539`) assigns `<|im_start|>`, `<|im_end|>`, `<|endoftext|>` to IDs `70–72`, conflicting with `config.hpp:251-253` (`151643–151645`).
    - **Solution:** Return `vocab::UNK` without inserting overflow words; reset `next_text_id`/`embedding_table`/`decode_*` on clear/load; cache extracted text or stream via temp file; scale shuffle block size dynamically (`min(chunk_tokens, train_count / 8)`) with `<EOS>` block separators; unify reserved chat token IDs in one header.

---

#### 5. Telemetry, Benchmarks & UI Banners

29. **[MEDIUM] Isolation test (`test_forward_backward.cu`): dead `pred_id=0` telemetry, misleading `dead_out` metric & 1-layer scope**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L975-L1017)
    - **Location:** [test_forward_backward.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/isolation/test_forward_backward.cu#L698-L699), [test_forward_backward.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/isolation/test_forward_backward.cu#L949), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L445-L498), [backward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/backward_pass.cu#L1204-L1206)
    - **Cause:** `compute_output_probs = !call_transformer_forward_block` (`false`), so `d_pred_id` is never written (`pred_id=0` forever). `dead_out` is the raw unnormalized 100-step sum of scalars with `|y| < 1e-6` in the final token vector only (`2,048` elems/step -> `47 / 204,800 = 0.023%`), printed as `47.000000`. Test also exercises only 1 layer on a single fixed batch.
    - **Solution:** Compute argmax on final-token logits when logging, normalize `dead_out` by `(log_interval * D)` as a percentage, and add a multi-layer (4-layer) + finite-difference gradient-check profile.

30. **[MEDIUM] Hardware Benchmark misrepresentations & hardcoded RTX 4080 constants**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L113-L148)
    - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L906-L996), [forward_pass.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/CUDA/kernel/forward_pass.cu#L1244-L1291), [telemetry.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/telemetry.hpp#L350)
    - **Cause:** (a) Stage 1 times a **1-layer** `S=1` block with no embedding lookup, no KV-cache growth, and no LM head (`2215 tok/s`), and syncs on `i == 0` only (inflating `TTFT = 8.1 ms` with WDDM flush while `i=1..99` pipeline asynchronously). (b) Stage 2 caps at `MAX_BUF_PER_SIDE = 3 GB` (`6.00 GB` total) yet logs `(leaving 2.00 GB OS safety headroom)` even with `10.80 GB` free, hardcodes `58 * 8` grid blocks (`forward_pass.cu:1266`, `main.cpp:996`), and prints `100% memory integrity verified` (`main.cpp:986`) **without reading back or comparing a single byte**. (c) Stage 3 HUD hardcodes `100.0% Pass (Locked Boost Frequency)` (`telemetry.hpp:350`) without measuring SM clock variance.
    - **Solution:** Benchmark full `N`-layer + LM-head decode, print actual remaining free VRAM (not hardcoded `2.00 GB`), run a real GPU/host checksum verify before claiming integrity, query `cudaDeviceProp::multiProcessorCount`, and compute actual per-iteration latency variance/CV for stability.

31. **[LOW] Misleading runtime banners & premature Bulk Training VRAM telemetry**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L48), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L599)
    - **Location:** [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L445), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L510-L515), [main.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/main.cpp#L1711), [ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L451)
    - **Cause:** GQA Chat banner (`main.cpp:445`) claims `(Paged Dynamic KV-Cache)` though it uses flat contiguous KV buffers; trained Chat banner (`main.cpp:510-511`) displays `(0 weights | 0 biases)` instead of transformer + embedding parameter counts; `print_hardware_telemetry` (`main.cpp:1711`) runs _before_ `run_training_loop` allocates the 4-layer Transformer (~3+ GB VRAM); `ai.cpp:451` only prints `expected 'AXIOM_V1'`.
    - **Solution:** Report actual parameter counts and flat vs. paged cache accurately, log VRAM telemetry _after_ transformer allocation (or both before/after), and keep magic/version messages current.

---

#### 6. Test Suite Weaknesses & False-Green Assertions

32. **[HIGH] `test_inference` VRAM leak test always passes & Gate 1 does not test the Transformer**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L763-L764), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L791-L797)
    - **Location:** [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L50-L58), [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L363-L365), [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L524-L566)
    - **Cause:** Line 363–365 checks `vram_free_end >= vram_free_start || diff < 1MB || get_allocated_vram() < 1MB` — because the BFC allocator only holds `755 KB` (`< 1 MB`), the 3rd disjunct makes the assertion pass even if `cudaMalloc` leaks gigabytes! Gate 1 (`lines 524-566`) runs a 16-token legacy flat linear layer (`in_dim = 32768`, 0 transformer layers) and passes `unique_tokens > 1` on 50 unmapped `[Token #...]` IDs.
    - **Solution:** Replace `|| get_allocated_vram() < 1MB` with `&& (alloc_end <= alloc_start)`, assert all generated tokens resolve to mapped vocabulary strings (no `[Token #...]`), and add a Gate 1 benchmark covering the actual 4-layer Transformer.

33. **[HIGH] `test_loss.cu` does not test production loss kernels & mixes raw `cudaMalloc` with BFC `free_vram`**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L1028-L1043)
    - **Location:** [test_loss.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/test_loss.cu#L83-L97), [test_loss.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/test_loss.cu#L173-L188), [test_loss.cu](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/CUDA/test_loss.cu#L233-L299)
    - **Cause:** Tests 1 & 3 only launch a dummy `atomicAdd` simulator (never calling `compute_cross_entropy_and_dz_kernel`), allocate `activations.d_loss` via raw `cudaMalloc` then free it through `free_gpu_activations` -> BFC `free_vram` (`cudaFreeAsync` error fallback), and Test 2 feeds constant inputs while checking only `[-10, 10]` instead of the analytical SwiGLU Jacobian.
    - **Solution:** Invoke the real cross-entropy forward/backward kernels against a CPU FP64 reference, allocate `d_loss` via `allocate_vram()`, and verify SwiGLU gradients element-by-element on varied positive/negative inputs against exact analytical derivatives.

34. **[MEDIUM] Superficial assertions & hidden cross-test dependencies across `test_optimizer`, `test_ai`, and `test_cuda_transfer`**
    - **Location:** [test_optimizer.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_optimizer.cpp#L79-L89), [test_optimizer.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_optimizer.cpp#L121-L128), [test_ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_ai.cpp#L587-L660), [test_ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_ai.cpp#L964), [test_cuda_transfer.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_cuda_transfer.cpp#L354-L450)
    - **Cause:** `test_optimizer` silently relies on `database/embedded_data.bin` left behind by prior suites, claims `"slide 1024 windows"` while calling `load_context_window` once, and only checks carry-forward is non-zero; `test_ai` checks only finiteness on SwiGLU backward, only index `[0]` on batched GEMM/transformer outputs, `FFN=16` on an 8-token cycle for Gate 3, and `D=32, FFN=64` for MoE (never hitting the 48 KiB smem boundary); `test_cuda_transfer` checks only 1,000 of 262,144 embeddings and only `std::isfinite` after scatter (never verifying value update or gradient sign).
    - **Solution:** Make every suite self-contained with its own fixture file, assert full-tensor numerical parity against CPU references, and test realistic `D=2048, FFN=6144` dimensions on MoE/attention kernels.

35. **[LOW] Stale hardcoded vocabulary partition & init-range labels across tests and codecs**
    - **Evidence:** [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L222), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L306-L307), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L733), [output.md](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/output.md#L921-L929)
    - **Location:** [test_embeddings.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_embeddings.cpp#L142-L162), [test_tokenization.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_tokenization.cpp#L179-L180), [test_inference.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_inference.cpp#L104), [test_decompressor.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_decompressor.cpp#L264), [test_decompressor.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/test/test_decompressor.cpp#L303), [compress_image.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/compressor/compress_image.hpp#L29-L38), [compress_audio.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/compressor/compress_audio.hpp#L30-L40), [parser.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/util/parser.cpp#L445-L476)
    - **Cause:** Test assertions and comments still reference legacy 64K ranges (`[4, 64511]`, `[64512..64767]`, `[64768..65023]`) and old `[-1.5, 1.5] (sin-based init)` instead of `vocab::VISUAL_START_ID` (`150528`), `vocab::ACOUSTIC_START_ID` (`150784`), and `[-1/sqrt(D), +1/sqrt(D)]`.
    - **Solution:** Format labels dynamically from `vocab::*` constants and tighten `test_embeddings.cpp` bounds to `[-1/sqrt(D), +1/sqrt(D)]`.

---

#### 7. Build System & C API Integration

36. **[HIGH] `core/Makefile` silently ignores `cuda_transfer.dll` link errors, lacks header deps, hardcodes local toolchains & duplicates binaries**
    - **Location:** [Makefile](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/Makefile#L16-L24), [Makefile](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/Makefile#L40-L42), [Makefile](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/Makefile#L58-L76), [Makefile](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/Makefile#L106)
    - **Cause:** (a) Line 73 prefixes the NVCC DLL link with `-` (`-$(NVCC) ... -shared`), telling `make` to ignore link failures and silently link stale/missing `cuda_transfer.dll`. (b) Compile rules (`lines 63-67`) lack `-MMD -MP` dependency files, so editing `.hpp`/`.cuh` headers does not rebuild `.o`/`.cu.obj` -> silent struct-layout/ABI mismatch risk. (c) Hardcodes exact Windows paths (`CUDA/v13.3`, `MSVC/14.44.35207`) and `-arch=sm_89` without PTX fallback (`-gencode arch=compute_89,code=[sm_89,compute_89]`). (d) `APP_OBJS` and `TEST_OBJS` are identical (`ALL_OBJS`), shipping test code inside `app.exe`. (e) `all` omits `test_forward_backward`, and `clean` misses `training/*.axiom`.
    - **Solution:** Remove `-` from line 73, add `-MMD -MP` + `-include $(DEPS)`, allow overriding `CUDA_DIR`/`MSVC_BIN`/`CUDA_ARCH` via `?=` env vars, split test objects out of `APP_OBJS`, add `test_forward_backward` to test targets, and update `clean` paths.

37. **[MEDIUM] `axiom_c_api.cpp` cannot load Bulk-Trained checkpoints, uses unsynchronized global state & truncates UTF-8 mid-character**
    - **Location:** [axiom_c_api.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/axiom_c_api.cpp#L23), [axiom_c_api.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/axiom_c_api.cpp#L65-L71), [axiom_c_api.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/axiom_c_api.cpp#L74-L104)
    - **Cause:** `axiom_load_model` only invokes `load_axiom_model_mmap()` (incompatible with Bulk-Trained `AXIOM_V1` checkpoints); `static AI* g_engine` has no mutex or opaque handle lifecycle; `axiom_extract_document` silently truncates at `out_buffer_capacity - 1` (potentially slicing a multi-byte UTF-8 codepoint).
    - **Solution:** Dispatch by file magic (`AXM2` mmap vs. `AXIOM_V1` `load_weights`), return an opaque `AxiomHandle*` (or guard with `std::mutex`), and step `copy_len` back to a valid UTF-8 boundary while signaling required buffer size on truncation.

---

## 3. Changes Made

- **None** — read-only analysis and audit performed strictly per your instructions.

---

## 6. Risks & Deferred

- **Unwired showcase subsystems:** MoE ([ai.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/ai.cpp#L901)), CUDA Graphs ([cuda_graph.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/cuda_graph.cpp#L20)), PagedAttention ([paged_cache.cpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/src/paged_cache.cpp#L22)), and ATen `Tensor`/Autograd ([tensor.hpp](file:///c:/Users/Omid/My%20Work%20Place/Programming/PROJECT-AXIOM/core/include/tensor.hpp#L234)) are currently isolated to unit tests; wiring any of them into production before resolving items **#14, #17, #18, #19, and #22** will cause immediate memory corruption or training divergence.
- **Model-to-data ratio:** Training 529M parameters on 5.51M tokens (~0.017 tok/param) is ~1,000× under Chinchilla optimal scaling and will heavily overfit without smaller model configs (`D=512–768, V=16k–32k`) or a 100M+ token corpus.

---

## 7. Next Safe Improvements (Recommended Execution Order)

1. **P0 Correctness & Safety Fixes (low risk, immediate impact):** Fix BFC stream UAF (#14), `AI::generate()` unmapped-ID filter & Top-P (#23), continual-training vocab/weight sync (#5), `Makefile` `-` link suppression & `-MMD` deps (#36), `std::cout` `FormatGuard` (#27), and the 2 failing tests + 69.5 GB test fixture burn (#1, #2, #25, #32).
2. **P1 ML Training Quality & Architecture Unification:** Mask `<UNK>`/`<PAD>` in CE/softmax (#8), surface validation loss & metrics on `[OK] Done` (#7), add gradient accumulation + global L2 grad-norm clipping + learnable RMSNorm `gamma` (#9, #10), and migrate text tokenization to byte-level BPE (#8, #12).

Let me know which group or specific item numbers you want me to tackle next.
