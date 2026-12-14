// Licensed asset library: Poly Haven (CC0 HDRIs, PBR textures, glTF models) and Wikimedia Commons photos
// (CC0 / public domain / CC BY only; never BY-SA). Every download is recorded in assets/credits.json.
//
//   npm run asset -- search <hdri|texture|model> <words...> [--limit 12]
//   npm run asset -- get <slug> [--res 1k|2k|4k] [--yes]          size first; downloads only with --yes
//   npm run asset -- use <slug> <videoId> [--res 2k]              copy into public/3d/<videoId>/<slug>/
//   npm run asset -- photo <words...> [--limit 10]                Commons search, licence-filtered
//   npm run asset -- photo-get "File:Name.jpg" <videoId> [--width 2160]   -> public/img/<videoId>/
//   npm run asset -- credits [videoId]                            what's downloaded / used, with licences
//
// Poly Haven downloads go to assets/library/ (outside public/, because Remotion copies all of public/ into every
// bundle and /tmp is RAM). `use` copies only what a video needs into public/.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..');
const LIB = path.join(ROOT, 'assets/library');
const LEDGER = path.join(ROOT, 'assets/credits.json');
const UA = 'studio-asset-fetch/1.0 (local video tool)';
const PH = 'https://api.polyhaven.com';
const TYPES = { hdri: 0, texture: 1, model: 2 };
const TYPE_NAME = ['hdri', 'texture', 'model'];

const args = process.argv.slice(2);
const opt = (name, def) => {
  const i = args.indexOf(`--${name}`);
  if (i === -1) return def;
  const v = args[i + 1];
  args.splice(i, 2);
  return v;
};
const flag = (name) => {
  const i = args.indexOf(`--${name}`);
  if (i !== -1) args.splice(i, 1);
  return i !== -1;
};
const WANT_PREVIEW = flag('preview');
const die = (m) => { console.error(m); process.exit(1); };
const mb = (n) => `${(n / 1e6).toFixed(1)} MB`;
const rel = (p) => path.relative(ROOT, p);

const getJson = async (url) => {
  const r = await fetch(url, { headers: { 'User-Agent': UA } });
  if (!r.ok) die(`${r.status} ${r.statusText}: ${url}`);
  return r.json();
};
const download = async (url, dest, md5) => {
  const r = await fetch(url, { headers: { 'User-Agent': UA } });
  if (!r.ok) die(`${r.status} ${r.statusText}: ${url}`);
  const buf = Buffer.from(await r.arrayBuffer());
  if (md5 && crypto.createHash('md5').update(buf).digest('hex') !== md5) die(`checksum mismatch: ${url}`);
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  fs.writeFileSync(`${dest}.part`, buf);
  fs.renameSync(`${dest}.part`, dest);
  return buf.length;
};

const ledger = () => (fs.existsSync(LEDGER) ? JSON.parse(fs.readFileSync(LEDGER, 'utf8')) : { assets: {} });
const saveLedger = (l) => {
  fs.mkdirSync(path.dirname(LEDGER), { recursive: true });
  fs.writeFileSync(LEDGER, JSON.stringify(l, null, 2) + '\n');
};

// ------------------------------------------------------------------ Poly Haven
/** The files to fetch for one asset at one resolution: [{ rel, url, size, md5 }]. */
const phFiles = (type, files, res) => {
  if (type === 0) {
    const f = files.hdri?.[res]?.hdr;
    if (!f) die(`no ${res} .hdr (have: ${Object.keys(files.hdri ?? {}).join(', ')})`);
    const out = [{ rel: path.basename(new URL(f.url).pathname), ...f }];
    const tm = files.tonemapped; // full-resolution LDR jpg (~20 MB): only with --preview
    if (tm?.url && WANT_PREVIEW) out.push({ rel: 'preview.jpg', ...tm });
    return out;
  }
  const g = files.gltf?.[res]?.gltf;
  if (!g) die(`no ${res} glTF (have: ${Object.keys(files.gltf ?? {}).join(', ')})`);
  return [
    { rel: path.basename(new URL(g.url).pathname), url: g.url, size: g.size, md5: g.md5 },
    ...Object.entries(g.include ?? {}).map(([p, f]) => ({ rel: p, ...f })),
  ];
};

