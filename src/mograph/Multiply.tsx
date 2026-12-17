import React from 'react';
import type { ReactNode } from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import { springValue } from '../motion/spring';

// Scale shown by multiplication: one item, big, shrinks into its slot while copies pop in around it,
// rippling outward by distance (one browser → a grid of hundreds). Pull back further with `zoomOut`
// so the grid becomes a texture.
//
//   <Multiply width={1080} height={1080} cols={8} rows={10} at={30} cell={(i, isHero) => <Card dim={!isHero} />} />

export const Multiply: React.FC<{
  width: number; height: number; cols: number; rows: number;
  /** frame the hero starts shrinking */
  at: number;
  cell: (i: number, isHero: boolean) => ReactNode;
  /** index of the hero cell (default: centre) */
  hero?: number;
  gap?: number;
  /** frames of delay per cell of distance (default 1.2) */
  each?: number;
  /** hero size at start, as a fraction of the frame width (default 0.8) */
  heroScale?: number;
  /** extra pull-back after the grid fills: scale at the end of `zoomOutDur` frames (e.g. 0.55) */
  zoomOut?: number; zoomOutAt?: number; zoomOutDur?: number;
}> = ({ width, height, cols, rows, at, cell, hero, gap = 16, each = 1.2, heroScale = 0.8, zoomOut, zoomOutAt, zoomOutDur = 45 }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const cw = (width - gap * (cols + 1)) / cols, ch = (height - gap * (rows + 1)) / rows;
  const h = hero ?? Math.floor(rows / 2) * cols + Math.floor(cols / 2);
  const hc = h % cols, hr = Math.floor(h / cols);
  const p = springValue((f - at) / fps, { duration: 0.7, bounce: 0 });
  const heroS0 = (width * heroScale) / cw;
  const hx = gap + hc * (cw + gap), hy = gap + hr * (ch + gap);
  const z = zoomOut ? 1 + (zoomOut - 1) * springValue((f - (zoomOutAt ?? at + 30)) / fps, { duration: zoomOutDur / fps, bounce: 0 }) : 1;
  const cells: ReactNode[] = [];
  for (let i = 0; i < cols * rows; i++) {
    const c = i % cols, r = Math.floor(i / cols);
    const x = gap + c * (cw + gap), y = gap + r * (ch + gap);
    if (i === h) {
      const s = heroS0 + (1 - heroS0) * p;
      const tx = (width / 2 - cw / 2 - hx) * (1 - p), ty = (height / 2 - ch / 2 - hy) * (1 - p);
      cells.push(<div key={i} style={{ position: 'absolute', left: x, top: y, width: cw, height: ch, zIndex: 2, transform: `translate(${tx}px, ${ty}px) scale(${s})` }}>{cell(i, true)}</div>);
      continue;
    }
    const d = Math.hypot(c - hc, r - hr);
    const q = springValue((f - at - 8 - d * each) / fps, { duration: 0.4, bounce: 0.1 });
    if (q <= 0.001) continue;
    cells.push(<div key={i} style={{ position: 'absolute', left: x, top: y, width: cw, height: ch, opacity: Math.min(1, q * 1.4), transform: `scale(${0.6 + 0.4 * q})` }}>{cell(i, false)}</div>);
  }
  return (
    <div style={{ position: 'relative', width, height, transform: z !== 1 ? `scale(${z})` : undefined }}>
      {cells}
    </div>
  );
};
