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

const { spawn } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ALLOWED_MODES = new Set(['--bulk', '--chat', '--benchmark', '--test', '--status']);
// eslint-disable-next-line no-control-regex
const ANSI_PATTERN = /\x1b\[[0-9;?]*[A-Za-z]/g;
const SUITE_SUMMARY_PATTERN = /^===\s+(.+?):\s+(\d+)\s+passed,\s+(\d+)\s+failed\s+===$/;

function stripAnsi(text) {
  return text.replace(ANSI_PATTERN, '');
}

function classifyLogLevel(line) {
  if (/^\[!\]|error|failed|fatal/i.test(line)) return 'error';
  if (/^\[OK\]|PASSED|100% GREEN|SUCCESS/i.test(line)) return 'ok';
  if (/warn|divergence|reset/i.test(line)) return 'warn';
  return 'info';
}

function collectCoreDirectories(customCoreDir, workspaceDir) {
  const seen = new Set();
  const dirs = [];
  const add = (dir) => {
    if (!dir) return;
    const resolved = path.resolve(dir);
    if (resolved.includes('.asar')) return;
    const key = resolved.toLowerCase();
    if (!seen.has(key)) {
      seen.add(key);
      dirs.push(resolved);
    }
  };

  add(customCoreDir);
  if (process.resourcesPath) {
    add(path.join(process.resourcesPath, 'core'));
  }
  add(workspaceDir);

  const searchRoots = [
    process.env.PORTABLE_EXECUTABLE_DIR,
    process.cwd(),
    path.resolve(__dirname, '..', '..'),
  ].filter((p) => p && !p.includes('.asar'));

  for (const root of searchRoots) {
    let cursor = path.resolve(root);
    for (let depth = 0; depth < 5; depth += 1) {
      add(cursor);
      add(path.join(cursor, 'core'));
      const parent = path.dirname(cursor);
      if (parent === cursor) break;
      cursor = parent;
    }
  }
  return dirs;
}

function resolveCoreDirectory(customCoreDir, workspaceDir) {
  const candidates = collectCoreDirectories(customCoreDir, workspaceDir);
  for (const dir of candidates) {
    if (fs.existsSync(path.join(dir, 'app.exe'))) {
      return dir;
    }
  }
  for (const dir of candidates) {
    if (fs.existsSync(path.join(dir, 'Makefile'))) {
      return dir;
    }
  }
  return candidates[0] || path.resolve(__dirname, '..', '..', 'core');
}

function isInsideTempDir(targetPath) {
  if (!targetPath) return false;
  const resolved = path.resolve(targetPath).toLowerCase();
  const tmp = path.resolve(os.tmpdir()).toLowerCase();
  return resolved === tmp || resolved.startsWith(tmp + path.sep);
}

function resolveWorkspaceDirectory(customWorkspaceDir, coreDir) {
  if (customWorkspaceDir) return customWorkspaceDir;

  // Walk upward from portable executable location, cwd, and repo location (never %TEMP%)
  const roots = [
    process.env.PORTABLE_EXECUTABLE_DIR,
    process.cwd(),
    path.resolve(__dirname, '..', '..'),
    coreDir,
  ].filter((candidate) => candidate && !isInsideTempDir(candidate) && !candidate.includes('.asar'));

  for (const root of roots) {
    let cursor = path.resolve(root);
    for (let depth = 0; depth < 5; depth += 1) {
      if (isInsideTempDir(cursor)) break;
      if (fs.existsSync(path.join(cursor, 'asset_sample'))) {
        return cursor;
      }
      if (fs.existsSync(path.join(cursor, 'core', 'asset_sample'))) {
        return path.join(cursor, 'core');
      }
      const parent = path.dirname(cursor);
      if (parent === cursor) break;
      cursor = parent;
    }
  }

  // Persistent fallback beside portable Axiom.exe or in %LOCALAPPDATA%\Axiom (never %TEMP%)
  const persistentBase =
    (process.env.PORTABLE_EXECUTABLE_DIR && !isInsideTempDir(process.env.PORTABLE_EXECUTABLE_DIR)
      ? process.env.PORTABLE_EXECUTABLE_DIR
      : null) ||
    (process.env.LOCALAPPDATA ? path.join(process.env.LOCALAPPDATA, 'Axiom') : null) ||
    path.join(os.homedir(), '.axiom');
  const dataDir = path.join(persistentBase, 'axiom_data');
  for (const sub of ['asset_sample', 'training', 'models', 'database']) {
    fs.mkdirSync(path.join(dataDir, sub), { recursive: true });
  }
  return dataDir;
}

function sanitizeArgs(args) {
  if (!Array.isArray(args)) return [];
  const clean = [];
  for (const arg of args) {
    if (typeof arg !== 'string') continue;
    const trimmed = arg.trim();
    if (!trimmed || trimmed.includes('\0')) continue;
    clean.push(trimmed);
  }
  return clean;
}

class AxiomProcessManager {
  constructor(options = {}) {
    this.customCoreDir = options.coreDir || null;
    this.workspaceDir = resolveWorkspaceDirectory(options.workspaceDir, this.customCoreDir);
    this.coreDir = resolveCoreDirectory(this.customCoreDir, this.workspaceDir);
    this.activeProc = null;
    this.activeMode = null;
    this.currentSuite = null;
    this.listeners = new Set();
  }

  onEvent(callback) {
    if (typeof callback !== 'function') return () => {};
    this.listeners.add(callback);
    return () => {
      this.listeners.delete(callback);
    };
  }

  emit(event) {
    for (const listener of this.listeners) {
      try {
        listener(event);
      } catch {
        // Keep bridge stream alive if one subscriber throws
      }
    }
  }

  resolveExecutable(mode) {
    const exeName = mode === '--test' ? 'test.exe' : 'app.exe';
    const candidateDirs = collectCoreDirectories(this.customCoreDir, this.workspaceDir);

    for (const dir of candidateDirs) {
      const candidate = path.join(dir, exeName);
      if (fs.existsSync(candidate)) {
        this.coreDir = dir;
        return candidate;
      }
    }
    if (mode === '--test') {
      for (const dir of candidateDirs) {
        const fallback = path.join(dir, 'app.exe');
        if (fs.existsSync(fallback)) {
          this.coreDir = dir;
          return fallback;
        }
      }
    }
    return path.join(this.coreDir, exeName);
  }

  handleLine(rawLine, streamName) {
    const clean = stripAnsi(rawLine).trimEnd();
    if (!clean.trim()) return;

    const trimmed = clean.trim();
    if (trimmed.startsWith('{') && trimmed.endsWith('}')) {
      try {
        const parsed = JSON.parse(trimmed);
        if (parsed && typeof parsed.type === 'string') {
          if (parsed.type === 'test' && parsed.status === 'running' && parsed.suite) {
            this.currentSuite = parsed.suite;
          }
          this.emit(parsed);
          return;
        }
      } catch {
        // Fall through to plain log event
      }
    }

    if (this.activeMode === '--test') {
      const summaryMatch = trimmed.match(SUITE_SUMMARY_PATTERN);
      if (summaryMatch && this.currentSuite) {
        const passed = Number.parseInt(summaryMatch[2], 10);
        const failed = Number.parseInt(summaryMatch[3], 10);
        this.emit({
          type: 'test',
          suite: this.currentSuite,
          status: failed === 0 ? 'pass' : 'fail',
          passed,
          failed,
        });
      }
    }

    this.emit({
      type: 'log',
      level: streamName === 'stderr' ? 'error' : classifyLogLevel(trimmed),
      text: trimmed,
    });
  }

  attachLineReader(stream, streamName) {
    if (!stream) return;
    let buffer = '';
    stream.on('data', (chunk) => {
      buffer += chunk.toString('utf8');
      const lines = buffer.split(/\r?\n/);
      buffer = lines.pop() ?? '';
      for (const line of lines) {
        this.handleLine(line, streamName);
      }
    });
    stream.on('end', () => {
      if (buffer.trim()) {
        this.handleLine(buffer, streamName);
      }
      buffer = '';
    });
  }

  async start(mode, extraArgs = []) {
    if (!ALLOWED_MODES.has(mode)) {
      throw new Error(`Unsupported Axiom execution mode: ${mode}`);
    }

    await this.stop();

    const exePath = this.resolveExecutable(mode);
    if (!fs.existsSync(exePath)) {
      const msg = `Engine binary not found at ${exePath}. Build core/ first.`;
      this.emit({ type: 'log', level: 'error', text: msg });
      this.emit({ type: 'exit', code: 1, mode });
      return;
    }

    const spawnArgs = [mode, '--json-logs', ...sanitizeArgs(extraArgs)];
    this.activeMode = mode;
    this.currentSuite = null;

    const child = spawn(exePath, spawnArgs, {
      cwd: this.workspaceDir,
      env: { ...process.env, AXIOM_UI_MANAGED: '1' },
      shell: false,
      windowsHide: true,
      stdio: ['pipe', 'pipe', 'pipe'],
    });
    this.activeProc = child;

    this.attachLineReader(child.stdout, 'stdout');
    this.attachLineReader(child.stderr, 'stderr');

    child.on('error', (err) => {
      this.emit({ type: 'log', level: 'error', text: `Failed to spawn engine: ${err.message}` });
      if (this.activeProc === child) {
        this.activeProc = null;
        this.activeMode = null;
      }
      this.emit({ type: 'exit', code: 1, mode });
    });

    child.on('close', (code) => {
      if (this.activeProc === child) {
        this.activeProc = null;
        this.activeMode = null;
      }
      this.emit({ type: 'exit', code: typeof code === 'number' ? code : 0, mode });
    });
  }

  async sendLine(text) {
    if (!this.activeProc || !this.activeProc.stdin || this.activeProc.stdin.destroyed) {
      throw new Error('No active Axiom engine process to receive stdin.');
    }
    const safeLine = String(text).replace(/[\r\n]+/g, ' ');
    return new Promise((resolve, reject) => {
      this.activeProc.stdin.write(`${safeLine}\n`, 'utf8', (err) => {
        if (err) reject(err);
        else resolve();
      });
    });
  }

  async stop() {
    const child = this.activeProc;
    if (!child) return;

    this.activeProc = null;
    this.activeMode = null;

    await new Promise((resolve) => {
      let settled = false;
      const done = () => {
        if (!settled) {
          settled = true;
          resolve();
        }
      };

      child.once('close', done);
      try {
        child.kill('SIGTERM');
      } catch {
        done();
      }
      setTimeout(() => {
        if (!settled) {
          try {
            child.kill('SIGKILL');
          } catch {
            // Process already exited
          }
          done();
        }
      }, 1500);
    });
  }

  queryStatus() {
    const exePath = this.resolveExecutable('--status');
    if (!fs.existsSync(exePath)) {
      return Promise.resolve(null);
    }

    return new Promise((resolve) => {
      const child = spawn(exePath, ['--status', '--json-logs'], {
        cwd: this.workspaceDir,
        env: { ...process.env, AXIOM_UI_MANAGED: '1' },
        shell: false,
        windowsHide: true,
        stdio: ['ignore', 'pipe', 'pipe'],
      });

      let statusEvent = null;
      let buffer = '';
      child.stdout.on('data', (chunk) => {
        buffer += chunk.toString('utf8');
        const lines = buffer.split(/\r?\n/);
        buffer = lines.pop() ?? '';
        for (const line of lines) {
          const trimmed = line.trim();
          if (trimmed.startsWith('{') && trimmed.endsWith('}')) {
            try {
              const parsed = JSON.parse(trimmed);
              if (parsed.type === 'status') {
                statusEvent = parsed;
              }
            } catch {
              // Ignore non-JSON startup noise
            }
          }
        }
      });
      child.on('error', () => resolve(null));
      child.on('close', () => {
        if (!statusEvent && buffer.trim().startsWith('{')) {
          try {
            const parsed = JSON.parse(buffer.trim());
            if (parsed.type === 'status') statusEvent = parsed;
          } catch {
            // Ignore
          }
        }
        if (statusEvent) {
          this.emit(statusEvent);
        }
        resolve(statusEvent);
      });
    });
  }
}

module.exports = {
  AxiomProcessManager,
  ALLOWED_MODES,
  resolveCoreDirectory,
  stripAnsi,
};
