"""Photo-real hero shots in Blender Cycles, driven by a JSON shot spec (Blender 4.5 LTS, headless).

    npm run blender -- src/videos/<id>/shots/<name>.json [--preview] [--frames 0,45,89]

Coordinates and rotations use the kit's three.js convention (x right, y up, z toward the viewer; degrees),
converted here to Blender's z-up. Full renders write PNGs to renders/_blender/<name>/ and encode them to
`out` (H.264 CFR, no B-frames, short GOP for OffthreadVideo; `.webm` = VP9 with alpha for transparent shots),
then delete the PNGs. --preview renders a few stills at half size and low samples into renders/_blender/<name>/preview/.

Spec (all optional except camera):
{
  "out": "public/video/<id>/<name>.mp4", "width": 1080, "height": 1920, "fps": 30, "frames": 90,
  "samples": 64, "volumeStep": 4, "noise": 0.02, "denoise": true, "motionBlur": false, "transparent": false, "exposure": 0, "look": "AgX - Base Contrast",
  "world": { "hdri": "assets/library/polyhaven/<slug>/2k/<slug>_2k.hdr", "strength": 1, "rotate": 0,
             "background": "hdri" | "#rrggbb" (exact sRGB, composited after the view transform) | "transparent" }
           | { "color": "#ffffff", "strength": 1 }
           | { "sky": { "elevation": 35, "rotation": 225, "air": 1, "dust": 1 }, "strength": 0.3 } (Nishita clear sky),
  "floor": { "catcher": true } | { "color": "#eeeeee", "roughness": 0.5, "size": 40 } | false,
  "lights": [ { "type": "AREA"|"SUN"|"POINT"|"SPOT", "position": [x,y,z], "target": [x,y,z], "power": 300, "size": 2, "color": "#ffffff" } ],
  "objects": [ { "gltf": "assets/library/polyhaven/<slug>/1k/<slug>_1k.gltf", "fit": 0.7, "anchor": "bottom"|"center"|"none",
                 "position": [0,0,0], "rotation": [0,0,0], "scale": 1,
                 "keys": [ [frame, { "position": [...], "rotation": [...], "scale": 1 }, "inOut"|"linear"|"out"|"in"], ... ] } ],
  "camera": { "fov": 30, "clipEnd": 200, "keys": [ [frame, { "position": [x,y,z], "target": [x,y,z], "fov": 30 }, "inOut"], ... ],
              "dof": { "fstop": 2.8, "focus": "target" | <distance> } }
}
"""
import json
import math
import shutil
import subprocess
import sys
sys.stdout.reconfigure(line_buffering=True)  # [shot] lines reach scripts/blender.mjs as they happen (progress bar)
import time
from pathlib import Path

import bpy
from mathutils import Euler, Vector

ROOT = Path(__file__).resolve().parents[1]
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
if not argv:
    sys.exit('usage: blender -b -P blender/render.py -- <shot.json> [--preview] [--frames a,b,c]')
spec_path = Path(argv[0]).resolve()
PREVIEW = '--preview' in argv
# --draft: the whole shot at 50 % and few samples, culling and motion blur ON (they cause most glitches), into
# renders/_draft/<name>.mp4 for scripts/clip-qa.mjs before the real render
DRAFT = '--draft' in argv and not PREVIEW
LAYER = argv[argv.index('--layer') + 1] if '--layer' in argv else None  # bg: plate only · fg: objects on transparent
only = None
if '--frames' in argv:
    only = [int(x) for x in argv[argv.index('--frames') + 1].split(',')]
S = json.loads(spec_path.read_text())
NAME = spec_path.stem

# ------------------------------------------------------------------ helpers
def P(p):
    """repo-relative path -> absolute"""
    p = Path(p)
    return p if p.is_absolute() else ROOT / p


def v3(p):
    """three.js (y up, z toward viewer) -> Blender (z up, -y toward viewer)"""
    return Vector((p[0], -p[2], p[1]))


def rot3(r):
    """three.js XYZ degrees -> Blender euler (a y spin becomes a z spin)"""
    return Euler((math.radians(r[0]), math.radians(-r[2]), math.radians(r[1])), 'XZY')


def hexcol(h, a=1.0):
    h = h.lstrip('#')
    srgb = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    lin = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb]
    return (*lin, a)


EASE = {
    'linear': lambda t: t,
    'in': lambda t: t * t * t,
    'out': lambda t: 1 - (1 - t) ** 3,
    'inOut': lambda t: 4 * t * t * t if t < 0.5 else 1 - (-2 * t + 2) ** 3 / 2,
}


def lerp(a, b, t):
    if isinstance(a, (int, float)):
        return a + (b - a) * t
    return [x + (y - x) * t for x, y in zip(a, b)]


def sample(keys, f, field, default):
    """value of `field` at frame f from [[frame, {..}, ease?], ...]; each segment eases with its end key's curve"""
    pts = [(k[0], k[1][field], k[2] if len(k) > 2 else 'inOut') for k in keys if field in k[1]]
    if not pts:
        return default
    if f <= pts[0][0]:
        return pts[0][1]
    for (f0, a, _), (f1, b, e) in zip(pts, pts[1:]):
        if f <= f1:
            return lerp(a, b, EASE[e]((f - f0) / max(1e-6, f1 - f0)))
    return pts[-1][1]


