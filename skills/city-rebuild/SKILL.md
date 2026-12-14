---
name: city-rebuild
description: Rebuild a real street, road or small city area in Blender so it matches reference footage (a Street View / Google Earth screen recording, a phone walk-through or drone clip) — OSM layout, road cross-section, every building's massing and facade, trees and street furniture — then render a matched drive or fly-through. Use it whenever the user asks to "build this road / area / city part in Blender", "same as the video", a digital twin, a street for a game or film, or says a rebuilt place "doesn't match" (wrong building heights, architecture, positions, colours, trees). Covers the camera match from the video, measuring widths and heights from the image, per-building architecture cards, the compare loop (tools/match_compare.py) and render speed.
---

# City rebuild: a real place in Blender that matches the footage

The generator is `blender/props/city.py` (OSM loader, road cross-section, `facade()` building builder, trees, street
furniture). Shots run with `npm run blender` (EEVEE, live progress, clip QA; `docs/blender.md`). This skill is the method. The
first build ("demo 1" below, an Indian arterial road) got the layout right but the architecture, colours and trees
only roughly, and each of those failures has a step below.

## 0. Rules before anything

- **Reference rights.** Google Street View / Earth frames are a *visual reference for an internal demo only*: never
  trace their pixels into textures, never publish a model derived from them, mark the project "internal" in NOTES.md.
  For anything public: the user's own footage (or CC0/CC BY photos) + OSM.
- **OSM** is ODbL: credit "© OpenStreetMap contributors" in NOTES.md. if overpass-api.de refuses or
  rate-limits, use the mirror `https://maps.mail.ru/osm/tools/overpass/api/interpreter`.
- Ask once what to leave out (demo 1: **no vehicles or people**). Signs and shop boards stay **blank** (no real names,
  no logos). No maps on screen.
- A full area is a big build: plan first (sections, landmark list, order, time) and wait for review.

## 0b. Cities with open data: import first, measure less

New York has surveyed data for almost everything: footprints with roof
heights, a CityGML 3D model with roof levels (setbacks), census trees with species and trunk size, planimetric curbs
and sidewalks, the shoreline and park polygons. Write a small importer that turns them (+ OSM lamps, signals,
crossings, benches) into one scene.json and a builder prop for it. There, heights and positions are data, not
measurements: the reference footage is only needed for facades, materials, signage and furniture types. Check other
cities for the same (open building heights, tree inventories, LOD2 models) before measuring by hand; Google Open
Buildings 2.5D covers building heights in India (check its licence for the use).

## 1. What the reference must contain (ask for it up front)

One pass is not enough for "exact". Ask for, per section of road:
- a recording **in both directions**, moving slowly, **turning left and right every 20–30 m** so each building is seen
  from two places (two views = position by triangulation; one view = guess);
