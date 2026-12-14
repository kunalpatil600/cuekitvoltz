#!/usr/bin/env node
// Pacing check: measures, from the pixels of a rendered video, whether it feels alive.
//
//   node scripts/pacing.mjs renders/<id>/<id>.mp4 [--max-gap 1.0] [--min-hold 0.3] [--allow 12.5-15,18-20] [--end-hold 2] [--calm]
//
// Fails (exit 1) on:
//   dead gap   nothing visibly changes for more than --max-gap s (a 0.1 s step where < 0.4 % of pixels
//              move by > 14 levels counts as "no change"). Declared holds (--allow ranges, the final
//              --end-hold seconds) are exempt; a hold of 3 s or more outside them is a hard fail.
//   flash      a shot shorter than --min-hold between two hard cuts (single intentional hit frames: --allow)
//   blank      frame 0 is one flat colour (blank thumbnail); flat frames after cuts are only warned
//   energy     fewer than 15 big changes (> 5 % of pixels in 0.1 s) per 10 s; skip with --calm
// Prints an activity strip (one character per 0.25 s), shot stats and writes <video>.pacing.json.
// Ideas from claude-video-2's pacing_check and Claude-Video-Skills' verify.py; written fresh here.

import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(`--${k}`); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const maxGap = Number(opt('max-gap', 1.0));
const minHold = Number(opt('min-hold', 0.3));
const endHold = Number(opt('end-hold', 0));
const calm = args.includes('--calm') ? (args.splice(args.indexOf('--calm'), 1), true) : false;
const allow = opt('allow', '').split(',').filter(Boolean).map((r) => r.split('-').map(Number));
const video = args[0];
if (!video) { console.error('usage: node scripts/pacing.mjs <video.mp4> [--max-gap 1] [--min-hold 0.3] [--allow a-b,..] [--end-hold s]'); process.exit(1); }

const probe = JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height:format=duration', '-of', 'json', video]).toString());
const dur = Number(probe.format.duration);
const { width, height } = probe.streams[0];

const gray = (fps, w) => {
  const h = Math.round((w * height) / width / 2) * 2;
  const buf = execFileSync('ffmpeg', ['-v', 'error', '-i', video, '-vf', `fps=${fps},scale=${w}:${h},format=gray`, '-f', 'rawvideo', '-'], { maxBuffer: 1 << 30 });
  const n = w * h;
  const frames = [];
  for (let o = 0; o + n <= buf.length; o += n) frames.push(buf.subarray(o, o + n));
  return { frames, n };
};
const moved = (a, b, n, th = 14) => { let c = 0; for (let i = 0; i < n; i++) if (Math.abs(a[i] - b[i]) > th) c++; return c / n; };
const inAllow = (a, b) => allow.some(([x, y]) => a >= x - 0.05 && b <= y + 0.05) || (endHold && b >= dur - 0.06 && a >= dur - endHold - 0.06);

// 1. activity at 10 steps per second
const A = gray(10, 240);
const act = [0];
for (let i = 1; i < A.frames.length; i++) act.push(moved(A.frames[i - 1], A.frames[i], A.n));
const events = act.map((m, i) => (m > 0.004 ? i / 10 : null)).filter((t) => t !== null && t > 0);
const pts = [0, ...events, +dur.toFixed(2)];
const gaps = pts.slice(1).map((t, i) => ({ from: +pts[i].toFixed(2), to: +t.toFixed(2), len: +(t - pts[i]).toFixed(2) }));
const dead = gaps.filter((g) => g.len > maxGap + 0.05).map((g) => ({ ...g, allowed: inAllow(g.from, g.to), hard: g.len >= 3 }));

// 2. cuts and short shots at 30 steps per second
const B = gray(30, 160);
const cuts = [];
let cutEnd = -1;
// a transition (whip, zoom) trips several consecutive frames: count it once, at its first frame
for (let i = 1; i < B.frames.length; i++) {
  if (moved(B.frames[i - 1], B.frames[i], B.n, 30) <= 0.35) continue;
  const t = +(i / 30).toFixed(3);
  if (cuts.length && t - cutEnd <= 0.2) { cutEnd = t; continue; }
  cuts.push(t); cutEnd = t;
}
const edges = [0, ...cuts, dur];
const shots = edges.slice(1).map((t, i) => ({ from: +edges[i].toFixed(2), to: +t.toFixed(2), len: +(t - edges[i]).toFixed(2) }));
const flashes = shots.filter((s, i) => i > 0 && i < shots.length - 1 && s.len < minHold - 0.01 && !inAllow(s.from, s.to));

