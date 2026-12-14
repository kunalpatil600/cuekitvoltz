# engine/ = neon (C++/CUDA path tracer)

Load the `neon-engine` skill before changing a scene or the renderer; `README.md` here is the file map.
- Run through `engine/run.sh <scene> <out> ...` (builds, runs capped, converts). `--preview` while iterating; finals only
  when a laptop is on mains power (`/sys/class/power_supply/BAT*/status` = Charging/Full).
- New props: the `sculta` skill (`assets/props/<name>.sculta` -> `engine/assets/props/<name>.glb`), loaded with
  `gltf::load`; map material names to engine materials like `src/car_glb.h`.
- Third-party code here must be MIT/BSD/Apache/zlib/ISC, or NVIDIA SDK headers kept out of git. No GPL code (Sculta
  is a separate program, never copied in). Models and textures: CC0 / CC BY only, credited in README.md.
- Original scenes only: a reference image sets the mood, never the content (no game/film key art, logos, real brands).
