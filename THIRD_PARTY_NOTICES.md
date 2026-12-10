# Third-Party Notices

**Project Axiom** (`LicenseRef-Axiom-Proprietary-2.0`) may reference, link against,
or interoperate with the following third-party components. All third-party
components remain the property of their respective copyright holders and are
governed exclusively by their respective upstream licenses (Section 4 of `./LICENSE`).

## 1. NVIDIA CUDA Toolkit
- **Usage:** Referenced via local system installation only (not vendored in this repository).
- **Upstream License:** NVIDIA Software License Agreement / NVIDIA CUDA Toolkit EULA.
- **Note:** Pursuant to CUDA Toolkit EULA § 1.2, Project Axiom is not licensed for
  safety-critical / high-risk applications (Section 3.2(d) of `./LICENSE`).

## 2. NVIDIA CUTLASS (Core C++ Headers)
- **Usage:** Core C++ template headers in `core/third_party/cutlass` (excluding `python/CuTeDSL`).
- **Upstream License:** BSD 3-Clause License (`core/third_party/cutlass/LICENSE.txt`).
- **Notice:** Copyright (c) 2017 - 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

## 3. Other System / Package Dependencies
Any additional build tools, frontend npm packages, or system libraries referenced
in `package.json` or `CMakeLists.txt` remain subject to their respective upstream
open-source or proprietary licenses.