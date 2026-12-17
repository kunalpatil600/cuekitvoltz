---
name: sculta
description: Build hard-surface 3D props in code with Sculta (a small pure-Rust CLI modeller, CSG + bevel + shell + subsurf, exports .glb) and use them in the neon C++ engine, Blender shots or Remotion Model3D. Use it when a scene needs a custom object that is not organic (street lamp, AC unit, vending machine, kiosk, railing, pipes, shutter, sign frame, bench, crate, gadget, enclosure, drone part, product mock-up), when props look like plain boxes, when a Sketchfab model has a licence or logo problem, or when the user mentions Sculta. Not for faces, people, trees, cloth or realistic car bodies.
---

# Sculta: props as code -> .glb -> neon / Blender / Remotion

Sculta (github.com/wrong-nebula/sculta, v0.4.7, **GPL-3.0**) turns a short script (`Sculta-Pipe`) into a watertight
mesh in milliseconds with ~14 MB RAM and no GPU. We use it as a **separate program** that makes `.glb` files. Rendering
stays in our tools: its PNG renderer is a grey preview only.

**Status (2026-12-14): tested end to end on an Apple Silicon Mac** (v0.4.7, checksum OK, a lamp prop -> .glb ->
Blender render). Not yet tried inside a neon scene: run "First use" step 3 the first time.

## Which tool makes what

| Need | Tool |
|---|---|
| Hard-surface prop (lamp post, AC unit, vending machine, pipes, railing, kiosk, enclosure, gadget) | **Sculta** -> .glb |
| Whole procedural city / street / lighting / final image in C++ | neon engine (`neon-engine` skill, `engine/`) |
| Real place, HDRI hero shot, organic models, rigging, animation | Blender (`blender-shot`, `city-rebuild`) |
| Text, UI, motion graphics, the final video | Remotion |
| Faces, people, trees, cloth, realistic car body | not Sculta: procedural tree in neon, or a CC0/CC-BY model via `npm run web-asset` |

## Install (once)

Do not pipe the project's `curl ... | sh` installer into a shell. Download the release yourself and check the hash:

```bash
d=$(mktemp -d -p "$HOME/Downloads" sculta.XXXX) && cd "$d"
gh release download v0.4.7 -R wrong-nebula/sculta -p 'sculta-linux-x86_64-musl.*'
sha256sum -c sculta-linux-x86_64-musl.sha256        # must print OK
mkdir -p ~/opt/sculta && tar -xzf sculta-linux-x86_64-musl.tar.gz -C ~/opt/sculta
ln -sf ~/opt/sculta/sculta ~/.local/bin/sculta       # check the archive layout first; the binary may sit in a subfolder
sculta spec | head                                   # ~485-token language reference
```
For a newer version, change the tag and re-read the changelog.

## Files and commands

- Source: `assets/props/<name>.sculta` (one prop per file; parameters at the top).
- Output: `engine/assets/props/<name>.glb` for neon, `public/3d/<id>/<name>.glb` for Remotion, any path for Blender.
- Preview: `renders/_props/<name>.png`.

```bash
sculta eval --strict --critique --scene \
  --out engine/assets/props/<name>.glb --render renders/_props/<name>.png assets/props/<name>.sculta
sculta lint --json assets/props/<name>.sculta       # geometry lint + contact graph (parts touching / intersecting)
sculta spec --topic deform|curves|uv|remesh|scene   # extra operators
```
- **Always pass `--scene`.** Without it only the last-changed part is exported.
- `--strict` (the default) rolls back a non-watertight or approximate boolean and exits with code 3, writing nothing. Fix
  the script; do not switch to `--no-strict` to get a file out.

## Language in one screen (full: `sculta spec`)

