import React from 'react';
import type { CSSProperties } from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import { springValue } from '../motion/spring';
import { useTheme } from '../theme/theme';

// Kinetic word swap: one huge word at a time in the same slot, hard-cut on each word's frame (from
// VO.word()), with the background flipping colour as punctuation ("the next / trillion / USERS / won't
// be / people"). A word can arrive typed (`type`) or punch in with a 4-frame settle.
//
//   <WordSwap words={[{ at: VO.word('next'), text: 'the next' }, { at: VO.word('users'), text: 'users', bg: '#8BC926' }]} />

export type SwapWord = { at: number; text: string; bg?: string; color?: string; type?: boolean; size?: number; italic?: boolean };

export const WordSwap: React.FC<{
  words: SwapWord[];
  /** frame after which nothing shows (default: forever) */
  until?: number;
  size?: number; weight?: number; font?: string;
  bg?: string; color?: string;
  /** typing speed for `type` words, chars per second */
  cps?: number;
  style?: CSSProperties;
}> = ({ words, until = Infinity, size = 260, weight = 500, font, bg, color, cps = 22, style }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const theme = useTheme();
  const list = [...words].sort((a, b) => a.at - b.at);
  let i = -1;
  for (let k = 0; k < list.length; k++) if (f >= list[k].at) i = k;
  if (i < 0 || f >= until) return null;
  const w = list[i];
  const t = f - w.at;
  const text = w.type ? w.text.slice(0, Math.min(w.text.length, Math.floor((t / fps) * cps) + 1)) : w.text;
  const punch = w.type ? 1 : 1.035 - 0.035 * springValue(t / fps, { duration: 0.18, bounce: 0 });
  return (
    <div style={{ position: 'absolute', inset: 0, background: w.bg ?? bg ?? theme.bg, display: 'flex', alignItems: 'center', justifyContent: 'center', ...style }}>
      <div style={{ font: `${w.italic ? 'italic ' : ''}${weight} ${w.size ?? size}px ${font ?? theme.font.sans}`, letterSpacing: '-0.04em', lineHeight: 1,
        color: w.color ?? color ?? theme.text, transform: `scale(${punch})`, whiteSpace: 'pre' }}>
        {text}
      </div>
    </div>
  );
};