const search = async () => {
  const limit = Number(opt('limit', 12));
  const [kind, ...words] = args.slice(1);
  if (!(kind in TYPES)) die('usage: npm run asset -- search <hdri|texture|model> <words...>');
  const all = await getJson(`${PH}/assets?type=${kind}s`);
  const q = words.map((w) => w.toLowerCase());
  const hits = Object.entries(all)
    .map(([slug, a]) => {
      const hay = [slug, a.name, ...(a.tags ?? []), ...(a.categories ?? []), a.category ?? '', ...Object.values(a.attributes ?? {})].join(' ').toLowerCase();
      const score = q.length ? q.reduce((s, w) => s + (hay.includes(w) ? 1 : 0), 0) : 1;
      return { slug, a, score };
    })
    .filter((h) => h.score > 0)
    .sort((x, y) => y.score - x.score || (y.a.download_count ?? 0) - (x.a.download_count ?? 0))
    .slice(0, limit);
  if (!hits.length) return console.log('no matches');
  for (const { slug, a } of hits) console.log(`${slug.padEnd(34)} ${a.name}  ·  ${(a.tags ?? []).slice(0, 6).join(', ')}`);
  console.log(`\npreview: https://polyhaven.com/a/<slug>   get: npm run asset -- get <slug> --res 2k`);
};

const get = async () => {
  const slug = args[1];
  if (!slug) die('usage: npm run asset -- get <slug> [--res 1k|2k|4k] [--yes]');
  const res = opt('res', '2k');
  const yes = flag('yes');
  const [info, files] = await Promise.all([getJson(`${PH}/info/${slug}`), getJson(`${PH}/files/${slug}`)]);
  const list = phFiles(info.type, files, res);
  const total = list.reduce((s, f) => s + f.size, 0);
  const dir = path.join(LIB, 'polyhaven', slug, res);
  console.log(`${info.name} (${TYPE_NAME[info.type]}, ${res}): ${list.length} file(s), ${mb(total)} -> ${rel(dir)}`);
  if (!yes) return console.log('add --yes to download');
  for (const f of list) {
    const dest = path.join(dir, f.rel);
    if (fs.existsSync(dest) && fs.statSync(dest).size === f.size) continue;
    await download(f.url, dest, f.md5);
    process.stdout.write('.');
  }
  console.log(' done');
  const l = ledger();
  const prev = l.assets[slug] ?? {};
  l.assets[slug] = {
    ...prev,
    source: 'Poly Haven', licence: 'CC0', type: TYPE_NAME[info.type], name: info.name,
    authors: Object.keys(info.authors ?? {}), url: `https://polyhaven.com/a/${slug}`,
    res: [...new Set([...(prev.res ?? []), res])],
    main: list[0].rel, used: prev.used ?? [],
  };
  saveLedger(l);
};

const use = () => {
  const [, slug, id] = args;
  if (!slug || !id) die('usage: npm run asset -- use <slug> <videoId> [--res 2k]');
  const res = opt('res', '2k');
  const src = path.join(LIB, 'polyhaven', slug, res);
  if (!fs.existsSync(src)) die(`${rel(src)} missing: run npm run asset -- get ${slug} --res ${res} --yes`);
  const dest = path.join(ROOT, 'public/3d', id, slug);
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  fs.cpSync(src, dest, { recursive: true });
  const l = ledger();
  const a = l.assets[slug];
  if (a && !a.used.includes(id)) a.used.push(id);
  saveLedger(l);
  console.log(`-> ${rel(dest)}\n   staticFile('3d/${id}/${slug}/${a?.main ?? '<file>'}')   (CC0, ${a?.authors?.join(', ') ?? 'Poly Haven'})`);
};

