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

import { useEffect, useRef, useState } from 'react';
import { DiagStrip } from '../components/DiagStrip';
import { formatBytes, formatCompactNumber, formatDuration } from '../lib/axiomBridge';

function LossCurveSvg({ trainPoints, valPoints, maxSteps, targetLoss }) {
  const [hoveredIdx, setHoveredIdx] = useState(null);
  const W = 800;
  const H = 240;
  const padL = 46;
  const padR = 16;
  const padT = 18;
  const padB = 30;
  const plotW = W - padL - padR;
  const plotH = H - padT - padB;

  if (trainPoints.length === 0) {
    return (
      <div className="h-[240px] flex flex-col items-center justify-center text-center border border-dashed border-slate-800/80 rounded-lg bg-[#080d16]">
        <div className="text-xs font-mono text-slate-400">
          No training steps recorded in this session yet
        </div>
        <div className="text-[11px] text-slate-500 mt-1">
          Click &ldquo;Start Bulk Training&rdquo; to stream live cross-entropy loss from core/app.exe
        </div>
      </div>
    );
  }

  const allLosses = [
    ...trainPoints.map((p) => p.loss),
    ...valPoints.map((p) => p.loss),
    ...(Number.isFinite(targetLoss) && targetLoss > 0 ? [targetLoss] : []),
  ].filter(Number.isFinite);
  const rawMin = Math.min(...allLosses);
  const rawMax = Math.max(...allLosses);
  const yMin = Math.max(0, Math.floor((rawMin - 0.35) * 2) / 2);
  const yMax = Math.max(yMin + 1.0, Math.ceil((rawMax + 0.35) * 2) / 2);
  const xCeiling = Math.max(
    maxSteps || 1,
    trainPoints[trainPoints.length - 1]?.step || 1,
    10
  );

  const xMap = (step) => padL + (Math.min(xCeiling, Math.max(0, step)) / xCeiling) * plotW;
  const yMap = (loss) =>
    padT + (1 - (Math.min(yMax, Math.max(yMin, loss)) - yMin) / (yMax - yMin)) * plotH;

  const yTicks = 5;
  const xTicks = 6;
  const trainPath = trainPoints
    .map((p, idx) => `${idx === 0 ? 'M' : 'L'} ${xMap(p.step).toFixed(1)} ${yMap(p.loss).toFixed(1)}`)
    .join(' ');
  const valPath = valPoints
    .map((p, idx) => `${idx === 0 ? 'M' : 'L'} ${xMap(p.step).toFixed(1)} ${yMap(p.loss).toFixed(1)}`)
    .join(' ');

  const firstPt = trainPoints[0];
  const lastPt = trainPoints[trainPoints.length - 1];
  const areaPath =
    trainPoints.length > 1
      ? `${trainPath} L ${xMap(lastPt.step).toFixed(1)} ${H - padB} L ${xMap(firstPt.step).toFixed(1)} ${H - padB} Z`
      : '';

  const activePt =
    hoveredIdx !== null && trainPoints[hoveredIdx] ? trainPoints[hoveredIdx] : lastPt;
  const deltaPct =
    firstPt && firstPt.loss > 0
      ? (((activePt.loss - firstPt.loss) / firstPt.loss) * 100).toFixed(1)
      : null;

  const showTargetLine = Number.isFinite(targetLoss) && targetLoss >= yMin && targetLoss <= yMax;

  return (
    <div className="relative w-full h-[240px]">
      <svg viewBox={`0 0 ${W} ${H}`} className="w-full h-full overflow-visible">
        <defs>
          <linearGradient id="axiomCyanArea" x1="0" y1="0" x2="0" y2="1">
            <stop offset="0%" stopColor="#38bdf8" stopOpacity="0.28" />
            <stop offset="100%" stopColor="#38bdf8" stopOpacity="0.0" />
          </linearGradient>
        </defs>

        {Array.from({ length: yTicks + 1 }, (_, i) => {
          const val = yMin + ((yMax - yMin) * i) / yTicks;
          const py = yMap(val);
          return (
            <g key={`y-${i}`}>
              <line x1={padL} y1={py} x2={W - padR} y2={py} stroke="#192538" strokeWidth="1" />
              <text
                x={padL - 8}
                y={py + 4}
                fill="#64748b"
                fontSize="11"
                fontFamily="monospace"
                textAnchor="end"
              >
                {val.toFixed(1)}
              </text>
            </g>
          );
        })}

        {Array.from({ length: xTicks + 1 }, (_, i) => {
          const stepVal = Math.round((xCeiling * i) / xTicks);
          const px = xMap(stepVal);
          return (
            <g key={`x-${i}`}>
              <line x1={px} y1={padT} x2={px} y2={H - padB} stroke="#141e2e" strokeWidth="1" />
              <text
                x={px}
                y={H - 8}
                fill="#64748b"
                fontSize="11"
                fontFamily="monospace"
                textAnchor="middle"
              >
                {stepVal >= 1000 ? `${(stepVal / 1000).toFixed(1)}k` : stepVal}
              </text>
            </g>
          );
        })}

        {showTargetLine && (
          <g>
            <line
              x1={padL}
              y1={yMap(targetLoss)}
              x2={W - padR}
              y2={yMap(targetLoss)}
              stroke="#10b981"
              strokeWidth="1.25"
              strokeDasharray="6,4"
              strokeOpacity="0.7"
            />
            <text
              x={padL + 6}
              y={yMap(targetLoss) - 4}
              fill="#10b981"
              fontSize="10"
              fontFamily="monospace"
            >
              Target {targetLoss.toFixed(2)}
            </text>
          </g>
        )}

        {areaPath && <path d={areaPath} fill="url(#axiomCyanArea)" />}
        {valPath && (
          <path
            d={valPath}
            fill="none"
            stroke="#f59e0b"
            strokeWidth="2"
            strokeDasharray="5,4"
          />
        )}
        {trainPath && (
          <path
            d={trainPath}
            fill="none"
            stroke="#38bdf8"
            strokeWidth="2.5"
            strokeLinejoin="round"
          />
        )}

        {valPoints.map((p, idx) => (
          <circle
            key={`v-${p.step}-${idx}`}
            cx={xMap(p.step)}
            cy={yMap(p.loss)}
            r="3.5"
            fill="#f59e0b"
          />
        ))}

        {trainPoints.map((p, idx) => (
          <circle
            key={`t-${p.step}-${idx}`}
            cx={xMap(p.step)}
            cy={yMap(p.loss)}
            r={hoveredIdx === idx ? 5.5 : 3.2}
            fill="#38bdf8"
            className="cursor-pointer"
            onMouseEnter={() => setHoveredIdx(idx)}
            onMouseLeave={() => setHoveredIdx(null)}
          />
        ))}

        <circle
          cx={xMap(activePt.step)}
          cy={yMap(activePt.loss)}
          r="7"
          fill="#38bdf8"
          fillOpacity="0.25"
          stroke="#38bdf8"
          strokeWidth="2"
        />
      </svg>

      <div className="absolute top-2 right-2 px-3 py-1.5 rounded-lg bg-[#111c2d]/95 border border-sky-500/45 shadow-lg text-center pointer-events-none tabular-nums">
        <div className="text-[10px] font-mono text-slate-400">
          Step {activePt.step.toLocaleString()}
        </div>
        <div className="text-sm font-mono font-bold text-white">{activePt.loss.toFixed(4)}</div>
        {deltaPct !== null && (
          <div className="text-[10px] font-mono text-sky-400">
            ({Number(deltaPct) > 0 ? `+${deltaPct}` : deltaPct}% vs 1st)
          </div>
        )}
      </div>
    </div>
  );
}

