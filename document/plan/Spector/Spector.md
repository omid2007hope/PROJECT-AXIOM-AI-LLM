<!--
  Project Axiom — Built from scratch. Engineered for the future.
  Copyright (c) 2026 Omid Teimory. All rights reserved.
-->

# Project Spector: Master Architecture & Engineering Plan

> **Updated as of 2nd December 2026.** Aligns Project Spector's closed-loop OSINT & legal intelligence design with Project Axiom's verified **C++20 / CUDA `sm_89`** core (`axiom_core.dll` C ABI, `cuda_transfer.dll`, Byte-Level BPE `0 <UNK>`, `2048D` Causal SwiGLU, and `AXIOM_V2` vocab-checksum persistence).

---

> [!IMPORTANT]
> **Strategic Foundation:** Building **Project Axiom** from scratch in C++20 and CUDA provides **Project Spector** with a self-contained, zero-cloud, cryptographically checksum-verified (`AXIOM_V2`) cognitive core—able to run local generation (`248–331 tok/s`) and incremental adaptation (`16.9–17.3k tok/s`) offline via [axiom_core.dll](../../../core/src/axiom_c_api.cpp).

---

## System Specification Metadata

| Specification Attribute | Implementation Detail (Aligned Dec 2, 2026) |
| :--- | :--- |
| **System Classification** | Closed-Loop Open-Source Intelligence (OSINT) & Legal Analysis Platform |
| **Backend Substrate** | Node.js, Express.js, & MongoDB Reactive Data Refining Pipeline |
| **Cognitive Core** | **Project Axiom** (`C++20` / CUDA `sm_89` CUTLASS v4.8.0 via `axiom_core.dll` C ABI & `cuda_transfer.dll`) |
| **Model Geometry** | `2048D`, `1024`-token context (`4L` active training / `24L` `XIOM` v2 mmap GQA), Byte-Level BPE (`0 <UNK>`) |
| **Checkpoint Safety** | `AXIOM_V2` 64-bit FNV-1a vocabulary checksum rejecting mismatched weight/vocab pairs hard at load time |
| **Reasoning Topology** | Asynchronous Dual-Stream Directed Acyclic Graph (DAG) with Immutable Context Re-Anchor Lifeline |
| **Recursion Guard** | Hard ceiling: Strictly capped at **Max 2 recursive research passes** |

---

## 1. Executive Architecture Overview

Project Spector couples an external ingestion/refining backend with Axiom's bounded dual-stream reasoning graph:

1. **OSINT Data Refining Plane (`Node.js / Express / MongoDB`):** Handles external OSINT ingestion, authentication/validation middleware, raw MongoDB persistence, and scheduled triggers into `axiom_core.dll` / `--bulk` incremental training.
2. **Cognitive Execution Plane (`Project Axiom DAG`):** Forks user prompts into parallel heuristic synthesis (`Think_1`) and asynchronous evidence retrieval (`Research Node`), enforces a hard **2-pass** research bound, and re-anchors deductions against the immutable original prompt via `Context Node`.

![Project Spector Master Blueprint](./Spector.jpg)

*Figure 1.1: Project Spector Closed-Loop Architecture & Dual-Stream Cognitive DAG.*

### 1.1. Unified Architectural Schematic

```text
====================================================================================================
                        PROJECT SPECTOR — UNIFIED SYSTEM ARCHITECTURE
====================================================================================================

  [ PART A: OSINT DATA REFINING & CONTINUOUS LEARNING SYSTEM ]

   +----------+          Saves (Raw Ingestion Arc)          +----------------------+
   |   Data   |-------------------------------------------->|                      |
   +----+-----+                                             |      DataBase        |
        |        +--------------+       +------------+      |     (MongoDB)        |
        v        |  MiddleWare  |       |            |<---->|                      |
   +----------+  |   (Auth /    |       |  AI Core   |      +--^--------^-------^--+
   |   API    |  |  Validation) |       | (Axiom C   |         |        |       |
   | (OSINT)  |  +------^-------+       |   ABI)     |---------+        |       |
   +----+-----+         |               +-----^------+  Refines &       |       |
        |               v                     |         Save Again      |       |
        v        +--------------+             |                         |       |
   +----------+  |              |-------------+                         |       |
   |  Router  |<-|    Router    |<------------->+------------+          |       |
   +----------+  |              |               | Controller |<-------->|Service|
                 +------^-------+               +------------+          +-------+
                        |
                        v
                 +--------------+       +------------+      +--------------+
                 |    Server    |<----->| Front End  |<---->| Receive/Send |
                 |(Node/Express)|       |   / APIs   |      |   (Client)   |
                 +--------------+       +------------+      +--------------+

----------------------------------------------------------------------------------------------------

  [ PART B: AXIOM COGNITIVE EXECUTION & RE-ANCHOR GRAPH ]

                    +-----+   +-----+   +-----+   +-----+
                    | ETC |   | DBs |   | API |   | Web |<--- Trigger targeted query ---+
                    +--+--+   +--+--+   +--+--+   +--+--+                               |
                       +---------+----+----+---------+                                  |
                                      v                                                 |
                               +--------------+                         +---------------+---+
                        +----->|Research Node |--- Research Output ---->| Research_req Node |
                        |      | (Async Agg)  |-------+                 |  (Max 2 passes)   |
                        |      +--------------+       |                 +---------^---------+
                 Stream 1 ('Cloned_1')                v                           |
  +------------+   +----+-----+                +--------------+            +------+-------+
  | Input Node |-->|Clone Node|                | Think_2 Node |----------->|  conclusion  |--+
  | (Prompt /  |   |(I/O Fork)|                |  (Sync Hub)  |            |(Final Deduct)|  |
  |Constraints)|   +----+-----+                +------^-------+            +------+-------+  |
  +-----+------+ Stream 2 ('Cloned_2')                |                           |          |
        |               |      +--------------+       |                    Deduction         |
        |               +----->| Think_1 Node |-------+                           v          v
        |                      | (Zero-Shot)  |                            +------------+ +------+
        |                      +--------------+                            |  Context   |>|output|
        |                                                                  +------^-----+ +--++--+
        |            Context Anchor Path (Immutable Data/Context Lifeline)        |          |
        +------------------------------------------------------------------+-----++-----+    |
                                                                           |Context Node|    v
                                                                           |(Re-Anchor) |  [User]
                                                                           +------------+
====================================================================================================
```

