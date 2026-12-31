// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
 */

'use strict';

const fs = require('fs');
const path = require('path');

const uiRoot = path.resolve(__dirname, '..');
const coreDir = path.resolve(uiRoot, '..', 'core');
const stageDir = path.join(uiRoot, 'dist-core');

const CORE_ARTIFACTS = [
  { src: path.join(coreDir, 'app.exe'), dest: 'app.exe', required: true },
  { src: path.join(coreDir, 'test.exe'), dest: 'test.exe', required: true },
  { src: path.join(coreDir, 'test_loss.exe'), dest: 'test_loss.exe', required: false },
  {
    src: path.join(coreDir, 'test_forward_backward.exe'),
    dest: 'test_forward_backward.exe',
    required: false,
  },
  { src: path.join(coreDir, 'cuda_transfer.dll'), dest: 'cuda_transfer.dll', required: true },
  { src: path.join(coreDir, 'build', 'axiom_core.dll'), dest: 'axiom_core.dll', required: false },
];

const RUNTIME_DLL_PATTERNS = [
  /^libgcc_s_seh-1\.dll$/i,
  /^libwinpthread-1\.dll$/i,
  /^libstdc\+\+-6\.dll$/i,
  /^zlib1\.dll$/i,
  /^libicuuc\d+\.dll$/i,
  /^libicudt\d+\.dll$/i,
];

function findOnPath(patterns) {
  const pathEntries = (process.env.PATH || '')
    .split(path.delimiter)
    .map((p) => p.trim())
    .filter(Boolean);
  const found = new Map();

  for (const dir of pathEntries) {
    if (!fs.existsSync(dir)) continue;
    let entries;
    try {
      entries = fs.readdirSync(dir);
    } catch {
      continue;
    }
    for (const file of entries) {
      for (const pattern of patterns) {
        if (pattern.test(file) && !found.has(file.toLowerCase())) {
          found.set(file.toLowerCase(), path.join(dir, file));
        }
      }
    }
  }
  return Array.from(found.values());
}

fs.rmSync(stageDir, { recursive: true, force: true });
fs.mkdirSync(stageDir, { recursive: true });

for (const artifact of CORE_ARTIFACTS) {
  if (!fs.existsSync(artifact.src)) {
    if (artifact.required) {
      console.error(`[!] Missing required core binary: ${artifact.src}`);
      process.exit(1);
    }
    continue;
  }
  fs.copyFileSync(artifact.src, path.join(stageDir, artifact.dest));
  console.log(`[OK] Staged ${artifact.dest}`);
}

const runtimeDlls = findOnPath(RUNTIME_DLL_PATTERNS);
for (const dllPath of runtimeDlls) {
  const name = path.basename(dllPath);
  fs.copyFileSync(dllPath, path.join(stageDir, name));
  console.log(`[OK] Staged runtime DLL ${name}`);
}

console.log(`[OK] Staged ${CORE_ARTIFACTS.length + runtimeDlls.length} core runtime files to ${stageDir}`);