// 3. flat frames (std of luma < 2.5): frame 0, and frames right after cuts
const flat = [];
const std = (f) => { let s = 0, q = 0; for (let i = 0; i < f.length; i++) { s += f[i]; q += f[i] * f[i]; } const m = s / f.length; return Math.sqrt(Math.max(0, q / f.length - m * m)); };
const check = [0, ...cuts.map((c) => Math.round(c * 30))];
for (const i of check) if (B.frames[i] && std(B.frames[i]) < 2.5 && !inAllow(i / 30, i / 30)) flat.push(+(i / 30).toFixed(2));

// 4. energy: big changes (> 5 % of pixels in 0.1 s) per 10 s. Reference launch films measured
//    31–67 (2026-12-05: Kernel 44, Metal 35, Thunder reveal 32, Barracuda 67); our static drone pitch 9.7.
const big = act.map((m, i) => (m > 0.05 ? i / 10 : null)).filter((t) => t !== null);
const energy = +((big.length / dur) * 10).toFixed(1);
const bp = [0, ...big, dur];
const infoGaps = bp.slice(1).map((t, i) => ({ from: +bp[i].toFixed(2), to: +t.toFixed(2), len: +(t - bp[i]).toFixed(2) }))
  .filter((g) => g.len > 2.5 && !inAllow(g.from, g.to));

// report
const bars = ' ▁▂▃▄▅▆▇█';
let strip = '';
for (let t = 0; t < dur; t += 0.25) {
  const seg = act.slice(Math.round(t * 10), Math.round((t + 0.25) * 10));
  const m = Math.max(0, ...seg);
  strip += m <= 0.004 ? '·' : bars[Math.min(8, 1 + Math.floor(Math.log10(m / 0.004) * 3.5))];
}
const lens = shots.map((s) => s.len).sort((a, b) => a - b);
const report = {
  video, duration: +dur.toFixed(2), cuts: cuts.length, averageShot: +(dur / shots.length).toFixed(2), medianShot: lens[Math.floor(lens.length / 2)],
  longestShot: lens.at(-1), deadGaps: dead, flashes, flatFrames: flat,
  energy, infoGaps,
  stillShare: +(act.filter((m) => m <= 0.004).length / act.length).toFixed(3),
};
writeFileSync(video.replace(/\.mp4$/, '') + '.pacing.json', JSON.stringify({ ...report, shots, activity: act.map((m) => +m.toFixed(4)) }, null, 1));

console.log(`pacing: ${video}`);
for (let i = 0; i < strip.length; i += 80) console.log(`  ${String((i * 0.25).toFixed(0)).padStart(3)}s ${strip.slice(i, i + 80)}`);
console.log(`  ${report.cuts} cuts · average shot ${report.averageShot} s · median ${report.medianShot} s · longest ${report.longestShot} s · still ${Math.round(report.stillShare * 100)} % of the time`);
const fails = [];
for (const g of dead) {
  const tag = g.allowed ? (g.hard && !(endHold && g.to >= dur - 0.06) ? 'HOLD ≥3s (declared)' : 'ok (declared hold)') : g.hard ? 'FAIL static hold ≥ 3 s' : 'FAIL dead gap';
  console.log(`  ${g.from.toFixed(2)}–${g.to.toFixed(2)} s  ${g.len} s nothing changes  ${tag}`);
  if (!g.allowed) fails.push('dead');
}
for (const s of flashes) { console.log(`  ${s.from}–${s.to} s  shot of ${s.len} s  FAIL flash (< ${minHold} s)`); fails.push('flash'); }
for (const t of flat) {
  if (t === 0) { console.log('  0 s  flat single-colour frame 0  FAIL blank thumbnail'); fails.push('blank'); }
  else console.log(`  ${t} s  flat single-colour frame after a cut  warn (fine if it is a deliberate colour beat)`);
}
const lowE = energy < 15 && !calm;
console.log(`  energy ${energy} big changes / 10 s${lowE ? '  FAIL static: reference launch films run 31–67 (use --calm for a deliberately slow film)' : energy < 20 ? '  warn low: reference launch films run 31–67' : ''}`);
if (lowE) fails.push('energy');
for (const g of infoGaps) console.log(`  ${g.from.toFixed(1)}–${g.to.toFixed(1)} s  ${g.len} s without a big change (only drift)  warn`);
console.log(fails.length ? `pacing: FAIL (${fails.length})` : 'pacing: PASS');
process.exit(fails.length ? 1 : 0);
