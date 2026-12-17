import React from 'react';
import type { CSSProperties } from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import { useTheme } from '../theme/theme';

// Typed text with a caret. A typewriter is a clock: characters advance linearly (no easing), the caret
// is solid while typing and blinks at ~2.4 Hz when idle. `takes` retypes the same slot: each take
// backspaces the previous text (fast) and types the next, e.g. a URL bar going login → redirect → sso.

export type Take = { at: number; text: string };

/** How many characters of each take are visible at frame f (pure). */
export const typedAt = (f: number, takes: Take[], cps: number, fps: number, backspaceCps = cps * 2.5) => {
  let shown = '';
  let typing = false;
  for (let i = 0; i < takes.length; i++) {
    const { at, text } = takes[i];
    if (f < at) break;
    const prev = shown;
    // delete the previous text first (only the part that differs), then type the new one
    let common = 0;
    while (common < prev.length && common < text.length && prev[common] === text[common]) common++;
    const del = prev.length - common;
    const delFrames = (del / backspaceCps) * fps;
    const typeFrames = ((text.length - common) / cps) * fps;
    const t = f - at;
    if (t < delFrames) { shown = prev.slice(0, prev.length - Math.floor((t / delFrames) * del)); typing = true; continue; }
    const k = Math.min(text.length - common, Math.floor(((t - delFrames) / typeFrames) * (text.length - common) + 1e-6));
    shown = text.slice(0, common + Math.max(0, k));
    typing = t < delFrames + typeFrames;
  }
  return { text: shown, typing };
};

export const Typewriter: React.FC<{
  /** one string typed at `at`, or several takes retyped in the same slot */
  text?: string; at?: number; takes?: Take[];
  /** characters per second (default 28 ≈ 0.035 s per character) */
  cps?: number;
  caret?: boolean; caretColor?: string; caretWidth?: number;
  /** hide the caret after this frame */
  caretUntil?: number;
  style?: CSSProperties;
}> = ({ text = '', at = 0, takes, cps = 28, caret = true, caretColor, caretWidth = 0.08, caretUntil, style }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const theme = useTheme();
  const { text: shown, typing } = typedAt(f, takes ?? [{ at, text }], cps, fps);
  const blinkOn = typing || Math.floor((f / fps) * 2.4 * 2) % 2 === 0;
  const showCaret = caret && (caretUntil == null || f < caretUntil) && f >= (takes?.[0]?.at ?? at) - fps * 0.4;
  return (
    <span style={{ whiteSpace: 'pre', ...style }}>
      {shown}
      {showCaret && (
        <span style={{ display: 'inline-block', width: `${caretWidth}em`, height: '1.05em', marginLeft: '0.06em', verticalAlign: '-0.15em',
          background: caretColor ?? theme.accent, opacity: blinkOn ? 1 : 0 }} />
      )}
    </span>
  );
};
