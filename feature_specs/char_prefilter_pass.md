# Pre-Filter Ordered Character Pass

## 1. Hook Point

- Runs **before** the existing word-by-word golden standard filter.
- Executes immediately after parsing/normalization while the cleaned stream sits in a single `std::string` buffer—prior to word splitting, chunking, or tokenization.
- Leaves the existing word-by-word golden standard filter completely untouched.

## 2. Ordered Whole-Buffer Indexing

- Processes the entire normalized `std::string` buffer as a single unit (never word-by-word or chunk-by-chunk).
- Indexes every `char` sequentially (`0, 1, 2, ...`, e.g., `h → 0`, `e → 1`, `l → 2`, `l → 3`, ...).
- Preserves strict positional order so reassembly reproduces the exact original text layout.

## 3. Hardcoded Character Filter Pass

- Iterates over each `char` independently.
- Applies explicit hardcoded rules to strip or normalize:
  - Spaces (including explicit multi-space runs from 1 up to 4–10 spaces)
  - Unwanted symbols
  - Emojis
  - Any other explicitly targeted characters

## 4. Handoff & Dual-Map Dictionary

1. Reassemble the filtered character sequence into words.
2. Pass directly into the existing **word-by-word golden standard filter** (second independent check).
3. Commit final verified tokens into both lookup maps:
   - **Main dictionary:** `word → ID` (`std::unordered_map`)
   - **Reverse main dictionary:** `ID → word` (`std::unordered_map`)