# ------------------------------------------------------------------ scene
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
W, H = S.get('width', 1080), S.get('height', 1920)
FPS, N = S.get('fps', 30), S.get('frames', 90)
sc.render.engine = 'CYCLES'
sc.render.resolution_x, sc.render.resolution_y = W, H
sc.render.resolution_percentage = 50 if PREVIEW or DRAFT else 100
sc.render.fps = FPS
sc.frame_start, sc.frame_end = 0, N - 1
RANGE = S.get('range')  # [first, last]: render only these frames (the clip starts at `first`)
if RANGE and not PREVIEW:
    sc.frame_start, sc.frame_end = RANGE[0], RANGE[1]
BG = S.get('world', {}).get('background', 'hdri')
# a flat hex background is composited after the view transform (ffmpeg), so it comes out exactly that sRGB colour
FLAT = BG if isinstance(BG, str) and BG.startswith('#') else None
sc.render.film_transparent = bool(S.get('transparent')) or BG == 'transparent' or FLAT is not None or LAYER == 'fg'
if LAYER == 'fg':
    FLAT = None  # the foreground layer stays transparent: it's composited in the video
sc.render.use_persistent_data = True
sc.render.use_motion_blur = bool(S.get('motionBlur')) and not PREVIEW
sc.view_settings.view_transform = 'AgX'
if S.get('look'):
    try:
        sc.view_settings.look = S['look']
    except TypeError as e:
        print(f'look "{S["look"]}" unknown ({e}); keeping the default')
sc.view_settings.exposure = S.get('exposure', 0)

cy = sc.cycles
cy.samples = 24 if PREVIEW else min(16, S.get('samples', 64)) if DRAFT else S.get('samples', 64)
cy.use_adaptive_sampling = True
cy.adaptive_threshold = S.get('noise', 0.02)  # looser than the 0.01 default: the OptiX denoiser cleans the rest
cy.use_denoising = S.get('denoise', True)
if S.get('textureLimit'):          # e.g. "1024": Cycles loads every image at most this size (big city scenes, 8 GB RAM)
    sc.render.use_simplify = True
    cy.texture_limit_render = str(S['textureLimit'])
# product-shot light paths: enough bounces for metal and glass, no caustics, clamped indirect light. Fewer
# fireflies means fewer samples for a clean frame.
bnc = S.get('bounces', [8, 3, 4])   # [total, diffuse, glossy]
cy.max_bounces, cy.diffuse_bounces, cy.glossy_bounces = bnc
cy.transmission_bounces, cy.transparent_max_bounces, cy.volume_bounces = 8, 8, 0
cy.caustics_reflective = cy.caustics_refractive = False
cy.use_light_tree = S.get('lightTree', True)          # BlenderProc turns it off: per-sample overhead, only pays off with many lights
if S.get('fastGI'):                                     # BlenderProc-style AO approximation of indirect light after N bounces
    cy.use_fast_gi = True
    cy.ao_bounces_render = S['fastGI']
cy.volume_step_rate = S.get('volumeStep', 4.0)  # haze: coarse steps are fine for a soft medium
cy.volume_max_steps = S.get('volumeMaxSteps', 256)
cy.blur_glossy = 1.0
cy.sample_clamp_indirect = 10
cy.texture_limit_render = '2048'  # 4 GB of VRAM
prefs = bpy.context.preferences.addons['cycles'].preferences
gpu = None
for kind in ('OPTIX', 'CUDA', 'METAL'):   # METAL: Apple Silicon
    try:
        prefs.compute_device_type = kind
        prefs.refresh_devices()
        devs = [d for d in prefs.devices if d.type == kind]
        if devs:
            for d in prefs.devices:
                # "cpu": true renders on the CPU threads too (hybrid with OptiX/CUDA)
                d.use = d.type == kind or (d.type == 'CPU' and bool(S.get('cpu')) and not PREVIEW)
            gpu = kind
            break
    except TypeError:
        pass
cy.device = 'GPU' if gpu else 'CPU'
cy.denoiser = 'OPTIX' if gpu == 'OPTIX' else 'OPENIMAGEDENOISE'
ENGINE = S.get('engine', 'cycles')
if ENGINE == 'eevee':
    # EEVEE Next: rasterised + screen-space ray tracing, volumetric haze and shadows. ~1 s/frame instead of ~10.
    sc.render.engine = 'BLENDER_EEVEE_NEXT'
    ee = sc.eevee
    ee.taa_render_samples = 8 if PREVIEW else min(4, S.get('eeveeSamples', 64)) if DRAFT else S.get('eeveeSamples', 64)
    EE = S.get('eevee', {})
    ee.use_raytracing = EE.get('raytracing', True)
    ee.ray_tracing_method = 'SCREEN'
    ee.ray_tracing_options.resolution_scale = '2'
    ee.ray_tracing_options.use_denoise = True
    ee.use_shadows = True
    ee.shadow_ray_count = EE.get('shadowRays', 2)
    ee.shadow_step_count = EE.get('shadowSteps', 8)
    ee.shadow_resolution_scale = 1.0
    ee.volumetric_tile_size = str(EE.get('volTile', 4))
    ee.volumetric_samples = EE.get('volSamples', 96)
    ee.volumetric_start, ee.volumetric_end = 0.1, 80
    ee.use_volumetric_shadows = EE.get('volShadows', True)
    ee.volumetric_shadow_samples = EE.get('volShadowSamples', 24)
    ee.use_gtao = True
    ee.fast_gi_method = 'GLOBAL_ILLUMINATION'
    ee.use_fast_gi = EE.get('fastGI', True)
    sc.render.film_transparent = sc.render.film_transparent
