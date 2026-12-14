---
name: neon-engine
description: Use the project's own C++/CUDA path-tracing engine (engine/, "neon") to turn a prompt or a reference mood into a rendered still or shot without Blender — write a scene file in C++ (procedural city, roads, signs, lights, rain/fog, a .glb model), render on the RTX 2050, debug and tune it. Use it when the user asks for a scene "in C++", "our engine", a cinematic still/shot from a text prompt, a neon/cyberpunk/night city, or to improve quality/speed/noise of a neon render. For library research and the realtime/game route see the procedural-cpp skill.
---

# neon engine: prompt -> C++ scene -> GPU path tracer -> still / shot

Code: `engine/` (README = file map + commands). Each `engine/scenes/<name>.cpp` becomes `engine/build/neon-<name>`.
Run: `engine/run.sh <scene> <out> [--frames a:b] [--spp N] [--preview] [--png] [--mp4]` (builds, runs capped, converts).
Measured on an RTX 2050 laptop, 8 GB RAM (cyber_car, ~250k tris): ~134 MB RAM, ~210 MB VRAM; 1920x816 at 64 spp ~18 s, 128 spp ~40 s;
`--preview` (half size, 16 spp) 1–4 s. **On battery the GPU drops to ~210 MHz (5x slower)**: check
`/sys/class/power_supply/BAT*/status`, do previews only until it reads Charging/Full.

## Writing a scene (see scenes/cyber_car.cpp)
- `build_scene(S, argc, argv)`: materials (`S.mat`), meshes (`S.mesh()`, Mesh: box/cylinder/lathe/loft/tri, uv in metres),
  instances (`S.place`). **Mesh 0 = the static world** (the light-sampling focus box `set.lightLo/Hi` applies to it).
- `animate_scene(S, t)`: instance motion (pos0 + vel*t, yaw, roll, wheel spin), spot lights (headlights attached to an
  instance via `inst`, lamps near the camera only), camera at shutter open/close (`cam0/cam1`), `set.time`.
- Patterns are evaluated in the shader (render.cu `shade`): PAT_WINDOWS (lit facades), PAT_WET_ROAD (puddles, rain
  ripples, lane paint), PAT_SIDEWALK, PAT_NEON_SIGN (abstract neon-tube glyphs: **no real script, brand or logo**),
  PAT_STRIPES, PAT_CARPAINT (flakes under the coat). Add a pattern there when a surface needs detail.
- Models: `gltf::load` (src/gltf.h) reads .glb geometry + material factors (no textures). Only CC0 / CC-BY models via
  `npm run web-asset`; look at the thumbnail sheet for brand marks; credit CC-BY in engine/README.md. Map the model's
  material names to engine materials; detect the front/back from the light materials (see `load_car_glb`).
- Custom hard-surface props (lamp posts, AC units, vending machines, pipes, railings, kiosks) instead of plain boxes:
  write them in Sculta (`sculta` skill) → `engine/assets/props/<name>.glb` → same `gltf::load` path. No licence or logo check needed.

## Debug loop
`--debug 1|2|3` (normals / albedo / depth at the first hit) first whenever a frame is black or wrong; `--fog 0` to
split fog from surface problems; `--no-denoise` to see raw noise. Always look at a 1:1 or zoomed crop before calling
quality done (the half-size preview hides aliasing).

## Lessons (bugs already hit)
- Black frame with fog: the a-trous denoiser divided by a zero weight where pixels had no surface normal (fog/glass) -> NaN. Guarded now.
- GPU buffers sized at `renderer_create` must hold the per-frame maximum (spot lights: 512).
- A rotation sign flipped a model (brake lights in front): print the orientation decision once.
- Paint looked pink/white: the flake normal was also used by the clear coat, turning the coat rough. Keep `cn` (coat normal) smooth.
- Signs looked like TV static ("pixels"): sub-pixel random dot grids alias. Use shapes larger than a few pixels (tubes, strokes) with soft edges.
- Chromatic aberration must sample bilinearly (integer shifts make stair-steps). Keep film grain ~1 %.
- Fog + strong neon lights the whole air: keep density ~0.003–0.005 and clamp fog NEE (fireflies).
- Thousands of emissive triangles: restrict light sampling to the shot's region (`lightLo/Hi`).

## Rules
Original designs only: no recreation of a game's / film's key art, characters, vehicles or logos (a reference image
sets the mood, not the content). Show a small preview while working; give % done + time left when asked.

## Realism kit (textures, text signs, trees)
- Real surfaces: `#include "texture.h"`, `Material m = pbr(load_acg(S, "PaintedPlaster017"), 3.f, tint)`; get more CC0
  sets with `npm run web-asset -- get ambientcg <id>`. Ground: set `m.wet = 1` for puddles after rain.
- Text on signs: add entries in `engine/tools/make_signs.py` (neon / board / vending), run it with `python3 -I` (needs Pillow + `engine/assets/fonts/NotoSansJP.ttf`, see engine/README.md),
  load with `load_tex(S, "engine/assets/signs/<name>.png", w, h)` as `tEmit` (neon) or `tAlb`+`tEmit` (backlit board),
  `tileU/tileV` = the quad size in metres so the image maps once. Invented names only; Japanese via Noto Sans JP (OFL).
- Orientation: tex v=0 is the image bottom, quad a->b = image left->right as seen by the camera, a->d = up.
- Trees: `night_alley.cpp` `tree()` (recursive bark-textured branches, triangle leaves at the tips; lean the trunk
  towards the street so the canopy reads in frame).
- Smooth finals: `engine/run.sh <scene> <out> --frames 0 --w 1920 --h 1080 --spp 160 --ss` (2x render, lanczos down; kills speckle + jaggies). Grain is 0.004, CA scales with width.
- Detail that sells it: recessed windows (lit back panel + curtain + thin glass + frame), shop interiors behind the
  front, shutters, AC units, downpipes, cables as catenaries, lanterns, puddle reflections. Check sign repeats.

## Speed: OptiX backend (default)
- The engine traces rays on the RT cores (OptiX) and denoises with the OptiX AI denoiser (temporal for sequences).
  Log line `OptiX on (RT cores)` confirms it; `NEON_NO_OPTIX=1` forces the old software path for comparisons.
- Video: `--spp 24` (AI denoiser cleans it), 4 bounces default. 720p night_alley ≈ 4 s/frame on the RTX 2050.
- Moving instances must have their velocity/spin set by the time `animate_scene(f0)` runs (main calls it before
  creating the renderer) so the motion-blur pipeline is enabled; else moving objects render frozen at mid-shutter.
- After editing device code (`device.cuh`, `path.cuh`, `optix_programs.cu`) the PTX rebuilds via CMake automatically.
