# blender/ = Cycles/EEVEE shot renderer + code-built props

- `render.py`: JSON shot spec -> clip (spec format at the top of the file). Run it only via
  `npm run blender -- <spec> [--preview|--draft|--frames a,b]`, which caps memory, forces the NVIDIA GPU, pauses on
  battery and runs clip QA. Skills: `blender-shot`, `city-rebuild`; notes: `docs/blender.md`.
- `props/*.py`: props built in bpy (`"objects": [{ "script": "blender/props/<x>.py", "args": {...} }]`): `city.py`
  (street from OpenStreetMap), `warehouse.py`, `drone.py`, `fish.py`. Hard-surface props can also come from the
  `sculta` skill as .glb (`"objects": [{ "gltf": ... }]`).
- Blender 4.5 LTS: `$BLENDER`, else `~/opt/blender/blender` (portable build from blender.org). One Blender at a time on
  8 GB RAM.
