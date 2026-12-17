import React from 'react';
import { AbsoluteFill, Audio, staticFile, useCurrentFrame, useVideoConfig } from 'remotion';
import { Sfx } from '../shared/Sfx';
import { Glitch, glitchBurst } from '../shared/Glitch';
import {
  Captions, Cut, Look, Nebula, Scene, Scenes, Stage, Starfield, Stick, crossfade, dip, ease, kitFonts, performance, spring, springs, tween, voiceScenes,
  voiceTrack, zoomThrough,
} from 'cuekitvoltz';
import type { Box, Motion, Pose } from 'cuekitvoltz';
import vo from './vo.json';

// "Are we living in a simulation?" (shorts, ~62 s): the bh-fall look (deep-space black, thin
// wide-tracked type, a stick-figure astronaut, HUD callouts) plus a wireframe 3D globe for "a world
// that is code" and an infinite screen-inside-a-screen zoom for the nested simulations. Built
// TTS-first: the voice director's sections cut the scenes and its anchors land every beat.
const C = { space: '#020306', blue: '#0092FF', sim: '#46F0C8', gold: '#F4C46B', red: '#E23B2E', text: '#EEF2F8', dim: '#9AA4B4' };
const FPS = 30;
export const VO = voiceTrack(vo, FPS);
export const SIM_DURATION = VO.frames;
const SECTIONS = ['hook', 'npc', 'future', 'build', 'loop', 'odds', 'top', 'glitch', 'outro'];
const CUTS = [18, 18, 18, 20, 18, 18, 16, 18];
const { scenes: SCENES, starts: STARTS } = voiceScenes(VO, SECTIONS, CUTS);
const rel = (i: number, f: number) => f - STARTS[i];

const float: Pose = { armL: [70, 25], armR: [55, 35], legL: [12, 18], legR: [22, -6], lean: 4, head: -6, lift: 0, shrug: 0 };
const look: Pose = { armL: [10, -10], armR: [94, 4], legL: [4, -2], legR: [6, -2], lean: 3, head: -4, lift: 0, shrug: 0 };
const ponder: Pose = { armL: [-24, -62], armR: [-60, -120], legL: [3, -2], legR: [3, -2], lean: 2, head: 9, lift: 0, shrug: 0 };
const up: Pose = { ...ponder, head: -14, lean: -2 };
/** A side-swinging walk cycle for the NPCs. */
const walk = (phase: number, speed = 0.2): Motion<Pose> => (f) => {
  const s = Math.sin(f * speed + phase);
  return { armL: [12 + 16 * s, -14], armR: [12 - 16 * s, -14], legL: [6 + 15 * s, -4 - 12 * Math.max(0, -s)], legR: [6 - 15 * s, -4 - 12 * Math.max(0, s)], lean: 2, head: 0, lift: Math.abs(s) * 4, shrug: 0 };
};

// ---------------------------------------------------------------- type, labels, background
const thin = (size: number, extra: React.CSSProperties = {}): React.CSSProperties => ({
  font: `200 ${size}px/1.1 ${kitFonts.sans}`, letterSpacing: '0.32em', textTransform: 'uppercase', color: C.text, ...extra,
});
const hud = (size = 20, extra: React.CSSProperties = {}): React.CSSProperties => ({
  font: `400 ${size}px/1.2 ${kitFonts.mono}`, letterSpacing: '0.18em', textTransform: 'uppercase', color: C.dim, ...extra,
});

/** Thin type that fades in letter by letter. */
const Spaced: React.FC<{ text: string; at: number; size: number; style?: React.CSSProperties; each?: number }> = ({ text, at, size, style, each = 1.2 }) => {
  const frame = useCurrentFrame();
  return (
    <div style={{ ...thin(size), ...style }}>
      {Array.from(text).map((ch, i) => (
        <span key={i} style={{ opacity: tween({ at: at + i * each, dur: 10 })(frame), filter: `blur(${(1 - tween({ at: at + i * each, dur: 10 })(frame)) * 6}px)` }}>{ch}</span>
      ))}
    </div>
  );
};

/** A HUD label with a hairline pointer from (x1, y1) to the label at (x2, y2). */
const Callout: React.FC<{ x1: number; y1: number; x2: number; y2: number; at: number; title: string; sub?: string; align?: 'left' | 'right'; color?: string }> = ({ x1, y1, x2, y2, at, title, sub, align = 'left', color = C.text }) => {
  const frame = useCurrentFrame();
  const { width, height } = useVideoConfig();
  const draw = tween({ at, dur: 14, ease: ease.out })(frame);
  const show = tween({ at: at + 8, dur: 10 })(frame);
  return (
    <>
      <svg width={width} height={height} style={{ position: 'absolute', left: 0, top: 0 }}>
        <circle cx={x1} cy={y1} r={5} fill={color} opacity={draw} />
        <line x1={x1} y1={y1} x2={x1 + (x2 - x1) * draw} y2={y1 + (y2 - y1) * draw} stroke={color} strokeOpacity={0.6} strokeWidth={1.5} />
      </svg>
      <div style={{ position: 'absolute', left: align === 'left' ? x2 + 14 : undefined, right: align === 'right' ? width - x2 + 14 : undefined, top: y2 - 14, opacity: show, textAlign: align }}>
        <div style={hud(22, { color, letterSpacing: '0.28em' })}>{title}</div>
        {sub && <div style={hud(18, { marginTop: 8, letterSpacing: '0.12em', textTransform: 'none' })}>{sub}</div>}
      </div>
    </>
  );
};

