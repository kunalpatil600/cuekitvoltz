import type { Motion } from '../core/motion';
import { springValue, springs } from '../motion/spring';
import type { SpringConfig } from '../motion/spring';

// A value that changes target many times, each change on its own spring. The value at a frame is the
// start value plus one spring step per change, so a new target issued mid-flight carries on from where
// the value is (no jump) and the whole thing stays a pure function of the frame.
//
//   const w = track(120, [[30, 640], [90, 900, springs.pop], [150, 120]], fps);

export type TrackKey = [at: number, value: number, spring?: SpringConfig];

export const track = (v0: number, keys: TrackKey[], fps: number, def: SpringConfig = springs.smooth): Motion => {
  const ev: [number, number, SpringConfig][] = [];
  let cur = v0;
  for (const [at, v, cfg] of [...keys].sort((a, b) => a[0] - b[0])) {
    if (v !== cur) ev.push([at, v - cur, cfg ?? def]);
    cur = v;
  }
  return (f) => {
    let v = v0;
    for (const [at, d, cfg] of ev) v += d * springValue((f - at) / fps, cfg);
    return v;
  };
};

/**
 * A zoom track interpolated in log space: zooming 1→4 feels even when each doubling takes the same
 * time. Linear zoom rushes the start and crawls at the end.
 */
export const zoomTrack = (z0: number, keys: TrackKey[], fps: number, def: SpringConfig = springs.gentle): Motion => {
  const t = track(Math.log(z0), keys.map(([at, v, c]) => [at, Math.log(v), c] as TrackKey), fps, def);
  return (f) => Math.exp(t(f));
};

/**
 * Enter on a spring, exit short and early: the visibility of a piece of content inside a morphing
 * container. Returns opacity, blur (px) and a small rise (px). Swapping two contents with `vis` windows
 * that touch never double-prints, because the old one is gone before the new one is legible.
 */
export const vis = (f: number, fps: number, at: number, out?: number, exitFrames = 4) => {
  const e = springValue((f - at) / fps, { duration: 0.32, bounce: 0 });
  const x = out == null ? 0 : Math.min(1, Math.max(0, (f - out) / exitFrames));
  const xo = x * x;
  return { opacity: e * (1 - xo), blur: (1 - e) * 10 + xo * 10, y: (1 - e) * 16 - xo * 10, shown: e * (1 - xo) > 0.001 };
};
