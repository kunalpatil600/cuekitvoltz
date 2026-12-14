// Runs blender/render.py headless on a shot spec, inside a memory-capped systemd unit (an OOM kills only the unit).
//   npm run blender -- <shot.json> [--preview] [--draft] [--frames 0,45,89] [--force]
//   --draft: whole shot at 50 %, few samples, culling + motion blur on -> renders/_draft/<name>.mp4 + clip QA
// Blender: $BLENDER, else ~/opt/blender/blender (portable 4.5 LTS), else on macOS /Applications/Blender.app.
//
// Always full speed. Power watchdog: if the battery keeps draining during a full render (on battery, or a charger too
// weak for the load), the render pauses after ~30 s of draining. Frames done so far are kept: run the same command
// again to resume. --force disables the watchdog.
// Shows a live progress bar with ETA, and after a full render runs scripts/clip-qa.mjs on the clip
// (<clip>.qa.json + <clip>.qa.jpg next to it; a failure is printed loudly, the exit code stays 0).
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..');
const args = process.argv.slice(2);
if (!args[0]) { console.error('usage: npm run blender -- <shot.json> [--preview] [--frames a,b,c] [--force]'); process.exit(1); }
const MAC_BLENDER = '/Applications/Blender.app/Contents/MacOS/Blender';
const blender = process.env.BLENDER ?? (process.platform === 'darwin' && !fs.existsSync(path.join(os.homedir(), 'opt/blender/blender')) ? MAC_BLENDER : path.join(os.homedir(), 'opt/blender/blender'));
if (!fs.existsSync(blender)) { console.error(`no Blender at ${blender} (set BLENDER=...)`); process.exit(1); }
const force = args.includes('--force');
if (force) args.splice(args.indexOf('--force'), 1);
const full = !args.includes('--preview') && !args.includes('--frames'); // full or --draft: a clip comes out

const battery = () => {
  try {
    const dir = '/sys/class/power_supply';
    const b = fs.readdirSync(dir).find((d) => fs.existsSync(path.join(dir, d, 'status')) && fs.existsSync(path.join(dir, d, 'capacity')));
    if (!b) return null;
    return { status: fs.readFileSync(path.join(dir, b, 'status'), 'utf8').trim(), cap: fs.readFileSync(path.join(dir, b, 'capacity'), 'utf8').trim() };
  } catch { return null; }
};
const draining = (b) => b && b.status !== 'Charging' && b.status !== 'Full';

// EEVEE draws through EGL/OpenGL, which picks the Intel iGPU by default on this hybrid laptop (~40x slower).
// PRIME offload + the NVIDIA EGL vendor file put it on the RTX 2050 (Cycles ignores these).
const NV = ['__NV_PRIME_RENDER_OFFLOAD=1', '__GLX_VENDOR_LIBRARY_NAME=nvidia', '__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json']
  .filter((e) => !e.startsWith('__EGL') || fs.existsSync(e.split('=')[1]));
const cmd = [blender, '-b', '--factory-startup', '-P', path.join(ROOT, 'blender/render.py'), '--', path.resolve(args[0]), ...args.slice(1)];
const unit = `cue-blender-${path.basename(args[0], '.json').replace(/[^\w-]/g, '')}-${process.pid}`;
const hasSystemd = spawnSync('systemd-run', ['--version'], { stdio: 'ignore' }).status === 0;
const child = hasSystemd
  ? spawn('systemd-run', ['--user', `--unit=${unit}`, '-p', 'MemoryMax=2900M', '-p', 'MemorySwapMax=0', '-p', 'OOMScoreAdjust=900',
    `--working-directory=${ROOT}`, '-E', `PATH=${process.env.PATH}`, '-E', `HOME=${os.homedir()}`, ...NV.flatMap((e) => ['-E', e]), '--wait', '--pipe', '--quiet', ...cmd], { stdio: ['ignore', 'pipe', 'inherit'] })
  : spawn(cmd[0], cmd.slice(1), { stdio: ['ignore', 'pipe', 'inherit'], cwd: ROOT, env: { ...process.env, ...Object.fromEntries(NV.map((e) => e.split('='))) } });

