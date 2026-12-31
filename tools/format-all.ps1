# SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
# Copyright (c) 2026 Omid Teimory. All Rights Reserved.
#
# PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
# Permission to view, clone, or compile this file is granted strictly on the
# condition precedent of full compliance with the root ./LICENSE file.
# Copying snippets, modifying, creating derivative works, redistributing,
# commercial/SaaS use, and AI/ML training (reserved under EU Directive
# 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
# Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.

param(
  [string[]]$Roots = @("."),
  [switch]$Check
)

$file_extensions = @("*.cpp", "*.hpp", "*.c", "*.h", "*.cu", "*.cuh")
$mode = if ($Check) { @("--dry-run", "--Werror") } else { @("-i") }
$failed_count = 0

foreach ($root in $Roots) {
  if (-not (Test-Path $root)) { continue }
  Get-ChildItem -Path $root -Recurse -File -Include $file_extensions |
    Where-Object { $_.FullName -notmatch '\\(build|out|third_party|external|\.git|\.venv|venv|node_modules|__pycache__)\\' } |
    ForEach-Object {
      clang-format @mode -style=file $_.FullName
      if ($LASTEXITCODE -ne 0) { $failed_count++ }
    }
}

if ($Check -and $failed_count -gt 0) {
  Write-Error "clang-format check failed on $failed_count file(s)."
  exit 1
}