const Space: React.FC<{ zoom?: Motion; drift?: [number, number]; nebula?: number; seed?: string; children?: React.ReactNode }> = ({ zoom, drift = [-0.25, 0.08], nebula = 0.5, seed = 'sim', children }) => (
  <AbsoluteFill style={{ background: C.space }}>
    {nebula > 0 && <Nebula strength={nebula} seed={seed} />}
    <Starfield seed={seed} drift={drift} zoom={zoom} count={240} />
    {children}
  </AbsoluteFill>
);

// ---------------------------------------------------------------- the wireframe globe (true 3D, projected)
/** Lat/long wireframe sphere, rotated and tilted in 3D and projected; the far side is drawn faint. */
const WireGlobe: React.FC<{ cx: number; cy: number; r: number; spin?: number; tilt?: number; color?: string; opacity?: number; nodes?: boolean }> = ({
  cx, cy, r, spin = 0.012, tilt = 0.42, color = C.sim, opacity = 1, nodes = true,
}) => {
  const frame = useCurrentFrame();
  const a = frame * spin;
  const ct = Math.cos(tilt), st = Math.sin(tilt);
  const proj = (lat: number, lon: number) => {
    const x = Math.cos(lat) * Math.sin(lon + a), y = Math.sin(lat), z = Math.cos(lat) * Math.cos(lon + a);
    return { x: cx + r * x, y: cy - r * (y * ct - z * st), z: y * st + z * ct };
  };
  // split each line into runs of front (z > 0) and back points
  const runs = (pts: { x: number; y: number; z: number }[]) => {
    const out: { front: boolean; d: string }[] = [];
    let cur: { front: boolean; p: string[] } | null = null;
    for (const p of pts) {
      const front = p.z > 0;
      if (!cur || cur.front !== front) {
        if (cur) out.push({ front: cur.front, d: cur.p.join(' ') });
        cur = { front, p: cur ? [cur.p[cur.p.length - 1]] : [] };
      }
      cur.p.push(`${p.x.toFixed(1)},${p.y.toFixed(1)}`);
    }
    if (cur) out.push({ front: cur.front, d: cur.p.join(' ') });
    return out;
  };
  const lines: { front: boolean; d: string }[] = [];
  for (let m = 0; m < 14; m++) {
    const lon = (m / 14) * Math.PI * 2;
    lines.push(...runs(Array.from({ length: 33 }, (_, k) => proj(-Math.PI / 2 + (k / 32) * Math.PI, lon))));
  }
  for (let p = 1; p < 8; p++) {
    const lat = -Math.PI / 2 + (p / 8) * Math.PI;
    lines.push(...runs(Array.from({ length: 49 }, (_, k) => proj(lat, (k / 48) * Math.PI * 2))));
  }
  const dots = nodes
    ? Array.from({ length: 14 * 7 }, (_, i) => proj(-Math.PI / 2 + ((Math.floor(i / 14) + 1) / 8) * Math.PI, ((i % 14) / 14) * Math.PI * 2)).filter((d) => d.z > 0.15)
    : [];
  const gid = `glob-${Math.round(cx)}-${Math.round(cy)}`;
  return (
    <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0, opacity }}>
      <defs>
        <radialGradient id={gid} cx={cx - r * 0.3} cy={cy - r * 0.35} r={r * 1.3} gradientUnits="userSpaceOnUse">
          <stop offset="0" stopColor={color} stopOpacity={0.16} />
          <stop offset="0.7" stopColor={color} stopOpacity={0.04} />
          <stop offset="1" stopColor={color} stopOpacity={0} />
        </radialGradient>
      </defs>
      <circle cx={cx} cy={cy} r={r} fill={`url(#${gid})`} />
      {lines.filter((l) => !l.front).map((l, i) => <polyline key={`b${i}`} points={l.d} fill="none" stroke={color} strokeOpacity={0.12} strokeWidth={1.2} />)}
      {lines.filter((l) => l.front).map((l, i) => <polyline key={`f${i}`} points={l.d} fill="none" stroke={color} strokeOpacity={0.55} strokeWidth={1.6} />)}
      {dots.map((d, i) => <rect key={i} x={d.x - 2.5} y={d.y - 2.5} width={5} height={5} fill={color} opacity={0.4 + 0.6 * d.z} />)}
      <circle cx={cx} cy={cy} r={r} fill="none" stroke={color} strokeOpacity={0.7} strokeWidth={2} style={{ filter: `drop-shadow(0 0 ${r * 0.08}px ${color})` }} />
    </svg>
  );
};

