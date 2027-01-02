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

import { formatBytes, formatCompactNumber } from '../lib/axiomBridge';

const NAV_ITEMS = [
  { id: 'bulk', label: 'Bulk Training', flag: '--bulk' },
  { id: 'chat', label: 'Chat & Inference', flag: '--chat' },
  { id: 'benchmark', label: 'Hardware Benchmark', flag: '--benchmark' },
  { id: 'tests', label: 'Test Suites', flag: '--test' },
];

export function Sidebar({
  activeTab,
  onSelectTab,
  runningMode,
  status,
  latestStep,
  benchResults,
  passedSuites,
  totalSuites,
  onRefreshStatus,
}) {
  const vramTotal = status?.vram_total_mb || latestStep?.vram_total_mb || 0;
  const vramFree =
    typeof status?.vram_free_mb === 'number'
      ? status.vram_free_mb
      : (latestStep?.vram_free_mb ?? 0);
  const vramUsed = Math.max(0, vramTotal - vramFree);
  const vramPct = vramTotal > 0 ? Math.min(100, (vramUsed / vramTotal) * 100) : 0;

  const ramTotal = status?.ram_total_mb || 0;
  const ramFree = typeof status?.ram_free_mb === 'number' ? status.ram_free_mb : 0;
  const ramUsed = Math.max(0, ramTotal - ramFree);
  const ramPct = ramTotal > 0 ? Math.min(100, (ramUsed / ramTotal) * 100) : 0;

  const isMha =
    typeof status?.heads === 'number' &&
    typeof status?.kv_heads === 'number' &&
    status.heads === status.kv_heads;
  const archLabel = isMha ? 'Causal Transformer (MHA)' : 'Causal GQA Transformer';
  const benchDone = Boolean(benchResults?.stage3);

  return (
    <aside className="lg:col-span-3 space-y-4">
      <div className="glass-panel rounded-xl p-3 space-y-1.5">
        <div className="text-[10px] font-mono uppercase tracking-widest text-slate-500 px-2 pb-1">
          Execution Mode
        </div>
        {NAV_ITEMS.map((item) => {
          const isActive = activeTab === item.id;
          const isModeRunning = runningMode === item.flag;
          const badgeText =
            item.id === 'tests' && passedSuites > 0
              ? `${passedSuites}/${totalSuites}`
              : item.id === 'benchmark' && benchDone
                ? `${benchResults.stage3.tflops.toFixed(0)} TF`
                : item.flag;

          return (
            <button
              key={item.id}
              type="button"
              onClick={() => onSelectTab(item.id)}
              className={`w-full text-left px-3 py-2.5 rounded-lg flex items-center justify-between transition-all cursor-pointer ${
                isActive
                  ? 'glass-panel-active text-sky-300'
                  : 'hover:bg-slate-800/70 text-slate-300 border border-transparent'
              }`}
            >
              <span className="flex items-center gap-2.5 font-medium text-sm">
                <span
                  className={`w-2.5 h-2.5 rounded-full transition-colors ${
                    isModeRunning
                      ? 'bg-emerald-400 shadow-[0_0_8px_#10b981] animate-pulse'
                      : isActive
                        ? 'bg-sky-400 shadow-[0_0_8px_#38bdf8]'
                        : (item.id === 'tests' && passedSuites === totalSuites) ||
                            (item.id === 'benchmark' && benchDone)
                          ? 'bg-emerald-500'
                          : 'bg-slate-600'
                  }`}
                />
                {item.label}
              </span>
              <span
                className={`text-[10px] font-mono tabular-nums ${
                  isModeRunning || (item.id === 'benchmark' && benchDone)
                    ? 'text-emerald-400 font-semibold'
                    : isActive
                      ? 'text-sky-300/90'
                      : 'text-slate-500'
                }`}
              >
                {badgeText}
              </span>
            </button>
          );
        })}
      </div>

      <div className="glass-panel rounded-xl p-4 space-y-3">
        <h2 className="text-xs font-bold uppercase tracking-wider text-slate-200 border-b border-slate-800 pb-2">
          Dataset &amp; Ocean
        </h2>
        <div className="space-y-1.5 text-xs tabular-nums">
          <div className="flex justify-between gap-2">
            <span className="text-slate-400">Asset Folder</span>
            <span className="font-mono text-slate-200 truncate">{status?.asset_dir || 'asset_sample/'}</span>
          </div>
          <div className="flex justify-between gap-2">
            <span className="text-slate-400">Asset Files</span>
            <span className="font-mono text-slate-200">
              {typeof status?.asset_files === 'number' ? status.asset_files.toLocaleString() : '—'}
            </span>
          </div>
          <div className="flex justify-between gap-2">
            <span className="text-slate-400">Corpus Size</span>
            <span className="font-mono text-slate-300">{formatBytes(status?.asset_bytes)}</span>
          </div>
          <div className="flex justify-between gap-2">
            <span className="text-slate-400">Tokens Ingested</span>
            <span className="font-mono text-sky-400">
              {formatCompactNumber(status?.ingested_tokens)}
            </span>
          </div>
          <div className="flex justify-between gap-2">
            <span className="text-slate-400">Ocean Buffer</span>
            <span className="font-mono text-slate-300">
              {status?.ocean_bytes > 0 ? formatBytes(status.ocean_bytes) : 'On-demand'}
            </span>
          </div>
        </div>
      </div>

      <div className="glass-panel rounded-xl p-4 space-y-3">
        <h2 className="text-xs font-bold uppercase tracking-wider text-slate-200 border-b border-slate-800 pb-2">
          Hyperparameters
        </h2>
        <ul className="space-y-1.5 text-xs text-slate-300 tabular-nums">
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Architecture</span>
            <span className="font-mono">{archLabel}</span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Context Window</span>
            <span className="font-mono text-sky-300">
              {status?.context_window ? `${status.context_window.toLocaleString()} tokens` : '—'}
            </span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Layers / Dim</span>
            <span className="font-mono">
              {status?.layers ? `${status.layers}L • D=${status.dim}` : '—'}
            </span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">FFN / Heads</span>
            <span className="font-mono">
              {status?.ffn_dim ? `${status.ffn_dim} • ${status.heads}H/${status.kv_heads}KV` : '—'}
            </span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Learning Rate</span>
            <span className="font-mono text-amber-300">
              {latestStep?.lr
                ? latestStep.lr.toExponential(2)
                : status?.lr
                  ? Number(status.lr).toExponential(2)
                  : '—'}
            </span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Grad Accum</span>
            <span className="font-mono">
              {status?.grad_accum ? `${status.grad_accum} steps` : '—'}
            </span>
          </li>
          <li className="flex justify-between gap-2">
            <span className="text-slate-400">Stop Target</span>
            <span className="font-mono text-emerald-400">
              {status?.stop_loss ? `<= ${Number(status.stop_loss).toFixed(2)}` : '—'}
            </span>
          </li>
        </ul>
      </div>

      <div className="glass-panel rounded-xl p-4 space-y-2.5">
        <div className="flex items-center justify-between border-b border-slate-800 pb-2">
          <h2 className="text-xs font-bold uppercase tracking-wider text-slate-200">
            Hardware Status
          </h2>
          <button
            type="button"
            onClick={onRefreshStatus}
            className="text-[10px] font-mono text-sky-400 hover:text-sky-300 cursor-pointer"
            title="Re-query GPU & checkpoint status"
          >
            Refresh
          </button>
        </div>
        <div className="text-xs space-y-1.5 tabular-nums">
          <div className="font-mono text-slate-200 truncate" title={status?.device || ''}>
            {status?.device || 'Awaiting CUDA probe...'}
          </div>
          <div className="flex justify-between text-slate-400">
            <span>VRAM Used</span>
            <span className="font-mono text-sky-300">
              {vramTotal > 0
                ? `${(vramUsed / 1024).toFixed(1)} / ${(vramTotal / 1024).toFixed(1)} GB`
                : '—'}
            </span>
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden">
            <div
              className="h-full bg-gradient-to-r from-sky-500 to-cyan-300 transition-all duration-300"
              style={{ width: `${vramPct.toFixed(1)}%` }}
            />
          </div>
          <div className="flex justify-between text-slate-400 pt-1">
            <span>Memory Bus</span>
            <span className="font-mono text-slate-200">
              {status?.bus_width_bits
                ? `${status.bus_width_bits}-bit • ${status.peak_bw_gbs} GB/s`
                : '—'}
            </span>
          </div>
          <div className="flex justify-between text-slate-400">
            <span>Dense Peak</span>
            <span className="font-mono text-slate-200">
              {status?.peak_tflops ? `${Number(status.peak_tflops).toFixed(1)} TFLOPs` : '—'}
            </span>
          </div>
          <div className="flex justify-between text-slate-400 pt-1 border-t border-slate-800/80">
            <span>Host RAM</span>
            <span className="font-mono text-emerald-300">
              {ramTotal > 0
                ? `${(ramUsed / 1024).toFixed(1)} / ${(ramTotal / 1024).toFixed(1)} GB`
                : '—'}
            </span>
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden">
            <div
              className="h-full bg-gradient-to-r from-emerald-500 to-teal-300 transition-all duration-300"
              style={{ width: `${ramPct.toFixed(1)}%` }}
            />
          </div>
          <div className="flex justify-between text-slate-400 pt-1">
            <span>CPU Threads</span>
            <span className="font-mono text-slate-200">
              {status?.cpu_threads ? `${status.cpu_threads} threads` : '—'}
            </span>
          </div>
          <div className="flex justify-between text-slate-400">
            <span>Disk Free</span>
            <span className="font-mono text-slate-200">
              {status?.disk_free_bytes > 0 ? formatBytes(status.disk_free_bytes) : '—'}
            </span>
          </div>
        </div>
      </div>
    </aside>
  );
}
