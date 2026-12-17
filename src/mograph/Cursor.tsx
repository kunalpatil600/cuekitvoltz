import React from 'react';
import { useCurrentFrame, useVideoConfig } from 'remotion';
import { springValue } from '../motion/spring';
import type { SpringConfig } from '../motion/spring';
import { useTheme } from '../theme/theme';

// A cursor that decides: it travels on a bowed path (x and y on different springs), leans with its
// speed, leaves a short tapered trail when fast, pauses before a click, dips on the press and throws a
// ripple ring. An optional name pill trails it (an agent's cursor: "agent", "You").
//
//   const cur = cursorPath([{ at: 0, x: 900, y: 700 }, { at: 20, x: 420, y: 520, click: true }], fps);
//   <Cursor path={cur} label="agent" />
//   cur.clickAt(1)  // frame of the 2nd waypoint's press, for the UI response / SFX

export type Waypoint = { at: number; x: number; y: number; click?: boolean };
export type CursorPath = {
  x: (f: number) => number; y: (f: number) => number;
  /** 0 → 1 press depth around each click */
  press: (f: number) => number;
  /** frames since the most recent click (Infinity before any) */
  sinceClick: (f: number) => number;
  /** frame of the press at waypoint i (arrival + pause) */
  clickAt: (i: number) => number;
  clicks: number[];
};

const X_SPRING: SpringConfig = { duration: 0.55, bounce: 0.04 };
const Y_SPRING: SpringConfig = { duration: 0.7, bounce: 0 };

export const cursorPath = (points: Waypoint[], fps: number, { pause = 0.15 } = {}): CursorPath => {
  const sum = (sel: 'x' | 'y', cfg: SpringConfig) => (f: number) => {
    let v = points[0][sel];
    for (let i = 1; i < points.length; i++) v += (points[i][sel] - points[i - 1][sel]) * springValue((f - points[i].at) / fps, cfg);
    return v;
  };
  // a press happens once the cursor has (nearly) arrived, plus a short decision pause
  const arrive = 0.6 * fps;
  const clicks = points.map((p, i) => (p.click ? p.at + (i === 0 ? 0 : arrive) + pause * fps : NaN));
  const real = clicks.filter((c) => !Number.isNaN(c));
  return {
    x: sum('x', X_SPRING),
    y: sum('y', Y_SPRING),
    press: (f) => real.reduce((m, c) => Math.max(m, Math.exp(-(((f - c) / (0.045 * fps)) ** 2))), 0),
    sinceClick: (f) => { const past = real.filter((c) => c <= f); return past.length ? f - past[past.length - 1] : Infinity; },
    clickAt: (i) => clicks[i],
    clicks: real,
  };
};

export const Cursor: React.FC<{
  path: CursorPath; label?: string; color?: string; labelColor?: string;
  size?: number; trail?: boolean; ripple?: boolean;
  /** name pill font size in px (default 0.4 × size; keep ≥ 30 px on shorts) */
  labelSize?: number;
  /** fade the cursor in from this frame / out after this frame */
  from?: number; until?: number;
}> = ({ path, label, color, labelColor = '#fff', size = 46, labelSize, trail = true, ripple = true, from = -Infinity, until = Infinity }) => {
  const f = useCurrentFrame();
  const { fps } = useVideoConfig();
  const theme = useTheme();
  const c = color ?? theme.accent;
  const x = path.x(f), y = path.y(f);
  const vx = (x - path.x(f - 1)) * fps, vy = (y - path.y(f - 1)) * fps; // px/s
  const speed = Math.hypot(vx, vy);
  const lean = Math.max(-14, Math.min(14, -vx * 0.0045));
  const press = 1 - 0.16 * path.press(f);
  const born = Math.min(1, Math.max(0, (f - from) / 6)) * Math.min(1, Math.max(0, (until - f) / 6));
  if (born <= 0) return null;
  // trail: earlier positions on the same pure path, tapered, only when fast
  const trailA = Math.min(1, Math.max(0, (speed - 500) / 2500));
  const pts: [number, number][] = [];
  if (trail && trailA > 0) for (let k = 0; k <= 10; k++) pts.push([path.x(f - k * 0.27), path.y(f - k * 0.27)]);
  const since = path.sinceClick(f);
  const rip = ripple && since < 0.4 * fps ? since / (0.4 * fps) : -1;
  return (
    <div style={{ position: 'absolute', inset: 0, pointerEvents: 'none', opacity: born }}>
      {pts.length > 1 && (
        <svg style={{ position: 'absolute', inset: 0, overflow: 'visible' }} width="100%" height="100%">
          {pts.slice(1).map((p, k) => (
            <line key={k} x1={pts[k][0]} y1={pts[k][1]} x2={p[0]} y2={p[1]} stroke={c} strokeLinecap="round"
              strokeWidth={size * 0.22 * (1 - k / pts.length)} opacity={trailA * 0.5 * (1 - k / pts.length)} />
          ))}
        </svg>
      )}
      {rip >= 0 && (
        <div style={{ position: 'absolute', left: x, top: y, width: size * 1.6, height: size * 1.6, marginLeft: -size * 0.8, marginTop: -size * 0.8,
          borderRadius: '50%', border: `${Math.max(1, size * 0.06 * (1 - rip))}px solid ${c}`, transform: `scale(${0.3 + rip * 1.1})`, opacity: (1 - rip) * 0.8 }} />
      )}
      <div style={{ position: 'absolute', left: x, top: y, transformOrigin: '0 0', transform: `rotate(${lean}deg) scale(${press})` }}>
        <svg width={size} height={size} viewBox="0 0 24 24" style={{ display: 'block', overflow: 'visible', filter: 'drop-shadow(0 3px 6px rgba(0,0,0,0.25))' }}>
          <path d="M2 1.5 L2 19.5 L7 15 L10.5 22.5 L13.6 21 L10.2 13.8 L17 13.5 Z" fill={c} stroke="#fff" strokeWidth={1.6} strokeLinejoin="round" />
        </svg>
        {label && (
          <div style={{ position: 'absolute', left: size * 0.62 + Math.max(-30, Math.min(30, -vx * 0.012)), top: size * 0.78 + Math.max(-20, Math.min(20, -vy * 0.012)),
            padding: `${size * 0.1}px ${size * 0.26}px`, borderRadius: 999, background: c, color: labelColor,
            font: `600 ${labelSize ?? size * 0.4}px ${theme.font.mono}`, whiteSpace: 'nowrap', letterSpacing: '0.02em' }}>
            {label}
          </div>
        )}
      </div>
    </div>
  );
};