/** A perspective grid floor scrolling towards the viewer: the "simulated ground". */
const GridFloor: React.FC<{ horizon: number; color?: string; speed?: number; opacity?: number }> = ({ horizon, color = C.sim, speed = 0.012, opacity = 1 }) => {
  const frame = useCurrentFrame();
  const vx = 540;
  return (
    <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0, opacity }}>
      <defs>
        <linearGradient id="floor-fade" x1="0" y1={horizon} x2="0" y2={1920} gradientUnits="userSpaceOnUse">
          <stop offset="0" stopColor={color} stopOpacity={0} />
          <stop offset="0.25" stopColor={color} stopOpacity={0.5} />
          <stop offset="1" stopColor={color} stopOpacity={0.9} />
        </linearGradient>
      </defs>
      {Array.from({ length: 23 }, (_, i) => {
        const bx = vx + (i - 11) * 260;
        return <line key={`v${i}`} x1={vx} y1={horizon} x2={bx} y2={1920} stroke="url(#floor-fade)" strokeWidth={1.2} />;
      })}
      {Array.from({ length: 14 }, (_, k) => {
        const u = ((k / 14 + frame * speed) % 1);
        const y = horizon + Math.pow(u, 2.4) * (1920 - horizon);
        return <line key={`h${k}`} x1={0} y1={y} x2={1080} y2={y} stroke={color} strokeOpacity={0.08 + 0.4 * u} strokeWidth={1.2} />;
      })}
      <line x1={0} y1={horizon} x2={1080} y2={horizon} stroke={color} strokeOpacity={0.5} strokeWidth={1.5} />
    </svg>
  );
};

// ---------------------------------------------------------------- 1 hook: is this world someone's code?
const Hook: React.FC = () => {
  const frame = useCurrentFrame();
  const { fps } = useVideoConfig();
  const so = rel(0, VO.at('someone'));
  const perf = performance([{ at: 0, pose: float }], fps);
  const wire = tween({ at: so - 6, dur: 24 })(frame);
  return (
    <Space zoom={tween({ at: 0, dur: SCENES[0], from: 1, to: 1.08 })}>
      {/* a plain planet that turns into wireframe on "someone" */}
      <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
        <defs>
          <radialGradient id="hook-planet" cx="420" cy="860" r="460" gradientUnits="userSpaceOnUse">
            <stop offset="0" stopColor="#1C3A66" />
            <stop offset="0.7" stopColor="#0A1426" />
            <stop offset="1" stopColor="#03060C" />
          </radialGradient>
        </defs>
        <circle cx={540} cy={1000} r={330} fill="url(#hook-planet)" opacity={1 - wire * 0.85} />
        <circle cx={540} cy={1000} r={330} fill="none" stroke="#6FB6FF" strokeOpacity={0.5 * (1 - wire)} strokeWidth={3} style={{ filter: 'drop-shadow(0 0 18px #2F7BFF)' }} />
      </svg>
      <WireGlobe cx={540} cy={1000} r={330} opacity={wire} />
      <Stick pose={perf.pose} size={190} x={(f) => 790 + Math.sin(f * 0.03) * 10} y={(f) => 620 + Math.sin(f * 0.05) * 10} tumble={(f) => -14 + Math.sin(f * 0.025) * 8} />
      <div style={{ position: 'absolute', left: 90, top: 250, ...hud(20, { color: C.sim, opacity: wire }) }}>sim_0001 · running</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 380, textAlign: 'center' }}>
        <Spaced text="What if this world" at={4} size={28} style={{ letterSpacing: '0.42em', fontWeight: 300 }} each={0.6} />
      </div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 432, textAlign: 'center' }}>
        <Spaced text="is code" at={so - 2} size={84} style={{ letterSpacing: '0.3em', color: C.sim }} />
      </div>
    </Space>
  );
};

// ---------------------------------------------------------------- 2 npc: whole cities of characters
const NPCS = [
  { x0: 120, dir: 1, y: 1150, size: 210, id: 'npc_0412', phase: 0 },
  { x0: 980, dir: -1, y: 1080, size: 150, id: 'npc_1187', phase: 1.3 },
  { x0: 300, dir: 1, y: 1010, size: 110, id: 'npc_2030', phase: 2.1 },
  { x0: 840, dir: -1, y: 1250, size: 250, id: 'npc_0007', phase: 0.7 },
  { x0: 560, dir: 1, y: 965, size: 80, id: 'npc_3318', phase: 2.8 },
];
const Npc: React.FC = () => {
  const frame = useCurrentFrame();
  const city = rel(1, VO.at('city'));
  const ch = rel(1, VO.word('characters'));
  const chose = rel(1, VO.word('chose'));
  const rise = tween({ at: city - 4, dur: 26, ease: ease.out })(frame);
  const blocks = Array.from({ length: 16 }, (_, i) => ({ x: 40 + i * 64, w: 50, h: 80 + ((i * 53) % 7) * 34 + ((i * 17) % 3) * 40 }));
  return (
    <Space drift={[-0.1, 0]} nebula={0.35} seed="sim2">
      {/* skyline on the horizon, drawn as wireframe */}
      <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
        {blocks.map((b, i) => {
          const h = b.h * tween({ at: city - 4 + i * 1.2, dur: 20, ease: ease.out })(frame);
          return (
            <g key={i} opacity={0.35 + 0.4 * rise}>
              <rect x={b.x} y={920 - h} width={b.w} height={h} fill="none" stroke={C.sim} strokeOpacity={0.6} strokeWidth={1.2} />
              {Array.from({ length: Math.floor(h / 30) }, (_, k) => <rect key={k} x={b.x + 10 + (k % 2) * 18} y={920 - h + 12 + k * 30} width={8} height={10} fill={C.sim} opacity={(i + k) % 3 === 0 ? 0.6 : 0.15} />)}
            </g>
          );
        })}
      </svg>
      <GridFloor horizon={920} />
      {NPCS.map((n, i) => {
        const x = (f: number) => n.x0 + n.dir * f * (0.6 + n.size / 300);
        const show = tween({ at: ch - 4 + i * 3, dur: 10 })(frame);
        return (
          <React.Fragment key={n.id}>
            <Stick pose={walk(n.phase)} color={C.sim} size={n.size} x={x} y={() => n.y - n.size / 2} helmet={false} backpack={false} flip={n.dir < 0} glow={0.25} />
            <div style={{ position: 'absolute', left: x(frame) - 100, width: 200, top: n.y - n.size - 40, textAlign: 'center', opacity: show, ...hud(n.size > 140 ? 18 : 14, { color: C.sim }) }}>
              {n.id}
            </div>
          </React.Fragment>
        );
      })}
      <div style={{ position: 'absolute', left: 90, top: 250, ...hud(20, { color: C.sim }) }}>open world · 2026</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 380, textAlign: 'center' }}>
        <Spaced text="Living lives" at={chose - 26} size={64} />
      </div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 466, textAlign: 'center' }}>
        <Spaced text="they never chose" at={chose - 14} size={34} style={{ letterSpacing: '0.4em', fontWeight: 300, color: C.dim }} each={0.6} />
      </div>
    </Space>
  );
};

