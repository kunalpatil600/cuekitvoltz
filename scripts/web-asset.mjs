#!/usr/bin/env node
// Web assets beyond Poly Haven / Commons (`npm run asset` still covers those): 3D models from Sketchfab and CC0
// materials from ambientCG, with the licence filter and the credits ledger, plus a headless browser for pages.
//
//   npm run web-asset -- search sketchfab <words> [--private] [--max-faces 200000] [--n 24]
//   npm run web-asset -- get sketchfab <uid> [--private] [--tex 2048|1024]   (needs a login once: see `login`)
//   npm run web-asset -- search ambientcg <words> [--type Material|HDRI|3DModel]
//   npm run web-asset -- get ambientcg <assetId> [--res 2K-JPG]
//   npm run web-asset -- login sketchfab                          opens a visible browser: YOU log in, then close it
//   npm run web-asset -- status                                   which sites the saved browser session is logged in to
//   npm run web-asset -- page <url> [--out dir]                   headless render of any page: screenshot + text (JS sites)
//
// Licences (CLAUDE.md): CC0 and CC BY only. `--private` also allows NonCommercial / NoDerivs for private,
// never-posted tests (memory: private-test-licences); ShareAlike, Standard and Editorial are never allowed.
// Every search writes a thumbnail sheet (renders/_assets/) so models can be checked for brand marks BEFORE
// downloading; every download is recorded in assets/credits.json with its licence, author and URL.
// The browser profile (cookies of the sites YOU logged in to) lives in ~/.cache/cue-browser, outside the repo.
// Claude never types passwords: the login step is a real window for the user.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..');
const LIB = path.join(ROOT, 'assets/library');
const LEDGER = path.join(ROOT, 'assets/credits.json');
const SHEETS = path.join(ROOT, 'renders/_assets');
const PROFILE = path.join(os.homedir(), '.cache/cue-browser');
const CHROME = process.env.CHROME ?? ['/usr/bin/chromium', '/usr/bin/google-chrome', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'].find((p) => fs.existsSync(p));
const UA = 'studio-asset-fetch/1.0 (local video tool)';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(`--${k}`); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const flag = (k) => { const i = args.indexOf(`--${k}`); if (i < 0) return false; args.splice(i, 1); return true; };
const priv = flag('private');
const maxFaces = Number(opt('max-faces', 400000));
const nWant = Number(opt('n', 24));
const res = opt('res', '2K-JPG');
const tex = Number(opt('tex', 2048)); // Sketchfab glb texture size cap
const acType = opt('type', 'Material');
const outDir = opt('out', '');
const [cmd, site, ...rest] = args;
const die = (m) => { console.error(m); process.exit(1); };
const slug = (s) => s.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 48);
const mb = (n) => `${(n / 1e6).toFixed(1)} MB`;

