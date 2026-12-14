#!/usr/bin/env node
// Film gate: the hard "is this a film or a slideshow?" check on a rendered video. Run it on a draft
// render (--scale 0.5 is fine) BEFORE handing anyone a final render command.
//
//   node scripts/film-gate.mjs renders/<id>/<id>.mp4 [--longest 12] [--share 40] [--min-text 40]
//        [--allow 10-12,40-41] [--end-hold 3] [--no-ocr]
//
// FAILS (exit 1) on a STUCK LAYOUT: the frame's structure (its edges: boxes, type, device frame,
// shapes) is still in the same place 3 s later (>= 70 % of edges persist). Content may change inside
// it (a phone screen playing, a title swapping) and it still counts as stuck. Fails when one stuck run
// is longer than --longest s, or stuck time adds up to more than --share % of the film.
// Calibrated 2026-12-11 (longest stuck run / share of film):
//   film (rating)                    longest  share  result
//   Saathi v1 (user: -10/10)          55 s     83 %   FAIL
//   Notion "Agents" launch film       10 s     33 %   pass (warn)
//   Google Astra phone demo            8 s     11 %   pass (warn)
//   Amino Analytica editorial film   4.5 s     21 %   pass
//   Ligo cryo-EM 3D process film     3.5 s     17 %   pass
//   hovrix-film (user: 8.5/10)       3.5 s      8 %   pass
//   drone-pitch v1 / v2 (1/10, 2/10) 2.5/1 s  13/5 %  pass  <- flat stills/2D: taste, not structure
//   BFL robotics 5-min documentary  12.5 s     19 %   FAIL on one interview hold: for interview-led
//                                                     films pass --longest 15 or --allow the interview
// So this is a floor against slideshows, not a taste score: v2 passed and was still flat. Warns from
// 6 s / 25 %. Good app films hold one UI while it types, but keep reframing around it.
//
// WARNS (no fail) on:
//   long shot  > 6 s between hard cuts (fine if the camera keeps moving; good app films do 20 s+)
//   small      OCR (tesseract, tools/tessdata) sees 4+ lines under --min-text px (1080 p) for 3 s+.
//              Product UI being small is fine while the camera is zoomed on it; our own type is not.
//              The exact DOM check for our type is `node scripts/stills.mjs <id> … --qa` (kit Stage).
// Strip, one char per 0.5 s: '#' stuck, 's' small text, '|' cut. Writes <video>.gate.json.
// Declared holds (--allow ranges, the last --end-hold s) are exempt.

