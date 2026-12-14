# Procedural 3D in C++: research (2026-12-12)

Three web/GitHub research passes (READMEs + GitHub API; nothing installed). Skill: `.claude/skills/procedural-cpp/SKILL.md`.
Unverified items are marked; check them before committing to a library.

## Realtime engines
| Engine | Licence | Activity | Linux APIs | Lighting features (per README) | Verdict |
|---|---|---|---|---|---|
| Filament | Apache-2.0 | v1.81.2, 2026-12 | GL 4.1+, Vulkan, WebGPU | PBR, IBL, cascaded/PCSS/EVSM shadows, SSAO, SSR; no GI | Most realistic own-engine option |
| Godot 4 + godot-cpp | MIT | 4.8, 2026-12 | Linux (Vulkan per docs, unverified here) | Full engine | Best path to a game |
| Diligent Engine | Apache-2.0 | v2.5.6, 2024-09 | GL 4.1, Vulkan | PBR+IBL, shadows, SSAO, instancing tutorial | Second realistic option |
| OGRE-Next | MIT | v3.0.0, 2024-10 | GL 3.3+, Vulkan | PBS/HDR, VCT GI | Possible, older |
| Wicked Engine | MIT | active 2026-12 | Vulkan default | not captured | Check docs |
| raylib | zlib | 6.2, 2026-10 | GL 3.3 | no IBL/shadows listed | Prototype only |
| bgfx, Magnum, sokol | BSD-2 / MIT / zlib | active | | none (abstraction layers) | Write your own renderer |
| The Forge, O3DE, VSG | Apache / Apache / MIT | | | | Not for this laptop/goal |

## Path tracers (stills from code)
| Renderer | Licence | GPU on Linux/NVIDIA | Scene from code | Verdict |
|---|---|---|---|---|
| Mitsuba 3 | BSD-3 | CUDA/OptiX (driver 535+) | Python `load_dict`, C++ core | Best fit for programmatic stills |
| pbrt-v4 | Apache-2.0 | `--gpu` CUDA/OptiX (GPU path limited) | `.pbrt` text only | Alternative |
| LuxCore | Apache-2.0 | CUDA/OptiX/OpenCL (backends unconfirmed) | C++ + pyluxcore | Alternative |
| Cycles standalone | Apache-2.0 | CUDA/OptiX | XML, no documented API | Use Blender instead |
| appleseed | MIT | likely CPU | C++ + Python | Slow for a city |
| Embree / OIDN | Apache-2.0 | CPU / CUDA | components | OIDN as denoiser on top |
Memory for ~200 buildings + 1000+ tree instances on 4 GB VRAM: not documented anywhere, needs a test.

## Generator libraries
| Need | Pick | Licence | Notes |
|---|---|---|---|
| Triangulation | mapbox/earcut.hpp | ISC | header-only, active |
| Polygon offset/clip | AngusJohnson/Clipper2 | BSL-1.0 | archived upstream (read-only), stable |
| Roofs (straight skeleton) | akashskypatel/StraightSkeleton | BSD-3 | small repo, header-only per DeepWiki (verify); CGAL is GPL/LGPL |
| Noise | Auburn/FastNoiseLite | MIT | single header |
| LOD / simplify | zeux/meshoptimizer | MIT | active |
| Trees | dsforza96/tree-gen (space colonisation) | MIT | reference; proctree licence unclear |
| Facade grammar | DonBeleren/split-grammar-2d | MIT | reference; edifice = PolyForm Noncommercial; shapeml = GPL-3 |
| Whole city | MMulevicius/LiteCityForge | MIT | C++17/OpenGL, roads → lots → buildings, OBJ export; tiny project |
| WFC | daniel-meilak/Wavefunction-Collapse | MIT | raylib, tile grids |
No maintained permissive C++ port of Parish & Müller (2001) was found: the city/facade generator is our own code.