---

## 2. Part A: OSINT Data Refining Pipeline

* **Client & Server Layer:** `Node.js` / `Express` handles auth/schema `MiddleWare`, REST/WebSocket delivery, and clean CRUD routing (`Router -> Controller -> Service -> MongoDB`).
* **Native Axiom Bridge (`axiom_core.dll`):** External hosts bind directly to Axiom's stable C ABI ([axiom_c_api.cpp](../../../core/src/axiom_c_api.cpp)) rather than an internal HTTP server (`--serve` is decommissioned).
* **Autonomous Ingestion & Training (`Refines -> Save Again`):**
  1. New raw records in `asset_sample` / MongoDB pass through [identifier.cpp](../../../core/util/identifier.cpp), [decompress_document.cpp](../../../core/util/decompressor/decompress_document.cpp), and [parser.cpp](../../../core/util/parser.cpp) (native Byte-Level BPE, `0 <UNK>` so legal citations, IP addresses, hashes, and foreign entities never suffer unknown-token loss).
  2. Incremental training runs via `step_trained_transformer` / [training.cpp](../../../core/src/training.cpp) and [backward_pass.cu](../../../core/src/CUDA/kernel/backward_pass.cu) (`16`-step grad accum, L2 clip `1.0f`, FP32 master AdamW $\beta_2=0.95$) using deterministic `AXIOM_V2` checkpoints.
  3. Structured summaries write cleanly back to MongoDB alongside verifiable model provenance.

---

## 3. Part B: Cognitive DAG & Immutable Re-Anchor Lifeline

1. **Fork (`Input Node -> Clone Node`):** Splits execution concurrently into external retrieval (`Research Node`) and local zero-shot deduction (`Think_1 Node`), while dispatching an unmodified prompt/constraint snapshot along the `Context Anchor Path` directly to `Context Node`.
2. **Synchronization (`Think_2 Node`):** Waits on both evidence (`Stream 1`) and preliminary deduction (`Stream 2`), checking coherence against the anchored original constraints.
3. **Bounded Recursion (`Research_req Node`, Max 2 Passes):** Dispatches at most two targeted follow-up queries to fill evidentiary gaps before guaranteeing termination.
4. **Conclusion & Synthesis (`conclusion -> Context -> output`):** Emits the final verified report grounded in raw constraints.

---

## 4. Implementation Milestones

| Phase | Milestone | Target Components |
| :--- | :--- | :--- |
| **Milestone 1** | **OSINT Backend Skeleton** | `Server` (`Node/Express`), `MiddleWare`, `Router`, `Controller`, `Service`, `DataBase` (`MongoDB`) |
| **Milestone 2** | **Axiom Native C-ABI Bridge** | Bind Node/C++ N-API host directly to `axiom_core.dll` ([axiom_c_api.cpp](../../../core/src/axiom_c_api.cpp)) with `AXIOM_V2` checksum checks |
| **Milestone 3** | **Autonomous Refinery Loop** | MongoDB change stream -> `--bulk` / BPE ocean update -> verified `AXIOM_V2` weight commit |
| **Milestone 4** | **Dual-Stream DAG Engine** | `Input`, `Clone`, async `Research`, and KV-cached `Think_1` workers |
| **Milestone 5** | **Re-Anchor Sync & Guard** | `Think_2`, `Context Anchor Path`, `Research_req` (strict cap `<= 2`), `conclusion`, and `output` |

See [00_INDEX.md](../../00_INDEX.md) for Project Axiom's complete core technical documentation.
