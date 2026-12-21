# Sprint 2 — Purify & Scale the Pretraining Corpus (`CORP-01..06`)

> **Goal:** Make the text extraction pipeline produce clean, code-accurate Markdown with zero textbook boilerplate pollution, fix memory-safety bugs in `gen_corpus.py` and the C++ codecs, and build a clean **`50M–150M+` token** pretraining corpus across all 66 unique PDFs + supplemental STEM/code text.
> **Exit Gate:** `0` `### #include`/`### int main()` misclassified headings | `0` `../images/` links | `0` `char∗p` Unicode asterisks in code | `0` ISBN/TOC/blank-page blocks | `>= 50M` clean tokens with `0 <UNK>` and proper `<EOS>` boundaries.

---

## 1. Audit & Finish `gen_corpus.py` Purification (`CORP-01`, `CORP-02`, `CORP-03`)

### Current State in `HEAD` (`3409bc11`)
- `gen_corpus.c` has already been **deleted** (only `gen_corpus.py` remains).
- `gen_corpus.py` already has `\u2217 -> *` (`L106`), `FRONTMATTER_SECTION_HEADING_PATTERN` / `FRONTMATTER_BOILERPLATE_PATTERN` (`L219, 236, 4124–4199`), `--no-images` orphan caption stripping (`L4199`), and `strip_references` (`L3987`).
- **Still needs verification & hardening** on live re-extracted `.md` output (since `core/asset_sample/text/` is currently empty on disk).

### Where
- `core/tools/scripts/gen_corpus.py` (heading classification, newline normalization, quote/`§`/kerning cleanup, `--no-images` handling)
- `core/util/parser.cpp` (text-only ingestion safeguard)

### What & How
1. **Kill Bold-Code-as-Heading (`CORP-01`):**
   - Locate the bold-heading classifier in `gen_corpus.py` (where bold short lines without trailing `.` are promoted to `###`).
   - Add a `looks_like_code(line: str) -> bool` guard **before** heading promotion: reject any line containing `#include`, `#define`, `{`, `}`, `;`, `//`, `/*`, `->`, `::`, `<<`, `>>`, `std::`, `template<`, `int `, `void `, `class `, `struct `, `return `, `def `, `fn `, or unbalanced parentheses.
   - Merge consecutive code lines into fenced ` ``` ` blocks and expand `MONOSPACE_HINTS` with textbook fonts (`lucida`, `dejavusansmono`, `nimbusmono`, `ocr`, `typewriter`, `tt`, `code`, `prestige`, `lettergothic`).
2. **Eliminate Markdown Image Links in Text Pretraining (`CORP-02`):**
   - Confirm `--no-images` in `gen_corpus.py` emits **zero** `![...](../images/...)` lines.
   - Add a defensive regex/span strip in `parser.cpp` (when ingesting text-only `.md` files) so even externally sourced Markdown never feeds raw `![...](...)` image paths into text tokenization.
3. **Finish Text Normalization (`CORP-03`):**
   - **CRLF doubling:** Verify `text = text.replace("\r\n", "\n").replace("\r", "\n")` runs *before* any `\r` → `\n` substitution so Windows line endings never double into blank lines.
   - **LaTeX quotes & Unicode math:** Normalize `''` and `` `` `` → `"`, `\u2212` (`−`) → `-`, `\u2032` (`′`) → `'`, `•` → `- ` (on top of the existing `\u2217` → `*` at `L106`).
   - **Section cross-reference spam:** Strip bare textbook cross-references like `(§5.2.5)` or `(§3.2.3, §6.3.4)` so the model doesn't hallucinate `§16.3.4` in chat answers.
   - **PDF kerning splits:** Check PyMuPDF span-joining gap threshold on Stroustrup C++ pages to stop intra-word splits (`Te xt`, `siz e()`, `gav e`).

### Mentoring Tips & Pitfalls
- **Test on the hardest PDF first:** Always test `gen_corpus.py` on *The C++ Programming Language (4th Ed.)* by Stroustrup first—it has bold Helvetica code listings, `char∗p` pointers, `§` cross-refs, and `''` quotes all in one book. If Stroustrup comes out spotless, the other 65 PDFs will too.
- **Don't over-strip real chapters:** When stripping backmatter (`Index`, `Bibliography`, `Glossary`), make sure you don't accidentally strip real `Appendix` chapters or code-heavy final chapters.

---

## 2. Re-Extract All 66 Unique PDFs & Scale to `50M–150M+` Clean Tokens (`CORP-04`, `CORP-05`)

### Why This Matters
Your previous `9.44M` token run had only **`0.037` tokens/param** (540× below Chinchilla), causing rapid overfitting by Epoch 3–4, and had only **25** `<EOS>` tokens across 10.48M tokens (`0.00024%`), so the model never learned to stop generating.

