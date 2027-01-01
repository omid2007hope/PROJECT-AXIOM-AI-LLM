# Tiered Model Sizing & Automated Training Pipeline

**References:** [TrainingMode](../core/include/config.hpp#L87-L97) · [vocab::parameter_*](../core/include/config.hpp#L236-L240)

## 1. Scaling Tiers (`TrainingMode : uint64_t`)

| Tier | Label | Target Scale | Est. 4-Epoch Runtime (RTX 4080 Laptop) |
| --- | --- | --- | --- |
| `USLM` | Ultra Small | `4.47M` (`parameter_4M`) | ~16 min *(measured)* |
| `SLM` | Small | `50M` (`parameter_50M`) | ~2 – 3.3 hours |
| `MLM` | Medium | `100M` (`parameter_100M`) | ~6.5 hours |
| `LLM` | Large | `1B+` (`parameter_1B`) | ~2.7 days |

## 2. Scenario 1 — Manual Bulk Training (`asset_sample/`)

1. Ingest via existing pipeline: `asset_sample/` → Identifier (magic byte + extension) → Decompressor (PDF/MD/etc.) → pure text buffer → Parser.
2. Measure total extracted stream size in bytes (1 byte per 8-bit `char`).
3. Map `bytes → estimated tokens → projected tier` using the `constexpr` tier thresholds.
4. Print a pre-run estimate before training starts:
   - Total files ingested & raw byte/character count
   - Projected token count & matching `TrainingMode` tier
   - Estimated training time across 4 epochs

## 3. Scenario 2 — Automated Domain Training (Zero Manual Files)

1. User picks a `TrainingMode` tier (`USLM`, `SLM`, `MLM`, `LLM`) and enters a topic (e.g., *transistor current detection*).
2. Tier maps directly to the required token/byte volume.
3. **Fetch MCP (Python):** Searches web/databases and retrieves the target volume of relevant text.
4. **Corpus MCP (Python):** Cleans fetched text into a corpus and feeds `Identifier → Decompressor → Parser → Tokenizer → Training`.
5. Prints the 4-epoch ETA and executes end-to-end automatically.

## 4. Optional Future Layer — Hardware Profile & AI Auto-Tuning

- User supplies hardware specs and an optional AI API key.
- AI tunes `constexpr`/config parameters to fit available VRAM/RAM automatically.
- Standard users only select a `TrainingMode` tier and define the training topic.