- the **browser URL visible** now and then (Google Earth's URL is the camera pose, §3);
- the same zoom throughout (don't scroll-zoom: FOV changes per frame and every measurement drifts);
- for the user's own footage: phone at fixed zoom, exposure locked, a known length in shot (a lane line, a kerb run).

## 2. Survey the footage before modelling

```bash
ffmpeg -i ref.webm -vf "fps=1/2.5,scale=480:-1,tile=4x8" -frames:v 1 sheet.jpg     # what is in it
ffmpeg -ss <t> -i ref.webm -frames:v 1 -vf scale=1280:-2 ref/t<t>.jpg              # key stills, 1280 wide
```
Pick 3–6 **key stills**: the start, the end, one per landmark, and every frame with the URL bar. Note the travel
direction and the *order* things pass on each side: that order must survive into the model.

## 3. Camera pose from the image (do this first: demo 1 lost an hour by guessing the FOV)

Google Earth URL `@lat,lon,<alt>a,<d>d,<fov>y,<heading>h,<tilt>t,<roll>r`:
- `y` = FOV. Start by treating it as the **vertical FOV of the map viewport** (60y in demo 1 overlaid the end still
  well); a frame with more height (full screen) shows vfov_full = 2·atan(tan(y/2) · H_full / H_viewport). Focal length
  in pixels f = (H/2) / tan(vfov/2). **Verify** on that still: f ≈ (v_h − cy) / tan(pitch). In demo 1 the horizon check
  gave ~52° instead of 60° — when they disagree, settle it with the compare loop (§6) on the road overlay.
- `h` = heading (0 = north, clockwise). Road azimuth from OSM after rotation → yaw = road azimuth − heading (+ = left).
- `t` = tilt: 90 = level, 102 = 12° up → pitch = t − 90.
- `lat,lon` = the pano position = the scene origin. Trust the pano + building footprints over OSM road centrelines
  (those were 8 m off in demo 1).

Without a URL, per still: **vanishing point** of the road (lane lines meet) → yaw = atan((u_vp − cx)/f);
**horizon row** v_h (the vanishing point's row) → pitch = atan((v_h − cy)/f). Check f with a still that has a URL.

Write the poses into a small `match.py` that emits the shot JSON: one key per still, frames 0..n.

## 4. Widths from the image (no focal length needed)

For a straight edge on the ground (kerb, lane line) at lateral offset d from the camera, height h:
u − u_vp = (d / h) · (v − v_h). Measure the slope (u−u_vp)/(v−v_h) of the left and right kerb in a still:
d_left/h and d_right/h. With h = 2.5 m (Street View car; 1.5 m for a phone at chest height) you get the carriageway
width and which lane the camera is in. Demo 1: 4 lanes, 17.5 m, camera 11.4 m from the left kerb (`K`, `CW` in
city.py). Then list the cross-section left → right from the stills (kerb, footpath, tree line, service road, wall,
setback …) with widths, and the furniture spacing (lamps, trees: count them between two landmarks).

## 5. Building cards: the architecture, one card per building (the step demo 1 skipped)

Generic patterns made every tower look the same. For **every building in view**, crop it from its best still and
write a card in the project's NOTES.md (or a `buildings.json`) before modelling:

| field | how to get it |
|---|---|
| id / name | OSM id if it has a footprint; else "T-A, T-B" with a note |
| footprint | OSM polygon, or triangulated (below) + width/depth from its angular size |
| floors | count window rows (count twice); floor height 3.0–3.2 m residential, 4–4.5 m retail/office |
| massing | blocks stacked bottom-up: podium (floors, material), body, setbacks, wings, stepped top, crown (shape, height) |
| facade rhythm | per face, left→right as facade() letters (below), bay width ≈ face width / bays counted |
| balconies | none / recessed (`B`) / cantilevered slab with glass rail (`C`) / curved (approximate with short bays) |
| materials + colours | sample the *lit* and *shaded* face colour (match_compare prints hex); albedo ≈ lit colour a little darker |
| roof | parapet, water tanks, lift room, crown frame, sign board (blank) |
| ground floor | shopfronts, canopy, entrance porch, compound wall type and height |

`facade()` letters (city.py): `P` pier · `W` window with sill/lintel · `B` recessed balcony · `C` cantilevered balcony
(white slab edge + glass rail) · `T` textured stone strip standing proud · `D` dark service slot · `G` glass curtain bay
· `S` solid podium stone. Style keys: `pattern`, `bay`, `crown`, `band_h`, `band_out`; args `floors`, `fh` (floor height),
`z0` (start height: stack calls for setbacks/podium-on-podium), `podium` (stone floors at the bottom).
If a building needs a shape facade() can't make (curved corner, angled wing, frame crown), **add an element to
facade() or a small builder in city.py** — don't settle for the nearest letter. A curved corner = a polygon footprint
with the corner split into 4–6 short edges.

**Position when OSM has no footprint (or a wrong one):** from one still, bearing θ = atan((u − u_vp)/f) from the road
axis and roof elevation φ = pitch + atan((cy − v_roof)/f); with the card's height H: distance D = (H − h_cam)/tan φ,
position = camera + D·(cos θ, sin θ). **Confirm in a second still from another position**; if the two disagree by more
than ~10 m, the floor count or the FOV is wrong — fix that, not the coordinates.

## 6. Build, then the compare loop

1. Road + cross-section first (`K`, `CW`, furniture spacing), render the key stills, compare — the road and kerbs must
   overlay before any building is placed (it proves the camera).
2. Buildings from the cards, near ones first.
3. Each round (stills render in 1–3 s):
   ```bash
   python3 src/videos/<id>/match.py && npm run blender -- src/videos/<id>/shots/match.json --preview --frames 0,1,2
   python3 tools/match_compare.py ref/t1.jpg renders/_blender/match/preview/0000.png [--ref-crop x,y,w,h]
   ```
   It prints the **skyline error per eighth of the width** (+ = render too short/missing, − = too tall/extra), colour
   per cell (ref → render hex, dL) and an edge F1, and writes a sheet (ref | render | blend + skylines | edges).
   Fix the biggest number first: camera → road overlay → skyline (positions/heights) → massing → facades → colours →
   trees. Render the *same* camera as the reference (same aspect; the tool warns).
4. Done when, on every key still: skyline mean error < 3 %, no colour cell off by dE > 12 except foliage/vehicles, and
   each building's card items are visible in the render. Show the user the compare sheets, not just the render.

## 7. Trees, ground, sky

- **Never alpha-cut leaf cards in EEVEE here**: 230 s/frame vs 1.5 s with opaque 6-gon leaf clusters (measured).
- Match species by silhouette: height, crown width, crown base height, density (sky visible through it?), trunk
  lean/paint (demo 1: blue-painted trunk bases). Count trees between two landmarks for spacing; don't fill evenly.
- Topiary/hedges: round clipped bushes (`bush`) or a solid hedge box with a bumpy leaf material.
- Road and paver colours: take them from match_compare's cells (demo 1's road came out darker than the reference —
  the texture tint must be set from the sampled colour, not guessed).
- Sky: `"world": { "sky": {...} }` (Nishita) + a SUN light placed where the shadows say (lit faces in the reference →
  sun behind those faces' normals). Distance haze is a shader mix in city.py (`HAZE`).

## 8. Render and QA

- Drive/fly path through the matched poses (`drive.json`): positions and yaw/pitch interpolate between stills; keep
  the reference FOV. 24 fps, EEVEE; ~2 s/frame at 1080p for demo 1's 150 m.
- Profile before blaming the GPU: scene build vs render time (`noTrees` arg skips vegetation); one variable at a time.
- `npm run blender` runs clip QA automatically; then make a side-by-side of reference stills vs the same frames.
- Long areas: split by sections (200–300 m), a shot per section, `x0/x1` per shot so off-screen geometry isn't built.

## 9. Time guide (RTX 2050 laptop)

| scope | work |
|---|---|
| 150 m, one side, with this skill | ~1.5–2 h (+ minutes of render) |
| 1 km, both sides, side roads/junctions, buildings carded | 2–3 days + an overnight render |
| fast version (OSM footprints, styles guessed, landmarks matched) | ~1 day |
