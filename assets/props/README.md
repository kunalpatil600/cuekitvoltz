# Props as code (Sculta)

One prop per `<name>.sculta` file, parameters at the top, metres, Z-up. Build with the `sculta` skill:

```bash
sculta eval --strict --critique --scene \
  --out engine/assets/props/<name>.glb --render renders/_props/<name>.png assets/props/<name>.sculta
```
The `.glb` goes into neon (`gltf::load`), a Blender shot spec (`"objects": [{ "gltf": ... }]`) or the kit's `<Model3D>`.
Sculta is an external GPL-3.0 tool: keep only our `.sculta` scripts here, never its source.
