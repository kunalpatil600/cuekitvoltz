import React from 'react';
import type { CSSProperties, ReactNode } from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import { mixColor } from '../core/color';
import { springValue } from '../motion/spring';
import type { SpringConfig } from '../motion/spring';
import { vis } from './track';

// One shape, never cut: a container that becomes every state of the story (a pill → a search bar → a
// card → a player) by springing its edges, radius and colour, while its content swaps with a short blur.
// The leading edge of each move runs on a stiffer spring than the trailing one, so the shape stretches
// as it travels and settles back (the liquid tab-pill feel). An optional dashed ghost marks where the
// previous state was, so the eye sees where the change came from.
//
//   <MorphBox states={[
//     { at: 0,  x: 400, y: 500, w: 280, h: 80, r: 40, bg: '#171717', content: <Typewriter … /> },
//     { at: 45, x: 160, y: 420, w: 760, h: 520, r: 28, bg: '#F4F1EA', content: <Results /> },
//   ]} ghost />

export type MorphState = {
  at: number; x: number; y: number; w: number; h: number; r?: number; bg?: string;
  border?: string; shadow?: string;
  content?: ReactNode;
  /** spring for this move (default smooth, 0.55 s) */
  spring?: SpringConfig;
  /** frames after `at` before the new content enters (default: ~40 % of the move) */
  contentDelay?: number;
};

type Edge = { v0: number; ev: [number, number, SpringConfig][] };
const lead = (s: SpringConfig): SpringConfig => ({ ...s, duration: s.duration * 0.62 });
const trail = (s: SpringConfig): SpringConfig => ({ ...s, duration: s.duration * 1.18, bounce: 0 });
const evalEdge = (e: Edge, f: number, fps: number) => e.ev.reduce((v, [at, d, c]) => v + d * springValue((f - at) / fps, c), e.v0);

export const MorphBox: React.FC<{
  states: MorphState[];
  /** the stretch: 0 = all edges on the same spring, 1 = full leading/trailing split */
  stretch?: number;
  ghost?: boolean;
  style?: CSSProperties;
  /** padding inside the box for content */
  pad?: number;
}> = ({ states, stretch = 1, ghost = false, style, pad = 0 }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const S = [...states].sort((a, b) => a.at - b.at);
  const def: SpringConfig = { duration: 0.55, bounce: 0.04 };
  // four edges, each with its own event list
  const E = { l: { v0: S[0].x, ev: [] } as Edge, r: { v0: S[0].x + S[0].w, ev: [] } as Edge, t: { v0: S[0].y, ev: [] } as Edge, b: { v0: S[0].y + S[0].h, ev: [] } as Edge };
  const R: Edge = { v0: S[0].r ?? 24, ev: [] };
  for (let i = 1; i < S.length; i++) {
    const a = S[i - 1], b = S[i];
    const cfg = b.spring ?? def;
    const k = stretch;
    const mix = (fast: boolean): SpringConfig => {
      const x = fast ? lead(cfg) : trail(cfg);
      return { duration: cfg.duration + (x.duration - cfg.duration) * k, bounce: fast ? cfg.bounce : (cfg.bounce ?? 0) * (1 - k) };
    };
    const dx = b.x + b.w / 2 - (a.x + a.w / 2), dy = b.y + b.h / 2 - (a.y + a.h / 2);
    E.l.ev.push([b.at, b.x - a.x, mix(dx < 0)]);
    E.r.ev.push([b.at, b.x + b.w - (a.x + a.w), mix(dx >= 0)]);
    E.t.ev.push([b.at, b.y - a.y, mix(dy < 0)]);
    E.b.ev.push([b.at, b.y + b.h - (a.y + a.h), mix(dy >= 0)]);
    R.ev.push([b.at, (b.r ?? 24) - (a.r ?? 24), cfg]);
  }
  const l = evalEdge(E.l, f, fps), r = evalEdge(E.r, f, fps), t = evalEdge(E.t, f, fps), b = evalEdge(E.b, f, fps);
  const rad = Math.max(0, evalEdge(R, f, fps));
  // colour: mix toward each state's bg on its own spring progress
  let bg = S[0].bg ?? 'transparent';
  let idx = 0;
  for (let i = 1; i < S.length; i++) {
    if (f >= S[i].at) idx = i;
    const p = Math.min(1, Math.max(0, springValue((f - S[i].at) / fps, { duration: (S[i].spring ?? def).duration, bounce: 0 })));
    if (S[i].bg && bg.startsWith('#') && S[i].bg!.startsWith('#')) bg = mixColor(bg, S[i].bg!, p);
    else if (p > 0.5 && S[i].bg) bg = S[i].bg!;
  }
  const cur = S[idx];
  const prev = idx > 0 ? S[idx - 1] : null;
  const ghostA = ghost && prev ? Math.min(1, (f - cur.at) / 6) * Math.max(0, 1 - (f - cur.at - fps * 1.6) / 10) : 0;
  return (
    <>
      {ghostA > 0 && prev && (
        <div style={{ position: 'absolute', left: prev.x, top: prev.y, width: prev.w, height: prev.h, borderRadius: prev.r ?? 24,
          border: `2px dashed ${typeof cur.bg === 'string' && cur.bg.startsWith('#') ? mixColor(cur.bg, '#888888', 0.6) : 'rgba(128,128,128,0.6)'}`, opacity: ghostA * 0.7 }} />
      )}
      <div style={{ position: 'absolute', left: l, top: t, width: Math.max(0, r - l), height: Math.max(0, b - t), borderRadius: rad, background: bg,
        border: cur.border, boxShadow: cur.shadow, overflow: 'hidden', ...style }}>
        {S.map((s, i) => {
          if (!s.content) return null;
          const next = S[i + 1];
          const enter = s.at + (i === 0 ? 0 : s.contentDelay ?? Math.round((s.spring ?? def).duration * fps * 0.4));
          const v = vis(f, fps, enter, next ? next.at : undefined);
          if (!v.shown) return null;
          return (
            <div key={i} style={{ position: 'absolute', inset: pad, opacity: v.opacity, filter: v.blur > 0.2 ? `blur(${v.blur}px)` : undefined, transform: `translateY(${v.y}px)` }}>
              {s.content}
            </div>
          );
        })}
      </div>
    </>
  );
};