import { execFileSync, spawn } from 'node:child_process';
import { existsSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(`--${k}`); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const flag = (k) => { const i = args.indexOf(`--${k}`); if (i < 0) return false; args.splice(i, 1); return true; };
const LONGEST = Number(opt('longest', 12));
const SHARE = Number(opt('share', 40));
const MIN_TEXT = Number(opt('min-text', 40));
const END_HOLD = Number(opt('end-hold', 3));
const allow = opt('allow', '').split(',').filter(Boolean).map((r) => r.split('-').map(Number));
const noOcr = flag('no-ocr');
const video = args[0];
if (!video) { console.error('usage: node scripts/film-gate.mjs <video.mp4> [--longest 12] [--share 40] [--min-text 40] [--allow a-b,..] [--end-hold 3] [--no-ocr]'); process.exit(1); }

const ROOT = resolve(new URL('..', import.meta.url).pathname);
const probe = JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height:format=duration', '-of', 'json', video]).toString());
const dur = Number(probe.format.duration);
const { width, height } = probe.streams[0];
const k1080 = 1080 / height; // OCR px -> 1080 p px (draft renders are smaller)
const exempt = (t) => t >= dur - END_HOLD || allow.some(([a, b]) => t >= a && t <= b);
const runs = (marks, step) => {
  const out = [];
  let s = -1;
  marks.forEach((m, i) => {
    if (m && s < 0) s = i;
    if ((!m || i === marks.length - 1) && s >= 0) { out.push([s * step, (m ? i + 1 : i) * step]); s = -1; }
  });
  return out;
};

// ---- stuck layout: edge persistence over 3 s ----------------------------------------------------
const FPS = 2, WIN = 3, W = 320, H = Math.round((W * height) / width / 2) * 2, N = W * H;
const buf = execFileSync('ffmpeg', ['-v', 'error', '-i', video, '-vf', `fps=${FPS},scale=${W}:${H},format=gray`, '-f', 'rawvideo', '-'], { maxBuffer: 1 << 30 });
const frames = [];
for (let o = 0; o + N <= buf.length; o += N) frames.push(buf.subarray(o, o + N));
const edges = frames.map((f) => {
  const e = new Uint8Array(N);
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) { const i = y * W + x; if (Math.abs(f[i + 1] - f[i - 1]) + Math.abs(f[i + W] - f[i - W]) > 40) e[i] = 1; }
  return e;
});
const near = edges.map((e) => { // 1 px tolerance
  const d = new Uint8Array(N);
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) { const i = y * W + x; if (e[i] | e[i - 1] | e[i + 1] | e[i - W] | e[i + W]) d[i] = 1; }
  return d;
});
const k = WIN * FPS;
const persist = []; // per frame i: share of its edges still there at i + 3 s
for (let i = 0; i + k < frames.length; i++) {
  // normalise by chance: in a dense texture (particles, foliage) most pixels are near *some* edge
  let a = 0, b = 0, c = 0;
  for (let q = 0; q < N; q++) { if (near[i + k][q]) c++; if (edges[i][q]) { a++; if (near[i + k][q]) b++; } }
  const chance = c / N;
  persist.push(a ? Math.max(0, (b / a - chance) / (1 - chance)) : 1);
}
const stuckAt = new Array(frames.length).fill(false);
persist.forEach((v, i) => { if (v >= 0.7) for (let j = i; j <= i + k; j++) stuckAt[j] = true; });
const stuck = runs(stuckAt.map((m, i) => m && !exempt(i / FPS)), 1 / FPS);
const stuckTotal = stuck.reduce((s, [a, b]) => s + b - a, 0);
const stuckLongest = Math.max(0, ...stuck.map(([a, b]) => b - a));

// ---- shots ----------------------------------------------------------------------------------------
const scLog = (() => {
  try { return execFileSync('bash', ['-c', `ffmpeg -nostats -i "${video}" -vf "scale=480:-2,select='gt(scene,0.3)',showinfo" -an -f null - 2>&1`], { maxBuffer: 1 << 28 }).toString(); } catch (e) { return String(e.stdout ?? ''); }
})();
const cuts = [...scLog.matchAll(/pts_time:([\d.]+)/g)].map((m) => Number(m[1]));
const bounds = [0, ...cuts, dur];
const shots = bounds.slice(1).map((e, i) => [bounds[i], e]);
const longShots = shots.filter(([a, b]) => b - a > 6 && !exempt((a + b) / 2));
const lens = shots.map(([a, b]) => b - a).sort((x, y) => x - y);

// ---- small text (OCR) -----------------------------------------------------------------------------
const smallAt = [];
if (!noOcr) {
  const dir = mkdtempSync(join(process.env.TMPDIR ?? join(ROOT, 'renders/_tmp'), 'gate-'));
  execFileSync('ffmpeg', ['-v', 'error', '-i', video, '-vf', 'fps=1', join(dir, 'f%04d.png')]);
  const files = readdirSync(dir).filter((f) => f.endsWith('.png')).sort();
  const ocr = (f) => new Promise((res) => {
    // a custom --tessdata-dir hides the stock 'tsv' config file, so ask for TSV with -c
    const p = spawn('tesseract', [join(dir, f), '-', ...(existsSync(join(ROOT, 'tools/tessdata')) ? ['--tessdata-dir', join(ROOT, 'tools/tessdata')] : []), '-l', 'eng', '--psm', '11', '-c', 'tessedit_create_tsv=1'], { stdio: ['ignore', 'pipe', 'ignore'] });
    let out = '';
    p.stdout.on('data', (d) => (out += d));
    p.on('close', () => res(out));
  });
  const results = new Array(files.length);
  let next = 0;
  await Promise.all(Array.from({ length: 4 }, async () => { while (next < files.length) { const i = next++; results[i] = await ocr(files[i]); } }));
  rmSync(dir, { recursive: true, force: true });
  results.forEach((tsv, i) => {
    // group confident words into lines. Tallest word box ~ 0.75-0.95 x font size (calibrated on Saathi v1: 48 px -> 37, 28 px -> 21, 70 px -> 66)
    const lines = new Map();
    for (const row of tsv.split('\n').slice(1)) {
      const c = row.split('\t');
      if (c.length < 12 || c[0] !== '5') continue;
      const conf = Number(c[10]), text = c[11].trim();
      if (conf < 70 || !/[A-Za-z]{3,}/.test(text)) continue;
      const key = `${c[2]}.${c[3]}.${c[4]}`;
      const l = lines.get(key) ?? { hs: [], text: '' };
      l.hs.push(Number(c[9]));
      l.text += ` ${text}`;
      lines.set(key, l);
    }
    const small = [...lines.values()].filter((l) => l.text.trim().length >= 6).map((l) => ({ text: l.text.trim(), px: (Math.max(...l.hs) * k1080) / 0.8 })).filter((l) => l.px < MIN_TEXT * 0.9);
    smallAt.push({ t: i, n: small.length, sample: small.slice(0, 3) });
  });
}
const smallRuns = runs(smallAt.map((s) => s.n >= 4 && !exempt(s.t)), 1).filter(([a, b]) => b - a >= 3);

