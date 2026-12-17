import React from 'react';
import type { CSSProperties, ReactNode } from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import type { Motion } from '../core/motion';

// A 2D camera over a large flat world: frame each state so it fills the screen, then push, whip or pull
// back. `x`/`y` are the world point at the centre of the screen; `zoom` should come from zoomTrack()
// (log-space) so zooms feel even. Children are laid out in world pixels.
//
//   const cx = track(540, [[60, 1400]], fps), z = zoomTrack(1, [[60, 2.2], [120, 0.6]], fps);
//   <Camera2D x={cx} y={() => 960} zoom={z}>…world…</Camera2D>

export const Camera2D: React.FC<{
  x: Motion; y: Motion; zoom?: Motion; rotate?: Motion;
  children: ReactNode; style?: CSSProperties;
}> = ({ x, y, zoom, rotate, children, style }) => {
  const f = useCurrentFrame();
  const { width, height } = useVideoConfig();
  const z = zoom ? zoom(f) : 1;
  return (
    <div style={{ position: 'absolute', inset: 0, overflow: 'hidden', ...style }}>
      <div style={{ position: 'absolute', left: 0, top: 0, transformOrigin: '0 0',
        transform: `translate(${width / 2}px, ${height / 2}px) scale(${z}) rotate(${rotate ? rotate(f) : 0}deg) translate(${-x(f)}px, ${-y(f)}px)` }}>
        {children}
      </div>
    </div>
  );
};
