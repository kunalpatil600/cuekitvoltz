# The four tools: which one for what

cuekitvoltz started as a Remotion kit. The repo now also carries the 3D side of the same studio, so a film can go
from a prop written in code to a path-traced shot to the final edit, all driven by Claude Code.

| Tool | Use it for | Where | Claude Code skill |
|---|---|---|---|
| **Remotion** + the kit | every final video: text, UI, motion graphics, voice, music, the edit of all footage | `src/`, `examples/` | `motion-director`, `voice-director`, `video-qa`, `cuekitvoltz-setup` |
| **Blender** (Cycles / EEVEE) | photo-real hero shots: products, models, HDRI light; real streets matched to footage | `blender/` | `blender-shot`, `city-rebuild` |
| **neon** (C++/CUDA path tracer) | prompt → cinematic still or shot, procedural cities, neon/night scenes; ~130 MB RAM | `engine/` | `neon-engine`, `procedural-cpp` |
| **Sculta** (external Rust CLI) | hard-surface props as code → `.glb` for the other three; not organic shapes | `assets/props/` | `sculta` |

Flow: Sculta props → neon or Blender renders stills/clips → Remotion cuts the film with voice, music and text → QA
(`video-qa`, `scripts/film-gate.mjs`, `scripts/pacing.mjs`, `scripts/clip-qa.mjs`).

## Install per tool

| Tool | Needs | Check |
|---|---|---|
| Remotion kit | Node ≥ 20.11, `npm install` | `npm run check` |
| Voice director | Python 3.11, `npx cuekitvoltz download voice` | `npx cuekitvoltz doctor` |
| Blender | Blender 4.5 LTS (`$BLENDER` or `~/opt/blender/blender`), NVIDIA GPU recommended | `npm run blender -- <spec> --preview` |
| neon | Linux, NVIDIA RTX GPU, CUDA 12/13, CMake ≥ 3.24, Ninja, ffmpeg, OptiX 9.1 headers (see `engine/README.md`) | `engine/run.sh night_alley renders/neon/t --frames 0 --preview --png` |
| Sculta | the release binary, checksum-verified (steps in `skills/sculta/SKILL.md`) | `sculta spec` |
| Assets | none (Poly Haven / ambientCG need no login); Sketchfab downloads need your own login + `puppeteer-core` | `npm run asset -- search hdri studio` |

## Running heavy jobs on a small machine

Renders, TTS and Blender can use 2–4 GB of RAM. On Linux run them in a capped systemd unit so an out-of-memory kill
takes only the job, never your editor:

```bash
scripts/capped.sh <name> [--mem 2900M] [--wait] -- <command ...>   # log in renders/_logs/<unit>.log
bash scripts/session-status.sh                                     # power, free RAM, GPU, running cue-* jobs
```
`npm run blender` and `engine/run.sh` cap themselves. On a laptop, do previews on battery and finals on mains power.

## Licences, in one place
- Our code (kit, engine, Blender scripts, skills): MIT.
- Sculta is **GPL-3.0** and stays a separate program: never copy its source into this repo. Models you write with it
  are yours.
- OptiX headers: NVIDIA SDK licence, cloned by you into `engine/third_party/` (git-ignored), never committed.
- Downloaded assets: CC0 / public domain / CC BY only, recorded in `assets/credits.json`; no CC BY-SA, NC (except
  private tests), stock or unclear licences. Credit CC BY wherever the render is shown.
- No recreated logos, brands or real products; no copies of game/film key art.