// ---- report ---------------------------------------------------------------------------------------
const strip = Array.from({ length: Math.ceil(dur * 2) }, (_, i) => {
  const t = i / 2;
  if (cuts.some((c) => c >= t && c < t + 0.5)) return '|';
  if (stuck.some(([a, b]) => t >= a && t < b)) return '#';
  if (smallRuns.some(([a, b]) => t >= a && t < b)) return 's';
  return '.';
}).join('');
const f1 = (x) => x.toFixed(1);
const share = (100 * stuckTotal) / dur;
console.log(`film gate: ${video} (${f1(dur)} s, ${width}x${height})`);
for (let i = 0; i < strip.length; i += 120) console.log(`  ${String(Math.floor(i / 2)).padStart(4)}s ${strip.slice(i, i + 120)}`);
console.log(`  stuck layout: longest ${f1(stuckLongest)} s (max ${LONGEST}), total ${f1(stuckTotal)} s = ${Math.round(share)} % (max ${SHARE} %)`);
console.log(`  shots ${shots.length}, median ${f1(lens[Math.floor(lens.length / 2)])} s, longest ${f1(lens.at(-1))} s`);
const fails = [];
for (const [a, b] of stuck.filter(([a, b]) => b - a > LONGEST)) fails.push(`stuck     ${f1(a)}-${f1(b)} s: the same layout for ${f1(b - a)} s (reframe, cut or change the layout)`);
if (share > SHARE) fails.push(`stuck     ${Math.round(share)} % of the film sits in a held layout (max ${SHARE} %)`);
const warns = [];
for (const [a, b] of longShots) warns.push(`long shot ${f1(a)}-${f1(b)} s without a hard cut (ok only if the camera keeps moving)`);
for (const [a, b] of smallRuns) {
  const s = smallAt.find((x) => x.t >= a && x.n >= 4);
  warns.push(`small     ${f1(a)}-${f1(b)} s: ${s.n} lines under ${MIN_TEXT} px, e.g. ${s.sample.map((l) => `"${l.text.slice(0, 28)}" ${Math.round(l.px)}px`).join(', ')}`);
}
if (stuckLongest > 6 && stuckLongest <= LONGEST) warns.push(`stuck     longest held layout ${f1(stuckLongest)} s (warn > 6 s)`);
if (share > 25 && share <= SHARE) warns.push(`stuck     ${Math.round(share)} % of the film in held layouts (warn > 25 %)`);
for (const w of warns) console.log(`  warn ${w}`);
console.log(fails.length ? fails.map((f) => `  FAIL ${f}`).join('\n') : '  PASS layout keeps changing');
writeFileSync(video.replace(/\.mp4$/, '') + '.gate.json', JSON.stringify({ dur, stuck, stuckTotal, stuckLongest, persist, cuts, longShots, smallRuns, smallAt, fails, warns }, null, 1) + '\n');
process.exit(fails.length ? 1 : 0);