// ------------------------------------------------------------------ Wikimedia Commons
const COMMONS = 'https://commons.wikimedia.org/w/api.php';
const strip = (s = '') => s.replace(/<[^>]+>/g, '').replace(/\s+/g, ' ').trim();
/** CC0, public domain or CC BY (any version); never ShareAlike, NonCommercial or NoDerivs. */
const licenceOk = (short = '') => {
  const s = short.toLowerCase().trim();
  if (/\b(sa|nc|nd)\b|gfdl|\bfal\b/.test(s)) return false;
  return /^(cc0|public domain|pd\b|pd-|cc[ -]by([ -]\d|$))/.test(s);
};
const commonsInfo = async (params) => {
  const u = new URL(COMMONS);
  for (const [k, v] of Object.entries({ action: 'query', format: 'json', prop: 'imageinfo', iiprop: 'url|size|extmetadata|mime', ...params })) u.searchParams.set(k, v);
  const d = await getJson(u.toString());
  return Object.values(d.query?.pages ?? {}).map((p) => ({ title: p.title, ii: p.imageinfo?.[0] })).filter((p) => p.ii);
};
const meta = (ii) => {
  const m = ii.extmetadata ?? {};
  return { licence: strip(m.LicenseShortName?.value), artist: strip(m.Artist?.value) || 'unknown', licenceUrl: m.LicenseUrl?.value ?? '' };
};

const photo = async () => {
  const limit = Number(opt('limit', 10));
  const words = args.slice(1).join(' ');
  if (!words) die('usage: npm run asset -- photo <words...> [--limit 10]');
  const pages = await commonsInfo({ generator: 'search', gsrsearch: `${words} filetype:bitmap`, gsrnamespace: '6', gsrlimit: '40' });
  const ok = pages.filter((p) => /image\/(jpeg|png|webp)/.test(p.ii.mime) && licenceOk(meta(p.ii).licence)).slice(0, limit);
  if (!ok.length) return console.log('no CC0 / PD / CC BY matches');
  for (const p of ok) {
    const m = meta(p.ii);
    console.log(`${p.title}\n   ${p.ii.width}×${p.ii.height} · ${m.licence} · ${m.artist.slice(0, 60)} · ${p.ii.descriptionurl}`);
  }
  console.log(`\nget: npm run asset -- photo-get "File:…" <videoId>`);
};

const photoGet = async () => {
  const [, title, id] = args;
  if (!title?.startsWith('File:') || !id) die('usage: npm run asset -- photo-get "File:Name.jpg" <videoId> [--width 2160]');
  const width = opt('width', '2160');
  const [p] = await commonsInfo({ titles: title, iiurlwidth: width });
  if (!p) die(`not found: ${title}`);
  const m = meta(p.ii);
  if (!licenceOk(m.licence)) die(`licence "${m.licence}" is not CC0 / PD / CC BY: not downloading`);
  const url = p.ii.width > Number(width) ? p.ii.thumburl : p.ii.url;
  const name = title.slice(5).replace(/[^\w.-]+/g, '_').toLowerCase();
  const dest = path.join(ROOT, 'public/img', id, name);
  const size = await download(url, dest);
  const l = ledger();
  l.assets[`commons:${title}`] = { source: 'Wikimedia Commons', licence: m.licence, licenceUrl: m.licenceUrl, authors: [m.artist], url: p.ii.descriptionurl, file: rel(dest), used: [id] };
  saveLedger(l);
  const credit = /cc0|public|pd/i.test(m.licence) ? '(no credit required)' : `credit: "${title.slice(5)}" by ${m.artist}, ${m.licence} (${p.ii.descriptionurl})`;
  console.log(`-> ${rel(dest)} (${mb(size)})  staticFile('img/${id}/${name}')\n   ${credit}`);
};

const credits = () => {
  const id = args[1];
  const l = ledger();
  const rows = Object.entries(l.assets).filter(([, a]) => !id || a.used?.includes(id));
  if (!rows.length) return console.log(id ? `nothing recorded for ${id}` : 'ledger is empty');
  for (const [k, a] of rows) console.log(`${a.licence.padEnd(12)} ${a.name ?? k}  ·  ${a.authors?.join(', ')}  ·  ${a.url}${a.used?.length ? `  ·  used: ${a.used.join(', ')}` : ''}`);
};

const cmds = { search, get, use, photo, 'photo-get': photoGet, credits };
const cmd = cmds[args[0]];
if (!cmd) die('usage: npm run asset -- <search|get|use|photo|photo-get|credits> …  (see scripts/asset.mjs)');
await cmd();