print(f'[shot] {NAME}: {W}x{H} @ {FPS}, {N} frames, ' + (f'EEVEE {sc.eevee.taa_render_samples} samples' if ENGINE == 'eevee' else f'{cy.samples} spp on {gpu or "CPU"}') + (" (preview)" if PREVIEW else " (draft)" if DRAFT else ""))

# world
world = bpy.data.worlds.new('World')
sc.world = world
world.use_nodes = True
nt = world.node_tree
nt.nodes.clear()
out = nt.nodes.new('ShaderNodeOutputWorld')
wspec = S.get('world', {'color': '#808080'})
light_bg = nt.nodes.new('ShaderNodeBackground')
light_bg.inputs['Strength'].default_value = wspec.get('strength', 1)
if 'sky' in wspec:
    # physical clear sky (Nishita): "sky": { "elevation": 35, "rotation": 120, "air": 1, "dust": 2.5, "ozone": 1 }
    ks = wspec['sky']
    sky = nt.nodes.new('ShaderNodeTexSky')
    sky.sky_type = 'NISHITA'
    sky.sun_disc = ks.get('disc', False)
    sky.sun_elevation = math.radians(ks.get('elevation', 35))
    sky.sun_rotation = math.radians(ks.get('rotation', 0))
    sky.altitude = ks.get('altitude', 10)
    sky.air_density = ks.get('air', 1.0)
    sky.dust_density = ks.get('dust', 2.0)
    sky.ozone_density = ks.get('ozone', 1.0)
    nt.links.new(sky.outputs['Color'], light_bg.inputs['Color'])
elif 'hdri' in wspec:
    env = nt.nodes.new('ShaderNodeTexEnvironment')
    env.image = bpy.data.images.load(str(P(wspec['hdri'])))
    mapping = nt.nodes.new('ShaderNodeMapping')
    mapping.inputs['Rotation'].default_value[2] = math.radians(wspec.get('rotate', 0))
    coord = nt.nodes.new('ShaderNodeTexCoord')
    nt.links.new(coord.outputs['Generated'], mapping.inputs['Vector'])
    nt.links.new(mapping.outputs['Vector'], env.inputs['Vector'])
    nt.links.new(env.outputs['Color'], light_bg.inputs['Color'])
else:
    light_bg.inputs['Color'].default_value = hexcol(wspec.get('color', '#808080'))
wl = wspec.get('light', S.get('worldLight'))
if wl is not None:
    # camera rays see the sky at full strength; lighting gets `light` × it (EEVEE does not occlude world light
    # with walls, so an interior lit by the sky through windows would glow everywhere)
    lp = nt.nodes.new('ShaderNodeLightPath')
    dim = nt.nodes.new('ShaderNodeBackground')
    dim.inputs['Strength'].default_value = wspec.get('strength', 1) * wl
    src = light_bg.inputs['Color'].links[0].from_socket if light_bg.inputs['Color'].is_linked else None
    if src:
        nt.links.new(src, dim.inputs['Color'])
    else:
        dim.inputs['Color'].default_value = light_bg.inputs['Color'].default_value
    mix = nt.nodes.new('ShaderNodeMixShader')
    nt.links.new(lp.outputs['Is Camera Ray'], mix.inputs['Fac'])
    nt.links.new(dim.outputs['Background'], mix.inputs[1])
    nt.links.new(light_bg.outputs['Background'], mix.inputs[2])
    nt.links.new(mix.outputs['Shader'], out.inputs['Surface'])
else:
    nt.links.new(light_bg.outputs['Background'], out.inputs['Surface'])

# floor
fspec = S.get('floor', {'catcher': True})
if fspec and not (LAYER == 'bg' and fspec.get('catcher')):
    bpy.ops.mesh.primitive_plane_add(size=fspec.get('size', 40))
    floor = bpy.context.active_object
    floor.name = 'floor'
    if fspec.get('catcher', False):
        floor.is_shadow_catcher = True
    else:
        m = bpy.data.materials.new('floor')
        m.use_nodes = True
        b = m.node_tree.nodes['Principled BSDF']
        b.inputs['Base Color'].default_value = hexcol(fspec.get('color', '#eeeeee'))
        b.inputs['Roughness'].default_value = fspec.get('roughness', 0.5)
        floor.data.materials.append(m)

# lights
for i, l in enumerate(S.get('lights', [])):
    kind = l.get('type', 'AREA')
    data = bpy.data.lights.new(f'light{i}', kind)
    data.energy = l.get('power', 300 if kind != 'SUN' else 3)
    data.color = hexcol(l.get('color', '#ffffff'))[:3]
    if kind == 'AREA':
        data.size = l.get('size', 2)
    ob = bpy.data.objects.new(f'light{i}', data)
    sc.collection.objects.link(ob)
    ob.location = v3(l.get('position', [0, 5, 5]))
    d = v3(l.get('target', [0, 0, 0])) - ob.location
    ob.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()

