# Blender shots

Photo-real shots (path-traced light, real glass and metal, contact shadows) rendered in Blender, then used in Remotion
as footage. Text, captions and UI stay in Remotion. Claude Code skills: `blender-shot`, `city-rebuild`.

- Blender **4.5 LTS**: `$BLENDER`, else `~/opt/blender/blender` (portable build from blender.org; check the sha256),
  else `/Applications/Blender.app` on macOS.
- Cycles uses OptiX (RTX) or CUDA and the OptiX denoiser; EEVEE is the fast option for long films.

## Use

```bash
npm run blender -- shots/<name>.json --preview      # 3 stills, half size -> renders/_blender/<name>/preview/
npm run blender -- shots/<name>.json --frames 0,45  # chosen frames at full quality
npm run blender -- shots/<name>.json --draft        # whole shot fast (50 %, few samples) -> renders/_draft/<name>.mp4
npm run blender -- shots/<name>.json                # full shot -> the spec's "out" (e.g. public/video/<id>/<name>.mp4)
```

`scripts/blender.mjs` runs Blender in a capped systemd unit (2.9 GB) on Linux, so an OOM only kills that unit. Full
renders are resumable. In the video: `<OffthreadVideo src={staticFile('video/<id>/<name>.mp4')} />` (a `.webm` out =
VP9 with alpha: `<OffthreadVideo transparent>`).

## Shot spec

Documented at the top of `blender/render.py`. Positions, targets and rotations use three.js axes (y up, z toward the
viewer), so a shot can be planned like a kit `<Scene3D>` one. Keyframes are `[frame, { position, target, fov |
rotation, scale }, ease]`; each segment eases with its end key's curve (`inOut`, `linear`, `in`, `out`). Every frame is
baked as a linear key, so motion blur sees the eased values.

- **Light:** a Poly Haven HDRI (`npm run asset -- search hdri <words>`, `npm run asset -- get <slug> --res 2k --yes`;
  the spec reads it from `assets/library/`), plus optional area/sun/spot lights.
- **Background:** `"hdri"`, `"transparent"`, or a hex colour (rendered transparent and composited after the AgX view
  transform, so it comes out exactly that sRGB colour).
- **Floor:** `{ "catcher": true }` is an invisible shadow catcher.
- **Objects:** `{ "gltf": "<path>.glb|.gltf", "fit": 0.7, "anchor": "bottom" }` or `{ "script": "blender/props/<x>.py", "args": {...} }`.
- **Output:** H.264 CRF 14, CFR, no B-frames, GOP 15 (OffthreadVideo-friendly).

## Timing (RTX 2050 laptop, 4 GB VRAM)
- Cycles preview still (540×960, 24 spp): ~2 s. Full 1080×1920 at 96 spp: first frame ~19 s (scene load + BVH).
- EEVEE (`"engine": "eevee"`): ~1 s/frame at 1080×1920 vs ~9 s in Cycles.
- Keep scenes small for 4 GB of VRAM; 1k–2k textures are fine.

## Gotchas
- **Power.** A laptop on battery (or on a weak charger) power-caps the GPU (~5–10x slower). During full renders
  `npm run blender` pauses after ~30 s of battery drain; re-running resumes. `--force` disables the watchdog.
- **Hybrid graphics.** `scripts/blender.mjs` forces the NVIDIA GPU (PRIME offload env); without it EEVEE may run on
  the integrated GPU at minutes per frame.
- `render.py` culls objects/lights the camera never sees (`"cull": false` to disable).
- EEVEE: `eevee: { raytracing: false, shadowRays: 1, volTile: 8 }` (thin light beams need `volTile: 2`). Emissive meshes
  don't light the scene: add real lights. `world.light` keeps the sky out of interiors.
- Cycles speed-ups: `lightTree: false`, `fastGI: 1`, `bounces: [3, 1, 1]`, 8–16 spp.
- Never alpha-cut leaf cards in EEVEE (230 s/frame vs 1.5 s with opaque leaf clusters).
- Check every model for brand marks (Poly Haven `Camera_01` is a Leica; a Sketchfab "Smartphone" was an iPhone).
- A wide object in a 9:16 frame needs more camera distance: the horizontal field is 0.56× the vertical one.

## Clip QA (every shot, before it goes into a film)

Every full or draft render runs `scripts/clip-qa.mjs` and writes `<clip>.qa.json` + `<clip>.qa.jpg` (previous |
flagged | next, problem boxed).

| Flag | Meaning | Usual fix |
|---|---|---|
| `pop` | something exists for a single frame | culling margin, a stray keyframe, a light toggling |
| `flicker` | 3+ pops in the same spot | z-fighting (offset a surface ~1 mm) or a strobing propeller |
| `jump` | a sudden change mid-shot | object culled/unculled, a key step, an exposure jump |
| `blank` | the frame is empty | delete it from `renders/_blender/<name>/frames` and re-run (resumes) |
| `magenta` | the frame shows pink | a texture is missing |
| `frozen` | the frame repeats | a dropped or duplicated frame |
| `exposure`, `fireflies`, `hold` | warn only | |

## Models and materials from the web
- `npm run web-asset -- search sketchfab <words>`: CC0 and CC BY only (`--private` adds NC/ND for never-published
  tests). Every search writes a thumbnail sheet: look at it for logos before `get`. Downloads need the user's own
  Sketchfab login (`npm run web-asset -- login sketchfab` opens a real browser window; requires `puppeteer-core` and
  Chrome/Chromium).
- `npm run web-asset -- get ambientcg <id>`: CC0 PBR materials, no login.
- Everything lands in `assets/library/` and is recorded in `assets/credits.json` (both git-ignored here; credit
  CC BY assets wherever the render is shown).