// ---------------------------------------------------------------- 3 future: compute goes vertical
const Future: React.FC = () => {
  const frame = useCurrentFrame();
  const mil = rel(2, VO.at('million'));
  const agi = rel(2, VO.word('agi'));
  const bey = rel(2, VO.word('beyond'));
  const X0 = 140, X1 = 900, Y0 = 1180, Y1 = 640;
  const curve = (t: number) => ({ x: X0 + (X1 - X0) * t, y: Y0 - (Y0 - Y1) * ((Math.exp(5 * t) - 1) / (Math.exp(5) - 1)) });
  const p = tween({ at: 8, dur: mil + 4, ease: ease.inOut })(frame);
  const pts = Array.from({ length: 61 }, (_, k) => curve((k / 60) * p));
  // past the chart: the line leaves through the top on "beyond"
  const off = tween({ at: bey - 4, dur: 20, ease: ease.in })(frame);
  const tip = curve(p);
  const mult = Math.round(Math.pow(10, 6 * tween({ at: mil - 24, dur: 30, ease: ease.inOut })(frame)));
  const chip = spring({ at: agi - 2, fps: FPS, ...springs.pop })(frame);
  return (
    <Space drift={[0, 0.3]} nebula={0.45} seed="sim3">
      <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
        <line x1={X0} y1={Y0} x2={X1 + 40} y2={Y0} stroke={C.dim} strokeOpacity={0.5} strokeWidth={1.5} />
        <line x1={X0} y1={Y0} x2={X0} y2={Y1 - 60} stroke={C.dim} strokeOpacity={0.5} strokeWidth={1.5} />
        <polyline points={pts.map((q) => `${q.x.toFixed(1)},${q.y.toFixed(1)}`).join(' ')} fill="none" stroke={C.blue} strokeWidth={4} strokeLinecap="round" style={{ filter: `drop-shadow(0 0 10px ${C.blue})` }} />
        {off > 0 && <line x1={tip.x} y1={tip.y} x2={tip.x + 40 * off} y2={tip.y - 520 * off} stroke={C.gold} strokeWidth={4} strokeLinecap="round" style={{ filter: `drop-shadow(0 0 14px ${C.gold})` }} />}
        {/* the AGI core at the tip */}
        {chip > 0.01 && (
          <g transform={`translate(${tip.x} ${tip.y}) scale(${chip})`}>
            <rect x={-46} y={-46} width={92} height={92} rx={14} fill="#06101C" stroke={C.blue} strokeWidth={3} style={{ filter: `drop-shadow(0 0 18px ${C.blue})` }} />
            <rect x={-22} y={-22} width={44} height={44} rx={6} fill={C.blue} opacity={0.35 + 0.25 * Math.sin(frame * 0.3)} />
            {[-28, -10, 10, 28].map((d) => (
              <React.Fragment key={d}>
                <line x1={d} y1={-46} x2={d} y2={-62} stroke={C.blue} strokeWidth={3} />
                <line x1={d} y1={46} x2={d} y2={62} stroke={C.blue} strokeWidth={3} />
                <line x1={-46} y1={d} x2={-62} y2={d} stroke={C.blue} strokeWidth={3} />
                <line x1={46} y1={d} x2={62} y2={d} stroke={C.blue} strokeWidth={3} />
              </React.Fragment>
            ))}
          </g>
        )}
      </svg>
      <div style={{ position: 'absolute', left: X0, top: Y0 + 20, ...hud(20) }}>today</div>
      <div style={{ position: 'absolute', right: 1080 - X1, top: Y0 + 20, ...hud(20) }}>+300 years</div>
      <div style={{ position: 'absolute', left: X0 + 16, top: Y1 - 70, ...hud(20) }}>compute</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 300, textAlign: 'center', opacity: tween({ at: mil - 24, dur: 8 })(frame) }}>
        <div style={{ font: `200 120px/1 ${kitFonts.sans}`, color: C.text, letterSpacing: '0.02em', fontVariantNumeric: 'tabular-nums' }}>
          <span style={{ color: C.blue }}>×</span>{mult.toLocaleString('en-US')}
        </div>
        <div style={hud(22, { marginTop: 16, letterSpacing: '0.34em' })}>times stronger</div>
      </div>
      <Callout x1={tip.x - 50} y1={tip.y + 50} x2={420} y2={860} at={agi} title="AGI" sub="and maybe beyond it" align="right" color={C.blue} />
    </Space>
  );
};