```sculta
h = 3.2                                    # scalars, metres, Z-up
def bolt(x) = cyl(0.02, 0.05, at=(x, 0, 0.02))
pole = cyl(0.06, h, segs=24, z0=0) | mat("pole_paint", color=(0.12,0.13,0.15), metallic=0.6, roughness=0.45)
arm  = tube([(0,0,h-0.1), (0.4,0,h+0.05), (0.9,0,h)], r=0.035) | mat("pole_paint", color=(0.12,0.13,0.15), metallic=0.6, roughness=0.45)
head = box(0.5, 0.18, 0.08, at=(0.95,0,h-0.02)) | bevel(vertical, 0.03, segs=2) | mat("lamp_body", color=(0.2,0.2,0.22), roughness=0.4)
lens = box(0.44, 0.14, 0.01, at=(0.95,0,h-0.065)) | mat("lamp_lens", color=(1,0.85,0.6), emissive=(1,0.8,0.55), emissive_strength=8)
_tmp = box(1,1,1)                          # _name = local helper, never exported
```
- Primitives: `box cyl cone sphere icosphere torus pipe gear extrude2d revolve loft thread arc_tube tube sheet text3d load(".glb|.obj|.stl")`.
- Ops: `add cut intersect` (`at=[...]` = batched, up to 512), `bevel(vertical|horizontal|top_rim|bottom_rim|outer_rim|sharp|all, w, segs)`,
  `shell(t, open_top=)`, `subsurf(levels, crease=true)`, `extrude/inset(top|bottom|front|back|left|right|sides|all, d)`,
  `mirror`, `array(n, step=)`, `radial(n, r=)`, `move rot scale`, `on(base)` (Z only), `align`, `decimate(0.5)`, `unwrap()`.
- Lists act as unions: `[box(0.1,0.1,1, at=(i*0.3,0,0)) for i in range(8)]`. `rand(i, seed)` gives a repeatable scatter.

## Gotchas (from the Sculta docs)
- Cutters must be taller/longer than what they cut (no coplanar faces). Joined solids overlap by ~0.02, never just touch.
- `bevel` before `shell`. Batch many holes into one `cut(..., at=[...])`.
- One material name = one look. For several colours use distinct names (`"tile_" + i`). Colours are sRGB 0..1.
- `on(base)` sets only Z; move X/Y yourself. Primitives are centred unless `at=` / `z0=`.
- Limits: 512 items per `range()`, 512 placements per `at=`, 200k faces per import.

## Into the neon engine
- `.glb` export is Y-up, metres: the same as the Sketchfab models we already load with `gltf::load` (`engine/src/gltf.h`).
- The loader reads positions, normals, indices, node hierarchy and material **factors** (base colour, metallic,
  roughness, emissive x `emissive_strength`, clearcoat). It does **not** read textures, alpha or transmission.
  So name materials clearly (`"glass"`, `"chrome"`, `"lamp_lens"`) and map the names to engine materials in C++, as
  `load_car_glb` in `engine/src/car_glb.h` does; give those engine materials ambientCG textures (`pbr(load_acg(...))`)
  if needed. Glass: map the name to the engine's thin-glass material.
- Each named part becomes its own glTF node/group, so lamp heads, screens or fans can be placed or animated separately.
- Lots of copies (AC units on every facade): load the mesh once and `S.place` instances.

## Into Blender and Remotion
- Blender shot spec: `"objects": [{ "gltf": "engine/assets/props/<name>.glb", "fit": ..., "anchor": "bottom" }]`
  (see the top of `blender/render.py`). Sculta can also write `.blend`, but that needs Blender on PATH; the .glb is enough.
- Remotion: copy to `public/3d/<id>/` and use the kit's `<Model3D>` (three.js, Y-up).

## Rules
- **Licence boundary.** Run the binary as a separate tool. Never copy Sculta source code into `engine/`, `src/kit` or
  any of our code: that would put our code under GPL-3.0. Models we write with it are ours.
- Original designs only: no real brand shapes, logos or trademarked product designs (e.g. no iPhone, no real car model).
  `text3d` text: invented names only.
- The project is new (created Dec 2026) and its speed and pass-rate numbers are self-reported. Trust what you measure.

## First use (then update this file)
1. Install as above; record version, binary size and `sculta spec` output length.
2. Build one prop (street lamp above), export `--scene`, look at the preview PNG.
3. Load it in a neon scene, render `--preview` and a 1:1 crop. Check scale (1 unit = 1 m), up axis, normals (smooth vs
   faceted), emissive strength.
4. Note the RAM and time, plus anything that broke, under a "Lessons" heading here.