# objects
holders = []
for i, o in enumerate(S.get('objects', [])):
    before = set(bpy.data.objects)
    if 'script' in o:
        # a procedural prop: a python file with build(args) that adds its objects to the scene
        import importlib.util
        spec_ = importlib.util.spec_from_file_location(f'prop{i}', P(o['script']))
        mod = importlib.util.module_from_spec(spec_)
        spec_.loader.exec_module(mod)
        mod.build(o.get('args', {}))
    else:
        bpy.ops.import_scene.gltf(filepath=str(P(o['gltf'])))
    new = [x for x in bpy.data.objects if x not in before]
    holder = bpy.data.objects.new(f'obj{i}', None)
    sc.collection.objects.link(holder)
    new = [x for x in new if sc in x.users_scene]  # skip objects that only live inside instanced collections
    for x in new:
        if x.parent is None:
            x.parent = holder
    bpy.context.view_layer.update()
    # bounds in world space
    pts = [x.matrix_world @ Vector(c) for x in new if x.type == 'MESH' for c in x.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    size = hi - lo
    s = o['fit'] / max(size) if o.get('fit') else 1
    anchor = o.get('anchor', 'bottom')
    inner = bpy.data.objects.new(f'obj{i}_fit', None)
    sc.collection.objects.link(inner)
    inner.parent = holder
    for x in new:
        if x.parent == holder:
            x.parent = inner
    inner.scale = (s, s, s)
    if anchor != 'none':
        c = (lo + hi) / 2
        inner.location = Vector((-c.x * s, -c.y * s, -(lo.z if anchor == 'bottom' else c.z) * s))
    holders.append((holder, o))

# camera
cspec = S['camera']
cam_data = bpy.data.cameras.new('cam')
cam_data.sensor_fit = 'VERTICAL'
cam_data.clip_start, cam_data.clip_end = cspec.get('clipStart', 0.01), cspec.get('clipEnd', 200)  # city shots: clipEnd 3000
cam = bpy.data.objects.new('cam', cam_data)
sc.collection.objects.link(cam)
sc.camera = cam
dof = cspec.get('dof')
if dof:
    cam_data.dof.use_dof = True
    cam_data.dof.aperture_fstop = dof.get('fstop', 2.8)


def pose(f):
    keys = cspec['keys']
    p = sample(keys, f, 'position', [0, 1, 6])
    t = sample(keys, f, 'target', [0, 0, 0])
    fov = sample(keys, f, 'fov', cspec.get('fov', 30))
    cam.location = v3(p)
    cam.rotation_euler = (v3(t) - v3(p)).to_track_quat('-Z', 'Y').to_euler()
    cam_data.angle_y = math.radians(fov)
    if dof:
        foc = dof.get('focus', 'target')
        cam_data.dof.focus_distance = (v3(t) - v3(p)).length if foc == 'target' else float(foc)
    for holder, o in holders:
        k = o.get('keys', [])
        holder.location = v3(sample(k, f, 'position', o.get('position', [0, 0, 0])))
        holder.rotation_euler = rot3(sample(k, f, 'rotation', o.get('rotation', [0, 0, 0])))
        sc_ = sample(k, f, 'scale', o.get('scale', 1))
        holder.scale = (sc_, sc_, sc_) if isinstance(sc_, (int, float)) else tuple(v3(sc_))


# bake every frame as linear keys, so motion blur and Cycles see exactly the eased values
for f in range(N):
    pose(f)
    cam.keyframe_insert('location', frame=f)
    cam.keyframe_insert('rotation_euler', frame=f)
    cam_data.keyframe_insert('lens', frame=f)
    if dof:
        cam_data.dof.keyframe_insert('focus_distance', frame=f)
    for holder, _ in holders:
        for prop in ('location', 'rotation_euler', 'scale'):
            holder.keyframe_insert(prop, frame=f)
for ob in [cam, cam_data] + [h for h, _ in holders]:
    ad = ob.animation_data
    if ad and ad.action:
        for fc in ad.action.fcurves:
            for kp in fc.keyframe_points:
                kp.interpolation = 'LINEAR'

# ------------------------------------------------------------------ toon look ("toon": {...})
# Cel shading for EEVEE: every Principled material becomes base colour × a stepped light ramp (Shader to RGB), plus
# a crisp highlight on glossy ones and its emission on top; every mesh gets an inverted-hull outline.
#   "toon": { "shadow": 0.55, "mid": 0.8, "outline": 0.012, "outlineColor": "#1b1d22", "spec": true }
TOON = S.get('toon')


def _toonify(m, cfg):
    if not m or not m.use_nodes or m.get('toon_done'):
        return
    nt = m.node_tree
    b = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL' and n.is_active_output), None) or next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None)
    if not b or not out:
        return
    m['toon_done'] = True
    L = nt.links
    base_src = b.inputs['Base Color'].links[0].from_socket if b.inputs['Base Color'].is_linked else None
    base_val = tuple(b.inputs['Base Color'].default_value)
    rough = b.inputs['Roughness'].default_value
    metal = b.inputs['Metallic'].default_value
    emis_src = b.inputs['Emission Color'].links[0].from_socket if b.inputs['Emission Color'].is_linked else None
    emis_col = tuple(b.inputs['Emission Color'].default_value)
    emis_str = b.inputs['Emission Strength']
    alpha = b.inputs['Alpha'].default_value
    diff = nt.nodes.new('ShaderNodeBsdfDiffuse')
    s2r = nt.nodes.new('ShaderNodeShaderToRGB')
    L.new(diff.outputs['BSDF'], s2r.inputs['Shader'])
    if b.inputs['Normal'].is_linked:
        L.new(b.inputs['Normal'].links[0].from_socket, diff.inputs['Normal'])
    bw = nt.nodes.new('ShaderNodeRGBToBW')
    L.new(s2r.outputs['Color'], bw.inputs['Color'])
    ramp = nt.nodes.new('ShaderNodeValToRGB')
    # three soft bands (anime cel look): cool shadow, mid, lit; short linear transitions between them
    ramp.color_ramp.interpolation = 'LINEAR'
    e = ramp.color_ramp.elements
    sh, mid = cfg.get('shadow', 0.45), cfg.get('mid', 0.78)
    tint = cfg.get('shadowTint', (0.86, 0.92, 1.08))
    shc = (sh * tint[0], sh * tint[1], sh * tint[2], 1)
    e[0].position, e[0].color = 0.0, shc
    e[1].position, e[1].color = cfg.get('t1', 0.1), shc
    for pos, c in ((cfg.get('t1', 0.1) + 0.06, (mid, mid, mid, 1)), (cfg.get('t2', 0.45), (mid, mid, mid, 1)),
                   (cfg.get('t2', 0.45) + 0.08, (1, 1, 1, 1))):
        el = e.new(pos); el.color = c
    L.new(bw.outputs['Val'], ramp.inputs['Fac'])
    mul = nt.nodes.new('ShaderNodeMix'); mul.data_type = 'RGBA'; mul.blend_type = 'MULTIPLY'; mul.inputs['Factor'].default_value = 1
    if base_src:
        L.new(base_src, mul.inputs['A'])
    else:
        mul.inputs['A'].default_value = base_val
    L.new(ramp.outputs['Color'], mul.inputs['B'])
    col = mul.outputs['Result']
    if cfg.get('spec', True) and (rough < 0.4 or metal > 0.5):
        gl = nt.nodes.new('ShaderNodeBsdfGlossy'); gl.inputs['Roughness'].default_value = max(0.15, rough)
        s2 = nt.nodes.new('ShaderNodeShaderToRGB'); L.new(gl.outputs['BSDF'], s2.inputs['Shader'])
        bw2 = nt.nodes.new('ShaderNodeRGBToBW'); L.new(s2.outputs['Color'], bw2.inputs['Color'])
        st = nt.nodes.new('ShaderNodeMath'); st.operation = 'GREATER_THAN'; st.inputs[1].default_value = cfg.get('specT', 0.6)
        L.new(bw2.outputs['Val'], st.inputs[0])
        k = nt.nodes.new('ShaderNodeMath'); k.operation = 'MULTIPLY'; k.inputs[1].default_value = 0.35
        L.new(st.outputs[0], k.inputs[0])
        add = nt.nodes.new('ShaderNodeMix'); add.data_type = 'RGBA'; add.blend_type = 'ADD'
        L.new(k.outputs[0], add.inputs['Factor']); L.new(col, add.inputs['A']); add.inputs['B'].default_value = (1, 1, 1, 1)
        col = add.outputs['Result']
    em = nt.nodes.new('ShaderNodeEmission')
    L.new(col, em.inputs['Color'])
    shader = em.outputs['Emission']
    # glow: the original emission rides on top (keeps LEDs, screens, scan lines; keyframes on its strength still drive it)
    if emis_src or (emis_str.is_linked or emis_str.default_value > 0 or (m.animation_data and m.node_tree.animation_data)):
        em2 = nt.nodes.new('ShaderNodeEmission')
        if emis_src:
            L.new(emis_src, em2.inputs['Color'])
        else:
            em2.inputs['Color'].default_value = emis_col
        if emis_str.is_linked:
            L.new(emis_str.links[0].from_socket, em2.inputs['Strength'])
        else:
            # drive from the BSDF socket so existing keyframes keep working
            drv = em2.inputs['Strength'].driver_add('default_value').driver
            drv.type = 'SCRIPTED'
            v = drv.variables.new(); v.name = 's'; v.type = 'SINGLE_PROP'
            v.targets[0].id_type = 'MATERIAL'; v.targets[0].id = m
            v.targets[0].data_path = f'node_tree.nodes["{b.name}"].inputs[{list(b.inputs).index(emis_str)}].default_value'
            drv.expression = 's'
        ad = nt.nodes.new('ShaderNodeAddShader')
        L.new(shader, ad.inputs[0]); L.new(em2.outputs['Emission'], ad.inputs[1])
        shader = ad.outputs['Shader']
    if alpha < 0.999 or b.inputs['Alpha'].is_linked:
        tr = nt.nodes.new('ShaderNodeBsdfTransparent'); mx = nt.nodes.new('ShaderNodeMixShader')
        if b.inputs['Alpha'].is_linked:
            L.new(b.inputs['Alpha'].links[0].from_socket, mx.inputs['Fac'])
        else:
            mx.inputs['Fac'].default_value = alpha
        L.new(tr.outputs['BSDF'], mx.inputs[1]); L.new(shader, mx.inputs[2]); shader = mx.outputs['Shader']
    for lk in list(out.inputs['Surface'].links):
        L.remove(lk)
    L.new(shader, out.inputs['Surface'])


if TOON and TOON.get('glow', 0.6):
    # bloom on emissive parts (EEVEE Next has none): a fog-glow glare in the compositor
    sc.use_nodes = True
    if hasattr(sc.render, 'compositor_device'):
        sc.render.compositor_device = 'GPU'   # the CPU compositor costs ~2 s/frame at 1080p with the ink filters
        sc.render.compositor_precision = 'AUTO'
    cnt = sc.node_tree
    cnt.nodes.clear()
    rl = cnt.nodes.new('CompositorNodeRLayers')
    gl = cnt.nodes.new('CompositorNodeGlare')
    gl.glare_type = 'FOG_GLOW'
    gl.threshold = TOON.get('glowThreshold', 0.9)
    gl.size = 7
    gl.mix = -1 + TOON.get('glow', 0.6)   # -1 = image only, 0 = 50/50
    co = cnt.nodes.new('CompositorNodeComposite')
    cnt.links.new(rl.outputs['Image'], gl.inputs['Image'])
    INK = TOON.get('ink')
    if INK:
        # screen-space ink lines on the GPU compositor (replaces Grease Pencil Line Art, which costs ~3 s/frame on the
        # CPU): Sobel edges of the normal pass (creases, folds) and of inverse depth (silhouettes), thresholded to ink
        vl_ = sc.view_layers[0]; vl_.use_pass_normal = True; vl_.use_pass_z = True
        def node(t, **kw):
            n_ = cnt.nodes.new(t)
            for k_, v_ in kw.items():
                setattr(n_, k_, v_)
            return n_
        fn = node('CompositorNodeFilter', filter_type='SOBEL'); cnt.links.new(rl.outputs['Normal'], fn.inputs['Image'])
        bn = node('CompositorNodeRGBToBW'); cnt.links.new(fn.outputs['Image'], bn.inputs['Image'])
        inv = node('CompositorNodeMath', operation='DIVIDE'); inv.inputs[0].default_value = INK.get('depthScale', 1.0)
        cnt.links.new(rl.outputs['Depth'], inv.inputs[1])
        fd = node('CompositorNodeFilter', filter_type='SOBEL'); cnt.links.new(inv.outputs[0], fd.inputs['Image'])
        bd = node('CompositorNodeRGBToBW'); cnt.links.new(fd.outputs['Image'], bd.inputs['Image'])
        kn = node('CompositorNodeMath', operation='MULTIPLY'); kn.inputs[1].default_value = INK.get('normal', 0.5); cnt.links.new(bn.outputs[0], kn.inputs[0])
        kd = node('CompositorNodeMath', operation='MULTIPLY'); kd.inputs[1].default_value = INK.get('depth', 4.0); cnt.links.new(bd.outputs[0], kd.inputs[0])
        mx_ = node('CompositorNodeMath', operation='MAXIMUM'); cnt.links.new(kn.outputs[0], mx_.inputs[0]); cnt.links.new(kd.outputs[0], mx_.inputs[1])
        rp = node('CompositorNodeValToRGB'); e_ = rp.color_ramp.elements
        e_[0].position, e_[0].color = INK.get('lo', 0.35), (0, 0, 0, 1); e_[1].position, e_[1].color = INK.get('hi', 0.7), (1, 1, 1, 1)
        cnt.links.new(mx_.outputs[0], rp.inputs['Fac'])
        mix_ = node('CompositorNodeMixRGB', blend_type='MIX')
        cnt.links.new(rp.outputs['Image'], mix_.inputs['Fac'])
        cnt.links.new(rl.outputs['Image'], mix_.inputs[1])
        mix_.inputs[2].default_value = hexcol(INK.get('color', '#1d2026'))
        cnt.links.new(mix_.outputs['Image'], gl.inputs['Image'])
    if sc.render.film_transparent:
        sa = cnt.nodes.new('CompositorNodeSetAlpha')
        cnt.links.new(gl.outputs['Image'], sa.inputs['Image'])
        cnt.links.new(rl.outputs['Alpha'], sa.inputs['Alpha'])
        cnt.links.new(sa.outputs['Image'], co.inputs['Image'])
    else:
        cnt.links.new(gl.outputs['Image'], co.inputs['Image'])

if TOON:
    sc.view_settings.view_transform = 'Standard'
    try:
        sc.view_settings.look = 'None'
    except TypeError:
        pass
    for m in list(bpy.data.materials):
        if not m.get('no_toon'):
            _toonify(m, TOON)
    ow = TOON.get('outline', 0.012)
    if ow:
        om = bpy.data.materials.new('toon_outline')
        om.use_nodes = True
        om.use_backface_culling = True
        ont = om.node_tree; ont.nodes.clear()
        oe = ont.nodes.new('ShaderNodeEmission'); oe.inputs['Color'].default_value = hexcol(TOON.get('outlineColor', '#1b1d22'))
        oo = ont.nodes.new('ShaderNodeOutputMaterial')
        # the hull must not cast shadows: every surface sits inside its own outline shell, which would shade it all
        lp_ = ont.nodes.new('ShaderNodeLightPath'); tr_ = ont.nodes.new('ShaderNodeBsdfTransparent'); mx_ = ont.nodes.new('ShaderNodeMixShader')
        ont.links.new(lp_.outputs['Is Shadow Ray'], mx_.inputs['Fac'])
        ont.links.new(oe.outputs['Emission'], mx_.inputs[1]); ont.links.new(tr_.outputs['BSDF'], mx_.inputs[2])
        ont.links.new(mx_.outputs['Shader'], oo.inputs['Surface'])
        om.use_transparent_shadow = True if hasattr(om, 'use_transparent_shadow') else None
        seen_me = set()
        for ob in bpy.data.objects:
            if ob.type != 'MESH' or ob.data.name in seen_me or ob.get('no_outline') or ob.data.get('no_outline'):
                continue
            if any(sl.material and sl.material.get('no_outline') for sl in ob.material_slots):
                continue
            seen_me.add(ob.data.name)
            sx = max(abs(v) for v in ob.matrix_world.to_scale()) or 1
            ob.data.materials.append(om)
            mod = ob.modifiers.new('outline', 'SOLIDIFY')
            mod.thickness = ow * ob.get('outline_scale', 1.0) / sx
            mod.offset = 1.0
            mod.use_flip_normals = True
            mod.use_rim = False
            mod.material_offset = 1000   # clamps to the last slot: the outline material

# ------------------------------------------------------------------ anime line art ("toon": { "lineart": {...} })
# Grease Pencil Line Art over the whole scene: contours, creases, material borders and intersections as clean ink
# lines (instead of / on top of the inverted-hull outline). "lineart": { "radius": 0.0016, "crease": 50, "color": "#1d2026" }
LA = None if (TOON or {}).get('ink') else (TOON or {}).get('lineart')
if LA:
    gp = bpy.data.grease_pencils_v3.new('lineart')
    gob = bpy.data.objects.new('lineart', gp)
    sc.collection.objects.link(gob)
    layer = gp.layers.new('Lines')
    layer.frames.new(sc.frame_start)   # line art writes its strokes into an existing drawing
    lm = bpy.data.materials.new('ink')
    bpy.data.materials.create_gpencil_data(lm)
    lm.grease_pencil.color = hexcol(LA.get('color', '#1d2026'))
    gp.materials.append(lm)
    mod = gob.modifiers.new('lineart', 'LINEART')
    mod.source_type = 'SCENE'
    mod.target_layer = 'Lines'
    mod.target_material = lm
    mod.use_object_instances = True
    mod.use_contour = mod.use_crease = mod.use_material = mod.use_intersection = True
    mod.use_loose = False
    mod.crease_threshold = math.radians(LA.get('crease', 50))
    mod.use_crease_on_smooth = False
    mod.radius = LA.get('radius', 0.0016)
    mod.opacity = LA.get('opacity', 1.0)
    mod.use_back_face_culling = True
    mod.overscan = 0.05
    gob['no_outline'] = True
    # decals / alpha cards (no_outline on the object or a material) would get their quad border inked: exclude them
    for ob in bpy.data.objects:
        if ob.type == 'MESH' and (ob.get('no_outline') or any(sl.material and sl.material.get('no_outline') for sl in ob.material_slots)):
            ob.lineart.usage = 'OCCLUSION_ONLY'   # no ink of its own, but still hides lines behind it

# ------------------------------------------------------------------ camera culling
# Hide every object and light the camera never sees during this shot's frames, so neither engine loads it.
# Test: the object's world bounding box against the camera frustum, sampled every few frames; an object counts as
# visible if any sample sees it (with a margin, so shadow casters and lights just off-frame stay).
def _frustum_planes():
    m = cam.matrix_world
    o = m.translation
    fwd = (m.to_3x3() @ Vector((0, 0, -1))).normalized()
    corners = [m @ c for c in cam_data.view_frame(scene=sc)]
    centre = o + fwd
    planes = [(fwd, fwd.dot(o))]   # near: in front of the camera
    for i in range(4):
        a, b = corners[i], corners[(i + 1) % 4]
        nrm = (a - o).cross(b - o).normalized()
        if nrm.dot(centre) - nrm.dot(o) < 0:
            nrm = -nrm
        planes.append((nrm, nrm.dot(o)))
    return planes


_bbox_cache = {}


def _coll_points(coll):
    """bbox corners (collection space) of everything a collection instances, nested instances included"""
    if coll.name in _bbox_cache:
        return _bbox_cache[coll.name]
    pts = []
    for ob in coll.all_objects:
        if ob.type == 'MESH':
            pts += [ob.matrix_world @ Vector(c) for c in ob.bound_box]
        elif ob.instance_type == 'COLLECTION' and ob.instance_collection:
            pts += [ob.matrix_world @ p for p in _coll_points(ob.instance_collection)]
    if pts:
        lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
        hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
        pts = [Vector((x, y, z)) for x in (lo.x, hi.x) for y in (lo.y, hi.y) for z in (lo.z, hi.z)]
    _bbox_cache[coll.name] = pts
    return pts


def _world_points(ob):
    if ob.type == 'MESH':
        return [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    if ob.instance_type == 'COLLECTION' and ob.instance_collection:
        return [ob.matrix_world @ p for p in _coll_points(ob.instance_collection)]
    return []


def _light_radius(ob):
    # distance at which the light falls below ~0.3 W/m² (sun: never culled)
    return math.sqrt(max(ob.data.energy, 1) / (4 * math.pi * 0.3))


CULL = S.get('cull', True) and not PREVIEW
if CULL:
    first, last = (RANGE if RANGE else (0, N - 1))
    step = max(1, (last - first) // 12)
    samples_f = sorted(set(list(range(first, last + 1, step)) + [last]))
    margin = S.get('cullMargin', 0.3 if TOON else 1.5)   # toon: only a thin band past the frame edge stays
    cands = [ob for ob in sc.objects if ob.type in ('MESH', 'LIGHT') or (ob.type == 'EMPTY' and ob.instance_type == 'COLLECTION' and ob.instance_collection)]
    cands = [ob for ob in cands if not (ob.type == 'LIGHT' and ob.data.type == 'SUN')]
    seen = set()
    for f in samples_f:
        sc.frame_set(f)
        planes = _frustum_planes()
        for ob in cands:
            if ob.name in seen:
                continue
            if ob.type == 'LIGHT':
                c, r = ob.matrix_world.translation, _light_radius(ob) + margin
                if all(n.dot(c) - d > -r for n, d in planes):
                    seen.add(ob.name)
                continue
            pts = _world_points(ob)
            if not pts or all(any(n.dot(p) - d > -margin for p in pts) for n, d in planes):
                seen.add(ob.name)
    hid = [ob for ob in cands if ob.name not in seen]
    for ob in hid:
        ob.hide_render = True
        ob.hide_viewport = True
    nl = sum(1 for ob in hid if ob.type == 'LIGHT')
    print(f'[shot] cull: hid {len(hid) - nl}/{sum(1 for o in cands if o.type != "LIGHT")} objects, {nl}/{sum(1 for o in cands if o.type == "LIGHT")} lights')
    sc.frame_set(first)

if '--count' in argv:   # scene budget: evaluated triangles (instances expanded) and lights
    dg = bpy.context.evaluated_depsgraph_get()
    tris = sum(len(oi.object.data.loop_triangles) if oi.object.data.loop_triangles else (oi.object.data.calc_loop_triangles() or len(oi.object.data.loop_triangles))
               for oi in dg.object_instances if oi.object.type == 'MESH')
    print(f'[shot] count: {tris:,} triangles, {sum(1 for oi in dg.object_instances if oi.object.type == "MESH"):,} mesh instances, '
          f'{sum(1 for o in sc.objects if o.type == "LIGHT")} lights')
    sys.exit(0)

# daylight city scenes: thousands of small emissive parts (lamps, signals) would each become a Cycles light and the
# light tree runs out of RAM. "emissiveLights": false keeps them glowing but stops sampling them as lights.
if ENGINE == 'cycles' and S.get('emissiveLights', True) is False:
    for m_ in bpy.data.materials:
        m_.cycles.emission_sampling = 'NONE'
    cy.use_light_tree = False
# ------------------------------------------------------------------ render
work = ROOT / 'renders' / '_blender' / (NAME + ('-draft' if DRAFT else ''))
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGBA' if sc.render.film_transparent else 'RGB'
t0 = time.time()
if LAYER == 'bg':
    for holder, _ in holders:
        for ch in [holder, *holder.children_recursive]:
            ch.hide_render = True
if PREVIEW or only:
    frames = only or sorted({0, N // 2, N - 1})
    d = work / ('preview' if PREVIEW else 'stills')
    d.mkdir(parents=True, exist_ok=True)
    for f in frames:
        sc.frame_set(f)
        sc.render.filepath = str(d / (f'{f:04d}.{LAYER}.png' if LAYER else f'{f:04d}.png'))
        bpy.ops.render.render(write_still=True)
        if FLAT:
            # composite onto the exact colour: a .jpg for previews, the .png itself for full-quality stills
            res = sc.render.resolution_percentage
            dst = Path(sc.render.filepath).with_suffix('.jpg' if PREVIEW else '.flat.png')
            subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', f'color=c={FLAT}:s={W * res // 100}x{H * res // 100}', '-i', sc.render.filepath,
                            '-filter_complex', '[0][1]overlay=format=auto', '-frames:v', '1', *(['-q:v', '2'] if PREVIEW else []), str(dst)], check=True)
            if not PREVIEW:
                dst.replace(sc.render.filepath)
                dst = Path(sc.render.filepath)
            print(f'[shot] {dst}')
        else:
            print(f'[shot] {sc.render.filepath}')
    print(f'[shot] {len(frames)} still(s) in {time.time() - t0:.1f} s ({(time.time() - t0) / len(frames):.1f} s each)')
    sys.exit(0)

# Resumable: frames already on disk are kept (a paused render picks up where it stopped). A changed spec or a
# changed render.py clears them.
frames_dir = work / 'frames'
stamp = __import__('hashlib').sha1(spec_path.read_bytes() + Path(__file__).read_bytes()).hexdigest()
stamp_file = frames_dir / '.spec'
if not stamp_file.exists() or stamp_file.read_text() != stamp:
    shutil.rmtree(frames_dir, ignore_errors=True)
frames_dir.mkdir(parents=True, exist_ok=True)
stamp_file.write_text(stamp)
for f in frames_dir.glob('*.png'):
    if f.stat().st_size == 0:  # cut off mid-write
        f.unlink()
pngs = sorted(frames_dir.glob('*.png'))
if pngs:
    pngs[-1].unlink()  # the last one may have been cut off mid-write: render it again
done = len(pngs) - 1 if pngs else 0
if done:
    print(f'[shot] resuming: {done}/{N} frames already rendered')
sc.render.filepath = str(frames_dir / '#####')
sc.render.use_overwrite = False
bpy.ops.render.render(animation=True)
took = time.time() - t0
dest = ROOT / 'renders' / '_draft' / f'{NAME}.mp4' if DRAFT else P(S.get('out', f'renders/_blender/{NAME}.mp4'))
dest.parent.mkdir(parents=True, exist_ok=True)
src = ['-framerate', str(FPS), '-start_number', str(sc.frame_start), '-i', str(frames_dir / '%05d.png')]
if FLAT:
    src = ['-f', 'lavfi', '-i', f'color=c={FLAT}:s={W}x{H}:r={FPS}', *src, '-filter_complex', '[0][1]overlay=format=auto:shortest=1']
if dest.suffix == '.webm':
    enc = ['-c:v', 'libvpx-vp9', '-pix_fmt', 'yuva420p', '-b:v', '0', '-crf', '18', '-row-mt', '1']
else:
    enc = ['-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-crf', '14', '-bf', '0', '-g', '15', '-keyint_min', '15', '-sc_threshold', '0', '-movflags', '+faststart']
subprocess.run(['ffmpeg', '-v', 'error', '-y', *src, *enc, str(dest)], check=True)
shutil.rmtree(frames_dir)
NR = sc.frame_end - sc.frame_start + 1
print(f'[shot] {NR - done} frames in {took:.0f} s ({took / max(1, NR - done):.1f} s/frame) -> {dest.relative_to(ROOT) if dest.is_relative_to(ROOT) else dest}')
