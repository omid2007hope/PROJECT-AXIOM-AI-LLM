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
