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

import { useState } from 'react';
import { axiomBridge } from '../lib/axiomBridge';

const SYNC_STYLES = {
  synced: {
    pill: 'bg-emerald-500/15 border-emerald-500/40 text-emerald-300',
    dot: 'bg-emerald-400',
    label: 'SYNCED',
  },
  pending: {
    pill: 'bg-amber-500/15 border-amber-500/40 text-amber-300',
    dot: 'bg-amber-400 animate-pulse',
    label: 'PENDING',
  },
  desync: {
    pill: 'bg-rose-500/15 border-rose-500/45 text-rose-300',
    dot: 'bg-rose-400 animate-pulse',
    label: 'DESYNC',
  },
  idle: {
    pill: 'bg-slate-800/80 border-slate-700 text-slate-400',
    dot: 'bg-slate-500',
    label: 'STANDBY',
  },
};

export function DiagStrip({ mode, diagState, status, latestStep, bestValLoss }) {
  const [copied, setCopied] = useState(false);

  const syncTone = SYNC_STYLES[diagState.syncState] || SYNC_STYLES.idle;
  const eff = diagState.effectiveParams || {};
  const latestAlert =
    diagState.alerts && diagState.alerts.length > 0
      ? diagState.alerts[diagState.alerts.length - 1]
      : null;

  const handleOpenLogs = async () => {
    if (!diagState.logDir) return;
    await axiomBridge.openDiagFolder(diagState.logDir).catch(() => {});
  };

  const handleCopyTail = async () => {
    if (!diagState.logDir) return;
    try {
      const text = await axiomBridge.getDiagTail(diagState.logDir, 50);
      if (text && navigator.clipboard?.writeText) {
        await navigator.clipboard.writeText(text);
        setCopied(true);
        setTimeout(() => setCopied(false), 1600);
      }
    } catch {
      // Clipboard unavailable
    }
  };

  return (
    <div className="glass-panel rounded-xl px-3.5 py-2.5 flex flex-wrap items-center justify-between gap-2.5 text-[11px] font-mono tabular-nums">
      <div className="flex flex-wrap items-center gap-2.5 min-w-0">
        <span
          className={`inline-flex items-center gap-1.5 px-2 py-0.5 rounded border font-semibold ${syncTone.pill}`}
          title={
            diagState.syncState === 'desync'
              ? `Desync (${diagState.syncReason || 'mismatch'}) seq=${diagState.lastSeq ?? '—'}`
              : `Control bus ${syncTone.label} (seq=${diagState.lastSeq ?? 0})`
          }
        >
          <span className={`w-1.5 h-1.5 rounded-full ${syncTone.dot}`} />
          {syncTone.label}
          {diagState.syncState === 'desync' && diagState.syncReason ? (
            <span className="text-[10px] opacity-85">({diagState.syncReason})</span>
          ) : null}
        </span>

        {mode === 'chat' ? (
          <div className="flex flex-wrap items-center gap-2 text-slate-300">
            <span className="text-slate-500">ACK:</span>
            <span>
              mode=<span className="text-sky-300">{eff.mode ?? '—'}</span>
            </span>
            <span>
              temp=<span className="text-sky-300">{typeof eff.temp === 'number' ? eff.temp.toFixed(2) : '—'}</span>
            </span>
            <span>
              rep=<span className="text-sky-300">{typeof eff.rep === 'number' ? eff.rep.toFixed(2) : '—'}</span>
            </span>
            <span>
              k=<span className="text-sky-300">{typeof eff.topk === 'number' ? eff.topk : '—'}</span>
            </span>
            <span>
              p=<span className="text-sky-300">{typeof eff.topp === 'number' ? eff.topp.toFixed(2) : '—'}</span>
            </span>
            <span>
              max=<span className="text-sky-300">{typeof eff.max === 'number' ? eff.max : '—'}</span>
            </span>
          </div>
        ) : (
          <div className="flex flex-wrap items-center gap-2 text-slate-300">
            <span className="text-slate-500">ENGINE:</span>
            <span>
              lr=
              <span className="text-amber-300">
                {typeof latestStep?.lr === 'number'
                  ? latestStep.lr.toExponential(2)
                  : status?.lr
                    ? Number(status.lr).toExponential(2)
                    : '—'}
              </span>
            </span>
            <span>
              accum=<span className="text-sky-300">{status?.grad_accum ?? '—'}</span>
            </span>
            <span>
              best_val=
              <span className="text-amber-300">
                {typeof bestValLoss === 'number' ? bestValLoss.toFixed(4) : '—'}
              </span>
            </span>
          </div>
        )}
      </div>

      <div className="flex flex-wrap items-center gap-2">
        <span
          className={`px-1.5 py-0.5 rounded border ${
            diagState.ffdCount > 0
              ? 'bg-amber-500/15 border-amber-500/40 text-amber-300'
              : 'bg-slate-900/80 border-slate-800 text-slate-400'
          }`}
          title="UTF-8 replacement character (U+FFFD) hits"
        >
          FFD:{diagState.ffdCount}
        </span>
        <span
          className={`px-1.5 py-0.5 rounded border ${
            diagState.capHits > 0 && diagState.eosStops === 0
              ? 'bg-amber-500/15 border-amber-500/40 text-amber-300'
              : 'bg-slate-900/80 border-slate-800 text-slate-400'
          }`}
          title="Clean EOS/stop completions vs max_tokens cap hits"
        >
          EOS:{diagState.eosStops}/{diagState.eosStops + diagState.capHits}
        </span>
        <span
          className={`px-1.5 py-0.5 rounded border ${
            diagState.errCount > 0
              ? 'bg-rose-500/15 border-rose-500/40 text-rose-300'
              : 'bg-slate-900/80 border-slate-800 text-slate-400'
          }`}
          title="Stderr lines, parse failures, and diagnostic alerts"
        >
          ERR:{diagState.errCount}
        </span>

        {latestAlert && (
          <span
            className="px-2 py-0.5 rounded border bg-amber-500/15 border-amber-500/40 text-amber-200 max-w-[220px] truncate"
            title={latestAlert.message || latestAlert.code}
          >
            ! {latestAlert.code}
          </span>
        )}

        <button
          type="button"
          disabled={!diagState.logDir}
          onClick={handleOpenLogs}
          className="px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 disabled:opacity-40 disabled:cursor-not-allowed text-slate-200 border border-slate-700 transition cursor-pointer"
        >
          Open Log Folder
        </button>
        <button
          type="button"
          disabled={!diagState.logDir}
          onClick={handleCopyTail}
          className="px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 disabled:opacity-40 disabled:cursor-not-allowed text-sky-300 border border-slate-700 transition cursor-pointer"
        >
          {copied ? 'Copied!' : 'Copy Last 50 Lines'}
        </button>
      </div>
    </div>
  );
}
