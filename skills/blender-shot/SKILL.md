---
name: blender-shot
description: Render a photo-real hero shot or clip in Blender Cycles (portable 4.5 LTS, RTX 2050, OptiX) from a JSON shot spec and use it as footage in Remotion. Use it when a video needs a real-looking product, object, drone, vehicle or room (HDRI light, glass, metal, contact shadows), a 3D model from Poly Haven / Sketchfab / Sculta rendered realistically, a camera move around an object, or when the user says "Blender". For a real street or city that must match footage use the city-rebuild skill; for C++ prompt-to-image scenes use neon-engine.
---

# Blender shot: JSON spec -> Cycles -> clip -> Remotion

Full reference: `docs/blender.md` (read it before the first shot of a session). Needs Blender 4.5 LTS
(`$BLENDER`, else `~/opt/blender/blender`). The spec format is documented at the
top of `blender/render.py`. Props built in code: `blender/props/*.py`.

## Steps
1. Plan the shot in words first (what is in frame, camera move, light, length) and show the user.
2. Assets, licence-filtered: HDRI `npm run asset -- search hdri <words>` / `get <slug> --res 2k --yes`; models
   `npm run web-asset -- search sketchfab <words>` (look at the thumbnail sheet for brand marks); custom hard-surface
   props from the `sculta` skill (.glb). Credits go in `assets/credits.json` + the video's NOTES.md.
3. Write `src/videos/<id>/shots/<name>.json` (three.js axes: y up, z toward the viewer).
4. `npm run blender -- <spec> --preview` (3 half-size stills) and look at them. Then `--frames 0,45` at full quality.
5. Full shot only when the battery reads Charging/Full: `npm run blender -- <spec>` -> `public/video/<id>/<name>.mp4`.
   It runs in a capped unit, resumes, and pauses itself on battery. Then `node scripts/clip-qa.mjs <clip>`.
6. In Remotion: `<OffthreadVideo src={staticFile('video/<id>/<name>.mp4')} />`; text and UI stay in Remotion.

## Rules
- Never run Blender outside the capped unit (`npm run blender` does it for you); one Blender at a time (8 GB RAM).
- EEVEE + culling is ~1 s/frame for drafts; Cycles + OptiX denoiser for finals (timings in docs/blender.md).
- No real logos or brand shapes on models; check every downloaded model.
