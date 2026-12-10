# How Project Axiom's Vocabulary Works (Zero-Mystery Guide)

> **The 10-second mental model:**
> A vocabulary is NOT magic AI math. It is literally a **numbered list of lockers** (`0, 1, 2, 3, ...`) stored in RAM. Each locker holds a tiny piece of data (a byte, a word piece, or a control tag). When you feed text to the GPU, your CPU just swaps each piece of text for its **locker number**.

---

## 1. The Entire Locker Room (`core/include/config.hpp`)

Here is the whole ID table from top to bottom, matching the real constants in `core/include/config.hpp`:

| Locker IDs | Count | Constant in `config.hpp` | What lives inside? | Has a `<TAG>`? |
| :--- | :---: | :--- | :--- | :---: |
| **`0`** | 1 | `vocab::PAD` | `<PAD>` — blank filler to make sequences equal length | Yes |
| **`1`** | 1 | `vocab::UNK` | `<UNK>` — emergency fallback slot (unused by BPE!) | Yes |
| **`2`** | 1 | `vocab::BOS` | `<BOS>` — "Beginning Of Sequence" marker | Yes |
| **`3`** | 1 | `vocab::EOS` | `<EOS>` — "End Of Sequence" marker | Yes |
| **`4 .. 259`** | 256 | `VISUAL_START_ID..END_ID` | Raw image bytes (`0x00..0xFF`) | No |
| **`260 .. 515`** | 256 | `VIDEO_START_ID..END_ID` | Raw video bytes (`0x00..0xFF`) | No |
| **`516 .. 771`** | 256 | `ACOUSTIC_START_ID..END_ID` | Raw audio bytes (`0x00..0xFF`) | No |
| **`772 .. 1,027`** | 256 | `TEXT_START_ID` + `0..255` | Every single raw text byte (`'A'`, `'b'`, `' '`, `'\n'`, UTF-8 bytes) | No |
| **`1,028 .. 16,383`** *(up to `151,039`)* | learned | `TEXT_START_ID..TEXT_MAX_ID` | Common text chunks learned by BPE (`"hello"`, `"ing"`, `"int"`, `"void"`) | No |
| **`151,040 .. 151,551`** | 512 | `EXPANSION_START_ID..MAX_ID` | Empty reserved lockers for future modalities | No |
| **`151,643 .. 151,645`** | 3 | `ENDOFTEXT`, `IM_START`, `IM_END` | Chat turn boundary tokens (Qwen3-compatible) | Yes |

### The Biggest Misconception Cleared Up
**99.9% of the vocabulary has NO tag.**
Only a tiny handful of control lockers (`0..3`, plus chat turn markers at the very end) are special tags. Everything else is just plain bytes or plain text:

- `"hello"` $\rightarrow$ locker `1420` *(no tag)*
- `"my"` $\rightarrow$ locker `1105` *(no tag)*
- `"name"` $\rightarrow$ locker `1890` *(no tag)*
- `"is"` $\rightarrow$ locker `1042` *(no tag)*

When you feed `"hello my name is"` into the model, the GPU literally receives:

```text
[1420, 1105, 1890, 1042]
```

No `<PAD>`, no `<UNK>`, no `<CLS>`, no `<MASK>`. Those control tags just sit quietly in lockers `0..3` until a real boundary (`<EOS>` = `3`) or padding (`<PAD>` = `0`) is actually needed.

---

## 2. Who Picks the ID Numbers?

**You did** — through the constants in `core/include/config.hpp` and the C++ loop in `core/util/parser.cpp`. Nobody manually names or invents IDs.

### Step A: Fixed Lockers (Hardcoded in `config.hpp`)
- Lockers `0..3` are hardcoded (`PAD`, `UNK`, `BOS`, `EOS`).
- Lockers `772..1027` are hardcoded with simple addition:
  $$\text{byte\_id} = 772 + \text{byte\_value}$$
  - `'A'` is ASCII `65` (`0x41`) $\rightarrow$ `772 + 65 = 837`
  - `'B'` is ASCII `66` (`0x42`) $\rightarrow$ `772 + 66 = 838`
  - Because every byte `0..255` is a different integer, two bytes can **never** share a locker.

### Step B: Learned Lockers (`next_id++` in `parser.cpp`)
Everything from **`1028` onward** is created automatically by your **BPE (Byte-Pair Encoding)** training loop:

1. Start with your entire `.md` corpus converted into raw byte IDs (`772..1027`).
2. Count every adjacent pair of IDs across the whole corpus.
3. Pick the **single most frequent pair** (for example, `'t'` + `'h'` = `888` + `876`).
4. Glue their bytes together (`"th"`), verify it is not already in the hash map (`token_to_id`), and push it onto the end of the array (`id_to_token`).
5. Its new ID is simply **the next empty slot**: `1028`.
6. Replace every `888, 876` in the corpus with `1028`.
7. Repeat for `1029`, `1030`, `1031`, ... until you hit your budget (e.g., `16,384` tokens) or no pair appears at least `min_frequency` (`3`) times.

```text
Before merge:  [888, 876, 873]   ->  "t" + "h" + "e"   (3 tokens)
Merge #1:      "th"  gets ID 1028 -> [1028, 873]        (2 tokens)
Merge #2:      "the" gets ID 1029 -> [1029]             (1 token!)
```

Common words (`"the"`, `"return"`, `"vector"`) earn their own single locker early. Rare words stay split into smaller reusable pieces.

---

## 3. Why Collisions Are Impossible (And What the GPU Actually Sees)

