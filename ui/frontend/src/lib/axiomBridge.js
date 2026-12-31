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

export const TEST_SUITE_NAMES = [
  'test_path',
  'test_ifstream',
  'test_embeddings',
  'test_tokenization',
  'test_optimizer',
  'test_cuda_transfer',
  'test_transfer',
  'test_ai',
  'test_inference',
  'test_identifier',
  'test_decompressor',
  'test_loss',
  'test_forward_backward',
];

export function hasDesktopBridge() {
  return typeof window !== 'undefined' && typeof window.axiomBridge === 'object' && window.axiomBridge !== null;
}

export const axiomBridge = {
  async start(mode, args = []) {
    if (!hasDesktopBridge()) {
      throw new Error('Desktop host bridge unavailable. Launch via Electron (npm run desktop in ui/).');
    }
    return window.axiomBridge.start(mode, args);
  },

  async sendLine(text) {
    if (!hasDesktopBridge()) {
      throw new Error('Desktop host bridge unavailable.');
    }
    return window.axiomBridge.sendLine(text);
  },

  async sendControl(frame) {
    if (!hasDesktopBridge()) {
      throw new Error('Desktop host bridge unavailable.');
    }
    return window.axiomBridge.sendControl(frame);
  },

  async openDiagFolder(dirPath) {
    if (!hasDesktopBridge() || typeof window.axiomBridge.openDiagFolder !== 'function') {
      return false;
    }
    return window.axiomBridge.openDiagFolder(dirPath);
  },

  async getDiagTail(dirPath, maxLines = 50) {
    if (!hasDesktopBridge() || typeof window.axiomBridge.getDiagTail !== 'function') {
      return '';
    }
    return window.axiomBridge.getDiagTail(dirPath, maxLines);
  },

  async stop() {
    if (!hasDesktopBridge()) return;
    return window.axiomBridge.stop();
  },

  onEvent(callback) {
    if (!hasDesktopBridge()) return () => {};
    return window.axiomBridge.onEvent(callback);
  },
};

export function formatDuration(totalSeconds) {
  if (!Number.isFinite(totalSeconds) || totalSeconds < 0) return '00:00:00';
  const secs = Math.floor(totalSeconds);
  const h = Math.floor(secs / 3600);
  const m = Math.floor((secs % 3600) / 60);
  const s = secs % 60;
  return `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}:${String(s).padStart(2, '0')}`;
}

export function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes <= 0) return '—';
  const units = ['B', 'KB', 'MB', 'GB', 'TB'];
  let idx = 0;
  let value = bytes;
  while (value >= 1024 && idx < units.length - 1) {
    value /= 1024;
    idx += 1;
  }
  return `${value.toFixed(value >= 100 || idx === 0 ? 0 : 2)} ${units[idx]}`;
}

export function formatCompactNumber(value) {
  if (!Number.isFinite(value) || value <= 0) return '—';
  if (value >= 1_000_000_000) return `${(value / 1_000_000_000).toFixed(2)}B`;
  if (value >= 1_000_000) return `${(value / 1_000_000).toFixed(2)}M`;
  if (value >= 1_000) return `${(value / 1_000).toFixed(1)}K`;
  return value.toLocaleString();
}
