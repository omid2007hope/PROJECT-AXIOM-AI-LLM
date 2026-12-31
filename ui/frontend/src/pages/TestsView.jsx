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

import { useEffect, useRef } from 'react';
import { TEST_SUITE_NAMES } from '../lib/axiomBridge';

const STATUS_STYLE = {
  pass: {
    card: 'border-emerald-500/30',
    badge: 'bg-emerald-500/15 text-emerald-400 border-emerald-500/35',
    label: 'PASS',
  },
  fail: {
    card: 'border-rose-500/40',
    badge: 'bg-rose-500/15 text-rose-400 border-rose-500/35',
    label: 'FAIL',
  },
  running: {
    card: 'border-sky-500/45',
    badge: 'bg-sky-500/15 text-sky-300 border-sky-500/35 animate-pulse',
    label: 'RUNNING',
  },
  idle: {
    card: 'border-slate-800',
    badge: 'bg-slate-800/80 text-slate-400 border-slate-700',
    label: 'IDLE',
  },
};

export function TestsView({
  runningMode,
  bridgeConnected,
  suiteStates,
  testLogs,
  onRunTests,
  onStop,
}) {
  const isTesting = runningMode === '--test';
  const passedCount = TEST_SUITE_NAMES.filter((s) => suiteStates[s]?.status === 'pass').length;
  const failedCount = TEST_SUITE_NAMES.filter((s) => suiteStates[s]?.status === 'fail').length;
  const totalAssertionsPassed = TEST_SUITE_NAMES.reduce(
    (sum, s) => sum + (suiteStates[s]?.passed || 0),
    0
  );
  const logContainerRef = useRef(null);

  useEffect(() => {
    if (logContainerRef.current) {
      logContainerRef.current.scrollTop = logContainerRef.current.scrollHeight;
    }
  }, [testLogs]);

  return (
    <section className="space-y-4">
      <div className="glass-panel rounded-xl p-5 space-y-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div>
            <h2 className="font-display text-sm md:text-base font-bold uppercase tracking-wider text-slate-100">
              Automated Test Suites (--test)
            </h2>
            <p className="text-xs text-slate-400 mt-0.5">
              11 C++23 suites (<span className="font-mono text-slate-300">core/test.exe</span>) + 2
              CUDA kernel suites (<span className="font-mono text-slate-300">test_loss.exe</span>,{' '}
              <span className="font-mono text-slate-300">test_forward_backward.exe</span>)
              {totalAssertionsPassed > 0 && (
                <span className="font-mono text-emerald-400">
                  {' '}
                  • {totalAssertionsPassed.toLocaleString()} assertions passed
                </span>
              )}
            </p>
          </div>

          <div className="flex items-center gap-2">
            <span
              className={`px-2.5 py-1 rounded-md border text-xs font-mono font-bold tabular-nums ${
                failedCount > 0
                  ? 'bg-rose-500/15 border-rose-500/35 text-rose-400'
                  : passedCount === TEST_SUITE_NAMES.length
                    ? 'bg-emerald-500/15 border-emerald-500/35 text-emerald-400'
                    : 'bg-slate-800/80 border-slate-700 text-slate-300'
              }`}
            >
              {passedCount}/{TEST_SUITE_NAMES.length}{' '}
              {failedCount > 0 ? `(${failedCount} FAIL)` : passedCount === TEST_SUITE_NAMES.length ? 'GREEN' : 'READY'}
            </span>

            {!isTesting ? (
              <button
                type="button"
                disabled={!bridgeConnected || runningMode !== null}
                onClick={onRunTests}
                className="px-3.5 py-1.5 rounded-lg bg-sky-500 hover:bg-sky-400 disabled:opacity-40 disabled:cursor-not-allowed text-slate-950 text-xs font-mono font-semibold transition cursor-pointer"
              >
                Run All {TEST_SUITE_NAMES.length} Suites
              </button>
            ) : (
              <button
                type="button"
                onClick={onStop}
                className="px-3.5 py-1.5 rounded-lg bg-rose-500/15 hover:bg-rose-500/25 text-rose-300 border border-rose-500/35 text-xs font-mono font-semibold transition cursor-pointer"
              >
                Abort Tests
              </button>
            )}
          </div>
        </div>

        <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-3 gap-3 tabular-nums">
          {TEST_SUITE_NAMES.map((suiteName) => {
            const state = suiteStates[suiteName] || { status: 'idle', passed: null, failed: null };
            const style = STATUS_STYLE[state.status] || STATUS_STYLE.idle;
            const detail =
              typeof state.passed === 'number'
                ? `${state.passed} passed, ${state.failed ?? 0} failed`
                : 'AXIOM_TEST_RUNNER';

            return (
              <div
                key={suiteName}
                className={`p-3.5 rounded-xl bg-[#0a101b] border flex items-center justify-between gap-2 transition-colors ${style.card}`}
              >
                <div className="min-w-0">
                  <div className="font-mono text-xs font-semibold text-slate-100 truncate">
                    {suiteName}()
                  </div>
                  <div className="text-[10px] font-mono text-slate-500 mt-0.5 truncate">
                    {detail}
                  </div>
                </div>
                <span
                  className={`px-2 py-0.5 rounded font-mono text-[10px] font-bold border shrink-0 ${style.badge}`}
                >
                  {style.label}
                </span>
              </div>
            );
          })}
        </div>

        {testLogs.length > 0 && (
          <div
            ref={logContainerRef}
            className="bg-[#070b12] border border-[#1a2639] rounded-xl p-3 font-mono text-xs h-[180px] overflow-y-auto scrollbar-thin space-y-1"
          >
            {testLogs.map((entry) => (
              <div
                key={entry.id}
                className={
                  entry.level === 'error'
                    ? 'text-rose-400'
                    : entry.level === 'ok'
                      ? 'text-emerald-400'
                      : 'text-slate-300'
                }
              >
                {entry.text}
              </div>
            ))}
          </div>
        )}
      </div>
    </section>
  );
}
