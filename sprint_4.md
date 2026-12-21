Sprint 4 — Clean Base Pretrain → Stage-2 SFT Instruction Tuning (SFT-02..04)

Stage 1 (Base): Pretrain the 12L × D=1024 GQA model on the clean 50M–150M+ token corpus (target Val Loss < 2.10).
Stage 2 (SFT): Add d_loss_mask (aligned to t + 1 targets) in backward_pass.cu + --sft <dataset.jsonl> so gradients train only on assistant replies + <|im_end|>. Fine-tune on 15K–50K curated C++/CUDA/CS/math Q&A pairs and verify with --eval (pointers, compilable Hello World, 2+2=4, clean <|im_end|> stops).
