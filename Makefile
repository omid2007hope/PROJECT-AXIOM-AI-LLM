# Project Axiom — Built from scratch. Engineered for the future.
# Copyright (c) 2026 Omid Teimory. All rights reserved.

# ==============================================================================
# MANDATORY LICENSE ACCEPTANCE GATE (CLICKWRAP / COMMAND-WRAP ASSENT)
# ==============================================================================
AXIOM_ACCEPT_LICENSE ?= OFF
ifneq ($(AXIOM_ACCEPT_LICENSE),ON)
$(error [!] MANDATORY LICENSE v2.0 ACCEPTANCE REQUIRED (NOT OPEN SOURCE). Durable local copy: ./LICENSE | Direct URL: https://github.com/omid2007hope/PROJECT-AXIOM-AI-LLM/blob/main/LICENSE | Re-run make with AXIOM_ACCEPT_LICENSE=ON to accept)
endif

.PHONY: all clean dll test test_loss

all:
	@$(MAKE) -C core all

clean:
	@$(MAKE) -C core clean

dll:
	@$(MAKE) -C core dll

test:
	@$(MAKE) -C core test

test_loss:
	@$(MAKE) -C core test_loss

%:
	@$(MAKE) -C core $@

