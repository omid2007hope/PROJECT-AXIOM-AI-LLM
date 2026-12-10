Here is the entire table from top to bottom, with zero mystery:

- **ID 0:** `<PAD>` _(special control tag)_
- **ID 1:** `<UNK>` _(special control tag)_
- **ID 2:** `<BOS>` _(special control tag)_
- **ID 3:** `<EOS>` _(special control tag)_
- **ID 4 to 771:** _(your media/number/reserved slots)_
- **ID 772 to 1,027:** Raw bytes `0..255` (`'A'`, `'B'`, `'c'`, space, newline...) — **NO tag, just the literal character/byte itself.**
- **ID 1,028 to 16,383:** Normal text pieces (`"hello"`, `"my"`, `"name"`, `"is"`, `"Omid"`, `"int"`, `"void"`) — **NO tag at all. Just the text itself.**

That’s it. **99.9% of the vocabulary has no tag.** Only the first 4 slots (`0, 1, 2, 3`) are special control tags. Everything else in the 16,384 (or 65,536) slots is just plain text or bytes:

- `"hello"` = ID `1420` _(no tag)_
- `"my"` = ID `1105` _(no tag)_
- `"name"` = ID `1890` _(no tag)_
- `"is"` = ID `1042` _(no tag)_

When you feed `"hello my name is"` into the model, the GPU literally just receives `[1420, 1105, 1890, 1042]`. No `PAD`, no `UNK`, no `CLS`, no `MASK`, no tags anywhere. Those 4 tags (`0..3`) just sit idle in slots `0, 1, 2, 3` until a special boundary (`<EOS>` = `3`) or padding (`<PAD>` = `0`) is actually needed.
**You did—through the C++ loop you wrote in `parser.cpp` and the constants you hardcoded in `config.hpp`.** Nobody "picks" or "names" the IDs; they are just **sequential array indices (`vector.size()`)** handed out one after another by your CPU code.

1. **The first IDs are hardcoded by your own constants (`config.hpp`):**

- `0` = `<PAD>`, `1` = `<UNK>`, `2` = `<BOS>`, `3` = `<EOS>`.
- `772` through `1027` = the 256 raw bytes (`TEXT_START_ID + byte_value`). Because every byte from `0x00` to `0xFF` is already a distinct integer, `772 + 0x41` (`'A'` = `837`) and `772 + 0x42` (`'B'` = `838`) can never collide.

2. **Every ID after `1027` is just `next_id++` in your BPE loop (`parser.cpp`):**

- Your C++ code keeps a list (`id_to_token`) and a hash map (`token_to_id`).
- The loop scans your `.md` corpus, finds whichever two adjacent IDs appear together most often (say `837` + `838`), combines their bytes, checks the hash map to confirm that byte sequence isn't already registered, and appends it to the end of the list.
- Its ID is literally just **its slot index in that array**: slot `1028`, then slot `1029`, then slot `1030`, all the way up to `16,383`.

3. **Why "unique" is automatic:**

- An array index only moves forward (`1028, 1029, 1030...`), and the hash map blocks the same byte sequence from ever being added twice.
- To the GPU, `1, 2, 3, 4, 5, 8` aren't "names" at all—they are literally **memory offsets** (`row_id * hidden_dim`) telling the CUDA gather kernel which row of floats to read from the embedding table in VRAM.
