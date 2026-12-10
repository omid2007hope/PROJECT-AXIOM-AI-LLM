cmake_minimum_required(VERSION 3.22)

# ==============================================================================
# MANDATORY LICENSE ACCEPTANCE GATE (CLICKWRAP / COMMAND-WRAP ASSENT)
# ==============================================================================
set(AXIOM_LICENSE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(AXIOM_LICENSE_SHA256 "8e0eddc0e504cab2cb4b45029a2296e1fa8fd40cdec685e9c8cd3df680305c71")
set(AXIOM_LICENSE_URL "https://github.com/omid2007hope/PROJECT-AXIOM-AI-LLM/blob/main/LICENSE")

if(NOT EXISTS "${AXIOM_LICENSE_FILE}")
    message(FATAL_ERROR "[LEGAL] Missing ./LICENSE file at: ${AXIOM_LICENSE_FILE}")
endif()

file(SHA256 "${AXIOM_LICENSE_FILE}" AXIOM_ACTUAL_SHA256)
if(NOT AXIOM_ACTUAL_SHA256 STREQUAL AXIOM_LICENSE_SHA256)
    message(FATAL_ERROR
        "[LEGAL] ./LICENSE SHA-256 mismatch!\n"
        "  Expected: ${AXIOM_LICENSE_SHA256}\n"
        "  Actual:   ${AXIOM_ACTUAL_SHA256}\n"
        "  Restore the unmodified License v2.0 from: ${AXIOM_LICENSE_URL}"
    )
endif()

option(AXIOM_ACCEPT_LICENSE "Affirmative acceptance of the Project Axiom Proprietary Source-Available License v2.0" OFF)

if(NOT AXIOM_ACCEPT_LICENSE)
    message(FATAL_ERROR
        "\n"
        "==============================================================================\n"
        "  PROPRIETARY LICENSE v2.0 ACCEPTANCE REQUIRED (NOT OPEN SOURCE)\n"
        "==============================================================================\n"
        "  Project Axiom is proprietary, source-available software owned exclusively\n"
        "  by Omid Teimory (All Rights Reserved; LicenseRef-Axiom-Proprietary-2.0).\n\n"
        "  - Personal, non-commercial, internal evaluation only; no commercial/SaaS,\n"
        "    redistribution, modification, snippet copying, or AI/TDM training.\n"
        "  - Austrian law governs; exclusive B2B forum: Handelsgericht Wien.\n"
        "  - Durable local copy: ${AXIOM_LICENSE_FILE}\n"
        "  - Direct license URL: ${AXIOM_LICENSE_URL}\n\n"
        "  To review, retain, and affirmatively accept License v2.0, re-run CMake:\n"
        "      cmake -B build -DAXIOM_ACCEPT_LICENSE=ON\n"
        "==============================================================================\n"
    )
else()
    message(STATUS "[LEGAL] Licensee accepted Project Axiom License v2.0 (${AXIOM_LICENSE_FILE} | ${AXIOM_LICENSE_URL}).")
    message(STATUS "[LEGAL] Scope: Personal non-commercial evaluation only; B2B forum: Handelsgericht Wien (SHA-256 verified).")
endif()

project(Axiom LANGUAGES CXX CUDA)

