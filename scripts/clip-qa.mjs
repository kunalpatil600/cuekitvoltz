#!/usr/bin/env node
// Clip QA: frame-by-frame glitch scan of rendered shots (Blender clips, footage parts). A clip is ONE shot,
// so anything that happens in a single frame, or as a sudden jump inside it, is a bug.
//
//   node scripts/clip-qa.mjs <clip.mp4 | dir> [more…] [--sheet out.jpg] [--strict] [--json out.json]
//
// Per clip, flags frames with:
//   blank     near-black or flat frame (a dropped/failed render)
//   magenta   Blender's missing-texture pink (> 0.2 % of the frame)
//   pop       pixels that differ from BOTH neighbours while the neighbours agree with each other: an object
//             or light that exists for one frame only (culling pop, flicker, z-fight, a bad frame)
//   jump      the change into this frame is > 4x the clip's usual frame-to-frame change and > 2 % of the
//             frame: something appears/disappears or the camera/exposure steps (culling, animation keys)
//   exposure  mean brightness steps away from its running median by > 6 levels (light/exposure flicker)
//   flicker   3+ pops in the same place (z-fighting surfaces, a strobing propeller, a blinking light)
//   frozen    repeated frames in the middle of a moving shot (dropped frame / duplicate); 'hold' = at the
//             head or tail (warn only: usually an intended ease)
//   fireflies isolated hot pixels far above the clip's usual count (Cycles noise, bad samples)
// Prints one line per clip, writes a sheet of every flagged frame (prev | frame | next, the problem boxed red)
// and exits 1 when any clip has an error. Warnings (exposure, fireflies, single frozen) don't fail unless --strict.

