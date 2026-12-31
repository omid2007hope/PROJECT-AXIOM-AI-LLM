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

const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('axiomBridge', {
  start(mode, args = []) {
    return ipcRenderer.invoke('axiom:start', mode, args);
  },
  sendLine(text) {
    return ipcRenderer.invoke('axiom:sendLine', text);
  },
  sendControl(frame) {
    return ipcRenderer.invoke('axiom:sendControl', frame);
  },
  openDiagFolder(dirPath) {
    return ipcRenderer.invoke('axiom:openDiagFolder', dirPath);
  },
  getDiagTail(dirPath, maxLines = 50) {
    return ipcRenderer.invoke('axiom:getDiagTail', dirPath, maxLines);
  },
  stop() {
    return ipcRenderer.invoke('axiom:stop');
  },
  onEvent(callback) {
    if (typeof callback !== 'function') return () => {};
    const listener = (_ipcEvent, payload) => {
      callback(payload);
    };
    ipcRenderer.on('axiom:event', listener);
    return () => {
      ipcRenderer.removeListener('axiom:event', listener);
    };
  },
});
