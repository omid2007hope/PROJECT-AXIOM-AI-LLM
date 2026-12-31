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

import { formatDuration } from '../lib/axiomBridge';

const SESSION_LABELS = {
  bulk: 'BULK TRAINING',
  chat: 'INTERACTIVE CHAT ENGINE',
  benchmark: 'HARDWARE SATURATION BENCHMARK',
  tests: 'AUTOMATED TEST SUITES',
};

export function HeaderBar({
  activeTab,
  runningMode,
  bridgeConnected,
  status,
  latestStep,
  chatMetrics,
  testProgressPct,
  completedSuites,
  passedSuites,
  failedSuites,
  totalSuites,
  benchStage,
  lastExitCode,
}) {
  const isRunning = runningMode !== null;
  const archLabel = status?.arch || 'sm_??';

  const kvUsed = chatMetrics?.cachedPrefix ?? status?.cached_prefix ?? 0;
  const kvCap = chatMetrics?.cacheCapacity ?? status?.cache_capacity ?? status?.context_window ?? 1024;
  const kvPct = kvCap > 0 ? Math.min(100, (kvUsed / kvCap) * 100) : 0;

  let progressPct = 0;
  let progressLabel = null;
  let metaLine = 'Engine standby • Select a mode to launch core/app.exe';
  let latchedStatus = null;

  if (runningMode === '--bulk' || (activeTab === 'bulk' && latestStep)) {
    if (latestStep && latestStep.max_steps > 0) {
      progressPct = Math.min(100, (latestStep.step / latestStep.max_steps) * 100);
      metaLine = `Step ${latestStep.step.toLocaleString()} / ${latestStep.max_steps.toLocaleString()} • Epoch ${latestStep.epoch}/${latestStep.total_epochs} • Elapsed: ${formatDuration(latestStep.elapsed_s)} • ETA: ${formatDuration(latestStep.eta_s)}`;
      if (!isRunning && latestStep.step >= latestStep.max_steps) {
        latchedStatus = 'COMPLETE';
      }
    } else if (runningMode === '--bulk') {
      metaLine = 'Ingesting corpus & initializing BF16 Tensor Core graph...';
    }
  } else if (runningMode === '--chat' || (activeTab === 'chat' && kvUsed > 0)) {
    progressPct = kvPct;
    progressLabel = `KV ${kvPct.toFixed(1)}%`;
    const layerTag = status?.layers ? `${status.layers}L D=${status.dim}` : 'Transformer';
    const vocabTag = status?.active_vocab
      ? `Vocab: ${status.active_vocab.toLocaleString()}`
      : status?.vocab_size
        ? `Vocab: ${status.vocab_size.toLocaleString()}`
        : 'Vocab: —';
    metaLine = `Weights: ${status?.weights_file || 'weights.axiom'} • ${layerTag} • ${vocabTag} • KV: ${kvUsed.toLocaleString()} / ${kvCap.toLocaleString()}`;
  } else if (runningMode === '--benchmark' || (activeTab === 'benchmark' && benchStage > 0)) {
    progressPct = Math.min(100, (benchStage / 3) * 100);
    if (runningMode === '--benchmark') {
      metaLine = `Running Stage ${Math.min(3, benchStage + 1)} / 3 on ${status?.device || 'CUDA GPU'}...`;
    } else {
      latchedStatus = benchStage >= 3 ? 'COMPLETE' : 'PARTIAL';
      metaLine = `Benchmark finished (${benchStage}/3 stages) on ${status?.device || 'CUDA GPU'} • ${status?.vram_free_mb?.toLocaleString() ?? '—'} / ${status?.vram_total_mb?.toLocaleString() ?? '—'} MiB VRAM free`;
    }
  } else if (runningMode === '--test' || (activeTab === 'tests' && completedSuites > 0)) {
    progressPct = testProgressPct;
    if (runningMode === '--test') {
      metaLine = `Executing native C++23 / CUDA verification suites (${completedSuites}/${totalSuites})...`;
    } else {
      latchedStatus = failedSuites > 0 ? 'FAILED' : passedSuites === totalSuites ? 'PASSED' : 'COMPLETE';
      metaLine = `Verification complete: ${passedSuites}/${totalSuites} passed${failedSuites > 0 ? ` • ${failedSuites} failed` : ' (100% GREEN)'}`;
    }
  } else if (status?.device) {
    metaLine = `${status.device} • ${status.vram_free_mb?.toLocaleString() ?? '—'} / ${status.vram_total_mb?.toLocaleString() ?? '—'} MiB VRAM free`;
  }

  const stateTitle = isRunning
    ? `SESSION: ${SESSION_LABELS[activeTab] || 'ENGINE'} RUNNING`
    : lastExitCode && lastExitCode !== 0
      ? `SESSION: EXITED WITH CODE ${lastExitCode}`
      : latchedStatus
        ? `SESSION: ${SESSION_LABELS[activeTab] || 'ENGINE'} ${latchedStatus}`
        : `SESSION: ${SESSION_LABELS[activeTab] || 'STANDBY'} READY`;

  const badgeTone = !bridgeConnected
    ? {
        box: 'bg-amber-500/10 border-amber-500/35',
        dot: 'bg-amber-400',
        label: 'BROWSER',
        sub: 'NO HOST',
        text: 'text-amber-300',
      }
    : isRunning
      ? {
          box: 'bg-emerald-500/10 border-emerald-500/40',
          dot: 'bg-emerald-400 animate-pulse',
          label: 'LIVE',
          sub: 'ACTIVE',
          text: 'text-emerald-400',
        }
      : latchedStatus === 'FAILED'
        ? {
            box: 'bg-rose-500/10 border-rose-500/40',
            dot: 'bg-rose-400',
            label: 'FAILED',
            sub: 'ERROR',
            text: 'text-rose-400',
          }
        : latchedStatus === 'PASSED' || latchedStatus === 'COMPLETE'
          ? {
              box: 'bg-emerald-500/10 border-emerald-500/35',
              dot: 'bg-emerald-400',
              label: latchedStatus === 'PASSED' ? 'PASS' : 'DONE',
              sub: latchedStatus,
              text: 'text-emerald-400',
            }
          : {
              box: 'bg-sky-500/10 border-sky-500/30',
              dot: 'bg-sky-400',
              label: 'READY',
              sub: 'IDLE',
              text: 'text-sky-300',
            };

  return (
    <header className="grid grid-cols-1 lg:grid-cols-12 gap-4">
      <div className="lg:col-span-5 glass-panel rounded-xl p-4 flex items-center gap-4">
        <div className="shrink-0 w-14 h-14 rounded-lg bg-sky-500/10 border border-sky-500/30 flex items-center justify-center shadow-[0_0_20px_rgba(56,189,248,0.12)]">
          <svg
            className="w-8 h-8 text-sky-400"
            viewBox="0 0 24 24"
            fill="none"
            stroke="currentColor"
            strokeWidth="1.5"
            aria-hidden="true"
          >
            <path d="M12 2L20 6.5V17.5L12 22L4 17.5V6.5L12 2Z" />
            <path d="M12 2V22M4 6.5L20 17.5M20 6.5L4 17.5" strokeOpacity="0.55" />
            <circle cx="12" cy="12" r="2.2" fill="currentColor" />
            <circle cx="12" cy="2" r="1.2" fill="currentColor" />
            <circle cx="20" cy="6.5" r="1.2" fill="currentColor" />
            <circle cx="20" cy="17.5" r="1.2" fill="currentColor" />
            <circle cx="12" cy="22" r="1.2" fill="currentColor" />
            <circle cx="4" cy="17.5" r="1.2" fill="currentColor" />
            <circle cx="4" cy="6.5" r="1.2" fill="currentColor" />
          </svg>
        </div>

        <div className="min-w-0">
          <div className="flex items-center gap-2">
            <h1 className="font-display text-lg md:text-xl font-bold tracking-wider text-sky-400 truncate">
              AXIOM // ORCHESTRATOR
            </h1>
            <span className="text-[10px] font-mono px-1.5 py-0.5 rounded bg-slate-800/90 text-slate-300 border border-slate-700 shrink-0">
              v1.0.0
            </span>
          </div>
          <p className="text-[11px] text-slate-300/90 mt-0.5 truncate">
            C++23 • CUDA • Causal Transformer • CUTLASS Tensor Cores
          </p>
          <p className="text-[10px] text-slate-500 font-mono truncate">
            LicenseRef-Axiom-Proprietary-2.0 • © 2026 Omid Teimory
          </p>
        </div>
      </div>

      <div className="lg:col-span-7 glass-panel rounded-xl p-4 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
        <div className="flex items-center gap-3.5 min-w-0">
          <div className={`px-3 py-2 rounded-lg border text-center shrink-0 min-w-[78px] ${badgeTone.box}`}>
            <div className="flex items-center justify-center gap-1.5">
              <span className={`w-2 h-2 rounded-full ${badgeTone.dot}`} />
              <span className={`text-[10px] font-mono font-semibold ${badgeTone.text}`}>
                {badgeTone.label}
              </span>
            </div>
            <div className="text-sm font-bold font-mono text-white leading-tight mt-0.5 tabular-nums">
              {archLabel}
            </div>
            <div className="text-[9px] text-slate-300/80 uppercase tracking-wider">
              {badgeTone.sub}
            </div>
          </div>

          <div className="min-w-0">
            <div className="text-[11px] font-mono text-slate-400 truncate">
              core/src/main.cpp &gt; optimizer.hpp &gt; ai.hpp
            </div>
            <div className="font-display text-sm md:text-base font-bold text-sky-400 tracking-wide truncate">
              {stateTitle}
            </div>
            <div className="text-xs font-mono text-slate-300 mt-0.5 truncate tabular-nums">
              {metaLine}
            </div>
          </div>
        </div>

        <div className="sm:text-right shrink-0 min-w-[138px]">
          <div className="text-sm font-mono font-bold text-sky-400 tabular-nums">
            {progressLabel || `${progressPct.toFixed(1)}%`}
          </div>
          <div className="w-full sm:w-36 h-2.5 bg-slate-900 rounded-full overflow-hidden border border-slate-700/80 mt-1">
            <div
              className={`h-full rounded-full transition-all duration-300 ${
                isRunning
                  ? 'progress-stripes'
                  : latchedStatus === 'FAILED'
                    ? 'bg-rose-500/80'
                    : latchedStatus === 'PASSED' || latchedStatus === 'COMPLETE'
                      ? 'bg-emerald-400'
                      : 'bg-sky-500/70'
              }`}
              style={{ width: `${Math.max(0, Math.min(100, progressPct))}%` }}
            />
          </div>
        </div>
      </div>
    </header>
  );
}