import { execFileSync } from 'node:child_process';
import { existsSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(`--${k}`); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const flag = (k) => { const i = args.indexOf(`--${k}`); if (i < 0) return false; args.splice(i, 1); return true; };
const sheetOut = opt('sheet', '');
const jsonOut = opt('json', '');
const strict = flag('strict');
// --film: a whole edited film (cuts, fades, holds are intended): only single-frame events count:
// pop/flicker, a lone black frame (blank flash), magenta, fireflies. --allow a-b,c-d (seconds) skips ranges.
const film = flag('film');
const allowR = opt('allow', '').split(',').filter(Boolean).map((r) => r.split('-').map(Number));
const inputs = args.flatMap((a) => (existsSync(a) && statSync(a).isDirectory() ? readdirSync(a).filter((f) => f.endsWith('.mp4')).sort().map((f) => join(a, f)) : [a]));
if (!inputs.length) { console.error('usage: node scripts/clip-qa.mjs <clip.mp4|dir> [...] [--sheet out.jpg] [--json out.json] [--strict]'); process.exit(1); }

const ROOT = resolve(new URL('..', import.meta.url).pathname);
const W = 384;
const ERR = new Set(['blank', 'magenta', 'pop', 'flicker', 'jump', 'frozen-run']);
const FIX = {
  blank: 'a frame failed to render: delete it from the frames dir and re-run the shot (it resumes)',
  magenta: 'missing texture: check image paths in the spec / packed textures',
  pop: 'something exists for one frame: culling margin, an animation key, a light toggling, or motion blur glitching on that frame',
  flicker: 'z-fighting (two surfaces at the same depth: offset one by ~1 mm) or a strobing prop (motion blur on, or a speed that is not ~180°/frame)',
  jump: 'a sudden change inside the shot: object culled/unculled, a keyframe step, or exposure/light jump',
  'frozen-run': 'repeated frames mid-shot: a dropped or duplicated frame in the sequence',
  exposure: 'brightness steps: auto-exposure/bloom, or a light animating',
  fireflies: 'Cycles noise: more samples, clamp indirect, or denoise',
  hold: 'still frames at the head/tail: fine if it is an intended ease',
  'pop-edge': 'first/last frames differ: often the encoder; check by eye',
  'pop-small': 'a small one-frame change in a film: often screen-capture content; check the sheet',
};

function scan(clip) {
  const pr = JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height,r_frame_rate', '-of', 'json', clip]).toString()).streams[0];
  const H = Math.round((W * pr.height) / pr.width / 2) * 2, N = W * H;
  const [fn, fd] = pr.r_frame_rate.split('/').map(Number);
  const fps = fn / fd;
  const buf = execFileSync('ffmpeg', ['-v', 'error', '-i', clip, '-vf', `scale=${W}:${H}:flags=area,format=rgb24`, '-f', 'rawvideo', '-'], { maxBuffer: 2 ** 31 });
  const F = Math.floor(buf.length / (N * 3));
  const lum = [], stats = [];
  for (let i = 0; i < F; i++) {
    const o = i * N * 3, L = new Uint8Array(N);
    let sum = 0, sq = 0, mag = 0;
    for (let p = 0; p < N; p++) {
      const r = buf[o + p * 3], g = buf[o + p * 3 + 1], b = buf[o + p * 3 + 2];
      const y = (r * 77 + g * 150 + b * 29) >> 8;
      L[p] = y; sum += y; sq += y * y;
      if (r > 190 && b > 190 && g < 80) mag++;
    }
    let hot = 0; // isolated hot pixels
    for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) {
      const p = y * W + x;
      if (L[p] > 235 && (L[p - 1] + L[p + 1] + L[p - W] + L[p + W]) / 4 < L[p] - 120) hot++;
    }
    const mean = sum / N;
    lum.push(L);
    stats.push({ mean, std: Math.sqrt(Math.max(0, sq / N - mean * mean)), mag: mag / N, hot });
  }
  // frame-to-frame change: share of pixels moving > 20 levels
  const chg = (a, b) => { let n = 0; for (let p = 0; p < N; p++) if (Math.abs(a[p] - b[p]) > 20) n++; return n / N; };
  const d = [0];
  for (let i = 1; i < F; i++) d.push(chg(lum[i - 1], lum[i]));
  const sorted = [...d.slice(1)].sort((a, b) => a - b);
  const typical = sorted[Math.floor(sorted.length / 2)] ?? 0;
  const moving = typical > 0.001;
  const hotMed = [...stats.map((s) => s.hot)].sort((a, b) => a - b)[Math.floor(F / 2)] ?? 0;

  const issues = [];
  const add = (i, kind, detail, box) => issues.push({ frame: i, t: +(i / fps).toFixed(2), kind, detail, box });
  for (let i = 0; i < F; i++) {
    const s = stats[i];
    if (!clip.endsWith('.webm') && !film && (s.mean < 4 || s.std < 1.5)) add(i, 'blank', `mean ${s.mean.toFixed(1)}, std ${s.std.toFixed(1)}`);
    if (s.mag > 0.002) add(i, 'magenta', `${(s.mag * 100).toFixed(2)} % missing-texture pink`);
    if (s.hot > Math.max(25, hotMed * 4)) add(i, 'fireflies', `${s.hot} hot pixels (clip median ${hotMed})`);
  }
  // pop: pixels that differ from both neighbours while the neighbours agree. Fast thin motion does this on
  // every frame, so it is measured per tile (12x8 grid) against the same tile's own level in the frames
  // around it: a tile pops when > 4 % of it pops and that is > 4x its usual level. Tiles keep a small
  // glitch (a mug's liquid, a light) from drowning in the whole frame's motion noise. It must also beat
  // the same tile in the frames just before and after 3x: a one-frame glitch is isolated, motion is not.
  const TX = 12, TY = 8, tw = W / TX, th = H / TY, tileN = tw * th;
  const popT = [new Float32Array(TX * TY)];
  for (let i = 1; i < F - 1; i++) {
    const a = lum[i - 1], b = lum[i], c = lum[i + 1], t = new Float32Array(TX * TY);
    for (let p = 0; p < N; p++) {
      const da = b[p] - a[p], dc = b[p] - c[p];
      if (Math.abs(da) > 25 && Math.abs(dc) > 25 && Math.sign(da) === Math.sign(dc) && Math.abs(a[p] - c[p]) < 0.5 * Math.min(Math.abs(da), Math.abs(dc))) {
        t[Math.min(TY - 1, ((p / W) | 0) / th | 0) * TX + Math.min(TX - 1, (p % W) / tw | 0)]++;
      }
    }
    for (let k = 0; k < t.length; k++) t[k] /= tileN;
    popT.push(t);
  }
  popT.push(new Float32Array(TX * TY));
  for (let i = 1; i < F - 1; i++) {
    const hit = [];
    let sum = 0;
    for (let k = 0; k < TX * TY; k++) {
      const around = [];
      for (let j = Math.max(1, i - 5); j < Math.min(F - 1, i + 6); j++) if (j !== i) around.push(popT[j][k]);
      around.sort((x, y) => x - y);
      const base = around[Math.floor(around.length / 2)] ?? 0;
      const nb = Math.max(popT[i - 1][k], popT[i + 1][k]); // a real pop leaves its neighbours' scores low; motion keeps them high
      if (popT[i][k] > 0.04 && popT[i][k] > 4 * Math.max(base, 0.005) && popT[i][k] > 3 * Math.max(nb, 0.005)) { hit.push(k); sum += popT[i][k]; }
    }
    if (hit.length) {
      const xs = hit.map((k) => k % TX), ys = hit.map((k) => (k / TX) | 0);
      const box = { x: Math.min(...xs) / TX, y: Math.min(...ys) / TY, w: (Math.max(...xs) - Math.min(...xs) + 1) / TX, h: (Math.max(...ys) - Math.min(...ys) + 1) / TY };
      add(i, 'pop', `${hit.length} of ${TX * TY} regions show something for this frame only (${(100 * sum / hit.length).toFixed(0)} % of each)`, box);
      Object.assign(issues[issues.length - 1], { regions: hit.length, share: sum / hit.length });
    }
  }
  if (film) {
    const dark = (j) => j >= 0 && j < F && (stats[j].mean < 4 || stats[j].std < 1.5);
    for (let i = 0; i < F; i++) if (dark(i) && !dark(i - 1) && !dark(i + 1) && i > 0 && i < F - 1) add(i, 'blank', 'a single black frame between picture (flash)');
  }
  // jump: sudden change vs the clip's usual change (skip frames already explained by a pop)
  const popAt = new Set(issues.filter((x) => x.kind === 'pop').flatMap((x) => [x.frame, x.frame + 1]));
  for (let i = 1; i < F; i++) {
    const win = d.slice(Math.max(1, i - 6), i).concat(d.slice(i + 1, i + 7)).sort((a, b) => a - b);
    const local = win[Math.floor(win.length / 2)] ?? typical;
    if (!film && !popAt.has(i) && d[i] > 0.02 && d[i] > 4 * Math.max(local, 0.004)) add(i, 'jump', `${(100 * d[i]).toFixed(1)} % of the frame changes at once (usual ${(100 * local).toFixed(1)} %)`);
  }
  // exposure flicker: mean vs running median
  for (let i = 0; i < F; i++) {
    const w = stats.slice(Math.max(0, i - 4), i + 5).map((s) => s.mean).sort((a, b) => a - b);
    const med = w[Math.floor(w.length / 2)];
    if (!film && Math.abs(stats[i].mean - med) > 6) add(i, 'exposure', `brightness ${stats[i].mean.toFixed(0)} vs ${med.toFixed(0)} around it`);
  }
  // frozen frames inside a moving shot
  if (moving && !film) {
    let run = 0;
    for (let i = 1; i <= F; i++) {
      if (i < F && d[i] < typical * 0.05 && d[i] < 0.0005) run++;
      else {
        const edge = i - run <= 1 || i >= F; // a hold at the head or tail of the clip is usually intended (ease in/out)
        if (run >= 2) add(i - run, edge ? 'hold' : 'frozen-run', `${run + 1} identical frames ${edge ? (i >= F ? 'at the end' : 'at the start') : 'in the middle of a moving shot'}`);
        else if (run === 1 && !edge) add(i - 1, 'frozen', 'one repeated frame in a moving shot');
        run = 0;
      }
    }
  }
  // pops near the head/tail are often encoder edge effects: warn only
  for (const x of issues) if (x.kind === 'pop' && (x.frame <= 2 || x.frame >= F - 3)) x.kind = 'pop-edge';
  // 3+ pops in the same place = one flickering thing (z-fighting surfaces, a strobing propeller, a blinking light)
  const overlap = (p, q) => p && q && p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h;
  const pops = issues.filter((x) => x.kind === 'pop' && x.box && x.box.w * x.box.h < 0.5);
  const used = new Set();
  for (const p of pops) {
    if (used.has(p)) continue;
    // a clip is one shot: group across it. A film has many shots: chain only pops within 2 s of each other
    const group = [p];
    for (const q of pops) {
      if (q.frame <= group[group.length - 1].frame || used.has(q) || !overlap(p.box, q.box)) continue;
      if (film && q.frame - group[group.length - 1].frame > 2 * fps) break;
      group.push(q);
    }
    if (group.length < 3) continue;
    group.forEach((q) => used.add(q));
    add(group[0].frame, 'flicker', `the same spot changes for single frames ${group.length}x (frames ${group.map((q) => q.frame).join(', ')})`, group[0].box);
  }
  const kept = issues.filter((x) => !used.has(x) && !allowR.some(([a, b]) => x.t >= a && x.t <= b));
  // in a film, small single-frame changes are often content (sped-up screen captures, UI blips): warn only
  if (film) for (const x of kept) if (x.kind === 'pop' && x.regions < 3 && x.share < 0.2) x.kind = 'pop-small';
  kept.sort((a, b) => a.frame - b.frame);
  return { clip, frames: F, fps, W, H, typical, issues: kept, lum };
}