// --- licences ------------------------------------------------------------------------------------
const licenceOk = (label = '') => {
  const l = label.toLowerCase();
  if (/sharealike|share alike|standard|editorial/.test(l)) return false;
  if (/cc0|public domain/.test(l)) return true;
  if (l === 'cc attribution') return true;
  if (priv && /cc attribution-(noncommercial|noderivs|noncommercial-noderivs)$/.test(l)) return true;
  return false;
};
// brand names in a title: never Apple marks (CLAUDE.md); others need the logos stripped before use
const BRANDS = /\b(apple|iphone|ipad|macbook|airpods|samsung|galaxy|google pixel|pixel \d|huawei|xiaomi|oneplus|nokia|sony|nike|adidas|coca[- ]?cola|pepsi|starbucks|mcdonald|bmw|mercedes|audi|tesla|ferrari|porsche|lamborghini|toyota|honda|ford|boeing|airbus|lockheed|anduril|dji|gopro|nintendo|playstation|xbox|lego|disney|marvel|pokemon)\b/i;
const ledger = () => (fs.existsSync(LEDGER) ? JSON.parse(fs.readFileSync(LEDGER, 'utf8')) : { assets: {} });
const record = (key, entry) => {
  const l = ledger();
  l.assets ??= {};
  l.assets[key] = { ...entry, downloaded: new Date().toISOString().slice(0, 10) };
  fs.writeFileSync(LEDGER, JSON.stringify(l, null, 2) + '\n');
};
const getJSON = async (url, headers = {}) => {
  const r = await fetch(url, { headers: { 'User-Agent': UA, ...headers } });
  if (!r.ok) throw new Error(`${r.status} ${url}`);
  return r.json();
};
const download = async (url, dest, headers = {}) => {
  const r = await fetch(url, { headers: { 'User-Agent': UA, ...headers } });
  if (!r.ok) throw new Error(`${r.status} downloading ${url}`);
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  fs.writeFileSync(dest, Buffer.from(await r.arrayBuffer()));
  return fs.statSync(dest).size;
};
// thumbnails -> one labelled sheet, so brand marks / quality are checked by eye before downloading
const sheet = async (items, name) => {
  if (!items.length) return null;
  fs.mkdirSync(SHEETS, { recursive: true });
  const tmp = fs.mkdtempSync(path.join(ROOT, 'renders/_tmp/thumbs-'));
  const files = [];
  for (const [i, it] of items.entries()) {
    if (!it.thumb) continue;
    const f = path.join(tmp, `${String(i).padStart(3, '0')}.jpg`);
    try {
      await download(it.thumb, f);
      const lab = `${i + 1} ${it.name}`.replace(/['\\:%]/g, ' ').slice(0, 34);
      execFileSync('ffmpeg', ['-v', 'error', '-y', '-i', f, '-vf', `scale=320:180:force_original_aspect_ratio=increase,crop=320:180,drawtext=text='${lab}':x=6:y=160:fontsize=13:fontcolor=white:box=1:boxcolor=black@0.6`, `${f}.png`]);
      files.push(`${f}.png`);
    } catch { /* skip a broken thumbnail */ }
  }
  const out = path.join(SHEETS, `${name}.jpg`);
  if (files.length) {
    const cols = Math.min(6, files.length), rows = Math.ceil(files.length / cols);
    execFileSync('ffmpeg', ['-v', 'error', '-y', '-framerate', '1', '-i', path.join(tmp, '%03d.jpg.png'), '-vf', `tile=${cols}x${rows}`, '-frames:v', '1', out]);
  }
  fs.rmSync(tmp, { recursive: true, force: true });
  return files.length ? out : null;
};

// --- headless / headed browser with the saved profile --------------------------------------------
const browser = async (headless = true) => {
  if (!CHROME) die('no Chromium/Chrome found (set CHROME=/path/to/chrome)');
  const { default: puppeteer } = await import('puppeteer-core');
  fs.mkdirSync(PROFILE, { recursive: true });
  return puppeteer.launch({ executablePath: CHROME, headless: headless ? 'new' : false, userDataDir: PROFILE,
    args: ['--no-first-run', '--no-default-browser-check'], defaultViewport: headless ? { width: 1440, height: 900 } : null });
};

// --- Sketchfab -----------------------------------------------------------------------------------
const SF = 'https://api.sketchfab.com/v3';
async function sketchfabSearch(words) {
  const q = encodeURIComponent(words);
  const seen = [];
  let url = `${SF}/search?type=models&q=${q}&downloadable=true&count=24`;
  for (let page = 0; page < 4 && url && seen.length < nWant; page++) {
    const j = await getJSON(url);
    for (const m of j.results) {
      const lic = m.license?.label ?? '';
      if (!licenceOk(lic) || (m.faceCount ?? 0) > maxFaces) continue;
      const thumb = [...(m.thumbnails?.images ?? [])].sort((a, b) => Math.abs(a.width - 640) - Math.abs(b.width - 640))[0]?.url;
      seen.push({ brand: BRANDS.test(m.name), uid: m.uid, name: m.name, licence: lic, author: m.user?.displayName ?? m.user?.username, faces: m.faceCount, url: m.viewerUrl, thumb });
      if (seen.length >= nWant) break;
    }
    url = j.next;
  }
  seen.sort((a, b) => a.brand - b.brand); // brand-named models last
  seen.forEach((m, i) => console.log(`${String(i + 1).padStart(3)}  ${m.uid}  ${m.licence.replace('CC Attribution', 'CC-BY').padEnd(22)} ${String(m.faces ?? '?').padStart(7)} faces  ${m.brand ? '⚠BRAND ' : ''}${m.name.slice(0, 40)}  · ${m.author}`));
  const sh = await sheet(seen, `sketchfab-${slug(words)}`);
  console.log(`\n${seen.length} downloadable model(s) with an allowed licence${priv ? ' (incl. NC/ND: private tests only)' : ''}.`);
  if (sh) console.log(`thumbnails: ${path.relative(ROOT, sh)}  <- check for brand marks/logos before \`get\``);
  console.log('download: npm run web-asset -- get sketchfab <uid>' + (priv ? ' --private' : ''));
}

async function sketchfabGet(uid) {
  const m = await getJSON(`${SF}/models/${uid}`);
  const lic = m.license?.label ?? '';
  if (/\b(apple|iphone|ipad|macbook|airpods)\b/i.test(m.name)) die('refused: Apple product/trademark (CLAUDE.md: never Apple marks). Pick a generic model.');
  if (!licenceOk(lic)) die(`refused: licence "${lic}" is not allowed${/noncommercial|noderivs/i.test(lic) && !priv ? ' (use --private for a never-posted test)' : ''}`);
  const b = await browser(true);
  try {
    const page = await b.newPage();
    await page.goto('https://sketchfab.com/', { waitUntil: 'domcontentloaded' });
    // the site's own download endpoint, called with the saved login cookies
    const r = await page.evaluate(async (id) => {
      const x = await fetch(`/i/models/${id}/download`, { credentials: 'include', headers: { Accept: 'application/json' } });
      return { status: x.status, body: x.ok ? await x.json() : await x.text() };
    }, uid);
    if (r.status === 401 || r.status === 403) die('not logged in to Sketchfab (or the session expired).\n  -> run: npm run web-asset -- login sketchfab   (a window opens; log in yourself, then close it)');
    if (r.status !== 200) die(`download info failed: ${r.status} ${String(r.body).slice(0, 200)}`);
    // {status, latest: {glb: [{url, size, textureMaxResolution}], gltf: [...], source: [...]}} (2026-12 format);
    // older answers had {glb: {url, size}} at the top level
    const L = r.body.latest ?? r.body;
    const list = (k) => (Array.isArray(L[k]) ? L[k] : L[k] ? [L[k]] : []);
    const glbs = list('glb').sort((x, y) => (y.textureMaxResolution ?? 0) - (x.textureMaxResolution ?? 0));
    const pick = glbs.find((g) => (g.textureMaxResolution ?? 0) <= tex) ?? glbs.at(-1) ?? list('gltf')[0] ?? list('source')[0];
    if (!pick?.url) die(`no glb/gltf offered: ${JSON.stringify(Object.keys(L))}`);
    const kind = glbs.includes(pick) ? 'glb' : list('gltf').includes(pick) ? 'gltf.zip' : 'source.zip';
    // the archive URL is a site path served only with the login cookies: download it with the session's cookies
    pick.url = new URL(pick.url, 'https://sketchfab.com').href;
    const cookie = (await page.cookies('https://sketchfab.com')).map((c) => `${c.name}=${c.value}`).join('; ');
    // that path answers JSON {url: <signed S3 link>}; the file itself comes from the signed link (no cookies needed)
    const ar = await fetch(pick.url, { headers: { 'User-Agent': UA, Cookie: cookie, Referer: m.viewerUrl, Accept: 'application/json' } });
    if (!ar.ok) die(`archive request failed: ${ar.status} (login expired? npm run web-asset -- login sketchfab)`);
    const signed = (await ar.json()).url;
    if (!signed) die('archive answer had no file url');
    pick.url = signed;
    const dir = path.join(LIB, 'sketchfab', `${slug(m.name)}-${uid.slice(0, 6)}`);
    const file = path.join(dir, `${slug(m.name)}.${kind}`);
    console.log(`downloading ${m.name} (${kind}, ${pick.size ? mb(pick.size) : '?'}) · ${lic} · ${m.user?.displayName}`);
    const size = await download(pick.url, file);
    if (kind.endsWith('.zip')) execFileSync('unzip', ['-o', '-q', file, '-d', dir]);
    const thumb = [...(m.thumbnails?.images ?? [])].sort((a, b) => b.width - a.width)[0]?.url;
    if (thumb) await download(thumb, path.join(dir, 'thumbnail.jpg'));
    record(path.relative(ROOT, file), { source: 'Sketchfab', licence: lic, type: 'model', name: m.name, authors: [m.user?.displayName ?? m.user?.username],
      url: m.viewerUrl, faces: m.faceCount, privateOnly: /noncommercial|noderivs/i.test(lic) || undefined });
    console.log(`-> ${path.relative(ROOT, file)} (${mb(size)}), credited in assets/credits.json`);
    console.log('Before use: open thumbnail.jpg and a Blender still; strip logos/brand marks (CLAUDE.md).' + (/noncommercial|noderivs/i.test(lic) ? ' PRIVATE TEST ONLY: never post a video using it.' : ''));
  } finally { await b.close(); }
}

// --- ambientCG (all CC0) -------------------------------------------------------------------------
async function ambientSearch(words) {
  const j = await getJSON(`https://ambientcg.com/api/v2/full_json?type=${acType}&q=${encodeURIComponent(words)}&limit=${nWant}&include=displayData,imageData`);
  const items = j.foundAssets.map((a) => ({ uid: a.assetId, name: a.displayName, thumb: a.previewImage?.['256-PNG'] ?? a.previewImage?.['512-PNG'] ?? Object.values(a.previewImage ?? {})[0] }));
  items.forEach((a, i) => console.log(`${String(i + 1).padStart(3)}  ${a.uid.padEnd(16)} CC0  ${a.name}`));
  const sh = await sheet(items, `ambientcg-${slug(words)}`);
  console.log(`\n${items.length} result(s), all CC0.${sh ? `  thumbnails: ${path.relative(ROOT, sh)}` : ''}\ndownload: npm run web-asset -- get ambientcg <assetId> [--res 2K-JPG]`);
}
async function ambientGet(id) {
  const j = await getJSON(`https://ambientcg.com/api/v2/full_json?id=${encodeURIComponent(id)}&include=downloadData`);
  const a = j.foundAssets[0];
  if (!a) die(`no ambientCG asset ${id}`);
  const dls = a.downloadFolders?.default?.downloadFiletypeCategories?.zip?.downloads ?? [];
  const d = dls.find((x) => x.attribute === res) ?? dls[0];
  if (!d) die('no zip download offered');
  const dir = path.join(LIB, 'ambientcg', id);
  const zip = path.join(dir, `${id}_${d.attribute}.zip`);
  console.log(`downloading ${id} ${d.attribute} (${mb(d.size)}) · CC0`);
  await download(d.downloadLink, zip);
  execFileSync('unzip', ['-o', '-q', zip, '-d', dir]);
  fs.rmSync(zip);
  record(path.relative(ROOT, dir), { source: 'ambientCG', licence: 'CC0', type: acType.toLowerCase(), name: a.displayName, authors: ['ambientCG (Lennart Demes)'], url: `https://ambientcg.com/view?id=${id}`, res: d.attribute });
  console.log(`-> ${path.relative(ROOT, dir)}/ (${fs.readdirSync(dir).length} files), credited in assets/credits.json`);
}

// --- login / status / page -----------------------------------------------------------------------
const SITES = { sketchfab: 'https://sketchfab.com/login' };
async function login(name) {
  const url = SITES[name] ?? (name?.startsWith('http') ? name : null);
  if (!url) die(`unknown site "${name}" (known: ${Object.keys(SITES).join(', ')}, or pass a URL)`);
  console.log(`A browser window opens on ${url}.\n  1. Log in there yourself (Claude never sees or types your password).\n  2. Close the window when you are logged in. The session is saved in ${PROFILE}.`);
  const b = await browser(false);
  const [page] = await b.pages();
  await page.goto(url);
  await new Promise((res) => b.on('disconnected', res));
  console.log('window closed: session saved. Check with: npm run web-asset -- status');
}
async function status() {
  const b = await browser(true);
  try {
    const page = await b.newPage();
    await page.goto('https://sketchfab.com/', { waitUntil: 'domcontentloaded' });
    const me = await page.evaluate(async () => { const r = await fetch('/i/users/me', { credentials: 'include' }); return r.ok ? (await r.json()).username : null; });
    console.log(`sketchfab: ${me ? `logged in as ${me}` : 'not logged in (npm run web-asset -- login sketchfab)'}`);
  } finally { await b.close(); }
}
async function pageGrab(url) {
  const dir = outDir || path.join(ROOT, 'renders/_assets/pages', slug(new URL(url).hostname + new URL(url).pathname));
  fs.mkdirSync(dir, { recursive: true });
  const b = await browser(true);
  try {
    const page = await b.newPage();
    await page.goto(url, { waitUntil: 'networkidle2', timeout: 60000 });
    await page.screenshot({ path: path.join(dir, 'page.png'), fullPage: false });
    const text = await page.evaluate(() => document.body.innerText);
    const media = await page.evaluate(() => [...document.querySelectorAll('video source, video, img')].map((e) => e.currentSrc || e.src).filter(Boolean).slice(0, 50));
    fs.writeFileSync(path.join(dir, 'page.txt'), text);
    fs.writeFileSync(path.join(dir, 'media.txt'), media.join('\n') + '\n');
    console.log(`-> ${path.relative(ROOT, dir)}/ page.png, page.txt (${text.length} chars), media.txt (${media.length} urls)`);
  } finally { await b.close(); }
}

const words = rest.join(' ');
try {
  if (cmd === 'search' && site === 'sketchfab') await sketchfabSearch(words);
  else if (cmd === 'get' && site === 'sketchfab') await sketchfabGet(rest[0]);
  else if (cmd === 'search' && site === 'ambientcg') await ambientSearch(words);
  else if (cmd === 'get' && site === 'ambientcg') await ambientGet(rest[0]);
  else if (cmd === 'login') await login(site);
  else if (cmd === 'status') await status();
  else if (cmd === 'page') await pageGrab(site);
  else die('usage: see the header of scripts/web-asset.mjs (search|get sketchfab|ambientcg, login, status, page)');
} catch (e) { die(`web-asset: ${e.message}`); }
