---
name: procedural-cpp
description: Procedural 3D generation + programmatic rendering in C++ without Blender — a city, buildings, roads, trees or objects generated in code (from rules, noise or a JSON scene such as src/videos/<id>/data/scene.json) and drawn realtime (game) or path-traced to photo-real stills. Use it when the user asks for a C++ / non-Blender pipeline, a playable game from a generated or rebuilt city, a realtime engine, "procedural generation", shape grammars, Godot/Filament/Mitsuba, or wants to know which open-source library to use. Gives the researched stack (licences checked), the architecture, machine limits and the plan-first steps.
---

# Procedural 3D in C++: generate in code, render in code

We already have a working offline engine: `engine/` (CUDA path tracer, scenes in C++). Use the `neon-engine` skill for it;
this skill is for choosing libraries and for the realtime / game route.

Researched 2026-12-12 (GitHub READMEs + API; summary in `docs/procedural-cpp.md` of the cuekitvoltz repo). Nothing ready-made does "procedural
city + realistic realtime render" in one package: the **generator is our own code**, built on small permissive
libraries, and it feeds either a realtime engine (game) or a path tracer (stills). Big new builds: write the plan first
and wait for the user's review.

## Machine (reference setup)
Developed on GCC 15/16, CMake 4, Ninja, CUDA 13, an RTX 2050 (**4 GB VRAM**) and ~8 GB RAM. Check what the user has
(`nvcc --version`, `nvidia-smi`, `free -m`). Run builds and heavy renders in a capped unit (`scripts/capped.sh`).
Prefer libraries that vendor their own window layer, or fetch them via CMake FetchContent.

## Stack (pick per goal)
| Goal | Use | Licence | Why |
|---|---|---|---|
| Playable game, fastest path | **Godot 4 + godot-cpp (GDExtension)** | MIT | Editor, physics, audio, UI; C++ generator fills `ArrayMesh` / `MultiMesh` (instancing for trees, lamps) |
| Most realistic realtime look, own engine | **Google Filament** | Apache-2.0 | PBR, IBL from HDRI (cmgen), cascaded/PCSS shadows, SSAO, SSR; Vulkan + GL; no GI |
| Photo-real stills from code | **Mitsuba 3** (CUDA/OptiX variant) | BSD-3 | Scene as a Python/C++ dict, `envmap` HDRI, principled BSDF; test memory on 4 GB first |
| Stills, alternative | pbrt-v4 `--gpu` (Apache-2.0, write `.pbrt` text) · LuxCore (Apache-2.0, pyluxcore) | | |
| Quick toy / learning | raylib (zlib) | | No shadows/IBL: not for the realistic look |
| Denoise any tracer | Open Image Denoise (Apache-2.0, CUDA on Turing+) | | |

Avoid for this goal: The Forge (Linux not a target), bgfx / Magnum / sokol (no lighting, you write the renderer),
O3DE (too heavy for an 8 GB laptop), OptiX SDK raw (licence + you write everything), CGAL / shapeml (GPL/LGPL copyleft).

## Generator building blocks (permissive)
- Triangulation: **mapbox/earcut.hpp** (ISC, header-only). Polygon offset / inset: **Clipper2** (BSL-1.0; upstream archived, still fine).
- Roofs: **StraightSkeleton** (akashskypatel, BSD-3; verify the repo before use).
- Noise: **FastNoiseLite** (MIT, single header). LOD / simplification: **meshoptimizer** (MIT).
- Trees: space colonisation per **dsforza96/tree-gen** (MIT) as the reference; write our own (proctree's licence is unclear: do not copy it).
- Facades: our own split grammar (floor → bay → window with depth, sill, lintel, mullions, cornice). DonBeleren/split-grammar-2d (MIT) is a reference; edifice is **noncommercial**: read only, never copy.
- Whole-city base: LiteCityForge (MIT, C++17, OBJ export) only as a reference for road graph → lots → buildings.
Licences of code: MIT / BSD / zlib / ISC / Apache-2.0 / BSL only; anything GPL, noncommercial or unlicensed = read, don't copy.
Record every library + licence in the project's NOTES.md.

## Architecture
```
data (a scene.json from an open-data importer, or a road-graph generator for an invented city)
  → generator (C++ library: footprints → split-grammar facades, roads/kerbs/markings, trees, furniture; seeds for variants)
  → mesh buffers + material ids + instance lists (+ LODs via meshoptimizer, collision boxes)
  → backend: Godot (game) | Filament (own realtime app) | Mitsuba (stills)
```
Keep the generator engine-agnostic (plain structs: vertices, indices, material id, transforms) so one generator serves
all three backends. Materials: CC0 textures (ambientCG, Poly Haven) as in the Blender pipeline; bake procedural
grime/window variation into textures or write them as engine shaders.

## Rules carried over
- Real places rebuilt from Street View footage are **internal only**: a public game must use an invented city or open data only.
- No recreated brand logos. No vehicles/people in real-place rebuilds unless the user asks (a game may need them: ask).
- Show progress with a small screenshot; answer with % done + time left when asked.

## Steps for a first prototype (after the user approves the plan)
1. CMake project `game/` (or Godot project + `godot-cpp` extension) with FetchContent for earcut, Clipper2, FastNoiseLite, meshoptimizer.
2. Port the building generator: footprint + height (+ CityGML parts) → walls with recessed windows (split grammar), roof.
3. Roads/sidewalks/markings from `scene.json`; trees + lamps as instances.
4. HDRI sky + sun + shadows + SSAO; first-person walk with collision.
5. Profile at 1080p: target 60 FPS on the RTX 2050; add LODs before adding detail.
