# Third-party notices

cuekitvoltz's own code is MIT (see [LICENSE](LICENSE)). It builds on, bundles or downloads the
following, each under its own license.

## Peer dependencies (installed by you, not bundled)

| Project | License | Note |
|---|---|---|
| [Remotion](https://www.remotion.dev) | [Remotion License](https://www.remotion.dev/license) | Source-available, not open source. Free for individuals and companies of up to 3 people; larger companies need a company license. |
| [React](https://react.dev) | MIT | |
| [three.js](https://threejs.org) | MIT | includes the opentype.js build `Text3D` uses to read fonts (MIT) |
| [@react-three/fiber](https://github.com/pmndrs/react-three-fiber) | MIT | |
| [Lucide](https://lucide.dev) | ISC | optional; icon nodes for `Icon3D` and the examples |

## Fonts

- **Geist and Geist Mono** (The Geist Project Authors) and **Instrument Serif** (The Instrument Serif
  Project Authors) are under the SIL Open Font License 1.1.
- `kitFonts` loads them at render time from Google Fonts through `@remotion/google-fonts`.
- The theme font pairings use Inter, Newsreader, JetBrains Mono, Space Grotesk, Fraunces, Space Mono,
  IBM Plex Sans/Serif/Mono, DM Sans, DM Serif Display and DM Mono, all under the SIL Open Font
  License 1.1, loaded the same way.
- The examples also ship two `.ttf` files in `public/fonts/` for `Text3D`, with the license in
  [`public/fonts/OFL.txt`](public/fonts/OFL.txt).

## Voice director (Python, installed by `npx cuekitvoltz download voice`)

| Project | License | Note |
|---|---|---|
| [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M) | Apache 2.0 | TTS model and voices; downloaded on first use |
| [Chatterbox-Turbo](https://github.com/resemble-ai/chatterbox) (Resemble AI) | MIT | TTS model; its output carries Resemble's inaudible PerTh watermark |
| [misaki](https://github.com/hexgrad/misaki) | Apache 2.0 | grapheme-to-phoneme, used for Kokoro and for visemes |
| [torchaudio](https://github.com/pytorch/audio) WAV2VEC2_ASR_BASE_960H | BSD-2-Clause (torchaudio); the model weights come from fairseq (MIT) | forced alignment and the hear-back check |
| [spaCy](https://spacy.io) en_core_web_sm | MIT | used by misaki |
| librosa, pyloudnorm, soundfile, NumPy | ISC, MIT, BSD-3-Clause, BSD-3-Clause | audio processing |

## Example assets

- `public/sfx/` and `public/music/` were generated procedurally for this project and are part of it
  (MIT).
- `public/voice/` holds synthetic voice tracks made with Kokoro and Chatterbox-Turbo. No real
  person's voice was used or cloned.
- `voice/refs/ref-af_heart.wav` is a clip of Kokoro's `af_heart` voice. It prompts the `cb-heart`
  Chatterbox voice.

## 3D tools (repo only, not in the npm package)

| Project | License | Note |
|---|---|---|
| [Blender](https://www.blender.org) | GPL-2.0-or-later | installed by you; `blender/render.py` runs inside it as a script. Renders you make are yours. |
| [NVIDIA OptiX](https://developer.nvidia.com/optix) 9.1 headers | NVIDIA SDK License | cloned by you into `engine/third_party/optix` (git-ignored), not redistributed; the runtime ships with the NVIDIA driver |
| [CUDA Toolkit](https://developer.nvidia.com/cuda-toolkit) | NVIDIA EULA | installed by you |
| [Sculta](https://github.com/wrong-nebula/sculta) | GPL-3.0 | optional external CLI for props; not bundled and no code copied |
| [Noto Sans JP](https://fonts.google.com/noto/specimen/Noto+Sans+JP) | SIL OFL 1.1 | optional, downloaded by you to regenerate `engine/assets/signs/` |
| [ambientCG](https://ambientcg.com) textures | CC0 | downloaded by `engine/tools/get-textures.sh` / `npm run web-asset` into `assets/library/` (git-ignored) |
| [Poly Haven](https://polyhaven.com) HDRIs and models | CC0 | downloaded by `npm run asset` into `assets/library/` |
| [OpenStreetMap](https://www.openstreetmap.org/copyright) data | ODbL | fetched per project by `blender/props/city.py` users; credit "© OpenStreetMap contributors" |
| "Sports Car Concept" by VertaScan (Sketchfab) | CC BY 4.0 | optional, not bundled; the neon car scenes use it if you download it, else a code-built car |

`engine/assets/signs/*.png` were generated for this project with invented names and are MIT like the rest.
