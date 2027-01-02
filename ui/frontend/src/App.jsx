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

import { useCallback, useEffect, useRef, useState } from 'react';
import { HeaderBar } from './components/HeaderBar';
import { Sidebar } from './components/Sidebar';
import { axiomBridge, hasDesktopBridge, TEST_SUITE_NAMES } from './lib/axiomBridge';
import { BenchmarkView } from './pages/BenchmarkView';
import { BulkView } from './pages/BulkView';
import { ChatView } from './pages/ChatView';
import { TestsView } from './pages/TestsView';

const MAX_LOG_LINES = 250;
const MAX_CHART_POINTS = 160;

function createInitialSuites() {
  const map = {};
  for (const name of TEST_SUITE_NAMES) {
    map[name] = { status: 'idle', passed: null, failed: null };
  }
  return map;
}

function createInitialDiagState() {
  return {
    syncState: 'idle',
    syncReason: null,
    lastSeq: 0,
    effectiveParams: {},
    logDir: null,
    ffdCount: 0,
    eosStops: 0,
    capHits: 0,
    errCount: 0,
    alerts: [],
  };
}

export default function App() {
  const bridgeConnected = hasDesktopBridge();
  const [activeTab, setActiveTab] = useState('bulk');
  const [runningMode, setRunningMode] = useState(null);
  const [lastExitCode, setLastExitCode] = useState(null);
  const [status, setStatus] = useState(null);
  const [diagState, setDiagState] = useState(createInitialDiagState);

  // Bulk training state
  const [latestStep, setLatestStep] = useState(null);
  const [bestValLoss, setBestValLoss] = useState(null);
  const [trainPoints, setTrainPoints] = useState([]);
  const [valPoints, setValPoints] = useState([]);
  const [bulkLogs, setBulkLogs] = useState([]);

  // Chat state
  const [chatMessages, setChatMessages] = useState([]);
  const [chatLogs, setChatLogs] = useState([]);
  const [streamingReply, setStreamingReply] = useState(null);
  const [chatSettings, setChatSettings] = useState({
    mode: 'raw',
    temp: 0.7,
    rep: 1.09,
    topK: 40,
    topP: 0.9,
    maxTokens: 512,
  });
  const [chatMetrics, setChatMetrics] = useState({
    lastTtftMs: 0,
    lastTokS: 0,
    cachedPrefix: 0,
    cacheCapacity: 1024,
  });

  // Benchmark state
  const [benchResults, setBenchResults] = useState({
    stage1: null,
    stage2: null,
    stage3: null,
  });
  const [benchLogs, setBenchLogs] = useState([]);

  // Test suites state
  const [suiteStates, setSuiteStates] = useState(createInitialSuites);
  const [testLogs, setTestLogs] = useState([]);

  const idCounterRef = useRef(1);
  const runningModeRef = useRef(null);
  const streamingReplyRef = useRef(null);
  const chatSyncedRef = useRef(false);
  const chatSettingsRef = useRef(chatSettings);
  useEffect(() => {
    chatSettingsRef.current = chatSettings;
  }, [chatSettings]);

  const nextId = () => {
    idCounterRef.current += 1;
    return idCounterRef.current;
  };

  const appendLog = useCallback((setter, level, text) => {
    setter((prev) => {
      const next = [...prev, { id: nextId(), level, text }];
      return next.length > MAX_LOG_LINES ? next.slice(next.length - MAX_LOG_LINES) : next;
    });
  }, []);

  const updateVramFromEvent = useCallback((event) => {
    if (typeof event.vram_free_mb === 'number' && typeof event.vram_total_mb === 'number' && event.vram_total_mb > 0) {
      setStatus((prev) =>
        prev
          ? {
              ...prev,
              vram_free_mb: event.vram_free_mb,
              vram_total_mb: event.vram_total_mb,
            }
          : prev
      );
    }
  }, []);

  useEffect(() => {
    if (!bridgeConnected) return undefined;

    const unsubscribe = axiomBridge.onEvent((event) => {
      if (!event || typeof event.type !== 'string') return;

      if (event.type === 'diag_session') {
        setDiagState({
          ...createInitialDiagState(),
          logDir: event.logDir || null,
        });
        return;
      }

      if (event.type === 'diag_sync') {
        setDiagState((prev) => ({
          ...prev,
          syncState: event.state || prev.syncState,
          syncReason: event.reason || null,
          lastSeq: typeof event.seq === 'number' ? event.seq : prev.lastSeq,
          effectiveParams: event.effective ? { ...prev.effectiveParams, ...event.effective } : prev.effectiveParams,
          logDir: event.logDir || prev.logDir,
        }));
        return;
      }

      if (event.type === 'diag_alert') {
        setDiagState((prev) => ({
          ...prev,
          ffdCount:
            event.code === 'utf8_replacement'
              ? prev.ffdCount + Number(event.detail?.count || 1)
              : prev.ffdCount,
          errCount: prev.errCount + 1,
          alerts: [...prev.alerts.slice(-19), event],
        }));
        return;
      }

      if (event.type === 'status') {
        setStatus((prev) => {
          const merged = { ...(prev || {}), ...event };
          if (prev && event.mode === 'benchmark') {
            merged.asset_dir = prev.asset_dir;
            merged.asset_files = prev.asset_files;
            merged.asset_bytes = prev.asset_bytes;
            merged.ingested_tokens = prev.ingested_tokens;
            merged.ocean_bytes = prev.ocean_bytes;
            merged.vocab_size = prev.vocab_size;
            merged.active_vocab = prev.active_vocab;
            merged.weights_file = prev.weights_file;
            merged.weights_exists = prev.weights_exists;
            merged.vocab_exists = prev.vocab_exists;
            merged.estimated_size_bytes = prev.estimated_size_bytes;
            merged.estimated_parameters = prev.estimated_parameters;
            merged.estimated_time_seconds = prev.estimated_time_seconds;
          }
          return merged;
        });
        if (typeof event.cached_prefix === 'number') {
          setChatMetrics((prev) => ({
            ...prev,
            cachedPrefix: event.cached_prefix,
            cacheCapacity: event.cache_capacity || event.context_window || prev.cacheCapacity,
          }));
        }
        if (event.mode === 'chat' && runningModeRef.current === '--chat' && !chatSyncedRef.current) {
          chatSyncedRef.current = true;
          const s = chatSettingsRef.current;
          axiomBridge.sendControl({ type: 'set_param', key: 'mode', value: s.mode }).catch(() => {});
          axiomBridge.sendControl({ type: 'set_param', key: 'temp', value: Number(s.temp.toFixed(2)) }).catch(() => {});
          axiomBridge.sendControl({ type: 'set_param', key: 'rep', value: Number(s.rep.toFixed(2)) }).catch(() => {});
          axiomBridge.sendControl({ type: 'set_param', key: 'topk', value: s.topK }).catch(() => {});
          axiomBridge.sendControl({ type: 'set_param', key: 'topp', value: Number(s.topP.toFixed(2)) }).catch(() => {});
          axiomBridge.sendControl({ type: 'set_param', key: 'max', value: s.maxTokens }).catch(() => {});
        }
        return;
      }

      if (event.type === 'step') {
        setLatestStep(event);
        updateVramFromEvent(event);
        setTrainPoints((prev) => {
          const next = [...prev, { step: event.step, loss: event.loss }];
          return next.length > MAX_CHART_POINTS ? next.slice(next.length - MAX_CHART_POINTS) : next;
        });
        if (event.has_val && Number.isFinite(event.val_loss)) {
          setValPoints((prev) => {
            const next = [...prev, { step: event.step, loss: event.val_loss }];
            return next.length > MAX_CHART_POINTS ? next.slice(next.length - MAX_CHART_POINTS) : next;
          });
        }
        if (event.has_best_val && Number.isFinite(event.best_val_loss)) {
          setBestValLoss(event.best_val_loss);
        } else if (event.has_val && Number.isFinite(event.val_loss)) {
          setBestValLoss((prev) => (prev === null ? event.val_loss : Math.min(prev, event.val_loss)));
        }
        const valText = event.has_val ? ` | Val ${Number(event.val_loss).toFixed(4)}` : '';
        appendLog(
          setBulkLogs,
          'info',
          `[Step ${event.step}/${event.max_steps}] Loss ${Number(event.loss).toFixed(4)} | Rolling ${Number(event.rolling_loss).toFixed(4)}${valText} | |G| ${Number(event.grad_norm).toFixed(2)} | ${Math.round(event.tok_s).toLocaleString()} tok/s`
        );
        return;
      }

      if (event.type === 'chat_token') {
        setStreamingReply((prev) => {
          const updated = {
            text: (prev?.text || '') + (event.text || ''),
            ttftMs: event.ttft_ms ?? prev?.ttftMs ?? 0,
            tokS: event.tok_s ?? prev?.tokS ?? 0,
            tokens: event.tokens ?? (prev?.tokens || 0) + 1,
          };
          streamingReplyRef.current = updated;
          return updated;
        });
        if (typeof event.cached_prefix === 'number') {
          setChatMetrics((prev) => ({
            ...prev,
            lastTtftMs: event.ttft_ms ?? prev.lastTtftMs,
            lastTokS: event.tok_s ?? prev.lastTokS,
            cachedPrefix: event.cached_prefix,
            cacheCapacity: event.cache_capacity || prev.cacheCapacity,
          }));
        }
        return;
      }

      if (event.type === 'chat_done') {
        const finalStream = streamingReplyRef.current;
        streamingReplyRef.current = null;
        setStreamingReply(null);
        updateVramFromEvent(event);
        setChatMessages((prev) => [
          ...prev,
          {
            id: nextId(),
            role: 'assistant',
            text: finalStream?.text || '',
            ttftMs: event.ttft_ms ?? finalStream?.ttftMs ?? 0,
            tokS: event.tok_s ?? finalStream?.tokS ?? 0,
            tokens: event.tokens ?? finalStream?.tokens ?? 0,
            reason: event.reason || null,
          },
        ]);
        setChatMetrics({
          lastTtftMs: event.ttft_ms ?? 0,
          lastTokS: event.tok_s ?? 0,
          cachedPrefix: event.cached_prefix ?? 0,
          cacheCapacity: event.cache_capacity ?? 1024,
        });
        setDiagState((prev) => ({
          ...prev,
          eosStops: event.eos_hit ? prev.eosStops + 1 : prev.eosStops,
          capHits: !event.eos_hit && event.reason === 'max_tokens' ? prev.capHits + 1 : prev.capHits,
        }));
        return;
      }

      if (event.type === 'chat_cleared') {
        setChatMetrics((prev) => ({
          ...prev,
          cachedPrefix: 0,
          cacheCapacity: event.cache_capacity || prev.cacheCapacity,
        }));
        return;
      }

      if (event.type === 'bench') {
        updateVramFromEvent(event);
        if (event.stage === 1) {
          setBenchResults((prev) => ({ ...prev, stage1: event }));
          appendLog(
            setBenchLogs,
            'ok',
            `[Stage 1/3] KV-Cached Decode (${event.passes} passes): TTFT ${Number(event.ttft_ms).toFixed(1)} ms | ${Number(event.tok_s).toFixed(1)} tok/s (${Number(event.latency_ms).toFixed(2)} ms/tok) | BW ${Number(event.bw_gbs).toFixed(1)} GB/s (${Number(event.bw_pct).toFixed(1)}%)`
          );
        }
        if (event.stage === 2) {
          setBenchResults((prev) => ({ ...prev, stage2: event }));
          appendLog(
            setBenchLogs,
            'ok',
            `[Stage 2/3] VRAM Bus Stress: Allocated ${Number(event.alloc_gb).toFixed(2)} GB (${Number(event.headroom_gb).toFixed(2)} GB headroom) | GDDR6 Stream ${Number(event.bw_gbs).toFixed(1)} GB/s (${Number(event.bw_pct).toFixed(1)}% bus)`
          );
        }
        if (event.stage === 3) {
          setBenchResults((prev) => ({ ...prev, stage3: event }));
          appendLog(
            setBenchLogs,
            'ok',
            `[Stage 3/3] CUTLASS Saturation (M=${event.m}, N=${event.n}, K=${event.k}, ${event.iters} sweeps): ${Number(event.tflops).toFixed(1)} TFLOPs (${Number(event.mfu).toFixed(1)}% MFU) | ${Number(event.sweep_ms).toFixed(2)} ms/sweep | Stability ${Number(event.stability_pct).toFixed(1)}%`
          );
        }
        return;
      }

      if (event.type === 'test' && event.suite) {
        setSuiteStates((prev) => ({
          ...prev,
          [event.suite]: {
            status: event.status || prev[event.suite]?.status || 'running',
            passed:
              typeof event.passed === 'number'
                ? event.passed
                : (prev[event.suite]?.passed ?? null),
            failed:
              typeof event.failed === 'number'
                ? event.failed
                : (prev[event.suite]?.failed ?? null),
          },
        }));
        return;
      }

      if (event.type === 'log') {
        const mode = runningModeRef.current;
        const level = event.level || 'info';
        if (level === 'error') {
          setDiagState((prev) => ({ ...prev, errCount: prev.errCount + 1 }));
        }
        if (mode === '--benchmark') {
          appendLog(setBenchLogs, level, event.text || '');
        } else if (mode === '--test') {
          appendLog(setTestLogs, level, event.text || '');
        } else if (mode === '--chat') {
          appendLog(setChatLogs, level, event.text || '');
        } else {
          appendLog(setBulkLogs, level, event.text || '');
        }
        return;
      }

      if (event.type === 'exit') {
        const exitedMode = event.mode || runningModeRef.current;
        runningModeRef.current = null;
        streamingReplyRef.current = null;
        chatSyncedRef.current = false;
        setRunningMode(null);
        setStreamingReply(null);
        setLastExitCode(event.code ?? 0);
        if (exitedMode === '--bulk') {
          appendLog(
            setBulkLogs,
            event.code === 0 ? 'ok' : 'error',
            `[Process] app.exe --bulk exited with code ${event.code ?? 0}`
          );
        } else if (exitedMode === '--benchmark') {
          appendLog(
            setBenchLogs,
            event.code === 0 ? 'ok' : 'error',
            `[Process] app.exe --benchmark exited with code ${event.code ?? 0}`
          );
        } else if (exitedMode === '--chat') {
          appendLog(
            setChatLogs,
            event.code === 0 ? 'info' : 'error',
            `[Process] app.exe --chat exited with code ${event.code ?? 0}`
          );
        }
        axiomBridge.start('--status').catch(() => {});
      }
    });

    axiomBridge.start('--status').catch(() => {});
    return unsubscribe;
  }, [appendLog, bridgeConnected, updateVramFromEvent]);

  const launchMode = async (mode, args = []) => {
    setLastExitCode(null);
    runningModeRef.current = mode;
    setRunningMode(mode);
    try {
      await axiomBridge.start(mode, args);
    } catch (err) {
      runningModeRef.current = null;
      setRunningMode(null);
      appendLog(setBulkLogs, 'error', err.message || 'Failed to launch engine.');
    }
  };

  const handleStartBulk = (args) => {
    setLatestStep(null);
    setBestValLoss(null);
    setTrainPoints([]);
    setValPoints([]);
    setBulkLogs([]);
    setActiveTab('bulk');
    launchMode('--bulk', args);
  };

  const handleStartChat = () => {
    setStreamingReply(null);
    streamingReplyRef.current = null;
    chatSyncedRef.current = false;
    setChatLogs([]);
    setActiveTab('chat');
    launchMode('--chat');
  };

  const handleUpdateChatSetting = (field, value) => {
    setChatSettings((prev) => ({ ...prev, [field]: value }));
  };

  const handleSendChatPrompt = async (prompt) => {
    setChatMessages((prev) => [...prev, { id: nextId(), role: 'user', text: prompt }]);
    const initialStream = { text: '', ttftMs: 0, tokS: 0, tokens: 0 };
    streamingReplyRef.current = initialStream;
    setStreamingReply(initialStream);
    try {
      await axiomBridge.sendLine(prompt);
    } catch (err) {
      streamingReplyRef.current = null;
      setStreamingReply(null);
      setChatMessages((prev) => [
        ...prev,
        { id: nextId(), role: 'system', text: `[Error] ${err.message}` },
      ]);
    }
  };

  const handleClearChat = async () => {
    setChatMessages([]);
    if (runningModeRef.current === '--chat') {
      await axiomBridge.sendControl({ type: 'cmd', op: 'clear' }).catch(() => {});
    }
  };

  const handleRunBenchmark = () => {
    setBenchResults({ stage1: null, stage2: null, stage3: null });
    setBenchLogs([]);
    setActiveTab('benchmark');
    launchMode('--benchmark');
  };

  const handleRunTests = () => {
    setSuiteStates(createInitialSuites());
    setTestLogs([]);
    setActiveTab('tests');
    launchMode('--test');
  };

  const handleSendCommand = async (cmd) => {
    try {
      await axiomBridge.sendLine(cmd);
    } catch (err) {
      appendLog(setBulkLogs, 'error', err.message || 'Failed to send stdin command.');
    }
  };

  const handleSendControl = async (frame) => {
    try {
      await axiomBridge.sendControl(frame);
    } catch (err) {
      appendLog(
        runningModeRef.current === '--chat' ? setChatLogs : setBulkLogs,
        'error',
        err.message || 'Failed to send control frame.'
      );
    }
  };

  const handleStop = async () => {
    await axiomBridge.stop();
    runningModeRef.current = null;
    streamingReplyRef.current = null;
    chatSyncedRef.current = false;
    setRunningMode(null);
    setStreamingReply(null);
    axiomBridge.start('--status').catch(() => {});
  };

  const handleRefreshStatus = () => {
    if (!bridgeConnected || runningMode !== null) return;
    axiomBridge.start('--status').catch(() => {});
  };

  const passedSuites = TEST_SUITE_NAMES.filter((s) => suiteStates[s]?.status === 'pass').length;
  const failedSuites = TEST_SUITE_NAMES.filter((s) => suiteStates[s]?.status === 'fail').length;
  const completedSuites = passedSuites + failedSuites;
  const testProgressPct = (completedSuites / TEST_SUITE_NAMES.length) * 100;
  const benchStage = [benchResults.stage1, benchResults.stage2, benchResults.stage3].filter(
    Boolean
  ).length;

  return (
    <div className="min-h-screen p-3 md:p-5">
      <div className="max-w-[1440px] mx-auto space-y-4">
        {!bridgeConnected && (
          <div className="rounded-xl px-4 py-2.5 bg-amber-500/10 border border-amber-500/35 text-xs font-mono text-amber-200 flex items-center justify-between gap-3">
            <span>
              Browser preview detected (window.axiomBridge unavailable). Launch native Electron
              desktop host with <code className="text-sky-300">npm run desktop</code> inside{' '}
              <code className="text-sky-300">ui/</code> to connect directly to{' '}
              <code className="text-sky-300">core/app.exe</code>.
            </span>
          </div>
        )}

        <HeaderBar
          activeTab={activeTab}
          runningMode={runningMode}
          bridgeConnected={bridgeConnected}
          status={status}
          latestStep={latestStep}
          chatMetrics={chatMetrics}
          testProgressPct={testProgressPct}
          completedSuites={completedSuites}
          passedSuites={passedSuites}
          failedSuites={failedSuites}
          totalSuites={TEST_SUITE_NAMES.length}
          benchStage={benchStage}
          lastExitCode={lastExitCode}
        />

        <div className="grid grid-cols-1 lg:grid-cols-12 gap-4">
          <Sidebar
            activeTab={activeTab}
            onSelectTab={setActiveTab}
            runningMode={runningMode}
            status={status}
            latestStep={latestStep}
            benchResults={benchResults}
            passedSuites={passedSuites}
            totalSuites={TEST_SUITE_NAMES.length}
            onRefreshStatus={handleRefreshStatus}
          />

          <main className="lg:col-span-9 space-y-4">
            {activeTab === 'bulk' && (
              <BulkView
                runningMode={runningMode}
                bridgeConnected={bridgeConnected}
                status={status}
                latestStep={latestStep}
                bestValLoss={bestValLoss}
                diagState={diagState}
                trainPoints={trainPoints}
                valPoints={valPoints}
                logs={bulkLogs}
                onStartBulk={handleStartBulk}
                onSendControl={handleSendControl}
                onStop={handleStop}
                onClearLogs={() => setBulkLogs([])}
              />
            )}

            {activeTab === 'chat' && (
              <ChatView
                runningMode={runningMode}
                bridgeConnected={bridgeConnected}
                status={status}
                diagState={diagState}
                messages={chatMessages}
                chatLogs={chatLogs}
                streamingReply={streamingReply}
                chatMetrics={chatMetrics}
                chatSettings={chatSettings}
                onUpdateChatSetting={handleUpdateChatSetting}
                onStartChat={handleStartChat}
                onSendPrompt={handleSendChatPrompt}
                onSendControl={handleSendControl}
                onSendCommand={handleSendCommand}
                onClearChat={handleClearChat}
                onStop={handleStop}
              />
            )}

            {activeTab === 'benchmark' && (
              <BenchmarkView
                runningMode={runningMode}
                bridgeConnected={bridgeConnected}
                status={status}
                benchResults={benchResults}
                benchLogs={benchLogs}
                onRunBenchmark={handleRunBenchmark}
                onStop={handleStop}
              />
            )}

            {activeTab === 'tests' && (
              <TestsView
                runningMode={runningMode}
                bridgeConnected={bridgeConnected}
                suiteStates={suiteStates}
                testLogs={testLogs}
                onRunTests={handleRunTests}
                onStop={handleStop}
              />
            )}
          </main>
        </div>
      </div>
    </div>
  );
}