// keep Blender's per-sample chatter out; show our lines, errors, a live progress line and the summary
let buf = '', total = 0, t0 = Date.now(), lastFra = -1, clip = null, seen = 0, startDone = 0;
const tty = process.stdout.isTTY;
const fmt = (s) => (s >= 60 ? `${Math.floor(s / 60)}m${String(Math.round(s % 60)).padStart(2, '0')}s` : `${Math.round(s)}s`);
child.stdout.on('data', (d) => {
  buf += d;
  const lines = buf.split('\n');
  buf = lines.pop();
  for (const l of lines) {
    const m = l.match(/^\[shot\] .*?, (\d+) frames,/);
    if (m) total = Number(m[1]);
    const r = l.match(/^\[shot\] resuming: (\d+)\/(\d+)/);
    if (r) { seen = startDone = Number(r[1]); }
    if (/^\[shot\] cull:/.test(l)) t0 = Date.now(); // timing starts when frames start
    const out = l.match(/^\[shot\] .* -> (\S+\.(?:mp4|webm))$/);
    if (out) clip = out[1];
    // Blender 4.5 prints one "Time: 00:00.41 (Saving: …)" line per finished frame
    if (/^\s*Time: \d.*Saving/.test(l) && full && total) {
      seen++;
      lastFra = seen;
      const doneN = Math.min(seen, total), el = (Date.now() - t0) / 1000, rate = el / Math.max(1, doneN - startDone);
      const pct = Math.round((100 * doneN) / total);
      const bar = '#'.repeat(Math.round(pct / 5)).padEnd(20, '.');
      const msg = `[shot] [${bar}] ${String(pct).padStart(3)}%  frame ${doneN}/${total}  ${rate.toFixed(1)} s/frame  ETA ${fmt(rate * (total - doneN))}`;
      if (tty) process.stdout.write(`\r${msg}   `); else if (doneN % 10 === 0 || doneN === total) console.log(msg);
      continue;
    }
    if (/^\[shot\]|Error|Traceback|error:|^\s+File /.test(l)) console.log((tty && lastFra >= 0 ? '\n' : '') + l);
  }
});

let paused = false;
const stop = () => (hasSystemd ? spawnSync('systemctl', ['--user', 'stop', unit], { stdio: 'ignore' }) : child.kill('SIGTERM'));
process.on('SIGINT', () => { stop(); process.exit(130); });
if (full && !force) {
  let strikes = 0;
  const timer = setInterval(() => {
    const b = battery();
    strikes = draining(b) ? strikes + 1 : 0;
    if (strikes >= 2) {
      paused = true;
      clearInterval(timer);
      console.log(`[shot] paused: the battery is draining (${b.cap}%, ${b.status}), so the GPU would be power-capped.`);
      console.log('[shot] frames so far are kept; run the same command again (on a charger that keeps up) to resume.');
      stop();
    }
  }, 15000);
  child.on('exit', () => clearInterval(timer));
}
child.on('exit', (code) => {
  if (paused || code !== 0 || !full || !clip) process.exit(paused ? 2 : code ?? 1);
  // every full render is scanned frame by frame (scripts/clip-qa.mjs); the verdict sits next to the clip
  const target = path.resolve(ROOT, clip);
  const qa = spawnSync('node', [path.join(ROOT, 'scripts/clip-qa.mjs'), target, '--json', target.replace(/\.(mp4|webm)$/, '.qa.json'),
    '--sheet', target.replace(/\.(mp4|webm)$/, '.qa.jpg')], { stdio: 'inherit' });
  if (qa.status) console.log(`[shot] CLIP QA FAILED: look at ${path.relative(ROOT, target.replace(/\.(mp4|webm)$/, '.qa.jpg'))}; fix the spec and re-render this shot.`);
  process.exit(0);
});
