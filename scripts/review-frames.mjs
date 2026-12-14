#!/usr/bin/env node
// Review frames for the critic review (video-qa §4), taken from the rendered MP4 itself.
//
//   node scripts/review-frames.mjs renders/<id>/<id>.mp4 [--per 12] [--every 1.5]
//
// Uses <video>.pacing.json (runs scripts/pacing.mjs if it is missing) for shot boundaries, then grabs
// for every shot: entry (+2 frames), settled (middle) and end of hold (−2 frames), plus the midpoint of
// every transition; long shots also get a frame every --every seconds. Writes renders/<id>/review/
// sheet-N.jpg (--per frames per sheet, timestamped) and frames.json.

import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(`--${k}`); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const per = Number(opt('per', 12));
const every = Number(opt('every', 1.5));
const video = args[0];
if (!video) { console.error('usage: node scripts/review-frames.mjs <video.mp4> [--per 12] [--every 1.5]'); process.exit(1); }
const pj = video.replace(/\.mp4$/, '') + '.pacing.json';
if (!existsSync(pj)) spawnSync('node', [join(import.meta.dirname, 'pacing.mjs'), video], { stdio: 'ignore' });
const pace = JSON.parse(readFileSync(pj, 'utf8'));
const f = 1 / 30;
const times = new Set();
const label = {};
const add = (t, l) => { t = +Math.min(pace.duration - f, Math.max(0, t)).toFixed(3); times.add(t); label[t] ??= l; };
pace.shots.forEach((s, i) => {
  add(s.from + 2 * f, `s${i + 1} in`);
  for (let t = s.from + every; t < s.to - every / 2; t += every) add(t, `s${i + 1}`);
  add((s.from + s.to) / 2, `s${i + 1} mid`);
  add(s.to - 2 * f, `s${i + 1} end`);
  if (i > 0) add(s.from - f, `cut ${i}`);
});
const list = [...times].sort((a, b) => a - b);
const out = join(dirname(video), 'review');
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
const probe = JSON.parse(execFileSync('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height', '-of', 'json', video]).toString()).streams[0];
const w = probe.width >= probe.height ? 480 : 270;
list.forEach((t, i) => {
  const txt = `${t.toFixed(2)}s ${label[t]}`.replace(/:/g, '\\:');
  execFileSync('ffmpeg', ['-v', 'error', '-y', '-ss', String(t), '-i', video, '-frames:v', '1', '-vf',
    `scale=${w}:-2,drawtext=text='${txt}':x=6:y=6:fontsize=${w > 300 ? 20 : 15}:fontcolor=yellow:box=1:boxcolor=black@0.7`, '-q:v', '3', join(out, `f${String(i).padStart(3, '0')}.jpg`)]);
});
const cols = probe.width >= probe.height ? 4 : 6;
const sheets = [];
for (let s = 0; s * per < list.length; s++) {
  const n = Math.min(per, list.length - s * per);
  const name = join(out, `sheet-${s + 1}.jpg`);
  execFileSync('ffmpeg', ['-v', 'error', '-y', '-start_number', String(s * per), '-i', join(out, 'f%03d.jpg'), '-frames:v', '1', '-vf', `select='lt(n\,${n})',tile=${cols}x${Math.ceil(per / cols)}:padding=6:color=white`, '-q:v', '3', name]);
  sheets.push(name);
}
writeFileSync(join(out, 'frames.json'), JSON.stringify(list.map((t) => ({ t, label: label[t] })), null, 1));
console.log(`${list.length} review frames from ${pace.shots.length} shots -> ${sheets.length} sheet(s):`);
sheets.forEach((s) => console.log(`  ${s}`));