Two tiny data structures guarantee every token is 100% unique:
1. **Array (`id_to_token`):** New IDs only move forward (`1028 -> 1029 -> 1030...`), so two tokens can never be handed the same number.
2. **Hash map (`token_to_id`):** Blocks the exact same byte sequence from ever being inserted twice.

### What Does the GPU Think ID `1420` Means?
The GPU **cannot read English** and does not know or care what `"hello"` looks like.
To your CUDA kernel, token ID `1420` is literally just a **row index (memory offset)** into a giant 2D table of floats sitting in VRAM called the **Embedding Matrix**:

$$\text{VRAM offset} = \text{token\_id} \times \text{hidden\_dim}$$

When ID `1420` arrives, the CUDA gather kernel simply jumps to row `1420` of that table and grabs its vector of floats. That is all an ID ever is: **a row pointer.**

---

## 4. The `<UNK>` Trap — Why Unique Names Do NOT Become `1, 1, 1, 1, 1`

### The Smart Question
> *"Wait... if ID `1` is `<UNK>`, and every rare/unique name gets turned into ID `1`, wouldn't `"Omid"`, `"London"`, and `"Vienna"` all become `[1]` — destroying all information?"*

### The Answer
**YES — that is exactly why old word-level tokenizers were terrible.**
And **your own Axiom Byte-Level BPE tokenizer NEVER emits ID `1` (`<UNK>`).**

Look at your real test log:
```text
[+] Byte-Level BPE (min merge count >= 3): 16384 active tokens (16128 merges, 0 <UNK>)
```

Notice **`0 <UNK>`** across 10.48 million tokens! Here is why:

When your tokenizer hits a brand-new word that does NOT have its own single locker — like `"Omid"`, `"London"`, `"Vienna"`, or `"X24"` — it **never** throws it away as `[1]`. Instead, it falls back to the **256 raw byte lockers (`772..1027`)** (or smaller learned subwords):

| Word | Byte breakdown (`772 + ASCII`) | Exact Token IDs sent to GPU | Info lost? |
| :--- | :--- | :--- | :---: |
| `"Omid"` | `772+'O'`, `772+'m'`, `772+'i'`, `772+'d'` | `[851, 881, 877, 872]` | **0%** |
| `"London"` | `772+'L'`, `772+'o'`, `772+'n'`, `772+'d'`, `772+'o'`, `772+'n'` | `[848, 883, 882, 872, 883, 882]` | **0%** |
| `"Vienna"` | `772+'V'`, `772+'i'`, `772+'e'`, `772+'n'`, `772+'n'`, `772+'a'` | `[858, 877, 873, 882, 882, 869]` | **0%** |

- Every single word, typo, emoji, C++ identifier, or foreign language name in human history is made of bytes `0x00..0xFF`.
- Because lockers `772..1027` cover **all 256 possible bytes**, encoding is **100% lossless and reversible**.
- Zero `1, 1, 1, 1, 1` duplication. Zero destroyed names.

### Then Why Does `vocab::UNK = 1` Even Exist in `config.hpp`?
Purely as a **defensive seatbelt**:
- If someone loads a legacy non-BPE word dictionary, or a corrupted file contains an out-of-range/invalid ID, the engine has a safe fallback constant (`1`) instead of crashing with an out-of-bounds VRAM read.
- During normal Byte-Level BPE training and inference, locker `1` sits completely empty and untouched.

---

## 5. Quick Cheat Sheet (Remember These 5 Rules)

1. **IDs are locker numbers, not magic labels.** `token_id * hidden_dim` just picks a row in VRAM.
2. **Only a tiny handful of slots are tags** (`0..3` and chat turn markers `151643..151645`). Normal words have **no tags**.
3. **Slots `772..1027` are all 256 raw bytes** — this is the safety net that makes Byte-Level BPE lossless.
4. **Slots `1028+` are frequent byte pairs merged by `parser.cpp`**, handed out sequentially (`next_id++`).
5. **`<UNK>` (ID `1`) is never emitted by BPE.** Unknown names simply spell themselves out using smaller subwords or raw byte IDs `772..1027`.

---

## 6. 30-Second Self-Check

Try answering these in your head, then open the answers to verify:

<details>
<summary><b>Q1: What ID does the raw byte <code>'A'</code> (ASCII 65) always get?</b></summary>

`772 + 65 = 837`. Because `vocab::TEXT_START_ID` is `772`, every raw byte `b` gets `772 + b`.
</details>

<details>
<summary><b>Q2: If you type a made-up word like <code>"Zorgblax99"</code>, will the tokenizer output <code>[1]</code> (<code>&lt;UNK&gt;</code>)?</b></summary>

**No!** It splits `"Zorgblax99"` into known subwords and/or raw byte IDs from `772..1027`, losing zero characters.
</details>

<details>
<summary><b>Q3: Why can't two different words accidentally get assigned the same BPE ID?</b></summary>

New IDs strictly increment (`next_id++`), and the hash map (`token_to_id`) rejects duplicates before allocating a new slot.
</details>

<details>
<summary><b>Q4: What does the CUDA kernel actually do with token ID <code>1420</code>?</b></summary>

It computes `1420 * hidden_dim` and reads row `1420` of float weights from the embedding table in VRAM.
</details>

<details>
<summary><b>Q5: Why is <code>vocab::UNK = 1</code> still kept in <code>config.hpp</code> if BPE never emits it?</b></summary>

As a defensive safety fallback for legacy word-level vocabularies or corrupted/out-of-range IDs.
</details>