### Where
- `core/pdfs/` (top-level unique PDFs; avoid duplicate `Foundation/` & `Programming/` subfolders and `Useless/` scans)
- `core/asset_sample/text/` (extracted `.md` output)
- `core/util/parser.cpp` (`bulk_tokenize_directory` at `L629` & `prepare_training_ocean` at `L1020`)

### What & How
1. **Cleanly extract all 66 unique PDFs:**
   - Run `gen_corpus.py` with `--no-images --no-recursive --min-quality 0.55` on your unique PDF directory so subfolders aren't double-counted.
   - Audit the extracted `.md` files with the PowerShell regex checks below before feeding them to Axiom.
2. **Supplement to `50M–150M+` tokens:**
   - The 66 cleaned PDFs will give `~25M–35M` tokens. Add clean, open-license STEM/coding/explanatory prose (e.g., C/C++/Python/Rust docs, Wikipedia STEM articles, clean Markdown tutorials) into `core/asset_sample/text/` to hit **`50M–150M+` tokens**.
3. **Increase `<EOS>` boundary density (`CORP-05`):**
   - Emit `<EOS>` (or a dedicated section break converted to `vocab::EOS` in `parser.cpp`) between major independent chapters/documents (`## Chapter ...` or independent tutorials) so `<EOS>` appears naturally every `~1,000–4,000` tokens in pretraining.

### Mentoring Tips & Pitfalls
- **Keep pretraining and SFT separate:** Don't mix chat Q&A JSONL into raw textbook pretraining yet—keep Sprint 2 focused on clean encyclopedic/code/book pretraining text so Stage-1 Base learns deep language + C++/CS knowledge first.
- **Deduplicate before tokenizing:** Duplicate books (like `Foundation/` vs top-level PDFs) inflate token count while actually *worsening* overfitting.

---

## 3. Fix Remaining Safety & Format Bugs in `gen_corpus.py` & C++ Codecs (`CORP-06`)

### Where
- `core/tools/scripts/gen_corpus.py:1830` (`int.bit_count()` Python <3.10 compat + DOCX zip-bomb cap + `raw_path` Windows slash normalization + `--min-quality nan` guard)
- `core/util/decompressor/decompress_video.cpp:39–110` (**heap OOB read** on `buffer[trak_sub + 8]` when `t_size == 8`, signed shift UB, 64-bit `mdat` offset)
- `core/util/compressor/compress_image.cpp:65, 111–113` (**signed 32-bit overflow UB** in `width * height * 3` before `size_t` cast)
- `core/util/compressor/compress_audio.cpp:53, 67–68` (`bits_per_sample < 8` → `block_align == 0`, >4 GB RIFF overflow)
- `core/util/decompressor/decompress_image.cpp:98–371`, `decompress_audio.cpp:61–285`, `decompress_document.cpp:172–931`

### What & How
1. **Patch memory-safety bugs first (highest risk):**
   - `decompress_video.cpp:85`: Bounds-check `trak_sub + 8 < trak_end` before reading, use `uint32_t` shifts, and advance 16 bytes for 64-bit `mdat` (`size == 1`).
   - `compress_image.cpp:65`: Cast `static_cast<size_t>(width) * static_cast<size_t>(height) * 3ULL` before checking buffer size.
   - `compress_audio.cpp:53`: Reject `bits_per_sample < 8` (or not multiple of 8) and reject RIFF payload `> UINT32_MAX - 36`.
2. **Harden `gen_corpus.py`:**
   - Replace `(left_hash ^ right_hash).bit_count()` (`L1830`) with `bin(left_hash ^ right_hash).count("1")` (or assert Python >= 3.10 explicitly).
   - Add a max uncompressed byte cap when reading DOCX XML entries (prevent zip bombs) and reject `math.isnan(min_quality)`.
3. **Harden remaining document/image/audio decoders:**
   - Guard `std::filesystem::file_size()` with `std::error_code`, reject non-PCM WAV (`audio_format != 1`), and avoid global cross-font `unicode_cmap` collisions in `decompress_document.cpp`.

### How to Verify Sprint 2
```powershell
python core/tools/scripts/gen_corpus.py --no-images --no-recursive --min-quality 0.55 core/pdfs core/asset_sample
# Must all return Count = 0:
Select-String -Path "core\asset_sample\text\*.md" -Pattern '^#{2,3}\s+(#include|void |int |class |struct |template|std::|//)' | Measure-Object
Select-String -Path "core\asset_sample\text\*.md" -Pattern '!\[.*\]\(\.\./images/' | Measure-Object
Select-String -Path "core\asset_sample\text\*.md" -Pattern '∗' | Measure-Object
mingw32-make -C core test
```
