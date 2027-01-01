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

const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { AxiomProcessManager, stripAnsi } = require('../engine_bridge');

async function runBridgeTests() {
  assert.strictEqual(stripAnsi('\x1b[1;36mhello\x1b[0m'), 'hello', 'stripAnsi removes CSI codes');

  const tmpDiagRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'axiom_bridge_diag_'));
  try {
    const manager = new AxiomProcessManager({ diagRootDir: tmpDiagRoot, ackTimeoutMs: 80 });
    const events = [];
    const unsub = manager.onEvent((evt) => events.push(evt));

    // Verify NDJSON and plain-text line parsing
    manager.handleLine('{"type":"step","step":10,"max_steps":100,"loss":2.5}', 'stdout');
    manager.handleLine('\x1b[32m[OK] Checkpoint saved\x1b[0m', 'stdout');
    manager.activeMode = '--test';
    manager.handleLine('{"type":"test","suite":"test_path","status":"running"}', 'stdout');
    manager.handleLine('=== Path Resolution Test Suite: 5 passed, 0 failed ===', 'stdout');
    manager.activeMode = null;

    assert.strictEqual(events.length, 5, 'Expected 5 parsed events');
    assert.strictEqual(events[0].type, 'step');
    assert.strictEqual(events[0].step, 10);
    assert.strictEqual(events[1].type, 'log');
    assert.strictEqual(events[1].level, 'ok');
    assert.strictEqual(events[1].text, '[OK] Checkpoint saved');
    assert.strictEqual(events[3].type, 'test');
    assert.strictEqual(events[3].suite, 'test_path');
    assert.strictEqual(events[3].passed, 5);
    assert.strictEqual(events[3].failed, 0);
    assert.strictEqual(events[4].type, 'log');

    // Verify strict mode allowlist
    let rejected = false;
    try {
      await manager.start('--invalid-mode');
    } catch {
      rejected = true;
    }
    assert.strictEqual(rejected, true, 'Invalid execution modes must be rejected');

    // Verify bare-\r progress overwrite collapse & bulk status effectiveConfig
    const beforeCrCount = events.length;
    manager.handleLine(
      '[..] Ingesting assets 5.0%\r\x1b[K[..] Ingesting assets 50.0%\r\x1b[K[OK] Ingesting assets 100.0%',
      'stdout'
    );
    assert.strictEqual(
      events[beforeCrCount].text,
      '[OK] Ingesting assets 100.0%',
      'Bare CR progress frames collapse to the final visible frame'
    );

    // Verify Echo-ACK roundtrip (temp slider -> pending -> param_ack -> synced) + timeout -> DESYNC
    const writtenLines = [];
    manager.beginDiagSession('--chat');
    manager.activeProc = {
      stdin: {
        destroyed: false,
        write(chunk, _enc, cb) {
          writtenLines.push(chunk.trim());
          cb(null);
        },
      },
      kill() {},
      once() {},
    };

    const syncEvents = [];
    const unsubSync = manager.onEvent((evt) => {
      if (evt.type === 'diag_sync') syncEvents.push(evt);
    });

    // 1. Happy-path ACK
    const seq1 = await manager.sendControl({ type: 'set_param', key: 'temp', value: 0.25 });
    assert.strictEqual(syncEvents[syncEvents.length - 1].state, 'pending', 'Control frame starts pending');
    assert.ok(writtenLines[0].includes('"temp"') && writtenLines[0].includes(`"seq":${seq1}`));
    manager.handleLine(
      JSON.stringify({
        type: 'param_ack',
        seq: seq1,
        key: 'temp',
        requested: 0.25,
        applied: 0.25,
        clamped: false,
        mode: 'raw',
        temp: 0.25,
        rep: 1.09,
        topk: 40,
        topp: 0.9,
        max: 512,
        eos_id: 3,
      }),
      'stdout'
    );
    assert.strictEqual(syncEvents[syncEvents.length - 1].state, 'synced', 'Matching ACK flips to synced');
    assert.strictEqual(syncEvents[syncEvents.length - 1].effective.temp, 0.25);

    // 2. Clamped ACK flags desync
    const seq2 = await manager.sendControl({ type: 'set_param', key: 'temp', value: 9.0 });
    manager.handleLine(
      JSON.stringify({
        type: 'param_ack',
        seq: seq2,
        key: 'temp',
        requested: 9.0,
        applied: 5.0,
        clamped: true,
        mode: 'raw',
        temp: 5.0,
      }),
      'stdout'
    );
    assert.strictEqual(syncEvents[syncEvents.length - 1].state, 'desync', 'Clamped ACK flags desync');
    assert.strictEqual(syncEvents[syncEvents.length - 1].reason, 'clamped');

    // 3. Missing ACK triggers DESYNC on timeout
    const seq3 = await manager.sendControl({ type: 'set_param', key: 'temp', value: 0.4 });
    assert.strictEqual(syncEvents[syncEvents.length - 1].state, 'pending');
    await new Promise((r) => setTimeout(r, 140));
    const timeoutEvt = syncEvents[syncEvents.length - 1];
    assert.strictEqual(timeoutEvt.state, 'desync', 'Missing ACK must trigger desync on timeout');
    assert.strictEqual(timeoutEvt.reason, 'ack_timeout');
    assert.strictEqual(timeoutEvt.seq, seq3);

    const logDir = manager.getDiagDir();
    manager.activeProc = null;
    manager.endDiagSession(0);
    unsubSync();

    // Verify all 4 diagnostic files exist and contain expected records
    assert.ok(fs.existsSync(path.join(logDir, 'engine_raw.ndjson')), 'engine_raw.ndjson created');
    assert.ok(fs.existsSync(path.join(logDir, 'ui_tx.ndjson')), 'ui_tx.ndjson created');
    assert.ok(fs.existsSync(path.join(logDir, 'acks_and_drift.ndjson')), 'acks_and_drift.ndjson created');
    assert.ok(fs.existsSync(path.join(logDir, 'summary.json')), 'summary.json created');
    const summary = JSON.parse(fs.readFileSync(path.join(logDir, 'summary.json'), 'utf8'));
    assert.strictEqual(summary.desyncCount, 2, 'Summary records clamped + timeout desyncs');
    assert.strictEqual(summary.effectiveConfig.temp, 5.0);
    assert.ok(manager.readDiagTail(logDir, 20).includes('ack_timeout'), 'readDiagTail returns drift tail');
    assert.strictEqual(manager.isPathInsideDiagRoot(path.resolve(tmpDiagRoot, '..')), false, 'Blocks path traversal');

    // Verify live --status probe against compiled core/app.exe
    const status = await manager.queryStatus();
    assert.ok(status && status.type === 'status', 'Live --status probe returned valid status JSON');
    assert.ok(typeof status.device === 'string' && status.device.length > 0, 'Status includes real GPU device');
    assert.ok(status.vram_total_mb > 0, 'Status includes real VRAM total');

    // Regression: if a %TEMP% unpacked coreDir loses app.exe/test.exe, recover dynamically via workspaceDir
    const missingTempCore = path.join(os.tmpdir(), 'axiom_missing_temp_core', 'resources', 'core');
    const resilient = new AxiomProcessManager({ coreDir: missingTempCore });
    const recoveredApp = resilient.resolveExecutable('--bulk');
    const recoveredTest = resilient.resolveExecutable('--test');
    assert.ok(fs.existsSync(recoveredApp), `Expected fallback app.exe to exist: ${recoveredApp}`);
    assert.ok(fs.existsSync(recoveredTest), `Expected fallback test.exe to exist: ${recoveredTest}`);

    unsub();
    console.log(
      `[PASS] AxiomProcessManager bridge & Echo-ACK/diag verified (GPU: ${status.device}, ${status.arch}, ${status.vram_free_mb}/${status.vram_total_mb} MiB free)`
    );
  } finally {
    fs.rmSync(tmpDiagRoot, { recursive: true, force: true });
  }
}

runBridgeTests().catch((err) => {
  console.error('[FAIL] Bridge test failed:', err);
  process.exit(1);
});
