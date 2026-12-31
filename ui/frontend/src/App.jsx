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

export default function App() {
  const bridgeConnected = hasDesktopBridge();
  const [activeTab, setActiveTab] = useState('bulk');
  const [runningMode, setRunningMode] = useState(null);
  const [lastExitCode, setLastExitCode] = useState(null);
  const [status, setStatus] = useState(null);

  // Bulk training state
  const [latestStep, setLatestStep] = useState(null);
  const [trainPoints, setTrainPoints] = useState([]);
  const [valPoints, setValPoints] = useState([]);
  const [bulkLogs, setBulkLogs] = useState([]);

  // Chat state
  const [chatMessages, setChatMessages] = useState([]);
  const [streamingReply, setStreamingReply] = useState(null);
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

  useEffect(() => {
    if (!bridgeConnected) return undefined;

    const unsubscribe = axiomBridge.onEvent((event) => {
      if (!event || typeof event.type !== 'string') return;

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
        return;
      }

      if (event.type === 'step') {
        setLatestStep(event);
        setTrainPoints((prev) => {
          const next = [...prev, { step: event.step, loss: event.loss }];
          return next.length > MAX_CHART_POINTS ? next.slice(next.length - MAX_CHART_POINTS) : next;
        });
        if (event.has_val) {
          setValPoints((prev) => {
            const next = [...prev, { step: event.step, loss: event.val_loss }];
            return next.length > MAX_CHART_POINTS ? next.slice(next.length - MAX_CHART_POINTS) : next;
          });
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
        return;
      }

      if (event.type === 'chat_done') {
        const finalStream = streamingReplyRef.current;
        streamingReplyRef.current = null;
        setStreamingReply(null);
        setChatMessages((prev) => [
          ...prev,
          {
            id: nextId(),
            role: 'assistant',
            text: finalStream?.text || '',
            ttftMs: event.ttft_ms ?? finalStream?.ttftMs ?? 0,
            tokS: event.tok_s ?? finalStream?.tokS ?? 0,
            tokens: event.tokens ?? finalStream?.tokens ?? 0,
          },
        ]);
        setChatMetrics({
          lastTtftMs: event.ttft_ms ?? 0,
          lastTokS: event.tok_s ?? 0,
          cachedPrefix: event.cached_prefix ?? 0,
          cacheCapacity: event.cache_capacity ?? 1024,
        });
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
        if (event.stage === 1) setBenchResults((prev) => ({ ...prev, stage1: event }));
        if (event.stage === 2) setBenchResults((prev) => ({ ...prev, stage2: event }));
        if (event.stage === 3) setBenchResults((prev) => ({ ...prev, stage3: event }));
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
        if (mode === '--benchmark') {
          appendLog(setBenchLogs, event.level || 'info', event.text || '');
        } else if (mode === '--test') {
          appendLog(setTestLogs, event.level || 'info', event.text || '');
        } else if (mode === '--chat') {
          setChatMessages((prev) => [
            ...prev,
            { id: nextId(), role: 'system', text: event.text || '' },
          ]);
        } else {
          appendLog(setBulkLogs, event.level || 'info', event.text || '');
        }
        return;
      }

      if (event.type === 'exit') {
        const exitedMode = event.mode || runningModeRef.current;
        runningModeRef.current = null;
        streamingReplyRef.current = null;
        setRunningMode(null);
        setStreamingReply(null);
        setLastExitCode(event.code ?? 0);
        if (exitedMode === '--bulk') {
          appendLog(
            setBulkLogs,
            event.code === 0 ? 'ok' : 'error',
            `[Process] app.exe --bulk exited with code ${event.code ?? 0}`
          );
          axiomBridge.start('--status').catch(() => {});
        }
      }
    });

    axiomBridge.start('--status').catch(() => {});
    return unsubscribe;
  }, [appendLog, bridgeConnected]);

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
    setTrainPoints([]);
    setValPoints([]);
    setBulkLogs([]);
    setActiveTab('bulk');
    launchMode('--bulk', args);
  };

  const handleStartChat = () => {
    setStreamingReply(null);
    streamingReplyRef.current = null;
    setActiveTab('chat');
    launchMode('--chat');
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
      await axiomBridge.sendLine('clear').catch(() => {});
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

  const handleStop = async () => {
    await axiomBridge.stop();
    runningModeRef.current = null;
    streamingReplyRef.current = null;
    setRunningMode(null);
    setStreamingReply(null);
  };

  const handleRefreshStatus = () => {
    if (!bridgeConnected || runningMode !== null) return;
    axiomBridge.start('--status').catch(() => {});
  };

  const passedSuites = TEST_SUITE_NAMES.filter((s) => suiteStates[s]?.status === 'pass').length;
  const completedSuites = TEST_SUITE_NAMES.filter(
    (s) => suiteStates[s]?.status === 'pass' || suiteStates[s]?.status === 'fail'
  ).length;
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
          testProgressPct={testProgressPct}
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
                trainPoints={trainPoints}
                valPoints={valPoints}
                logs={bulkLogs}
                onStartBulk={handleStartBulk}
                onSendCommand={handleSendCommand}
                onStop={handleStop}
                onClearLogs={() => setBulkLogs([])}
              />
            )}

            {activeTab === 'chat' && (
              <ChatView
                runningMode={runningMode}
                bridgeConnected={bridgeConnected}
                status={status}
                messages={chatMessages}
                streamingReply={streamingReply}
                chatMetrics={chatMetrics}
                onStartChat={handleStartChat}
                onSendPrompt={handleSendChatPrompt}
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