// ---------------------------------------------------------------- 4 build: a world that can't see out
const SCREEN = { x: 330, y: 500, w: 620, h: 800 };
const SCREEN_BOX: Box = { x: SCREEN.x, y: SCREEN.y, w: SCREEN.w, h: SCREEN.h, r: 18 };

/** A glass screen frame with a dark inside. */
const ScreenFrame: React.FC<{ x: number; y: number; w: number; h: number; glow?: number; color?: string; children?: React.ReactNode }> = ({ x, y, w, h, glow = 0, color = C.sim }) => (
  <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
    <rect x={x} y={y} width={w} height={h} rx={18} fill="#030B12" fillOpacity={0.85} stroke={color} strokeOpacity={0.45 + 0.5 * glow} strokeWidth={2 + 3 * glow} style={{ filter: `drop-shadow(0 0 ${8 + 30 * glow}px ${color})` }} />
  </svg>
);

const Build: React.FC = () => {
  const frame = useCurrentFrame();
  const { fps } = useVideoConfig();
  const feel = rel(3, VO.at('feel'));
  const think = rel(3, VO.word('think'));
  const dream = rel(3, VO.word('dream'));
  const outside = rel(3, VO.at('outside'));
  const grow = spring({ at: 2, fps, ...springs.smooth })(frame);
  const glow = tween({ at: outside - 4, dur: 10 })(frame) * (1 - tween({ at: outside + 18, dur: 20 })(frame) * 0.6);
  const perf = performance([{ at: 0, pose: float }, { at: 10, pose: look }], fps);
  const words = [{ t: 'feel', at: feel }, { t: 'think', at: think }, { t: 'dream', at: dream }];
  return (
    <Space drift={[-0.1, 0.03]} nebula={0.4} seed="sim4">
      <div style={{ position: 'absolute', inset: 0, transform: `scale(${0.9 + 0.1 * grow})`, transformOrigin: '640px 900px', opacity: grow }}>
        <ScreenFrame {...SCREEN} glow={glow} />
        <WireGlobe cx={640} cy={890} r={165} spin={0.016} />
        <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
          <line x1={SCREEN.x + 40} y1={1170} x2={SCREEN.x + SCREEN.w - 40} y2={1170} stroke={C.sim} strokeOpacity={0.4} strokeWidth={1.5} />
        </svg>
        {[0, 1, 2].map((i) => (
          <Stick key={i} pose={walk(i * 1.7, 0.24)} color={C.sim} size={70} x={(f) => SCREEN.x + 90 + ((f * (0.9 + i * 0.3) + i * 150) % (SCREEN.w - 180))} y={() => 1135} helmet={false} backpack={false} glow={0.3} />
        ))}
        {words.map((w, i) => (
          <div key={w.t} style={{ position: 'absolute', left: SCREEN.x, width: SCREEN.w, top: 545 + i * 40, textAlign: 'center', opacity: tween({ at: w.at - 2, dur: 8 })(frame), ...hud(24, { color: C.sim, letterSpacing: '0.5em' }) }}>{w.t}</div>
        ))}
        <div style={{ position: 'absolute', left: SCREEN.x, width: SCREEN.w, top: SCREEN.y + SCREEN.h - 64, textAlign: 'center', opacity: glow, ...hud(18, { color: C.sim, letterSpacing: '0.3em' }) }}>edge of the world</div>
      </div>
      <Stick pose={perf.pose} size={300} x={(f) => 175 + Math.sin(f * 0.04) * 6} y={(f) => 980 + Math.sin(f * 0.05) * 8} />
      <div style={{ position: 'absolute', left: 90, top: 250, ...hud(20, { color: C.blue }) }}>you · outside</div>
      <Callout x1={SCREEN.x + SCREEN.w} y1={SCREEN.y + 200} x2={760} y2={410} at={outside} title="No way to see out" align="right" color={C.sim} />
    </Space>
  );
};

// ---------------------------------------------------------------- 5 loop: worlds inside worlds (infinite zoom)
// Every world is the outer screen shrunk by S about the fixed point P, so zooming by 1/S per level loops.
const R0 = { x: 120, y: 330, w: 840, h: 1000 };
const P = { x: 636, y: 862 };
const S = 0.4;
const levelRect = (sc: number) => ({ x: P.x + (R0.x - P.x) * sc, y: P.y + (R0.y - P.y) * sc, w: R0.w * sc, h: R0.h * sc });
const at = (sc: number, x: number, y: number) => ({ x: P.x + (x - P.x) * sc, y: P.y + (y - P.y) * sc });

