import React from 'react';
import type { CSSProperties } from 'react';
import { random, useCurrentFrame } from 'remotion';

/**
 * Digital glitch: RGB split (text-shadow, so it works on any text color) plus a few horizontally
 * displaced slices that flicker at random. `amount` 0..1; 0 renders the children untouched.
 */
export const Glitch: React.FC<{ amount: number; seed: string; children: React.ReactNode; style?: CSSProperties }> = ({ amount, seed, children, style }) => {
  const frame = useCurrentFrame();
  if (amount <= 0.01) return <div style={{ position: 'relative', ...style }}>{children}</div>;
  const r = (k: number) => random(`${seed}-${Math.floor(frame / 2)}-${k}`);
  const burst = r(0) < 0.3 + 0.7 * amount;
  const split = (burst ? 4 + r(1) * 14 : 2) * amount;
  const shadow = `${split}px 0 rgba(255,40,80,0.85), ${-split}px 0 rgba(40,230,255,0.85)`;
  const slices = burst ? [0, 1, 2].map((k) => ({ top: r(10 + k) * 85, h: 4 + r(20 + k) * 14, dx: (r(30 + k) - 0.5) * 90 * amount })) : [];
  return (
    <div style={{ position: 'relative', ...style }}>
      <div style={{ textShadow: shadow, filter: burst ? `drop-shadow(${split}px 0 rgba(255,40,80,0.6)) drop-shadow(${-split}px 0 rgba(40,230,255,0.6))` : undefined }}>{children}</div>
      {slices.map((s, k) => (
        <div key={k} style={{ position: 'absolute', inset: 0, clipPath: `inset(${s.top}% 0 ${Math.max(0, 100 - s.top - s.h)}% 0)`, transform: `translateX(${s.dx}px)`, textShadow: shadow }}>
          {children}
        </div>
      ))}
    </div>
  );
};

/** A random burst envelope: mostly 0, short spikes. Use as `amount` around a hit. */
export const glitchBurst = (frame: number, at: number, len = 14, seed = 'gb') => {
  const t = frame - at;
  if (t < 0 || t > len) return 0;
  return (1 - t / len) * (random(`${seed}-${frame}`) < 0.7 ? 1 : 0.2);
};
