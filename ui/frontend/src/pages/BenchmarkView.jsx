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

export function BenchmarkView({
  runningMode,
  bridgeConnected,
  status,
  benchResults,
  benchLogs,
  onRunBenchmark,
  onStop,
}) {
  const isBenchRunning = runningMode === '--benchmark';
  const s1 = benchResults.stage1;
  const s2 = benchResults.stage2;
  const s3 = benchResults.stage3;
  const logContainerRef = useRef(null);

  useEffect(() => {
    if (logContainerRef.current) {
      logContainerRef.current.scrollTop = logContainerRef.current.scrollHeight;
    }
  }, [benchLogs]);

  const stabilityPct = s3?.stability_pct ?? 0;
  const mfuPct = s3?.mfu ?? 0;
  const bwPct = s3?.bw_pct ?? s2?.bw_pct ?? 0;

  return (
    <section className="space-y-4">
      <div className="glass-panel rounded-xl p-5 space-y-5">
        <div className="flex flex-wrap items-center justify-between gap-2">
          <div>
            <h2 className="font-display text-sm md:text-base font-bold uppercase tracking-wider text-slate-100">
              Hardware Benchmark &amp; Saturation Sweep Dashboard
            </h2>
            <p className="text-xs text-slate-400 mt-0.5 font-mono tabular-nums">
              {status?.device || 'CUDA GPU'} • {status?.arch || 'sm_??'} •{' '}
              {status?.vram_total_mb
                ? `${(status.vram_total_mb / 1024).toFixed(1)} GB VRAM`
                : 'VRAM —'}{' '}
              • Peak {status?.peak_bw_gbs ?? '—'} GB/s • {status?.peak_tflops ?? '—'} TFLOPs
            </p>
          </div>

          {!isBenchRunning ? (
            <button
              type="button"
              disabled={!bridgeConnected || runningMode !== null}
              onClick={onRunBenchmark}
              className="px-3.5 py-1.5 rounded-lg bg-sky-500 hover:bg-sky-400 disabled:opacity-40 disabled:cursor-not-allowed text-slate-950 text-xs font-mono font-semibold transition cursor-pointer"
            >
              Run Saturation Sweep
            </button>
          ) : (
            <button
              type="button"
              onClick={onStop}
              className="px-3.5 py-1.5 rounded-lg bg-rose-500/15 hover:bg-rose-500/25 text-rose-300 border border-rose-500/35 text-xs font-mono font-semibold transition cursor-pointer"
            >
              Abort Sweep
            </button>
          )}
        </div>

        <div className="space-y-3 tabular-nums">
          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
            <div>
              <div className="text-xs font-mono text-sky-400">STAGE 1 / 3</div>
              <div className="text-sm font-semibold text-slate-100">
                Micro-Dispatch Latency &amp; KV-Cached Decode Profile
              </div>
              <div className="text-xs text-slate-400">
                {s1 ? `${s1.passes} hardware-timed KV-cached decode steps` : '100 forward decode passes after 10 warmup passes'}
              </div>
            </div>
            <div className="flex items-center gap-6 font-mono text-right">
              <div>
                <div className="text-lg font-bold text-white">
                  {s1 ? `${s1.ttft_ms.toFixed(1)} ms` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">prefill TTFT</div>
              </div>
              <div>
                <div className="text-lg font-bold text-sky-400">
                  {s1 ? `${s1.tok_s.toFixed(1)} tok/s` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">
                  {s1 ? `${s1.latency_ms.toFixed(2)} ms/tok` : 'decode throughput'}
                </div>
              </div>
            </div>
          </div>

          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
            <div>
              <div className="text-xs font-mono text-emerald-400">STAGE 2 / 3</div>
              <div className="text-sm font-semibold text-slate-100">
                High-Capacity VRAM Allocation &amp; Memory Bus Saturation
              </div>
              <div className="text-xs text-slate-400">
                {s2
                  ? `Verified ${s2.alloc_gb.toFixed(2)} GB tensor sweep (${s2.headroom_gb.toFixed(2)} GB OS headroom preserved)`
                  : 'Dynamic VRAM stress test with 2.0 GB OS headroom'}
              </div>
            </div>
            <div className="flex items-center gap-6 font-mono text-right">
              <div>
                <div className="text-lg font-bold text-white">
                  {s2 ? `${s2.alloc_gb.toFixed(2)} GB` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">allocated</div>
              </div>
              <div>
                <div className="text-lg font-bold text-emerald-400">
                  {s2 ? `${s2.bw_gbs.toFixed(1)} GB/s` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">
                  {s2 ? `${s2.bw_pct.toFixed(1)}% bus` : 'streaming bandwidth'}
                </div>
              </div>
            </div>
          </div>

          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
            <div>
              <div className="text-xs font-mono text-amber-400">STAGE 3 / 3</div>
              <div className="text-sm font-semibold text-slate-100">
                CUTLASS Tensor Core Saturation Sweep
              </div>
              <div className="text-xs text-slate-400">
                M={s3?.m ?? 2048}, N={s3?.n ?? 4096}, K={s3?.k ?? 4096} •{' '}
                {(s3?.iters ?? 1000).toLocaleString()} sustained sweeps
                {s3 ? ` • ${s3.sweep_ms.toFixed(2)} ms/sweep` : ''}
              </div>
            </div>
            <div className="flex items-center gap-6 font-mono text-right">
              <div>
                <div className="text-lg font-bold text-white">
                  {s3 ? `${s3.tflops.toFixed(1)}` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">TFLOPs achieved</div>
              </div>
              <div>
                <div className="text-lg font-bold text-amber-400">
                  {s3 ? `${s3.mfu.toFixed(1)}%` : '—'}
                </div>
                <div className="text-[10px] text-slate-400">Peak MFU</div>
              </div>
            </div>
          </div>
        </div>

        <div className="grid grid-cols-1 md:grid-cols-3 gap-4 tabular-nums">
          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 space-y-2">
            <div className="flex justify-between text-xs font-mono">
              <span className="text-slate-400">P0 Clock Stability</span>
              <span className="text-emerald-400">
                {s3 ? `${stabilityPct.toFixed(1)}%` : '—'}
              </span>
            </div>
            <div className="w-full h-2.5 bg-slate-900 rounded-full overflow-hidden">
              <div
                className="h-full bg-gradient-to-r from-emerald-500 to-teal-300 transition-all duration-500"
                style={{ width: `${Math.min(100, stabilityPct)}%` }}
              />
            </div>
          </div>

          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 space-y-2">
            <div className="flex justify-between text-xs font-mono">
              <span className="text-slate-400">Tensor Core MFU</span>
              <span className="text-sky-400">{s3 ? `${mfuPct.toFixed(1)}%` : '—'}</span>
            </div>
            <div className="w-full h-2.5 bg-slate-900 rounded-full overflow-hidden">
              <div
                className="h-full bg-gradient-to-r from-sky-500 to-cyan-300 transition-all duration-500"
                style={{ width: `${Math.min(100, mfuPct)}%` }}
              />
            </div>
          </div>

          <div className="p-4 rounded-xl bg-[#0a101b] border border-slate-800 space-y-2">
            <div className="flex justify-between text-xs font-mono">
              <span className="text-slate-400">Memory Bus Saturation</span>
              <span className="text-amber-400">
                {s2 || s3 ? `${bwPct.toFixed(1)}%` : '—'}
              </span>
            </div>
            <div className="w-full h-2.5 bg-slate-900 rounded-full overflow-hidden">
              <div
                className="h-full bg-gradient-to-r from-sky-400 via-amber-400 to-rose-400 transition-all duration-500"
                style={{ width: `${Math.min(100, bwPct)}%` }}
              />
            </div>
          </div>
        </div>

        {benchLogs.length > 0 && (
          <div
            ref={logContainerRef}
            className="bg-[#070b12] border border-[#1a2639] rounded-xl p-3 font-mono text-xs h-[150px] overflow-y-auto scrollbar-thin space-y-1"
          >
            {benchLogs.map((entry) => (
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
