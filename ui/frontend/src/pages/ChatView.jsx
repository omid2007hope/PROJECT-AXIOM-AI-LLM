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
import { MarkdownMessage } from '../components/MarkdownMessage';

export function ChatView({
  runningMode,
  bridgeConnected,
  status,
  diagState,
  messages,
  chatLogs,
  streamingReply,
  chatMetrics,
  onStartChat,
  onSendPrompt,
  onSendControl,
  onClearChat,
  onStop,
}) {
  const isChatRunning = runningMode === '--chat';
  const [promptText, setPromptText] = useState('');
  const [temp, setTemp] = useState(0.7);
  const [repPenalty, setRepPenalty] = useState(1.09);
  const [topK, setTopK] = useState(40);
  const [topP, setTopP] = useState(0.9);
  const [maxTokens, setMaxTokens] = useState(512);
  const [promptMode, setPromptMode] = useState('raw');
  const [logsExpanded, setLogsExpanded] = useState(false);
  const scrollRef = useRef(null);
  const syncedOnConnectRef = useRef(false);

  useEffect(() => {
    if (scrollRef.current) {
      scrollRef.current.scrollTop = scrollRef.current.scrollHeight;
    }
  }, [messages, streamingReply]);

  // Sync any pre-configured UI sliders to the engine right after --chat emits its initial status
  useEffect(() => {
    if (!isChatRunning) {
      syncedOnConnectRef.current = false;
      return;
    }
    if (status?.mode === 'chat' && !syncedOnConnectRef.current) {
      syncedOnConnectRef.current = true;
      onSendControl({ type: 'set_param', key: 'mode', value: promptMode });
      onSendControl({ type: 'set_param', key: 'temp', value: Number(temp.toFixed(2)) });
      onSendControl({ type: 'set_param', key: 'rep', value: Number(repPenalty.toFixed(2)) });
      onSendControl({ type: 'set_param', key: 'topk', value: topK });
      onSendControl({ type: 'set_param', key: 'topp', value: Number(topP.toFixed(2)) });
      onSendControl({ type: 'set_param', key: 'max', value: maxTokens });
    }
  }, [isChatRunning, status?.mode, promptMode, temp, repPenalty, topK, topP, maxTokens, onSendControl]);

  const cacheUsed = chatMetrics.cachedPrefix ?? status?.cached_prefix ?? 0;
  const cacheCap = chatMetrics.cacheCapacity ?? status?.cache_capacity ?? status?.context_window ?? 1024;
  const kvPct = cacheCap > 0 ? Math.min(100, (cacheUsed / cacheCap) * 100) : 0;

  const isMha =
    typeof status?.heads === 'number' &&
    typeof status?.kv_heads === 'number' &&
    status.heads === status.kv_heads;
  const archShort = isMha ? 'Causal Transformer (MHA)' : 'Causal GQA Transformer';

  const pushParam = (key, value) => {
    if (isChatRunning) {
      onSendControl({ type: 'set_param', key, value });
    }
  };

  const handleSubmit = (e) => {
    e.preventDefault();
    const trimmed = promptText.trim();
    if (!trimmed || !isChatRunning || streamingReply !== null) return;
    setPromptText('');
    onSendPrompt(trimmed);
  };

  const errorLogCount = chatLogs.filter((entry) => entry.level === 'error').length;

  return (
    <section className="space-y-4">
      <DiagStrip mode="chat" diagState={diagState} status={status} />

      <div className="grid grid-cols-1 xl:grid-cols-12 gap-4">
        <div className="xl:col-span-4 glass-panel rounded-xl p-4 space-y-4">
          <div className="space-y-2">
            <div className="flex items-center justify-between">
              <h2 className="text-xs font-bold uppercase tracking-wider text-slate-200">
                Model Checkpoint
              </h2>
              {!isChatRunning ? (
                <button
                  type="button"
                  disabled={!bridgeConnected || runningMode !== null}
                  onClick={onStartChat}
                  className="px-2.5 py-1 rounded-md text-[11px] font-mono font-semibold bg-sky-500 hover:bg-sky-400 disabled:opacity-40 disabled:cursor-not-allowed text-slate-950 transition cursor-pointer"
                >
                  Start Engine
                </button>
              ) : (
                <button
                  type="button"
                  onClick={onStop}
                  className="px-2.5 py-1 rounded-md text-[11px] font-mono bg-rose-500/15 hover:bg-rose-500/25 text-rose-300 border border-rose-500/35 transition cursor-pointer"
                >
                  Stop Engine
                </button>
              )}
            </div>

            <div className="p-3 rounded-lg bg-[#0a101b] border border-slate-800 tabular-nums">
              <div className="flex items-center justify-between gap-2">
                <div className="text-xs font-mono font-semibold text-sky-400 truncate">
                  {status?.weights_file || 'weights.axiom'}
                </div>
                <span
                  className={`text-[10px] font-mono px-1.5 py-0.5 rounded border ${
                    status?.weights_exists
                      ? 'bg-emerald-500/10 text-emerald-400 border-emerald-500/30'
                      : 'bg-amber-500/10 text-amber-300 border-amber-500/30'
                  }`}
                >
                  {status?.weights_exists ? 'READY' : 'NOT TRAINED'}
                </span>
              </div>
              <div className="text-[11px] text-slate-400 mt-1">
                {status?.layers
                  ? `${status.layers}-Layer ${archShort} • D=${status.dim} • BF16`
                  : `${archShort} • BF16`}
              </div>
              <div className="mt-2 flex justify-between text-[10px] font-mono text-slate-400">
                <span>
                  Active Vocab:{' '}
                  {status?.active_vocab ? status.active_vocab.toLocaleString() : '—'}
                </span>
                <span>
                  Tokens:{' '}
                  {status?.vocab_size ? status.vocab_size.toLocaleString() : '—'}
                </span>
              </div>
            </div>
          </div>

          <div className="space-y-3 pt-1 tabular-nums">
            <div className="flex items-center justify-between border-b border-slate-800 pb-1.5">
              <h3 className="text-xs font-bold uppercase tracking-wider text-slate-200">
                Sampling Config
              </h3>
              <div className="flex items-center gap-1 text-[10px] font-mono">
                <button
                  type="button"
                  onClick={() => {
                    setPromptMode('raw');
                    pushParam('mode', 'raw');
                  }}
                  title="Direct base-model completion (no untrained chat template tokens)"
                  className={`px-2 py-0.5 rounded cursor-pointer ${
                    promptMode === 'raw'
                      ? 'bg-sky-500/20 text-sky-300 border border-sky-500/40'
                      : 'bg-slate-800 text-slate-400'
                  }`}
                >
                  raw
                </button>
                <button
                  type="button"
                  onClick={() => {
                    setPromptMode('chat');
                    pushParam('mode', 'chat');
                  }}
                  title="Wraps turns with <|im_start|>/<|assistance|> tokens (requires Stage-2 SFT)"
                  className={`px-2 py-0.5 rounded cursor-pointer ${
                    promptMode === 'chat'
                      ? 'bg-sky-500/20 text-sky-300 border border-sky-500/40'
                      : 'bg-slate-800 text-slate-400'
                  }`}
                >
                  chat
                </button>
              </div>
            </div>

            <div>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-slate-400">Temperature</span>
                <span className="font-mono text-sky-300">{temp.toFixed(2)}</span>
              </div>
              <input
                type="range"
                min="0"
                max="2"
                step="0.05"
                value={temp}
                onChange={(e) => setTemp(Number(e.target.value))}
                onMouseUp={() => pushParam('temp', Number(temp.toFixed(2)))}
                onTouchEnd={() => pushParam('temp', Number(temp.toFixed(2)))}
                onKeyUp={() => pushParam('temp', Number(temp.toFixed(2)))}
                className="w-full"
              />
            </div>

            <div>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-slate-400">Repetition Penalty</span>
                <span className="font-mono text-sky-300">{repPenalty.toFixed(2)}</span>
              </div>
              <input
                type="range"
                min="1"
                max="2"
                step="0.01"
                value={repPenalty}
                onChange={(e) => setRepPenalty(Number(e.target.value))}
                onMouseUp={() => pushParam('rep', Number(repPenalty.toFixed(2)))}
                onTouchEnd={() => pushParam('rep', Number(repPenalty.toFixed(2)))}
                onKeyUp={() => pushParam('rep', Number(repPenalty.toFixed(2)))}
                className="w-full"
              />
            </div>

            <div>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-slate-400">Top-K</span>
                <span className="font-mono text-sky-300">{topK}</span>
              </div>
              <input
                type="range"
                min="0"
                max="100"
                step="1"
                value={topK}
                onChange={(e) => setTopK(Number(e.target.value))}
                onMouseUp={() => pushParam('topk', topK)}
                onTouchEnd={() => pushParam('topk', topK)}
                onKeyUp={() => pushParam('topk', topK)}
                className="w-full"
              />
            </div>

            <div>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-slate-400">Top-P (Nucleus)</span>
                <span className="font-mono text-sky-300">{topP.toFixed(2)}</span>
              </div>
              <input
                type="range"
                min="0.1"
                max="1.0"
                step="0.05"
                value={topP}
                onChange={(e) => setTopP(Number(e.target.value))}
                onMouseUp={() => pushParam('topp', Number(topP.toFixed(2)))}
                onTouchEnd={() => pushParam('topp', Number(topP.toFixed(2)))}
                onKeyUp={() => pushParam('topp', Number(topP.toFixed(2)))}
                className="w-full"
              />
            </div>

            <div>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-slate-400">Max New Tokens</span>
                <span className="font-mono text-sky-300">{maxTokens}</span>
              </div>
              <input
                type="range"
                min="32"
                max={status?.context_window || 1024}
                step="32"
                value={Math.min(maxTokens, status?.context_window || 1024)}
                onChange={(e) => setMaxTokens(Number(e.target.value))}
                onMouseUp={() => pushParam('max', maxTokens)}
                onTouchEnd={() => pushParam('max', maxTokens)}
                onKeyUp={() => pushParam('max', maxTokens)}
                className="w-full"
              />
            </div>
          </div>

          <div className="pt-2 tabular-nums">
            <div className="flex justify-between text-[11px] font-mono mb-1">
              <span className="text-slate-400">KV Cache Window</span>
              <span className="text-sky-300">
                {cacheUsed.toLocaleString()} / {cacheCap.toLocaleString()}
              </span>
            </div>
            <div className="w-full h-2 bg-slate-900 rounded-full overflow-hidden border border-slate-800">
              <div
                className="h-full bg-sky-400 transition-all duration-300"
                style={{ width: `${kvPct.toFixed(1)}%` }}
              />
            </div>
          </div>
        </div>

        <div className="xl:col-span-8 glass-panel rounded-xl flex flex-col h-[540px]">
          <div className="px-4 py-3 border-b border-slate-800 flex items-center justify-between gap-2">
            <div className="flex items-center gap-2 min-w-0">
              <span
                className={`w-2 h-2 rounded-full shrink-0 ${
                  isChatRunning ? 'bg-emerald-400 animate-pulse' : 'bg-slate-600'
                }`}
              />
              <span className="text-sm font-semibold text-slate-100 truncate">
                Interactive AI Chat (--chat • {promptMode.toUpperCase()})
              </span>
            </div>
            <div className="flex items-center gap-2 shrink-0">
              <button
                type="button"
                onClick={() => setLogsExpanded((prev) => !prev)}
                className={`text-[11px] font-mono px-2.5 py-1 rounded border transition cursor-pointer ${
                  errorLogCount > 0
                    ? 'bg-rose-500/15 border-rose-500/40 text-rose-300'
                    : 'bg-slate-800 hover:bg-slate-700 border-slate-700 text-slate-300'
                }`}
              >
                Engine Logs ({chatLogs.length}){logsExpanded ? ' ▴' : ' ▾'}
              </button>
              <button
                type="button"
                onClick={onClearChat}
                className="text-[11px] font-mono px-2.5 py-1 rounded bg-slate-800 hover:bg-slate-700 text-slate-300 transition cursor-pointer"
              >
                Clear Context
              </button>
            </div>
          </div>

          {logsExpanded && (
            <div className="px-4 py-2.5 bg-[#070b12] border-b border-slate-800 font-mono text-[11px] max-h-[130px] overflow-y-auto scrollbar-thin space-y-1">
              {chatLogs.length === 0 ? (
                <div className="text-slate-500">No engine startup logs yet.</div>
              ) : (
                chatLogs.map((entry) => (
                  <div
                    key={entry.id}
                    className={
                      entry.level === 'error'
                        ? 'text-rose-400'
                        : entry.level === 'ok'
                          ? 'text-emerald-400'
                          : entry.level === 'warn'
                            ? 'text-amber-300'
                            : 'text-slate-400'
                    }
                  >
                    {entry.text}
                  </div>
                ))
              )}
            </div>
          )}

          <div
            ref={scrollRef}
            className="flex-1 overflow-y-auto scrollbar-thin p-4 space-y-3 text-sm"
          >
            <div className="p-3 rounded-lg bg-slate-900/80 border border-slate-800 text-xs font-mono text-slate-400">
              <span className="text-sky-400">[{promptMode.toUpperCase()}]</span> Native C++23 CUDA{' '}
              {archShort} ({status?.device || 'CUDA GPU'}, {status?.arch || 'sm_??'}) —{' '}
              {isChatRunning
                ? 'Live stdin/stdout pipe connected.'
                : 'Click "Start Engine" to load weights.axiom into VRAM.'}
            </div>

            {messages.map((msg) =>
              msg.role === 'user' ? (
                <div key={msg.id} className="flex justify-end">
                  <div className="max-w-[85%] rounded-xl rounded-tr-sm px-3.5 py-2.5 bg-sky-500/15 border border-sky-500/35 text-slate-100 whitespace-pre-wrap break-words">
                    {msg.text}
                  </div>
                </div>
              ) : msg.role === 'system' ? (
                <div
                  key={msg.id}
                  className="p-2.5 rounded-lg bg-rose-500/10 border border-rose-500/30 text-xs font-mono text-rose-300"
                >
                  {msg.text}
                </div>
              ) : (
                <div key={msg.id} className="flex justify-start">
                  <div className="max-w-[88%] rounded-xl rounded-tl-sm px-3.5 py-2.5 bg-[#0a101b] border border-slate-800 text-slate-200 space-y-1.5">
                    <div className="text-[10px] font-mono text-emerald-400 tabular-nums">
                      Axiom ❯ TTFT: {msg.ttftMs?.toFixed(1) ?? '—'} ms | Speed:{' '}
                      {msg.tokS?.toFixed(1) ?? '—'} t/s | Tokens: {msg.tokens ?? 0}
                      {msg.reason ? ` | Stop: ${msg.reason}` : ''}
                    </div>
                    <MarkdownMessage text={msg.text} />
                  </div>
                </div>
              )
            )}

            {streamingReply !== null && (
              <div className="flex justify-start">
                <div className="max-w-[88%] rounded-xl rounded-tl-sm px-3.5 py-2.5 bg-[#0a101b] border border-sky-500/35 text-slate-200 space-y-1.5">
                  <div className="text-[10px] font-mono text-sky-400 tabular-nums">
                    Generating... TTFT: {streamingReply.ttftMs?.toFixed(1) ?? '—'} ms | Speed:{' '}
                    {streamingReply.tokS?.toFixed(1) ?? '—'} t/s | Tokens: {streamingReply.tokens}
                  </div>
                  <div>
                    <MarkdownMessage text={streamingReply.text} />
                    <span className="inline-block w-2 h-4 bg-sky-400 align-middle ml-0.5 animate-pulse" />
                  </div>
                </div>
              </div>
            )}
          </div>

          <form onSubmit={handleSubmit} className="p-3 border-t border-slate-800 flex items-center gap-2">
            <input
              type="text"
              disabled={!isChatRunning || streamingReply !== null}
              value={promptText}
              onChange={(e) => setPromptText(e.target.value)}
              placeholder={
                isChatRunning
                  ? promptMode === 'raw'
                    ? 'Enter continuation prompt (RAW base mode)...'
                    : 'Ask Axiom (CHAT instruct mode)...'
                  : 'Start the chat engine to send prompts...'
              }
              className="flex-1 bg-[#0a101b] border border-slate-700/80 focus:border-sky-500 rounded-lg px-3.5 py-2 text-sm text-slate-100 placeholder-slate-500 outline-none disabled:opacity-50"
            />
            <button
              type="submit"
              disabled={!isChatRunning || streamingReply !== null || !promptText.trim()}
              className="px-4 py-2 rounded-lg bg-sky-500 hover:bg-sky-400 disabled:opacity-40 disabled:cursor-not-allowed text-slate-950 font-semibold text-sm transition cursor-pointer"
            >
              Send
            </button>
          </form>
        </div>
      </div>

      <div className="grid grid-cols-1 md:grid-cols-3 gap-4 tabular-nums">
        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Autoregressive Speed
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {chatMetrics.lastTokS > 0 ? chatMetrics.lastTokS.toFixed(1) : '—'}{' '}
            <span className="text-sm text-sky-400 font-semibold">tok/s</span>
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            Split-K FlashDecoding + M=1 BF16 GEMV
          </div>
        </div>
        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Prefill Latency (TTFT)
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {chatMetrics.lastTtftMs > 0 ? chatMetrics.lastTtftMs.toFixed(1) : '—'}{' '}
            <span className="text-sm text-emerald-400 font-semibold">ms</span>
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            Incremental Prefix KV Cache Reuse
          </div>
        </div>
        <div className="glass-panel rounded-xl p-4">
          <div className="text-[11px] font-mono uppercase tracking-wider text-slate-400">
            Active Context Usage
          </div>
          <div className="text-2xl font-bold font-mono text-white mt-1">
            {cacheUsed.toLocaleString()}{' '}
            <span className="text-sm text-amber-400 font-semibold">
              / {cacheCap.toLocaleString()}
            </span>
          </div>
          <div className="text-[11px] text-slate-400 mt-0.5">
            {kvPct.toFixed(1)}% of RoPE context window
          </div>
        </div>
      </div>
    </section>
  );
}