const LOG_LEVEL_CLASS = {
  error: 'text-rose-400',
  warn: 'text-amber-300',
  ok: 'text-emerald-400',
  info: 'text-slate-300',
};

export function BulkView({
  runningMode,
  bridgeConnected,
  status,
  latestStep,
  bestValLoss,
  diagState,
  trainPoints,
  valPoints,
  logs,
  onStartBulk,
  onSendControl,
  onStop,
  onClearLogs,
}) {
  const isBulkRunning = runningMode === '--bulk';
  const [epochs, setEpochs] = useState('4');
  const [maxSteps, setMaxSteps] = useState('');
  const [learningRate, setLearningRate] = useState('0.0003');
  const [targetLoss, setTargetLoss] = useState('2.20');
  const [minCount, setMinCount] = useState('3');
  const logContainerRef = useRef(null);

  useEffect(() => {
    if (logContainerRef.current) {
      logContainerRef.current.scrollTop = logContainerRef.current.scrollHeight;
    }
  }, [logs]);

  const handleLaunch = () => {
    const args = [];
    if (maxSteps.trim() !== '') {
      args.push(maxSteps.trim());
    }
    if (epochs.trim() !== '') {
      args.push('--epochs', epochs.trim());
    }
    if (learningRate.trim() !== '') {
      args.push('--lr', learningRate.trim());
    }
    if (targetLoss.trim() !== '') {
      args.push('--target-loss', targetLoss.trim());
    }
    if (minCount.trim() !== '') {
      args.push('--min-count', minCount.trim());
    }
    onStartBulk(args);
  };

  const stopTarget = status?.stop_loss || Number(targetLoss) || 2.2;
  const currentLoss = latestStep?.loss;
  const rollingLoss = latestStep?.rolling_loss;
  const firstLoss = latestStep?.first_loss;
  const deltaPct =
    typeof currentLoss === 'number' && typeof firstLoss === 'number' && firstLoss > 0
      ? (((currentLoss - firstLoss) / firstLoss) * 100).toFixed(1)
      : null;

  const vramTotal = status?.vram_total_mb || latestStep?.vram_total_mb || 0;
  const vramFree =
    typeof status?.vram_free_mb === 'number'
      ? status.vram_free_mb
      : (latestStep?.vram_free_mb ?? 0);
  const vramUsed = Math.max(0, vramTotal - vramFree);
  const vramPct = vramTotal > 0 ? Math.min(100, (vramUsed / vramTotal) * 100) : 0;

  const lossBarPct =
    typeof rollingLoss === 'number' && typeof firstLoss === 'number' && firstLoss > stopTarget
      ? Math.min(
          100,
          Math.max(5, ((firstLoss - rollingLoss) / (firstLoss - stopTarget)) * 100)
        )
      : 0;

  const estimatedSizeBytes = status?.estimated_size_bytes ?? 0;
  const estimatedParameters = status?.estimated_parameters ?? 0;
  const estimatedTimeSeconds = status?.estimated_time_seconds ?? 0;

  return (
    <section className="space-y-4">
      <DiagStrip
        mode="bulk"
        diagState={diagState}
        status={status}
        latestStep={latestStep}
        bestValLoss={bestValLoss}
      />

      <div className="glass-panel rounded-xl p-4 md:p-5 space-y-4">
        <div className="flex flex-col sm:flex-row sm:items-center justify-between gap-2">
          <h2 className="font-display text-sm md:text-base font-bold tracking-wider uppercase text-slate-100">
            Training Ocean Telemetry &amp; Hardware HUD
          </h2>
          <div className="flex items-center gap-1.5 flex-wrap">
            {!isBulkRunning ? (
              <button
                type="button"
                disabled={!bridgeConnected || runningMode !== null}
                onClick={handleLaunch}
                className="px-3 py-1.5 rounded-md text-xs font-mono font-semibold bg-sky-500 hover:bg-sky-400 disabled:opacity-40 disabled:cursor-not-allowed text-slate-950 transition cursor-pointer"
              >
                Start Bulk Training
              </button>
            ) : (
              <>
                <button
                  type="button"
                  onClick={() => onSendControl({ type: 'cmd', op: 'save' })}
                  className="px-2.5 py-1.5 rounded-md text-xs font-mono bg-emerald-500/15 hover:bg-emerald-500/25 text-emerald-300 border border-emerald-500/35 transition cursor-pointer"
                >
                  [S] Save Checkpoint
                </button>
                <button
                  type="button"
                  onClick={() => onSendControl({ type: 'cmd', op: 'reset' })}
                  className="px-2.5 py-1.5 rounded-md text-xs font-mono bg-amber-500/15 hover:bg-amber-500/25 text-amber-300 border border-amber-500/35 transition cursor-pointer"
                >
                  [R] Reset Brain
                </button>
                <button
                  type="button"
                  onClick={() => onSendControl({ type: 'cmd', op: 'quit' })}
                  className="px-2.5 py-1.5 rounded-md text-xs font-mono bg-sky-500/15 hover:bg-sky-500/25 text-sky-300 border border-sky-500/35 transition cursor-pointer"
                >
                  [Q] Save &amp; Quit
                </button>
                <button
                  type="button"
                  onClick={onStop}
                  className="px-2.5 py-1.5 rounded-md text-xs font-mono bg-rose-500/15 hover:bg-rose-500/25 text-rose-300 border border-rose-500/35 transition cursor-pointer"
                >
                  Kill
                </button>
              </>
            )}
          </div>
        </div>

        <div className="bg-[#0a101b] border border-sky-500/25 rounded-lg p-3 space-y-2 tabular-nums">
          <div className="flex flex-wrap items-center justify-between gap-2">
            <span className="text-[10px] font-mono uppercase tracking-wider text-sky-300">
              Pre-Training Estimate
              {status?.cpu_threads
                ? ` • ${status.device || 'GPU'} (${status.cpu_threads}T)`
                : ''}
            </span>
            <span className="text-[10px] font-mono text-amber-300/90">
              Approximate — review before starting training
            </span>
          </div>
          <div className="grid grid-cols-1 sm:grid-cols-3 gap-2.5 text-xs">
            <div className="bg-[#070b12] border border-slate-800/80 rounded px-3 py-2">
              <div className="text-[10px] font-mono uppercase text-slate-400">
                Estimated Vocab Size
              </div>
              <div className="text-sm font-mono font-semibold text-slate-100 mt-0.5">
                {estimatedSizeBytes > 0 ? formatBytes(estimatedSizeBytes) : '—'}
              </div>
            </div>
            <div className="bg-[#070b12] border border-slate-800/80 rounded px-3 py-2">
              <div className="text-[10px] font-mono uppercase text-slate-400">
                Estimated Parameters
              </div>
              <div className="text-sm font-mono font-semibold text-sky-300 mt-0.5">
                {estimatedParameters > 0 ? formatCompactNumber(estimatedParameters) : '—'}
              </div>
            </div>
            <div className="bg-[#070b12] border border-slate-800/80 rounded px-3 py-2">
              <div className="text-[10px] font-mono uppercase text-slate-400">
                Estimated Time
              </div>
              <div className="text-sm font-mono font-semibold text-emerald-300 mt-0.5">
                {estimatedTimeSeconds >= 1
                  ? formatDuration(estimatedTimeSeconds)
                  : estimatedTimeSeconds > 0
                    ? '< 1s'
                    : 'TBD'}
              </div>
            </div>
          </div>
        </div>

        <div className="grid grid-cols-2 sm:grid-cols-5 gap-2.5 bg-[#0a101b] border border-[#1a2639] rounded-lg p-3 text-xs">
          <label className="space-y-1">
            <span className="block text-[10px] font-mono uppercase text-slate-400">Epochs</span>
            <input
              type="number"
              min="1"
              disabled={isBulkRunning}
              value={epochs}
              onChange={(e) => setEpochs(e.target.value)}
              className="w-full bg-[#070b12] border border-slate-700/80 rounded px-2 py-1 font-mono text-slate-100 disabled:opacity-50"
            />
          </label>
          <label className="space-y-1">
            <span className="block text-[10px] font-mono uppercase text-slate-400">
              Max Steps (opt)
            </span>
            <input
              type="number"
              min="1"
              placeholder="auto"
              disabled={isBulkRunning}
              value={maxSteps}
              onChange={(e) => setMaxSteps(e.target.value)}
              className="w-full bg-[#070b12] border border-slate-700/80 rounded px-2 py-1 font-mono text-slate-100 placeholder-slate-600 disabled:opacity-50"
            />
          </label>
          <label className="space-y-1">
            <span className="block text-[10px] font-mono uppercase text-slate-400">
              Peak LR (Init)
            </span>
            <input
              type="text"
              disabled={isBulkRunning}
              value={learningRate}
              onChange={(e) => setLearningRate(e.target.value)}
              className="w-full bg-[#070b12] border border-slate-700/80 rounded px-2 py-1 font-mono text-slate-100 disabled:opacity-50"
            />
          </label>
          <label className="space-y-1">
            <span className="block text-[10px] font-mono uppercase text-slate-400">Target Loss</span>
            <input
              type="text"
              disabled={isBulkRunning}
              value={targetLoss}
              onChange={(e) => setTargetLoss(e.target.value)}
              className="w-full bg-[#070b12] border border-slate-700/80 rounded px-2 py-1 font-mono text-slate-100 disabled:opacity-50"
            />
          </label>
          <label className="space-y-1 col-span-2 sm:col-span-1">
            <span className="block text-[10px] font-mono uppercase text-slate-400">Min Freq</span>
            <input
              type="number"
              min="1"
              disabled={isBulkRunning}
              value={minCount}
              onChange={(e) => setMinCount(e.target.value)}
              className="w-full bg-[#070b12] border border-slate-700/80 rounded px-2 py-1 font-mono text-slate-100 disabled:opacity-50"
            />
          </label>
        </div>

        <div className="bg-[#0a101b] border border-[#1a2639] rounded-xl p-4">
          <div className="flex flex-wrap items-center justify-between gap-2 mb-3">
            <div className="text-xs font-semibold text-slate-200">
              Loss Curve (Step vs. Cross-Entropy Loss)
            </div>
            <div className="flex items-center gap-3 text-[11px] font-mono">
              <span className="flex items-center gap-1.5 text-sky-400">
                <span className="w-2.5 h-2.5 rounded-full bg-sky-400" /> Train Loss
              </span>
              <span className="flex items-center gap-1.5 text-amber-400">
                <span className="w-2.5 h-2.5 rounded-full bg-amber-400" /> Val Loss
                {typeof bestValLoss === 'number' ? ` (Best ${bestValLoss.toFixed(4)})` : ''}
              </span>
            </div>
          </div>
          <LossCurveSvg
            trainPoints={trainPoints}
            valPoints={valPoints}
            maxSteps={latestStep?.max_steps || 0}
            targetLoss={stopTarget}
          />
        </div>

        <div className="bg-[#070b12] border border-[#1a2639] rounded-xl p-3.5 font-mono text-xs leading-relaxed">
          <div className="flex items-center justify-between text-[10px] text-slate-500 pb-2 mb-2 border-b border-slate-800/80">
            <span>LIVE STDOUT • app.exe --bulk --json-logs</span>
            <div className="flex items-center gap-3">
              <span className={isBulkRunning ? 'text-emerald-400' : 'text-slate-500'}>
                {isBulkRunning ? 'PINNED WRITE-COMBINING STREAM ACTIVE' : 'STREAM STANDBY'}
              </span>
              <button
                type="button"
                onClick={onClearLogs}
                className="text-slate-400 hover:text-slate-200 cursor-pointer"
              >
                Clear
              </button>
            </div>
          </div>
          <div
            ref={logContainerRef}
            className="h-[180px] overflow-y-auto scrollbar-thin space-y-1 text-slate-300"
          >
            {logs.length === 0 ? (
              <div className="text-slate-500">
                Awaiting stdout telemetry from core/app.exe...
              </div>
            ) : (
              logs.map((entry) => (
                <div
                  key={entry.id}
                  className={`break-words ${LOG_LEVEL_CLASS[entry.level] || 'text-slate-300'}`}
                >
                  {entry.text}
                </div>
              ))
            )}
          </div>
        </div>
      </div>

      <div className="grid grid-cols-1 md:grid-cols-4 gap-4 tabular-nums">
        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Training Throughput
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {latestStep ? formatCompactNumber(latestStep.tok_s) : '—'}{' '}
            <span className="text-sm text-sky-400 font-semibold">tok/s</span>
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            {latestStep
              ? `${latestStep.steps_s.toFixed(1)} steps/s • |G| ${latestStep.grad_norm.toFixed(2)}`
              : `${status?.device || 'CUDA GPU'} (${status?.arch || 'sm_??'})`}
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden mt-3">
            <div
              className="h-full bg-sky-400 rounded-full transition-all duration-300"
              style={{
                width: `${latestStep && latestStep.max_steps > 0 ? Math.min(100, (latestStep.step / latestStep.max_steps) * 100) : 0}%`,
              }}
            />
          </div>
          <div className="text-[10px] font-mono text-slate-400 mt-1.5">
            {latestStep
              ? `Epoch ${latestStep.epoch}/${latestStep.total_epochs} • Dead ${latestStep.dead_pct.toFixed(1)}%`
              : 'Waiting for first training step'}
          </div>
        </div>

        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            VRAM &amp; Host Memory
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {vramTotal > 0 ? (vramUsed / 1024).toFixed(1) : '—'}{' '}
            <span className="text-sm text-emerald-400 font-semibold">
              {vramTotal > 0 ? `/ ${(vramTotal / 1024).toFixed(1)} GB` : 'GB'}
            </span>
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            {latestStep?.ram_mb
              ? `Process RAM: ${latestStep.ram_mb.toFixed(0)} MB`
              : `Peak Bus: ${status?.peak_bw_gbs ?? '—'} GB/s`}
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden mt-3">
            <div
              className="h-full bg-emerald-400 rounded-full transition-all duration-300"
              style={{ width: `${vramPct.toFixed(1)}%` }}
            />
          </div>
          <div className="text-[10px] font-mono text-slate-400 mt-1.5">
            {vramTotal > 0
              ? `${vramPct.toFixed(1)}% VRAM Allocated • ${vramFree.toLocaleString()} MiB Free`
              : 'Awaiting GPU memory stats'}
          </div>
        </div>

        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Optimizer &amp; Loss
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {typeof currentLoss === 'number' ? currentLoss.toFixed(4) : '—'}
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            Rolling EMA: {typeof rollingLoss === 'number' ? rollingLoss.toFixed(4) : '—'} (Target
            &lt;= {stopTarget.toFixed(2)})
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden mt-3">
            <div
              className="h-full bg-amber-400 rounded-full transition-all duration-300"
              style={{ width: `${lossBarPct.toFixed(1)}%` }}
            />
          </div>
          <div className="text-[10px] font-mono text-slate-400 mt-1.5">
            {deltaPct !== null ? `${Number(deltaPct) > 0 ? `+${deltaPct}` : deltaPct}% vs first` : 'No baseline'} •
            Live LR:{' '}
            {latestStep?.lr
              ? latestStep.lr.toExponential(2)
              : status?.lr
                ? Number(status.lr).toExponential(2)
                : '—'}
          </div>
        </div>

        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Best Val Loss
          </div>
          <div className="text-2xl font-bold font-mono text-amber-300 mt-1">
            {typeof bestValLoss === 'number' ? bestValLoss.toFixed(4) : '—'}
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            {valPoints.length > 0
              ? `${valPoints.length} held-out eval${valPoints.length === 1 ? '' : 's'} logged`
              : 'Awaiting validation checkpoint'}
          </div>
          <div className="w-full h-1.5 bg-slate-900 rounded-full overflow-hidden mt-3">
            <div
              className="h-full bg-amber-400 rounded-full transition-all duration-300"
              style={{
                width: `${typeof bestValLoss === 'number' && bestValLoss > 0 ? Math.min(100, Math.max(10, (stopTarget / bestValLoss) * 100)) : 0}%`,
              }}
            />
          </div>
          <div className="text-[10px] font-mono text-slate-400 mt-1.5">
            {valPoints.length > 0
              ? `Latest Val: ${valPoints[valPoints.length - 1].loss.toFixed(4)}`
              : 'Stratified 10% holdout'}
          </div>
        </div>
      </div>
    </section>
  );
}
