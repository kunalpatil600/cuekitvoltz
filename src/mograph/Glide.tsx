import React from 'react';
import type { CSSProperties, ReactNode } from 'react';

// Anti-jitter for text under slow moves. While a transform is axis-aligned, Chrome snaps glyphs to whole
// pixels, so text under a slow scale or translate sits still for a few frames and then jumps 1 px. A tilt
// too small to see (~0.6 px per 1024 px) takes the layer off the pixel grid and the motion becomes
// continuous. Wrap slowly moving text (holding pushes, Ken Burns, drifting labels); not needed for fast
// moves, which motion blur covers. Never add `will-change: transform` to text: renders split frames across
// tabs and neighbouring frames come out at different sharpness.
// Technique credit: Remocn (MIT), "Motion without jitter".

export const GLIDE_DEG = (Math.atan(0.6 / 1024) * 180) / Math.PI; // ≈ 0.0336°

/** `transform` fragment to append to a slowly moving element's transform. */
export const glide = `rotate(${GLIDE_DEG.toFixed(4)}deg)`;

export const Glide: React.FC<{ children: ReactNode; style?: CSSProperties; inline?: boolean }> = ({ children, style, inline }) => (
  <div style={{ display: inline ? 'inline-block' : undefined, transform: glide, ...style }}>{children}</div>
);
