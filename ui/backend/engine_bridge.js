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
const CUDA_PASS_PATTERN = /\[PASS\]/;
const CUDA_FAIL_PATTERN = /\[FAIL\]/;

function stripAnsi(text) {
  return text.replace(ANSI_PATTERN, '');
}

function classifyLogLevel(line) {
  if (/^\[!\]|error|failed|fatal/i.test(line)) return 'error';
  if (/^\[OK\]|PASSED|100% GREEN|SUCCESS/i.test(line)) return 'ok';
  if (/warn|divergence|reset/i.test(line)) return 'warn';
  return 'info';
}

function formatRunTimestamp(date = new Date()) {
  const pad = (n, w = 2) => String(n).padStart(w, '0');
  return (
    `${date.getFullYear()}${pad(date.getMonth() + 1)}${pad(date.getDate())}_` +
    `${pad(date.getHours())}${pad(date.getMinutes())}${pad(date.getSeconds())}_` +
    `${pad(date.getMilliseconds(), 3)}`
  );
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

class DiagSession {
  constructor(rootDir, mode) {
    const modeTag = String(mode || 'run').replace(/^--+/, '') || 'run';
    this.mode = mode;
    this.startedAtMs = Date.now();
    this.rawSeq = 0;
    this.txSeq = 0;
    this.closed = false;
    this.dir = path.join(rootDir, `${formatRunTimestamp()}_${modeTag}`);
    fs.mkdirSync(this.dir, { recursive: true });

    this.rawPath = path.join(this.dir, 'engine_raw.ndjson');
    this.txPath = path.join(this.dir, 'ui_tx.ndjson');
    this.acksPath = path.join(this.dir, 'acks_and_drift.ndjson');
    this.summaryPath = path.join(this.dir, 'summary.json');

    this.rawStream = fs.createWriteStream(this.rawPath, { flags: 'a', encoding: 'utf8' });
    this.txStream = fs.createWriteStream(this.txPath, { flags: 'a', encoding: 'utf8' });
    this.acksStream = fs.createWriteStream(this.acksPath, { flags: 'a', encoding: 'utf8' });
    this.rawStream.on('error', () => {});
    this.txStream.on('error', () => {});
    this.acksStream.on('error', () => {});

    this.metrics = {
      mode,
      logDir: this.dir,
      effectiveConfig: {},
      finalLoss: null,
      rollingLoss: null,
      bestValLoss: null,
      eosFiredCount: 0,
      capHitCount: 0,
      ffdCount: 0,
      desyncCount: 0,
      errCount: 0,
      exitCode: null,
    };
  }

  elapsedMs() {
    return Date.now() - this.startedAtMs;
  }

  logRaw(streamName, line) {
    if (this.closed) return;
    this.rawSeq += 1;
    this.rawStream.write(
      `${JSON.stringify({ t_ms: this.elapsedMs(), seq: this.rawSeq, stream: streamName, line })}\n`
    );
  }

  logTx(payload, seq = null) {
    if (this.closed) return;
    this.txSeq += 1;
    this.txStream.write(
      `${JSON.stringify({ t_ms: this.elapsedMs(), seq: seq ?? this.txSeq, payload })}\n`
    );
  }

  logAckOrDrift(record) {
    if (this.closed) return;
    this.acksStream.write(`${JSON.stringify({ t_ms: this.elapsedMs(), ...record })}\n`);
  }

  close(exitCode = 0) {
    if (this.closed) return;
    this.closed = true;
    this.metrics.exitCode = exitCode;
    this.metrics.durationMs = this.elapsedMs();
    try {
      this.rawStream.end();
      this.txStream.end();
      this.acksStream.end();
      fs.writeFileSync(this.summaryPath, `${JSON.stringify(this.metrics, null, 2)}\n`, 'utf8');
    } catch {
      // Best-effort flush on teardown
    }
  }
}

class AxiomProcessManager {
  constructor(options = {}) {
    this.customCoreDir = options.coreDir || null;
    this.workspaceDir = resolveWorkspaceDirectory(options.workspaceDir, this.customCoreDir);
    this.coreDir = resolveCoreDirectory(this.customCoreDir, this.workspaceDir);
    this.diagRootDir = path.resolve(
      options.diagRootDir || path.join(this.workspaceDir, 'logs', 'diag')
    );
    this.ackTimeoutMs =
      typeof options.ackTimeoutMs === 'number' && options.ackTimeoutMs > 0
        ? options.ackTimeoutMs
        : 1500;
    this.activeProc = null;
    this.activeMode = null;
    this.currentSuite = null;
    this.stopRequested = false;
    this.listeners = new Set();
    this.diagSession = null;
    this.lastDiagDir = null;
    this.controlSeq = 0;
    this.pendingAcks = new Map();
    this.effectiveConfig = {};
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

  resolveBinaryByName(exeName) {
    const candidateDirs = collectCoreDirectories(this.customCoreDir, this.workspaceDir);
    for (const dir of candidateDirs) {
      const candidate = path.join(dir, exeName);
      if (fs.existsSync(candidate)) {
        return candidate;
      }
    }
    return null;
  }

  resolveExecutable(mode) {
    const exeName = mode === '--test' ? 'test.exe' : 'app.exe';
    const found = this.resolveBinaryByName(exeName);
    if (found) {
      this.coreDir = path.dirname(found);
      return found;
    }
    if (mode === '--test') {
      const fallback = this.resolveBinaryByName('app.exe');
      if (fallback) {
        this.coreDir = path.dirname(fallback);
        return fallback;
      }
    }
    return path.join(this.coreDir, exeName);
  }

  getDiagDir() {
    return this.diagSession?.dir || this.lastDiagDir || null;
  }

  isPathInsideDiagRoot(targetPath) {
    if (!targetPath) return false;
    const resolvedRoot = path.resolve(this.diagRootDir).toLowerCase();
    const resolvedTarget = path.resolve(targetPath).toLowerCase();
    return resolvedTarget === resolvedRoot || resolvedTarget.startsWith(resolvedRoot + path.sep);
  }

  readDiagTail(dirPath, maxLines = 50) {
    const targetDir = dirPath || this.getDiagDir();
    if (!targetDir || !this.isPathInsideDiagRoot(targetDir) || !fs.existsSync(targetDir)) {
      return '';
    }
    const limit = Math.max(1, Math.min(200, Number(maxLines) || 50));
    const sections = [];
    for (const fileName of ['acks_and_drift.ndjson', 'engine_raw.ndjson']) {
      const filePath = path.join(targetDir, fileName);
      if (!fs.existsSync(filePath)) continue;
      try {
        const raw = fs.readFileSync(filePath, 'utf8').trim();
        if (!raw) continue;
        const lines = raw.split(/\r?\n/);
        const tail = lines.slice(-limit);
        sections.push(`=== ${fileName} (last ${tail.length}/${lines.length}) ===\n${tail.join('\n')}`);
      } catch {
        // Ignore unreadable file
      }
    }
    return sections.join('\n\n');
  }

  beginDiagSession(mode) {
    this.clearPendingAcks();
    this.effectiveConfig = {};
    try {
      this.diagSession = new DiagSession(this.diagRootDir, mode);
      this.lastDiagDir = this.diagSession.dir;
      this.emit({ type: 'diag_session', logDir: this.diagSession.dir, mode });
    } catch {
      this.diagSession = null;
    }
  }

  endDiagSession(exitCode = 0) {
    this.clearPendingAcks();
    if (this.diagSession) {
      this.diagSession.close(exitCode);
      this.diagSession = null;
    }
  }

  clearPendingAcks() {
    for (const entry of this.pendingAcks.values()) {
      clearTimeout(entry.timer);
    }
    this.pendingAcks.clear();
  }

  registerPendingAck(seq, key, requested) {
    const existing = this.pendingAcks.get(seq);
    if (existing) clearTimeout(existing.timer);

    const logDir = this.getDiagDir();
    this.emit({
      type: 'diag_sync',
      state: 'pending',
      seq,
      key,
      requested,
      effective: { ...this.effectiveConfig },
      logDir,
    });

    const timer = setTimeout(() => {
      if (!this.pendingAcks.has(seq)) return;
      this.pendingAcks.delete(seq);
      if (this.diagSession) {
        this.diagSession.metrics.desyncCount += 1;
        this.diagSession.logAckOrDrift({
          event: 'ack_timeout',
          seq,
          key,
          requested,
          timeout_ms: this.ackTimeoutMs,
        });
      }
      this.emit({
        type: 'diag_sync',
        state: 'desync',
        reason: 'ack_timeout',
        seq,
        key,
        requested,
        effective: { ...this.effectiveConfig },
        logDir: this.getDiagDir(),
      });
    }, this.ackTimeoutMs);
    if (typeof timer.unref === 'function') timer.unref();

    this.pendingAcks.set(seq, { seq, key, requested, timer });
  }

  resolveAckEvent(parsed) {
    const seq = typeof parsed.seq === 'number' ? parsed.seq : 0;
    const pending = this.pendingAcks.get(seq);
    if (pending) {
      clearTimeout(pending.timer);
      this.pendingAcks.delete(seq);
    }

    if (parsed.type === 'param_ack') {
      const nextEffective = {
        mode: parsed.mode ?? this.effectiveConfig.mode,
        temp: parsed.temp ?? this.effectiveConfig.temp,
        rep: parsed.rep ?? this.effectiveConfig.rep,
        topk: parsed.topk ?? this.effectiveConfig.topk,
        topp: parsed.topp ?? this.effectiveConfig.topp,
        max: parsed.max ?? this.effectiveConfig.max,
        eos_id: parsed.eos_id ?? this.effectiveConfig.eos_id,
      };
      this.effectiveConfig = nextEffective;
      if (this.diagSession) {
        this.diagSession.metrics.effectiveConfig = { ...nextEffective };
      }
    }

    const isClamped = Boolean(parsed.clamped);
    const isRejected = parsed.type === 'cmd_ack' && parsed.ok === false;
    const hasDrift = isClamped || isRejected;

    if (this.diagSession) {
      if (hasDrift) {
        this.diagSession.metrics.desyncCount += 1;
      }
      this.diagSession.logAckOrDrift({
        event: parsed.type,
        seq,
        clamped: isClamped,
        rejected: isRejected,
        ack: parsed,
      });
    }

    const state = hasDrift ? 'desync' : this.pendingAcks.size > 0 ? 'pending' : 'synced';
    const reason = isClamped ? 'clamped' : isRejected ? 'rejected' : 'ok';
    this.emit({
      type: 'diag_sync',
      state,
      reason,
      seq,
      key: parsed.key || parsed.op || null,
      requested: parsed.requested,
      applied: parsed.applied,
      clamped: isClamped,
      effective: { ...this.effectiveConfig },
      ack: parsed,
      logDir: this.getDiagDir(),
    });
  }

  handleLine(rawLine, streamName) {
    if (this.diagSession) {
      this.diagSession.logRaw(streamName, rawLine);
    }

    // Collapse bare carriage-return progress overwrites (\r\033[K) to the final visible frame
    let visibleRaw = rawLine;
    if (visibleRaw.includes('\r')) {
      const frames = visibleRaw.split('\r').filter((seg) => stripAnsi(seg).trim().length > 0);
      if (frames.length > 0) {
        visibleRaw = frames[frames.length - 1];
      }
    }

    const clean = stripAnsi(visibleRaw).trimEnd();
    if (!clean.trim()) return;

    const trimmed = clean.trim();
    if (trimmed.startsWith('{') && trimmed.endsWith('}')) {
      try {
        const parsed = JSON.parse(trimmed);
        if (parsed && typeof parsed.type === 'string') {
          if (parsed.type === 'test' && parsed.status === 'running' && parsed.suite) {
            this.currentSuite = parsed.suite;
          }
          if (parsed.type === 'param_ack' || parsed.type === 'cmd_ack') {
            this.resolveAckEvent(parsed);
          } else if (parsed.type === 'diag_alert') {
            if (this.diagSession) {
              if (parsed.code === 'utf8_replacement') {
                this.diagSession.metrics.ffdCount += Number(parsed.detail?.count || 1);
              }
              if (parsed.severity === 'error') {
                this.diagSession.metrics.errCount += 1;
              }
              this.diagSession.logAckOrDrift({ event: 'diag_alert', alert: parsed });
            }
          } else if (parsed.type === 'status' && this.diagSession) {
            this.diagSession.metrics.effectiveConfig = {
              ...this.diagSession.metrics.effectiveConfig,
              mode: parsed.mode,
              layers: parsed.layers,
              dim: parsed.dim,
              ffn_dim: parsed.ffn_dim,
              heads: parsed.heads,
              kv_heads: parsed.kv_heads,
              context_window: parsed.context_window,
              lr: parsed.lr,
              grad_accum: parsed.grad_accum,
              stop_loss: parsed.stop_loss,
              vocab_size: parsed.vocab_size,
              active_vocab: parsed.active_vocab,
            };
          } else if (parsed.type === 'step' && this.diagSession) {
            this.diagSession.metrics.finalLoss = parsed.loss;
            this.diagSession.metrics.rollingLoss = parsed.rolling_loss;
            if (parsed.has_best_val) {
              this.diagSession.metrics.bestValLoss = parsed.best_val_loss;
            }
          } else if (parsed.type === 'chat_done' && this.diagSession) {
            if (parsed.eos_hit) this.diagSession.metrics.eosFiredCount += 1;
            else if (parsed.reason === 'max_tokens') this.diagSession.metrics.capHitCount += 1;
          }
          this.emit(parsed);
          return;
        }
      } catch {
        if (this.diagSession) {
          this.diagSession.metrics.errCount += 1;
        }
      }
    }

    if (streamName === 'stderr' && this.diagSession) {
      this.diagSession.metrics.errCount += 1;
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

  attachLineReader(stream, streamName, onLine = null) {
    if (!stream) return;
    let buffer = '';
    const dispatch = onLine || ((line) => this.handleLine(line, streamName));
    stream.on('data', (chunk) => {
      buffer += chunk.toString('utf8');
      const lines = buffer.split(/\r?\n/);
      buffer = lines.pop() ?? '';
      for (const line of lines) {
        dispatch(line);
      }
    });
    stream.on('end', () => {
      if (buffer.trim()) {
        dispatch(buffer);
      }
      buffer = '';
    });
  }

  runCudaTestBinary(suiteName, exePath) {
    return new Promise((resolve) => {
      if (this.stopRequested) {
        resolve(1);
        return;
      }

      this.currentSuite = suiteName;
      this.emit({ type: 'test', suite: suiteName, status: 'running' });
      this.emit({
        type: 'log',
        level: 'info',
        text: `--- Running CUDA kernel suite: ${path.basename(exePath)} ---`,
      });

      let passed = 0;
      let failed = 0;
      const child = spawn(exePath, [], {
        cwd: path.dirname(exePath),
        env: { ...process.env, AXIOM_UI_MANAGED: '1' },
        shell: false,
        windowsHide: true,
        stdio: ['ignore', 'pipe', 'pipe'],
      });
      this.activeProc = child;

      const handleCudaLine = (rawLine, streamName) => {
        if (this.diagSession) {
          this.diagSession.logRaw(streamName, rawLine);
        }
        const clean = stripAnsi(rawLine).trim();
        if (!clean) return;
        if (CUDA_PASS_PATTERN.test(clean)) passed += 1;
        if (CUDA_FAIL_PATTERN.test(clean)) failed += 1;
        this.emit({
          type: 'log',
          level: streamName === 'stderr' ? 'error' : classifyLogLevel(clean),
          text: clean,
        });
      };

      this.attachLineReader(child.stdout, 'stdout', (line) => handleCudaLine(line, 'stdout'));
      this.attachLineReader(child.stderr, 'stderr', (line) => handleCudaLine(line, 'stderr'));

      child.on('error', (err) => {
        this.emit({
          type: 'log',
          level: 'error',
          text: `Failed to spawn ${path.basename(exePath)}: ${err.message}`,
        });
        this.emit({ type: 'test', suite: suiteName, status: 'fail', passed, failed: failed + 1 });
        resolve(1);
      });

      child.on('close', (code) => {
        const exitCode = typeof code === 'number' ? code : 1;
        const ok = exitCode === 0 && failed === 0;
        this.emit({
          type: 'test',
          suite: suiteName,
          status: ok ? 'pass' : 'fail',
          passed,
          failed: ok ? 0 : Math.max(1, failed),
        });
        resolve(ok ? 0 : 1);
      });
    });
  }

  async runFullTestPipeline(testExePath, extraArgs) {
    let overallCode = 0;

    // 1. Run 11 C++23 suites in core/test.exe
    const cppCode = await new Promise((resolve) => {
      const child = spawn(testExePath, ['--test', '--json-logs', ...sanitizeArgs(extraArgs)], {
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
        this.emit({ type: 'log', level: 'error', text: `Failed to spawn test.exe: ${err.message}` });
        resolve(1);
      });
      child.on('close', (code) => {
        resolve(typeof code === 'number' ? code : 1);
      });
    });
    if (cppCode !== 0) overallCode = cppCode;

    // 2. Run CUDA kernel test binaries sequentially when present
    const cudaSuites = [
      { suite: 'test_loss', exe: 'test_loss.exe' },
      { suite: 'test_forward_backward', exe: 'test_forward_backward.exe' },
    ];
    for (const item of cudaSuites) {
      if (this.stopRequested) break;
      const binPath = this.resolveBinaryByName(item.exe);
      if (!binPath) {
        this.emit({
          type: 'log',
          level: 'warn',
          text: `[!] Optional CUDA suite binary not found: ${item.exe} (build via make ${item.suite})`,
        });
        continue;
      }
      const code = await this.runCudaTestBinary(item.suite, binPath);
      if (code !== 0) overallCode = code;
    }

    this.activeProc = null;
    this.activeMode = null;
    this.currentSuite = null;
    if (!this.stopRequested) {
      this.emit({
        type: 'log',
        level: overallCode === 0 ? 'ok' : 'error',
        text:
          overallCode === 0
            ? 'ALL TEST SUITES PASSED (C++23 + CUDA KERNELS 100% GREEN)'
            : 'ONE OR MORE TEST SUITES FAILED',
      });
    }
    this.endDiagSession(overallCode);
    this.emit({ type: 'exit', code: overallCode, mode: '--test' });
  }

  async start(mode, extraArgs = []) {
    if (!ALLOWED_MODES.has(mode)) {
      throw new Error(`Unsupported Axiom execution mode: ${mode}`);
    }

    await this.stop();
    this.stopRequested = false;

    const exePath = this.resolveExecutable(mode);
    if (!fs.existsSync(exePath)) {
      const msg = `Engine binary not found at ${exePath}. Build core/ first.`;
      this.emit({ type: 'log', level: 'error', text: msg });
      this.emit({ type: 'exit', code: 1, mode });
      return;
    }

    this.activeMode = mode;
    this.currentSuite = null;
    this.beginDiagSession(mode);

    if (mode === '--test') {
      // Runs asynchronously; emits final exit event when all binaries complete
      this.runFullTestPipeline(exePath, extraArgs);
      return;
    }

    const spawnArgs = [mode, '--json-logs', ...sanitizeArgs(extraArgs)];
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
      this.endDiagSession(1);
      this.emit({ type: 'exit', code: 1, mode });
    });

    child.on('close', (code) => {
      const exitCode = typeof code === 'number' ? code : 0;
      if (this.activeProc === child) {
        this.activeProc = null;
        this.activeMode = null;
      }
      this.endDiagSession(exitCode);
      this.emit({ type: 'exit', code: exitCode, mode });
    });
  }

  async sendControl(frame) {
    if (!frame || typeof frame !== 'object') {
      throw new Error('Control frame must be an object.');
    }
    this.controlSeq += 1;
    const seq = typeof frame.seq === 'number' && frame.seq > 0 ? frame.seq : this.controlSeq;
    const payload = { ...frame, seq };
    const serialized = JSON.stringify(payload);
    this.registerPendingAck(seq, payload.key || payload.op || payload.type, payload.value);
    try {
      await this.sendLine(serialized, seq);
      return seq;
    } catch (err) {
      const pending = this.pendingAcks.get(seq);
      if (pending) {
        clearTimeout(pending.timer);
        this.pendingAcks.delete(seq);
      }
      throw err;
    }
  }

  async sendLine(text, explicitSeq = null) {
    if (!this.activeProc || !this.activeProc.stdin || this.activeProc.stdin.destroyed) {
      throw new Error('No active Axiom engine process to receive stdin.');
    }
    const safeLine = String(text).replace(/[\r\n]+/g, ' ');
    if (this.diagSession) {
      this.diagSession.logTx(safeLine, explicitSeq);
    }
    return new Promise((resolve, reject) => {
      this.activeProc.stdin.write(`${safeLine}\n`, 'utf8', (err) => {
        if (err) reject(err);
        else resolve();
      });
    });
  }

  async stop() {
    this.stopRequested = true;
    this.clearPendingAcks();
    const child = this.activeProc;
    if (!child) {
      this.endDiagSession(0);
      return;
    }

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
    this.endDiagSession(0);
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
