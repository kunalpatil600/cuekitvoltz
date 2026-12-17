import React from 'react';
import type { CSSProperties } from 'react';
import { useCurrentFrame } from 'remotion';
import type { Motion } from '../core/motion';

// A rolling-digit counter. Each digit is a vertical strip 0-9-0; a digit only rolls while the one below
// it carries, like a real odometer, so big numbers read as magnitude first and settle on the exact
// value. Tabular figures; slots are sized to the final number so nothing jumps sideways.
//
//   <Odometer value={tween({ at, dur: 36, from: 0, to: 4000, ease: ease.out })} format={{ comma: true, suffix: '+' }} />

export type OdometerFormat = { comma?: boolean; prefix?: string; suffix?: string; decimals?: number; /** minimum digits, zero-padded (e.g. 2 for minutes) */ pad?: number };

const FADE = 'linear-gradient(180deg, transparent 0%, #000 24%, #000 76%, transparent 100%)';

const digitPos = (v: number, p: number) => {
  // position of digit p (0 = units) for the continuous value v (in units of the last decimal)
  const P = 10 ** p;
  const base = Math.floor(v / P) % 10;
  const below = v % P;
  const carry = Math.max(0, below - (P - 1)); // 0..1 while the lower digits roll past 9
  return base + carry;
};

export const Odometer: React.FC<{
  value: Motion;
  /** the value it settles on: sizes the slots (default: value at frame 1e6) */
  final?: number;
  format?: OdometerFormat;
  style?: CSSProperties;
  /** height of a digit cell in em (line box) */
  line?: number;
}> = ({ value, final, format = {}, style, line = 1.1 }) => {
  const f = useCurrentFrame();
  const dec = format.decimals ?? 0;
  const scale = 10 ** dec;
  const target = Math.round((final ?? value(1e6)) * scale);
  const v = Math.max(0, value(f) * scale);
  const nDigits = Math.max(1, format.pad ?? 0, String(Math.abs(target)).length);
  const slots: React.ReactNode[] = [];
  for (let p = nDigits - 1; p >= 0; p--) {
    const pos = digitPos(v, p);
    // leading digits fade in as the value grows past them
    const lead = p > 0 && p >= dec && p >= (format.pad ?? 0) ? Math.min(1, Math.max(0, (Math.log10(Math.max(1, v)) - p) * 3 + 1)) : 1;
    slots.push(
      <span key={`d${p}`} data-qa-ignore style={{ display: 'inline-block', height: `${line}em`, overflow: 'hidden', verticalAlign: 'top', opacity: lead, width: lead < 0.02 ? 0 : undefined,
        // fade the cell's top and bottom so a digit mid-roll reads as motion, not a torn glyph
        WebkitMaskImage: FADE, maskImage: FADE }}>
        <span style={{ display: 'block', transform: `translateY(${-pos * line}em)` }}>
          {Array.from({ length: 11 }, (_, i) => <span key={i} style={{ display: 'block', height: `${line}em`, lineHeight: `${line}em` }}>{i % 10}</span>)}
        </span>
      </span>,
    );
    if (format.comma && p > dec && (p - dec) % 3 === 0) slots.push(<span key={`c${p}`} style={{ opacity: lead }}>,</span>);
    if (dec && p === dec) slots.push(<span key="dot">.</span>);
  }
  return (
    <span style={{ display: 'inline-flex', fontVariantNumeric: 'tabular-nums', lineHeight: `${line}em`, whiteSpace: 'pre', ...style }}>
      {format.prefix}
      {slots}
      {format.suffix}
    </span>
  );
};