const results = [];
let sheetRows = [];
const tmp = mkdtempSync(join(process.env.TMPDIR ?? join(ROOT, 'renders/_tmp'), 'clipqa-'));
for (const clip of inputs) {
  let r;
  try { r = scan(clip); } catch (e) { console.log(`ERROR ${clip}: ${e.message.split('\n')[0]}`); results.push({ clip, error: e.message }); continue; }
  const errs = r.issues.filter((x) => ERR.has(x.kind) || strict);
  const kinds = Object.entries(r.issues.reduce((m, x) => ((m[x.kind] = (m[x.kind] ?? 0) + 1), m), {})).map(([k, n]) => `${k}×${n}`).join(' ');
  console.log(`${errs.length ? 'FAIL' : r.issues.length ? 'warn' : 'ok  '} ${basename(clip).padEnd(22)} ${String(r.frames).padStart(4)} frames  ${kinds || 'clean'}`);
  for (const x of r.issues.slice(0, 8)) console.log(`       f${String(x.frame).padStart(4)} ${x.t.toFixed(2)}s  ${x.kind.padEnd(10)} ${x.detail}`);
  if (r.issues.length > 8) console.log(`       … ${r.issues.length - 8} more`);
  for (const k of new Set(r.issues.filter((x) => ERR.has(x.kind)).map((x) => x.kind))) console.log(`       fix ${k}: ${FIX[k]}`);
  // sheet rows: prev | frame | next, problem boxed
  if (sheetOut) for (const x of r.issues.filter((y) => y.kind !== 'exposure' || strict).slice(0, 6)) {
    const row = join(tmp, `r${sheetRows.length}.png`);
    const a = Math.max(0, x.frame - 1), c = Math.min(r.frames - 1, x.frame + 1);
    const box = x.box ? `,drawbox=x=${Math.round(x.box.x * 320) - 3}:y=${Math.round(x.box.y * 180) - 3}:w=${Math.round(x.box.w * 320) + 6}:h=${Math.round(x.box.h * 180) + 6}:color=red:t=3` : '';
    const lab = `drawtext=text='${basename(clip).replace(/'/g, '')} f${x.frame} ${x.kind}':x=6:y=6:fontsize=14:fontcolor=white:box=1:boxcolor=black@0.6`;
    execFileSync('ffmpeg', ['-v', 'error', '-y', '-i', clip, '-filter_complex',
      `[0:v]scale=320:180,split=3[p][f][n];[p]select='eq(n\\,${a})'[pa];[f]select='eq(n\\,${x.frame})',drawbox=x=0:y=0:w=iw:h=ih:color=red:t=2${box},${lab}[fa];[n]select='eq(n\\,${c})'[na];[pa][fa][na]hstack=3`,
      '-frames:v', '1', row]);
    sheetRows.push(row);
  }
  delete r.lum;
  results.push(r);
}
if (sheetOut && sheetRows.length) {
  execFileSync('ffmpeg', ['-v', 'error', '-y', ...sheetRows.flatMap((f) => ['-i', f]), '-filter_complex', `${sheetRows.map((_, i) => `[${i}]`).join('')}vstack=${sheetRows.length}`, sheetOut]);
  console.log(`sheet: ${sheetOut} (${sheetRows.length} rows: previous | flagged | next)`);
} else if (sheetOut) console.log('sheet: nothing flagged');
rmSync(tmp, { recursive: true, force: true });
if (jsonOut) writeFileSync(jsonOut, JSON.stringify(results, null, 1) + '\n');
const failed = results.filter((r) => r.error || r.issues?.some((x) => ERR.has(x.kind) || strict));
console.log(`clip-qa: ${results.length} clip(s), ${failed.length} failed`);
process.exit(failed.length ? 1 : 0);
