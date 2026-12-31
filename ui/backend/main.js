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

const { app, BrowserWindow, ipcMain, shell } = require('electron');
const path = require('path');
const { AxiomProcessManager } = require('./engine_bridge');

// Keep Chromium off discrete CUDA VRAM so 100% of GPU memory stays dedicated to Axiom
app.disableHardwareAcceleration();

// Prevent duplicate launches from colliding on portable %TEMP% extraction
const hasSingleInstanceLock = app.requestSingleInstanceLock();
if (!hasSingleInstanceLock) {
  app.quit();
}

let mainWindow = null;
const engine = new AxiomProcessManager();

engine.onEvent((event) => {
  if (mainWindow && !mainWindow.isDestroyed()) {
    mainWindow.webContents.send('axiom:event', event);
  }
});

function createMainWindow() {
  mainWindow = new BrowserWindow({
    width: 1480,
    height: 920,
    minWidth: 1080,
    minHeight: 720,
    title: 'AXIOM // ORCHESTRATOR',
    backgroundColor: '#090e17',
    autoHideMenuBar: true,
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });

  mainWindow.once('ready-to-show', () => {
    mainWindow.show();
  });

  mainWindow.webContents.on('did-finish-load', () => {
    engine.queryStatus();
  });

  const devUrl = process.env.AXIOM_DEV_URL;
  if (devUrl) {
    mainWindow.loadURL(devUrl);
  } else {
    mainWindow.loadFile(path.join(__dirname, '..', 'frontend', 'dist', 'index.html'));
  }

  mainWindow.on('closed', () => {
    mainWindow = null;
  });
}

ipcMain.handle('axiom:start', async (_event, mode, args) => {
  if (mode === '--status') {
    await engine.queryStatus();
    return;
  }
  await engine.start(mode, args);
});

ipcMain.handle('axiom:sendLine', async (_event, text) => {
  await engine.sendLine(text);
});

ipcMain.handle('axiom:sendControl', async (_event, frame) => {
  return engine.sendControl(frame);
});

ipcMain.handle('axiom:openDiagFolder', async (_event, dirPath) => {
  const target = dirPath || engine.getDiagDir();
  if (!target || !engine.isPathInsideDiagRoot(target)) {
    return false;
  }
  const err = await shell.openPath(target);
  return err === '';
});

ipcMain.handle('axiom:getDiagTail', async (_event, dirPath, maxLines = 50) => {
  return engine.readDiagTail(dirPath, maxLines);
});

ipcMain.handle('axiom:stop', async () => {
  await engine.stop();
});

if (hasSingleInstanceLock) {
  app.on('second-instance', () => {
    if (mainWindow && !mainWindow.isDestroyed()) {
      if (mainWindow.isMinimized()) mainWindow.restore();
      mainWindow.focus();
    }
  });

  app.whenReady().then(() => {
    createMainWindow();
    app.on('activate', () => {
      if (BrowserWindow.getAllWindows().length === 0) {
        createMainWindow();
      }
    });
  });
}

app.on('before-quit', () => {
  engine.stop();
});

app.on('window-all-closed', () => {
  engine.stop().finally(() => {
    if (process.platform !== 'darwin') {
      app.quit();
    }
  });
});