const Loop: React.FC = () => {
  const frame = useCurrentFrame();
  const sim = rel(4, VO.at('sim'));
  const theirs = rel(4, VO.word('theirs'));
  const worlds = rel(4, VO.at('worlds'));
  // levels travelled: slow at first, faster after "simulation", fastest on "theirs"
  const u = Math.max(0, frame - sim + 6) * 0.012 + Math.max(0, frame - theirs) * 0.02 + tween({ at: 0, dur: sim, from: 0, to: 0.3 })(frame);
  const phase = u % 1;
  const depth = Math.floor(u);
  const levels = [-1, 0, 1, 2, 3, 4, 5];
  return (
    <Space drift={[0, 0]} zoom={(f) => 1 + 0.002 * f} nebula={0.3} seed="sim5">
      {levels.map((k) => {
        const sc = Math.pow(S, k - phase);
        if (sc > 3.2 || sc < 0.012) return null;
        const r = levelRect(sc);
        const n = k + depth + 1;
        // a level fades out as it grows past the frame; its figure goes first, so no giant limbs sweep across
        const fade = Math.min(1, Math.max(0, (3.2 - sc) / 1.4));
        const figure = Math.min(1, Math.max(0, (1.5 - sc) / 0.4));
        const st = at(sc, 300, 1010);
        const color = n % 2 ? C.sim : C.blue;
        return (
          <React.Fragment key={k}>
            <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0, opacity: fade }}>
              <rect x={r.x} y={r.y} width={r.w} height={r.h} rx={20 * sc} fill="#03070C" stroke={color} strokeOpacity={0.6} strokeWidth={Math.max(1, 2.5 * Math.min(1, sc * 1.5))} style={{ filter: `drop-shadow(0 0 ${Math.min(10, 10 * sc)}px ${color})` }} />
            </svg>
            {sc > 0.05 && figure > 0 && (
              <>
                <Stick pose={() => look} color={color} size={360 * sc} x={() => st.x} y={() => st.y} helmet={n % 2 === 0} backpack={false} opacity={() => figure} />
                <div style={{ position: 'absolute', left: r.x + 28 * sc, top: r.y + 24 * sc, opacity: figure * Math.min(1, sc * 2), ...hud(Math.max(8, 24 * sc), { color, letterSpacing: '0.24em' }) }}>
                  world {String(n).padStart(2, '0')}
                </div>
              </>
            )}
          </React.Fragment>
        );
      })}
      <AbsoluteFill style={{ background: 'linear-gradient(180deg, rgba(2,3,6,0.92) 0px, rgba(2,3,6,0.92) 300px, rgba(2,3,6,0) 380px, rgba(2,3,6,0) 1340px, rgba(2,3,6,0.92) 1400px)' }} />
      <div style={{ position: 'absolute', left: 90, top: 250, ...hud(20, { color: C.text }) }}>depth {String(depth + 1).padStart(2, '0')}</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 290, textAlign: 'center' }}>
        <Spaced text="Worlds inside worlds" at={worlds - 2} size={46} each={0.6} />
      </div>
    </Space>
  );
};

// ---------------------------------------------------------------- 6 odds: Bostrom's three options
const OPTIONS = [
  { n: '01', t: 'Civilizations die out first', key: 'die' },
  { n: '02', t: 'They choose not to run them', key: 'choose' },
  { n: '03', t: 'We are almost certainly inside one', key: 'inside' },
];
const Odds: React.FC = () => {
  const frame = useCurrentFrame();
  const bos = rel(5, VO.at('bostrom'));
  const ins = rel(5, VO.at('inside'));
  const pick = tween({ at: ins + 2, dur: 14 })(frame);
  return (
    <Space drift={[-0.08, 0.02]} nebula={0.35} seed="sim6">
      <div style={{ position: 'absolute', left: 90, top: 250, opacity: tween({ at: bos - 4, dur: 10 })(frame), ...hud(20, { color: C.text }) }}>Nick Bostrom · 2003</div>
      <div style={{ position: 'absolute', left: 90, top: 300 }}>
        <Spaced text="The simulation" at={bos} size={58} style={{ letterSpacing: '0.2em' }} each={0.7} />
      </div>
      <div style={{ position: 'absolute', left: 90, top: 372 }}>
        <Spaced text="argument" at={bos + 8} size={58} style={{ letterSpacing: '0.2em', color: C.blue }} each={0.7} />
      </div>
      <div style={{ position: 'absolute', left: 90, top: 470, opacity: tween({ at: bos + 20, dur: 10 })(frame), ...hud(22, { textTransform: 'none', letterSpacing: '0.08em' }) }}>At least one of these is true:</div>
      {OPTIONS.map((o, i) => {
        const a = rel(5, VO.at(o.key));
        const inn = tween({ at: a - 4, dur: 14, ease: ease.out })(frame);
        const hot = i === 2 ? pick : 0;
        const dimmed = i < 2 ? 1 - 0.55 * pick : 1;
        return (
          <div key={o.n} style={{
            position: 'absolute', left: 90, width: 900, top: 560 + i * 210, height: 180, boxSizing: 'border-box', borderRadius: 18, padding: '0 40px',
            display: 'flex', alignItems: 'center', gap: 36, opacity: inn * dimmed, transform: `translateX(${(1 - inn) * -60}px)`,
            border: `1.5px solid ${hot > 0 ? `rgba(0,146,255,${0.35 + 0.65 * hot})` : 'rgba(238,242,248,0.22)'}`,
            background: `rgba(0,146,255,${0.04 + 0.12 * hot})`, boxShadow: hot > 0 ? `0 0 ${50 * hot}px rgba(0,146,255,${0.45 * hot})` : undefined,
          }}>
            <div style={{ font: `200 64px/1 ${kitFonts.sans}`, color: hot > 0.5 ? C.blue : C.dim }}>{o.n}</div>
            <div style={{ font: `300 44px/1.15 ${kitFonts.sans}`, color: C.text, letterSpacing: '0.01em' }}>{o.t}</div>
          </div>
        );
      })}
    </Space>
  );
};

