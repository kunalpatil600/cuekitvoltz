# cuekitvoltz

Studio-grade motion, 3D, voice and QA for Remotion videos, plus the 3D tools around it, driven by Claude Code.
Which tool does what, installs and licences: `docs/tools.md`. Module reference: `docs/README.md`.

| Folder | What | Skill / doc |
|---|---|---|
| `src/` | the kit (TypeScript, exported from `cuekitvoltz`) | `skills/motion-director`, `docs/` |
| `examples/` | showcases and lab boards (`npm run dev`) | `docs/examples.md` |
| `voice/` | the voice director (Python) | `skills/voice-director`, `voice/README.md` |
| `bin/` | the `cuekitvoltz` CLI (`init`, `doctor`, `stills`, `render`, `direct`, ...) | `skills/cuekitvoltz-setup` |
| `blender/` | Blender shot renderer + code-built props | `skills/blender-shot`, `skills/city-rebuild`, `docs/blender.md` |
| `engine/` | neon, a C++/CUDA path tracer | `skills/neon-engine`, `skills/procedural-cpp`, `engine/README.md` |
| `assets/props/` | Sculta prop scripts (`.sculta`) | `skills/sculta` |
| `agents/` | `researcher` (haiku, web facts + licences), `video-critic` (fresh-eyes review) | |
| `scripts/` | build, kit-check, QA (`film-gate`, `pacing`, `clip-qa`, `review-frames`), assets, `capped.sh` | |

## Rules
- The kit in `src/` stays self-contained and frame-pure (`npm run kit:check`); run `npm run check` before a PR.
- Every video component accepts `music?: boolean`.
- Voices: preset or synthetic only. Never clone a real person's voice.
- Assets: CC0 / public domain / CC BY only, credited; no CC BY-SA, stock or unclear licences. Check 3D models for
  brand marks. No recreated logos or real products; no copies of game/film key art; no country maps.
- Facts shown in a video need a source in the project's notes.
- Third-party code: MIT/BSD/Apache/zlib/ISC only. Sculta (GPL-3.0) runs as a separate program, never vendored.
  OptiX headers and downloaded assets never go into git.
- Heavy jobs (renders, TTS, Blender, neon) on Linux: `scripts/capped.sh` or the self-capping `npm run blender` /
  `engine/run.sh`. Previews on battery, finals on mains power.
- Big new features: write the plan first and wait for review.
