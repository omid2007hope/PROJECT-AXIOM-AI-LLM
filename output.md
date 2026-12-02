Expose a --vocab-budget <N> CLI flag to tune default_token_budget (currently 16384) when scaling to larger multi-language corpora.
Add a UTF-8 incomplete-codepoint stream buffer in the chat/C-API token callbacks so multi-byte non-ASCII characters split across consecutive BPE byte tokens flush cleanly to the terminal.
