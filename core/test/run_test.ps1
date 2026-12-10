# SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
#
# Copyright (c) 2026 Omid Teimory. All Rights Reserved.
#
# PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
# Permission to view, clone, or compile this file is granted strictly on the
# condition precedent of full compliance with the root ./LICENSE file.
# Copying snippets, modifying, creating derivative works, redistributing,
# commercial/SaaS use, and AI/ML training (reserved under EU Directive
# 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
# Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
#

mkdir test_dir\src
mkdir test_dir\include
echo #pragma once > test_dir\include\hdr.hpp
echo #include ^<iostream^> >> test_dir\include\hdr.hpp
echo inline void p() { std::cout ^<^< __FILE__ ^<^< std::endl; } >> test_dir\include\hdr.hpp
echo #include "../include/hdr.hpp" > test_dir\src\main.cpp
echo int main() { p(); return 0; } >> test_dir\src\main.cpp
g++ -Itest_dir\include test_dir\src\main.cpp -o test_dir\test_path.exe
.\test_dir\test_path.exe
