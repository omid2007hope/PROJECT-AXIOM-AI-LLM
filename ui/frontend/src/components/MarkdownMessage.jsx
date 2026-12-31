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

function renderInline(text, keyPrefix) {
  const parts = [];
  const pattern = /(`[^`]+`|\*\*[^*]+\*\*|\*[^*]+\*)/g;
  let lastIdx = 0;
  let match;
  let tokenIdx = 0;

  while ((match = pattern.exec(text)) !== null) {
    if (match.index > lastIdx) {
      parts.push(text.slice(lastIdx, match.index));
    }
    const raw = match[0];
    const key = `${keyPrefix}-in-${tokenIdx++}`;
    if (raw.startsWith('`') && raw.endsWith('`')) {
      parts.push(
        <code
          key={key}
          className="px-1.5 py-0.5 rounded bg-slate-800/90 text-sky-300 font-mono text-[0.88em]"
        >
          {raw.slice(1, -1)}
        </code>
      );
    } else if (raw.startsWith('**') && raw.endsWith('**')) {
      parts.push(
        <strong key={key} className="font-semibold text-white">
          {raw.slice(2, -2)}
        </strong>
      );
    } else if (raw.startsWith('*') && raw.endsWith('*')) {
      parts.push(
        <em key={key} className="italic text-slate-200">
          {raw.slice(1, -1)}
        </em>
      );
    }
    lastIdx = match.index + raw.length;
  }

  if (lastIdx < text.length) {
    parts.push(text.slice(lastIdx));
  }
  return parts;
}

function CodeBlock({ language, code }) {
  const [copied, setCopied] = useState(false);

  const handleCopy = async () => {
    try {
      if (navigator.clipboard?.writeText) {
        await navigator.clipboard.writeText(code);
        setCopied(true);
        setTimeout(() => setCopied(false), 1400);
      }
    } catch {
      // Clipboard unavailable
    }
  };

  return (
    <div className="my-2 rounded-lg overflow-hidden border border-slate-800 bg-[#060a11]">
      <div className="px-3 py-1 bg-slate-900/90 border-b border-slate-800 flex items-center justify-between text-[10px] font-mono text-slate-400">
        <span>{language || 'code'}</span>
        <button
          type="button"
          onClick={handleCopy}
          className="text-sky-400 hover:text-sky-300 cursor-pointer"
        >
          {copied ? 'Copied' : 'Copy'}
        </button>
      </div>
      <pre className="p-3 overflow-x-auto text-xs font-mono text-slate-200 leading-relaxed">
        <code>{code}</code>
      </pre>
    </div>
  );
}

function renderTextBlocks(segment, segIdx) {
  const lines = segment.split('\n');
  const elements = [];
  let listItems = [];
  let listOrdered = false;

  const flushList = (keyIdx) => {
    if (listItems.length === 0) return;
    const Tag = listOrdered ? 'ol' : 'ul';
    elements.push(
      <Tag
        key={`list-${segIdx}-${keyIdx}`}
        className={`my-1.5 pl-5 space-y-1 ${listOrdered ? 'list-decimal' : 'list-disc'}`}
      >
        {listItems.map((item, idx) => (
          <li key={`li-${segIdx}-${keyIdx}-${idx}`} className="leading-relaxed">
            {renderInline(item, `li-${segIdx}-${keyIdx}-${idx}`)}
          </li>
        ))}
      </Tag>
    );
    listItems = [];
  };

  lines.forEach((line, lineIdx) => {
    const headingMatch = line.match(/^(#{1,3})\s+(.+)$/);
    if (headingMatch) {
      flushList(lineIdx);
      const level = headingMatch[1].length;
      const headingClass =
        level === 1
          ? 'text-base font-bold text-white mt-2.5 mb-1'
          : level === 2
            ? 'text-sm font-bold text-sky-300 mt-2 mb-1'
            : 'text-sm font-semibold text-slate-100 mt-1.5 mb-0.5';
      elements.push(
        <div key={`h-${segIdx}-${lineIdx}`} className={headingClass}>
          {renderInline(headingMatch[2], `h-${segIdx}-${lineIdx}`)}
        </div>
      );
      return;
    }

    const ulMatch = line.match(/^\s*[-*]\s+(.+)$/);
    if (ulMatch) {
      if (listItems.length > 0 && listOrdered) flushList(lineIdx);
      listOrdered = false;
      listItems.push(ulMatch[1]);
      return;
    }

    const olMatch = line.match(/^\s*\d+\.\s+(.+)$/);
    if (olMatch) {
      if (listItems.length > 0 && !listOrdered) flushList(lineIdx);
      listOrdered = true;
      listItems.push(olMatch[1]);
      return;
    }

    flushList(lineIdx);
    if (line.trim() === '') {
      elements.push(<div key={`br-${segIdx}-${lineIdx}`} className="h-2" />);
    } else {
      elements.push(
        <p key={`p-${segIdx}-${lineIdx}`} className="leading-relaxed whitespace-pre-wrap break-words">
          {renderInline(line, `p-${segIdx}-${lineIdx}`)}
        </p>
      );
    }
  });

  flushList(lines.length);
  return elements;
}

export function MarkdownMessage({ text }) {
  if (!text) return null;

  const segments = [];
  const fenceRegex = /```([a-zA-Z0-9_+-]*)\n?([\s\S]*?)```/g;
  let lastIndex = 0;
  let match;

  while ((match = fenceRegex.exec(text)) !== null) {
    if (match.index > lastIndex) {
      segments.push({ type: 'text', value: text.slice(lastIndex, match.index) });
    }
    segments.push({ type: 'code', language: match[1] || '', value: match[2].replace(/\n$/, '') });
    lastIndex = match.index + match[0].length;
  }
  if (lastIndex < text.length) {
    segments.push({ type: 'text', value: text.slice(lastIndex) });
  }

  return (
    <div className="space-y-1 text-slate-200 break-words">
      {segments.map((seg, idx) =>
        seg.type === 'code' ? (
          <CodeBlock key={`cb-${idx}`} language={seg.language} code={seg.value} />
        ) : (
          <div key={`tx-${idx}`}>{renderTextBlocks(seg.value, idx)}</div>
        )
      )}
    </div>
  );
}