// ---------------------------------------------------------------- 7 top: one real world, millions below
const Top: React.FC = () => {
  const frame = useCurrentFrame();
  const mil = rel(6, VO.at('millions'));
  const one = rel(6, VO.at('one'));
  const ours = rel(6, VO.word('ours'));
  const scroll = frame * 0.6;
  const discs = Array.from({ length: 16 }, (_, k) => {
    const g = Math.pow(0.88, k);
    const y = 560 + 900 * (1 - Math.pow(0.9, k)) / (1 - 0.9) * 0.1 + k * 0;
    return { k, rx: 380 * g, ry: 64 * g, y: y + (k > 0 ? (scroll % 40) * g * 0.4 : 0) };
  });
  const real = tween({ at: one - 2, dur: 12 })(frame);
  const count = Math.round(Math.pow(10, 6 * tween({ at: mil - 18, dur: 26, ease: ease.inOut })(frame)));
  const you = discs[7];
  const youShow = tween({ at: ours - 6, dur: 10 })(frame);
  return (
    <Space drift={[0, -0.4]} nebula={0.4} seed="sim7">
      <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
        {discs.slice().reverse().map((d) => {
          const top = d.k === 0;
          const color = top ? C.gold : C.sim;
          return (
            <ellipse key={d.k} cx={540} cy={d.y} rx={d.rx} ry={d.ry} fill={top ? `rgba(244,196,107,${0.08 + 0.12 * real})` : 'rgba(70,240,200,0.03)'}
              stroke={color} strokeOpacity={top ? 0.5 + 0.5 * real : 0.5 - d.k * 0.025} strokeWidth={top ? 2.5 + 2 * real : 1.4}
              style={top ? { filter: `drop-shadow(0 0 ${8 + 26 * real}px ${C.gold})` } : undefined} />
          );
        })}
      </svg>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 448, textAlign: 'center', opacity: 0.6 + 0.4 * real, ...hud(24, { color: C.gold, letterSpacing: '0.4em' }) }}>base reality · 1</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 262, textAlign: 'center', opacity: tween({ at: mil - 18, dur: 8 })(frame) }}>
        <div style={{ font: `200 76px/1 ${kitFonts.sans}`, color: C.text, fontVariantNumeric: 'tabular-nums' }}>{count.toLocaleString('en-US')}</div>
        <div style={hud(20, { marginTop: 10, color: C.sim, letterSpacing: '0.34em' })}>simulated worlds</div>
      </div>
      <Stick pose={() => float} size={110} x={(f) => 540 + Math.sin(f * 0.05) * 6} y={() => you.y - 60} opacity={() => youShow} glow={0.4} />
      <Callout x1={505} y1={you.y - 90} x2={330} y2={you.y - 210} at={ours - 4} title="You are here?" align="right" color={C.blue} />
    </Space>
  );
};

// ---------------------------------------------------------------- 8 glitch: none found... so far
const GlitchScene: React.FC = () => {
  const frame = useCurrentFrame();
  const { fps } = useVideoConfig();
  const nf = rel(7, VO.at('nofind'));
  const g = glitchBurst(frame, nf - 2, 16, 'g1') + glitchBurst(frame, nf + 26, 8, 'g2') * 0.6;
  const scan = ((frame * 14) % 1400) + 280;
  const perf = performance([{ at: 0, pose: float }], fps);
  return (
    <Space drift={[-0.2, 0.05]} nebula={0.4} seed="sim8">
      <Glitch amount={g} seed="world" style={{ position: 'absolute', inset: 0 }}>
        <div style={{ position: 'absolute', inset: 0 }}>
          <WireGlobe cx={540} cy={960} r={300} spin={0.008} />
          <Stick pose={perf.pose} size={200} x={(f) => 780 + Math.sin(f * 0.03) * 8} y={(f) => 640 + Math.sin(f * 0.05) * 8} tumble={(f) => -10 + f * 0.1} />
        </div>
      </Glitch>
      <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0 }}>
        <line x1={90} y1={scan} x2={990} y2={scan} stroke={C.sim} strokeOpacity={0.5} strokeWidth={1.5} style={{ filter: `drop-shadow(0 0 8px ${C.sim})` }} />
      </svg>
      <div style={{ position: 'absolute', left: 90, top: 250, ...hud(20, { color: C.sim }) }}>scanning for anomalies</div>
      <div style={{ position: 'absolute', left: 90, top: 290, ...hud(20, { color: C.text }) }}>found: 0</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 420, textAlign: 'center' }}>
        <Glitch amount={g} seed="nf">
          <Spaced text="No glitch found" at={nf - 4} size={56} each={0.6} />
        </Glitch>
      </div>
    </Space>
  );
};

