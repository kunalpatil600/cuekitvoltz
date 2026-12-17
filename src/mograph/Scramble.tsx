import React from 'react';
import type { CSSProperties } from 'react';
import { random, useCurrentFrame, useVideoConfig } from 'remotion';

// Scramble-resolve: each character cycles through random glyphs, then locks to its real letter, left to
// right. Reads as a machine decoding a label (spec labels on hardware reveals, "decipher").
// Seeded and stepped on twos, so it is deterministic and not a strobe.

const GLYPHS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789#%&/<>=+*';

export const scrambleAt = (f: number, text: string, at: number, dur: number, seed = 'scramble', glyphs = GLYPHS, hold = 0.35) => {
  if (f < at) return '';
  const n = text.length;
  const step = Math.floor(f / 2); // change glyphs every 2 frames
  let out = '';
  for (let i = 0; i < n; i++) {
    const c = text[i];
    if (c === ' ') { out += ' '; continue; }
    // char i appears at at + i/n * dur * (1 - hold), and locks `hold` of the duration later
    const appear = at + (i / Math.max(1, n)) * dur * (1 - hold);
    const lock = appear + dur * hold;
    if (f < appear) break;
    if (f >= lock) { out += c; continue; }
    const r = random(`${seed}-${i}-${step}`);
    const g = glyphs[Math.floor(r * glyphs.length)];
    out += c === c.toLowerCase() && c !== c.toUpperCase() ? g.toLowerCase() : g;
  }
  return out;
};

export const Scramble: React.FC<{
  text: string; at: number;
  /** frames from first glyph to the last one locked (default 0.8 s) */
  dur?: number; seed?: string; glyphs?: string;
  /** reserve the final width so neighbours don't shift while it types */
  reserve?: boolean;
  style?: CSSProperties;
}> = ({ text, at, dur, seed, glyphs, reserve = true, style }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const s = scrambleAt(f, text, at, dur ?? fps * 0.8, seed ?? text, glyphs);
  return (
    <span style={{ position: 'relative', display: 'inline-block', whiteSpace: 'pre', ...style }}>
      {reserve && <span style={{ visibility: 'hidden' }}>{text}</span>}
      <span style={reserve ? { position: 'absolute', left: 0, top: 0 } : undefined}>{s}</span>
    </span>
  );
};