// ---------------------------------------------------------------- 9 outro: zoom out to the one watching us
const MON = { x: 430, y: 560, w: 520, h: 640 };
const Outro: React.FC = () => {
  const frame = useCurrentFrame();
  const { fps } = useVideoConfig();
  const wo = rel(8, VO.at('wondering'));
  const D = SCENES[8];
  // start with our world filling the frame, pull back to reveal the screen and its watcher
  const pull = tween({ at: 4, dur: 70, ease: ease.inOut })(frame);
  const Z0 = 1080 / MON.w * 1.05;
  const zoom = Z0 + (1 - Z0) * pull - 0.14 * tween({ at: wo + 10, dur: D - wo - 10, ease: ease.inOut })(frame);
  const cx = MON.x + MON.w / 2, cy = MON.y + MON.h / 2;
  const tx = (540 - cx) * (1 - pull), ty = (960 - cy) * (1 - pull);
  const watcher = performance([{ at: 0, pose: ponder }, { at: wo, pose: up }], fps);
  const outer = tween({ at: wo + 14, dur: 20 })(frame);
  const title = tween({ at: wo + 20, dur: 16 })(frame);
  return (
    <Space nebula={0.3} seed="sim9">
      <div style={{ position: 'absolute', inset: 0, transform: `translate(${tx}px, ${ty}px) scale(${zoom})`, transformOrigin: `${cx}px ${cy}px` }}>
        {/* the frame around the watcher: one level further up */}
        <svg width={1080} height={1920} style={{ position: 'absolute', left: 0, top: 0, opacity: outer }}>
          <rect x={60} y={360} width={960} height={1000} rx={22} fill="none" stroke={C.gold} strokeOpacity={0.55} strokeWidth={2.5} style={{ filter: `drop-shadow(0 0 16px ${C.gold})` }} />
        </svg>
        <ScreenFrame {...MON} color={C.sim} />
        <WireGlobe cx={cx} cy={cy - 30} r={170} spin={0.014} />
        <Stick pose={() => float} size={60} x={() => cx + 150} y={() => cy - 200} />
        <Stick pose={watcher.pose} color={C.gold} size={380} x={() => 250} y={() => 1060} helmet={false} backpack={false} glow={0.3} opacity={() => tween({ at: 10, dur: 20 })(frame)} />
      </div>
      <div style={{ position: 'absolute', left: 90, top: 250, opacity: outer, ...hud(20, { color: C.gold }) }}>sim_0000 · running</div>
      <div style={{ position: 'absolute', left: 0, right: 0, top: 316, textAlign: 'center', opacity: title }}>
        <Spaced text="Are we in one?" at={wo + 20} size={52} each={0.8} />
      </div>
      <AbsoluteFill style={{ background: '#000', opacity: tween({ at: D - 26, dur: 24 })(frame) }} />
    </Space>
  );
};

export const SimLoop: React.FC<{ music?: boolean }> = ({ music = true }) => (
  <Stage background={C.space}>
    <Look pack="film">
      <Scenes>
        <Scene duration={SCENES[0]} name="hook"><Hook /></Scene>
        <Cut duration={CUTS[0]} kind={crossfade()} />
        <Scene duration={SCENES[1]} name="npc"><Npc /></Scene>
        <Cut duration={CUTS[1]} kind={dip()} />
        <Scene duration={SCENES[2]} name="future"><Future /></Scene>
        <Cut duration={CUTS[2]} kind={crossfade()} />
        <Scene duration={SCENES[3]} name="build"><Build /></Scene>
        <Cut duration={CUTS[3]} kind={zoomThrough({ box: SCREEN_BOX, blur: 8 })} />
        <Scene duration={SCENES[4]} name="loop"><Loop /></Scene>
        <Cut duration={CUTS[4]} kind={dip()} />
        <Scene duration={SCENES[5]} name="odds"><Odds /></Scene>
        <Cut duration={CUTS[5]} kind={crossfade()} />
        <Scene duration={SCENES[6]} name="top"><Top /></Scene>
        <Cut duration={CUTS[6]} kind={dip()} />
        <Scene duration={SCENES[7]} name="glitch"><GlitchScene /></Scene>
        <Cut duration={CUTS[7]} kind={crossfade()} />
        <Scene duration={SCENES[8]} name="outro"><Outro /></Scene>
      </Scenes>
    </Look>
    <Captions
      track={VO} y={1400} size={50} maxWords={4} color="rgba(238,242,248,0.85)" active="#FFFFFF" accent={C.sim}
      style={{ font: `500 50px/1.15 ${kitFonts.sans}`, letterSpacing: '0.01em' }}
    />
    <Audio src={staticFile(VO.data.audio)} />
    {music && <Audio src={staticFile('music/space-drone.mp3')} volume={VO.duck(0.5, 0.22)} />}
    <Sfx at={VO.at('someone') - 4} name="glitch" volume={0.22} />
    <Sfx at={STARTS[1] - 6} name="whoosh-soft" volume={0.2} />
    <Sfx at={VO.at('million') - 4} name="riser" volume={0.18} />
    <Sfx at={VO.word('agi') - 2} name="impact" volume={0.22} />
    <Sfx at={VO.at('outside') - 2} name="glass" volume={0.2} />
    <Sfx at={STARTS[4] - 10} name="whoosh" volume={0.25} />
    <Sfx at={VO.at('worlds') - 4} name="reverse" volume={0.2} />
    <Sfx at={VO.at('inside') + 2} name="impact" volume={0.25} />
    <Sfx at={VO.at('one') - 2} name="chime" volume={0.22} />
    <Sfx at={VO.at('nofind') - 2} name="glitch" volume={0.3} />
    <Sfx at={VO.at('nofind') - 2} name="static" volume={0.12} />
    <Sfx at={VO.at('wondering') + 14} name="riser" volume={0.18} />
  </Stage>
);
