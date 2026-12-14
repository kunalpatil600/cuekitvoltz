"""A procedural high-bay warehouse (original, no brand marks), built in Blender's native z-up metres.

Aisles run along +Y (three.js -z: into the screen for a camera looking down -z). The main aisle is centred on x = 0
from y = 0 to y = LENGTH; a cross aisle with the drone dock lies at y < 0.

    { "script": "blender/props/warehouse.py", "anchor": "none",
      "args": { "mode": "night" | "dawn" | "day", "haze": 0.02, "dock": [0, -3], "ring": 30, "pulse": [frames, period] } }

Pallet loads and rack units are collection instances, so ~4000 boxes cost a few MB of VRAM.
"""
import math
import random
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
TEX = ROOT / 'assets/library/polyhaven/concrete_floor_worn_001/2k/textures'

BAY = 2.8          # beam span (two pallets)
NBAYS = 16
LENGTH = BAY * NBAYS
LEVELS = [0.0, 1.85, 3.6, 5.35, 7.1]   # pallet seats (0 = floor)
UPRIGHT_H = 8.7
ROW_D = 1.1        # rack depth
FLUE = 0.2         # gap between back-to-back rows
AISLE = 3.2
PITCH = AISLE + 2 * ROW_D + FLUE       # 5.6 m between aisle centres
UNITS = range(-6, 6)                     # unit centres at x = PITCH/2 + k*PITCH
ROOF_Z = 12.4
WALL_X = 35.0
Y0, Y1 = -13.0, LENGTH + 6.0


def col(h):
    h = h.lstrip('#')
    srgb = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def mat(name, color, rough=0.5, metal=0.0, coat=0.0, emit=None, power=0.0, alpha=1.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = col(color)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    b.inputs['Coat Weight'].default_value = coat
    if emit:
        b.inputs['Emission Color'].default_value = col(emit)
        b.inputs['Emission Strength'].default_value = power
    if alpha < 1:
        b.inputs['Alpha'].default_value = alpha
    return m


def nodes(m):
    return m.node_tree.nodes, m.node_tree.links, m.node_tree.nodes['Principled BSDF']


CARD = ROOT / 'assets/library/polyhaven/cardboard_box_01/1k/textures'


def cardboard(name, base, seed):
    """scanned cardboard (Poly Haven cardboard_box_01, CC0), box-projected in object space and tinted per variant"""
    m = mat(name, base, rough=0.86)
    n, l, b = nodes(m)
    tc = n.new('ShaderNodeTexCoord')
    mp = n.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (1.6, 1.6, 1.6)
    mp.inputs['Location'].default_value = (seed * 0.37, seed * 0.61, seed * 0.13)
    l.new(tc.outputs['Object'], mp.inputs['Vector'])

    def img(f, non_color=False):
        t = n.new('ShaderNodeTexImage')
        t.image = bpy.data.images.load(str(CARD / f), check_existing=True)
        if non_color:
            t.image.colorspace_settings.name = 'Non-Color'
        t.projection = 'BOX'
        t.projection_blend = 0.15
        l.new(mp.outputs['Vector'], t.inputs['Vector'])
        return t
    d = img('cardboard_box_01_diff_1k.jpg')
    tint = n.new('ShaderNodeMix'); tint.data_type = 'RGBA'; tint.blend_type = 'MULTIPLY'
    tint.inputs['Factor'].default_value = 1.0
    l.new(d.outputs['Color'], tint.inputs['A'])
    c = col(base)
    tint.inputs['B'].default_value = [min(1, x * 2.2) for x in c[:3]] + [1]
    l.new(tint.outputs['Result'], b.inputs['Base Color'])
    arm = img('cardboard_box_01_arm_1k.jpg', True)   # AO / roughness / metal packed in R / G / B
    sp = n.new('ShaderNodeSeparateColor')
    l.new(arm.outputs['Color'], sp.inputs['Color'])
    l.new(sp.outputs['Green'], b.inputs['Roughness'])
    return m


def label_mat():
    """white shipping label: text lines on top, a barcode below (procedural, on the face's UVs)"""
    m = mat('label', '#f3f1ea', rough=0.55)
    n, l, b = nodes(m)
    tc = n.new('ShaderNodeTexCoord')
    sep = n.new('ShaderNodeSeparateXYZ')
    l.new(tc.outputs['UV'], sep.inputs['Vector'])
    # barcode stripes: random black/white per 1/70 of the width, inside a box at the bottom
    mul = n.new('ShaderNodeMath'); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 70
    l.new(sep.outputs['X'], mul.inputs[0])
    fl = n.new('ShaderNodeMath'); fl.operation = 'FLOOR'
    l.new(mul.outputs[0], fl.inputs[0])
    wn = n.new('ShaderNodeTexWhiteNoise'); wn.noise_dimensions = '1D'
    l.new(fl.outputs[0], wn.inputs['W'])
    gt = n.new('ShaderNodeMath'); gt.operation = 'GREATER_THAN'; gt.inputs[1].default_value = 0.45
    l.new(wn.outputs['Value'], gt.inputs[0])

    def band(v, lo, hi):
        a = n.new('ShaderNodeMath'); a.operation = 'GREATER_THAN'; a.inputs[1].default_value = lo
        c = n.new('ShaderNodeMath'); c.operation = 'LESS_THAN'; c.inputs[1].default_value = hi
        l.new(v, a.inputs[0]); l.new(v, c.inputs[0])
        m_ = n.new('ShaderNodeMath'); m_.operation = 'MULTIPLY'
        l.new(a.outputs[0], m_.inputs[0]); l.new(c.outputs[0], m_.inputs[1])
        return m_.outputs[0]

    def times(a, b_):
        m_ = n.new('ShaderNodeMath'); m_.operation = 'MULTIPLY'
        l.new(a, m_.inputs[0]); l.new(b_, m_.inputs[1])
        return m_.outputs[0]

    bar = times(times(gt.outputs[0], band(sep.outputs['Y'], 0.1, 0.42)), band(sep.outputs['X'], 0.08, 0.92))
    # text lines: thin grey rows with ragged right ends
    rows = n.new('ShaderNodeMath'); rows.operation = 'MULTIPLY'; rows.inputs[1].default_value = 9
    l.new(sep.outputs['Y'], rows.inputs[0])
    fr = n.new('ShaderNodeMath'); fr.operation = 'FRACT'
    l.new(rows.outputs[0], fr.inputs[0])
    fl2 = n.new('ShaderNodeMath'); fl2.operation = 'FLOOR'
    l.new(rows.outputs[0], fl2.inputs[0])
    wn2 = n.new('ShaderNodeTexWhiteNoise'); wn2.noise_dimensions = '1D'
    l.new(fl2.outputs[0], wn2.inputs['W'])
    lim = n.new('ShaderNodeMath'); lim.operation = 'MULTIPLY_ADD'
    l.new(wn2.outputs['Value'], lim.inputs[0]); lim.inputs[1].default_value = 0.55; lim.inputs[2].default_value = 0.3
    short = n.new('ShaderNodeMath'); short.operation = 'LESS_THAN'
    l.new(sep.outputs['X'], short.inputs[0]); l.new(lim.outputs[0], short.inputs[1])
    txt = times(times(times(band(fr.outputs[0], 0.25, 0.62), band(sep.outputs['Y'], 0.52, 0.92)), short.outputs[0]), band(sep.outputs['X'], 0.08, 1.0))
    ink = n.new('ShaderNodeMath'); ink.operation = 'MAXIMUM'
    l.new(bar, ink.inputs[0])
    t2 = n.new('ShaderNodeMath'); t2.operation = 'MULTIPLY'; t2.inputs[1].default_value = 0.7
    l.new(txt, t2.inputs[0]); l.new(t2.outputs[0], ink.inputs[1])
    mix = n.new('ShaderNodeMix'); mix.data_type = 'RGBA'
    mix.inputs['A'].default_value = col('#f3f1ea'); mix.inputs['B'].default_value = col('#141414')
    l.new(ink.outputs[0], mix.inputs['Factor'])
    l.new(mix.outputs['Result'], b.inputs['Base Color'])
    return m


def stripes_mat(name, color, freq, rough=0.4, metal=0.35):
    """painted steel with a column of perforation slots (bands along z)"""
    m = mat(name, color, rough=rough, metal=metal)
    n, l, b = nodes(m)
    tc = n.new('ShaderNodeTexCoord')
    sep = n.new('ShaderNodeSeparateXYZ')
    l.new(tc.outputs['Object'], sep.inputs['Vector'])
    mul = n.new('ShaderNodeMath'); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = freq
    l.new(sep.outputs['Z'], mul.inputs[0])
    fr = n.new('ShaderNodeMath'); fr.operation = 'FRACT'
    l.new(mul.outputs[0], fr.inputs[0])
    gt = n.new('ShaderNodeMath'); gt.operation = 'GREATER_THAN'; gt.inputs[1].default_value = 0.62
    l.new(fr.outputs[0], gt.inputs[0])
    mix = n.new('ShaderNodeMix'); mix.data_type = 'RGBA'
    mix.inputs['A'].default_value = col(color); mix.inputs['B'].default_value = col('#0b0d12')
    l.new(gt.outputs[0], mix.inputs['Factor'])
    l.new(mix.outputs['Result'], b.inputs['Base Color'])
    return m


def corrugated(name, color):
    m = mat(name, color, rough=0.5, metal=0.6)
    n, l, b = nodes(m)
    tc = n.new('ShaderNodeTexCoord')
    w = n.new('ShaderNodeTexWave'); w.wave_type = 'BANDS'; w.bands_direction = 'X'
    w.inputs['Scale'].default_value = 0.0  # set below via mapping
    mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (4, 4, 4)
    l.new(tc.outputs['Object'], mp.inputs['Vector'])
    w.inputs['Scale'].default_value = 1
    l.new(mp.outputs['Vector'], w.inputs['Vector'])
    bump = n.new('ShaderNodeBump'); bump.inputs['Strength'].default_value = 0.4
    l.new(w.outputs['Fac'], bump.inputs['Height'])
    l.new(bump.outputs['Normal'], b.inputs['Normal'])
    return m


def floor_mat():
    m = mat('floor', '#8a8a86', rough=0.3)
    n, l, b = nodes(m)
    tc = n.new('ShaderNodeTexCoord')
    mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (0.22, 0.22, 0.22)
    l.new(tc.outputs['Object'], mp.inputs['Vector'])

    def img(f, non_color):
        t = n.new('ShaderNodeTexImage')
        t.image = bpy.data.images.load(str(TEX / f))
        if non_color:
            t.image.colorspace_settings.name = 'Non-Color'
        l.new(mp.outputs['Vector'], t.inputs['Vector'])
        return t
    d = img('concrete_floor_worn_001_diff_2k.jpg', False)
    r = img('concrete_floor_worn_001_rough_2k.jpg', True)
    nm = img('concrete_floor_worn_001_nor_gl_2k.jpg', True)
    # grey it down a touch and add a large-scale wet/polished variation, so lights streak across it
    hsv = n.new('ShaderNodeHueSaturation'); hsv.inputs['Saturation'].default_value = 0.4; hsv.inputs['Value'].default_value = 0.75
    l.new(d.outputs['Color'], hsv.inputs['Color'])
    l.new(hsv.outputs['Color'], b.inputs['Base Color'])
    big = n.new('ShaderNodeTexNoise'); big.inputs['Scale'].default_value = 0.06; big.inputs['Detail'].default_value = 3
    l.new(tc.outputs['Object'], big.inputs['Vector'])
    mr = n.new('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = 0.35; mr.inputs['From Max'].default_value = 0.65
    mr.inputs['To Min'].default_value = 0.05; mr.inputs['To Max'].default_value = 0.45
    l.new(big.outputs['Fac'], mr.inputs['Value'])
    rm = n.new('ShaderNodeMath'); rm.operation = 'MULTIPLY'
    l.new(r.outputs['Color'], rm.inputs[0]); l.new(mr.outputs['Result'], rm.inputs[1])
    ra = n.new('ShaderNodeMath'); ra.operation = 'ADD'; ra.inputs[1].default_value = 0.04
    l.new(rm.outputs[0], ra.inputs[0])
    l.new(ra.outputs[0], b.inputs['Roughness'])
    nmap = n.new('ShaderNodeNormalMap'); nmap.inputs['Strength'].default_value = 0.35
    l.new(nm.outputs['Color'], nmap.inputs['Color'])
    l.new(nmap.outputs['Normal'], b.inputs['Normal'])
    return m


# ------------------------------------------------------------------ bmesh helpers
def add_box(bm, center, size, mi, rz=0.0, bevel=0.0, uvs=False):
    """axis-aligned box (rotated rz about z) appended to bm; returns its faces"""
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res['verts']
    m = Matrix.Translation(Vector(center)) @ Matrix.Rotation(rz, 4, 'Z') @ Matrix.Diagonal((*size, 1))
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    faces = list({f for v in verts for f in v.link_faces})
    if bevel > 0:
        edges = list({e for v in verts for e in v.link_edges})
        out = bmesh.ops.bevel(bm, geom=verts + edges, offset=bevel, segments=1, affect='EDGES', profile=0.5)
        faces = list({f for f in faces if f.is_valid} | set(out['faces']))
    for f in faces:
        f.material_index = mi
        f.smooth = bevel > 0
    return faces


def add_quad(bm, corners, mi, uv_layer):
    vs = [bm.verts.new(c) for c in corners]
    f = bm.faces.new(vs)
    f.material_index = mi
    for loop, uv in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop[uv_layer].uv = uv
    return f


def mesh_object(name, bm, mats, coll):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in mats:
        me.materials.append(m)
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def instancer(name, coll_src, loc, rz, coll_dst):
    e = bpy.data.objects.new(name, None)
    e.instance_type = 'COLLECTION'
    e.instance_collection = coll_src
    e.location = loc
    e.rotation_euler = (0, 0, rz)
    coll_dst.objects.link(e)
    return e


# ------------------------------------------------------------------ pallet loads
BOX_BEVEL = 0.004
WRAP_CHANCE = 0.3   # shrink-wrapped loads (EEVEE renders the alpha film as a grey block, so shots there set 0)


def pallet_load(i, rng, M):
    """one pallet with a stack of boxes; labels face -x (the aisle for a row on the +x side of it)"""
    coll = bpy.data.collections.new(f'load{i}')
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new('UVMap')
    PX, PY = 1.2, 1.0   # pallet: depth (x) × width (y)
    # wooden pallet: 3 runners, 3 blocks high, 5 top boards
    for y in (-0.44, 0.0, 0.44):
        add_box(bm, (0, y, 0.05), (PX, 0.1, 0.1), M['wood'])
    for x in (-0.53, -0.18, 0.18, 0.53):
        add_box(bm, (x, 0, 0.122), (0.13, PY, 0.022), M['wood'])
    if i == 0:
        return coll, mesh_object(f'load{i}', bm, list(M['list']), coll)  # empty pallet
    kind = i % 4
    bx, by, bz = [(0.39, 0.32, 0.3), (0.58, 0.48, 0.42), (0.29, 0.24, 0.24), (0.4, 0.5, 0.36)][kind]
    nx, ny = max(1, int(PX // bx)), max(1, int(PY // by))
    layers = rng.randint(2, max(2, int(1.3 // bz)))
    z0 = 0.134
    card = [M['card0'], M['card1'], M['card2']]
    cm = card[rng.randrange(3)]
    wrap = rng.random() < WRAP_CHANCE
    for layer in range(layers):
        for ix in range(nx):
            for iy in range(ny):
                if layer == layers - 1 and rng.random() < 0.25:
                    continue
                cx = -PX / 2 + bx * (ix + 0.5) + (PX - nx * bx) / 2 + rng.uniform(-0.01, 0.01)
                cy = -PY / 2 + by * (iy + 0.5) + (PY - ny * by) / 2 + rng.uniform(-0.01, 0.01)
                cz = z0 + bz * (layer + 0.5)
                s = (bx - 0.008, by - 0.008, bz - 0.004)
                rz = rng.uniform(-0.025, 0.025)
                m = cm if rng.random() < 0.8 else card[rng.randrange(3)]
                add_box(bm, (cx, cy, cz), s, m, rz=rz, bevel=BOX_BEVEL)
                if layer == layers - 1 or rng.random() < 0.15:
                    add_box(bm, (cx, cy, cz + s[2] / 2 + 0.0008), (s[0] * 1.002, 0.05, 0.0016), M['tape'], rz=rz)
                if ix == 0 and rng.random() < 0.7:
                    # label on the -x face
                    lw, lh = min(0.16, s[1] * 0.6), min(0.11, s[2] * 0.5)
                    x = cx - s[0] / 2 - 0.0015
                    ly, lz = cy + rng.uniform(-0.03, 0.03), cz + rng.uniform(-0.04, 0.02)
                    add_quad(bm, [(x, ly + lw / 2, lz - lh / 2), (x, ly - lw / 2, lz - lh / 2), (x, ly - lw / 2, lz + lh / 2), (x, ly + lw / 2, lz + lh / 2)], M['label'], uv)
    if wrap:
        top = z0 + bz * layers
        add_box(bm, (0, 0, (z0 + top) / 2 + 0.01), (PX + 0.012, PY + 0.012, top - z0 + 0.03), M['wrap'], bevel=0.02)
    return coll, mesh_object(f'load{i}', bm, list(M['list']), coll)


# ------------------------------------------------------------------ rack unit (two back-to-back rows)
def rack_unit(name, rng, loads, M, nb=NBAYS):
    coll = bpy.data.collections.new(name)
    bm = bmesh.new()
    xs = {  # (front x, back x) per row; row -1 faces the -x aisle, row +1 the +x aisle
        -1: (-(FLUE / 2 + ROW_D), -FLUE / 2),
        1: (FLUE / 2 + ROW_D, FLUE / 2),
    }
    for side, (fx, bx) in xs.items():
        for b in range(nb + 1):
            y = b * BAY
            for x in (fx, bx):
                add_box(bm, (x - 0.04 * side * (1 if x == fx else -1), y, UPRIGHT_H / 2), (0.08, 0.09, UPRIGHT_H), M['blue'])
            # frame bracing between front and back post: zig-zag diagonals + a foot plate
            depth = abs(fx - bx) - 0.16
            cx = (fx + bx) / 2
            zs = [0.15 + k * 1.15 for k in range(8)]
            for k in range(len(zs) - 1):
                z0, z1 = zs[k], zs[k + 1]
                ang = math.atan2(z1 - z0, depth) * (1 if k % 2 else -1)
                ln = math.hypot(depth, z1 - z0)
                me = Matrix.Translation((cx, y, (z0 + z1) / 2)) @ Matrix.Rotation(ang, 4, 'Y') @ Matrix.Diagonal((ln, 0.03, 0.03, 1))
                res = bmesh.ops.create_cube(bm, size=1.0)
                bmesh.ops.transform(bm, matrix=me, verts=res['verts'])
                for f in {f for v in res['verts'] for f in v.link_faces}:
                    f.material_index = M['steel']
        # beams: orange step beams at each seat level (front and back)
        for z in LEVELS[1:]:
            for x in (fx, bx):
                add_box(bm, (x - 0.07 * side * (1 if x == fx else -1), nb * BAY / 2, z - 0.06), (0.05, nb * BAY, 0.12), M['orange'], bevel=0.006)
    mesh_object(f'{name}_steel', bm, list(M['list']), coll)
    # pallet loads in every slot (a few empty)
    for side, (fx, bx) in xs.items():
        cx = (fx + bx) / 2
        for b in range(nb):
            for lv, z in enumerate(LEVELS):
                for k in (0.72, 2.08):
                    r = rng.random()
                    if r < 0.07:
                        continue
                    li = 0 if r < 0.1 else rng.randrange(1, len(loads))
                    # labels face the aisle: load faces -x natively
                    rz = 0 if side == -1 else math.pi
                    instancer(f'{name}_p', loads[li], (cx, b * BAY + k, z + (0.0 if lv == 0 else 0.005)), rz + rng.uniform(-0.02, 0.02), coll)
    return coll


# ------------------------------------------------------------------ building
def build(args=None):
    args = args or {}
    rng = random.Random(args.get('seed', 7))
    mode = args.get('mode', 'night')
    sc = bpy.context.scene
    top = []

    M = {}
    mats = [
        ('wood', mat('wood', '#9c7a52', rough=0.85)),
        ('card0', cardboard('card0', '#b88a57', 1.3)),
        ('card1', cardboard('card1', '#a97c4c', 4.1)),
        ('card2', cardboard('card2', '#c49a68', 7.7)),
        ('tape', mat('tape', '#c29a64', rough=0.25, coat=0.4)),
        ('label', label_mat()),
        ('wrap', mat('wrap', '#dfe3e6', rough=0.12, coat=0.5, alpha=args.get('wrapAlpha', 0.38))),
        ('blue', stripes_mat('blue', '#1d4f9a', 18)),
        ('orange', mat('orange', '#e0561b', rough=0.32, metal=0.2, coat=0.3)),
        ('steel', mat('steel', '#9aa0a6', rough=0.35, metal=0.9)),
    ]
    M['list'] = [m for _, m in mats]
    for i, (k, _) in enumerate(mats):
        M[k] = i

    global BOX_BEVEL, WRAP_CHANCE
    BOX_BEVEL = args.get('boxBevel', 0.004)
    WRAP_CHANCE = args.get('wrapChance', 0.3 if sc.render.engine == 'CYCLES' else 0.0)
    loads = [pallet_load(i, rng, M)[0] for i in range(9)]
    # racks come in 4-bay segments (11.2 m), so render.py's camera culling can drop the ones a shot never sees
    SEG = 4
    segs = [rack_unit(f'seg{c}', rng, loads, M, nb=SEG) for c in 'ABCD']
    for k in (range(*args['units']) if 'units' in args else UNITS):   # 'units': [first, stop] to drop rack rows by hand
        x = PITCH / 2 + k * PITCH
        for j in range(NBAYS // SEG):
            top.append(instancer(f'rack{k}_{j}', segs[(k * 3 + j) % 4], (x, j * SEG * BAY, 0), 0, sc.collection))

    # floor + paint lines
    bm = bmesh.new()
    add_box(bm, (0, (Y0 + Y1) / 2, -0.05), (2 * WALL_X, Y1 - Y0, 0.1), 0)
    floor = mesh_object('wh_floor', bm, [floor_mat()], sc.collection)
    top.append(floor)
    paint = mat('paint', '#d6a419', rough=0.45)
    bm = bmesh.new()
    for k in list(UNITS) + [UNITS[-1] + 1]:
        xc = k * PITCH  # aisle centres
        for s in (-1, 1):
            add_box(bm, (xc + s * (AISLE / 2 - 0.12), LENGTH / 2, 0.001), (0.1, LENGTH, 0.002), 0)
    add_box(bm, (0, -0.6, 0.001), (2 * WALL_X - 2, 0.1, 0.002), 0)
    top.append(mesh_object('wh_paint', bm, [paint], sc.collection))

    # shell: walls, roof with skylight strips over the aisles, trusses, high-bay lamps
    wall = corrugated('wall', '#5b6066')
    roofm = mat('roof', '#2a2d31', rough=0.7, metal=0.3)
    bm = bmesh.new()
    H = ROOF_Z + 0.4
    add_box(bm, (-WALL_X, (Y0 + Y1) / 2, H / 2), (0.3, Y1 - Y0, H), 0)
    add_box(bm, (WALL_X, (Y0 + Y1) / 2, H / 2), (0.3, Y1 - Y0, H), 0)
    add_box(bm, (0, Y0, H / 2), (2 * WALL_X, 0.3, H), 0)
    # far wall with tall windows over every aisle (dawn sun comes straight down the aisles through them)
    WIN_W, WIN_Z0, WIN_Z1 = 2.6, 6.5, 11.6
    add_box(bm, (0, Y1, WIN_Z0 / 2), (2 * WALL_X, 0.3, WIN_Z0), 0)
    add_box(bm, (0, Y1, (WIN_Z1 + H) / 2), (2 * WALL_X, 0.3, H - WIN_Z1), 0)
    wc = [k * PITCH for k in list(UNITS) + [UNITS[-1] + 1]]
    xs = [-WALL_X] + [v for c in wc for v in (c - WIN_W / 2, c + WIN_W / 2)] + [WALL_X]
    for a, b in zip(xs[0::2], xs[1::2]):
        add_box(bm, ((a + b) / 2, Y1, (WIN_Z0 + WIN_Z1) / 2), (b - a, 0.3, WIN_Z1 - WIN_Z0), 0)
    for c in wc:   # mullions
        for dx in (-WIN_W / 6, WIN_W / 6):
            add_box(bm, (c + dx, Y1, (WIN_Z0 + WIN_Z1) / 2), (0.08, 0.32, WIN_Z1 - WIN_Z0), 0)
        add_box(bm, (c, Y1, (WIN_Z0 + WIN_Z1) / 2), (WIN_W, 0.32, 0.08), 0)
    top.append(mesh_object('wh_walls', bm, [wall], sc.collection))
    bm = bmesh.new()
    SKY_W, SKY_LEN, SKY_GAP = 1.6, 4.0, 4.4   # skylight panels over each aisle
    centres = [k * PITCH for k in list(UNITS) + [UNITS[-1] + 1]]
    edges = [-WALL_X]
    for c in centres:
        edges += [c - SKY_W / 2, c + SKY_W / 2]
    edges.append(WALL_X)
    for a, b in zip(edges[0::2], edges[1::2]):
        add_box(bm, ((a + b) / 2, (Y0 + Y1) / 2, ROOF_Z + 0.15), (b - a, Y1 - Y0, 0.3), 0)
    for c in centres:   # solid stretches between the glass panels
        y = Y0
        while y < Y1:
            seg = SKY_GAP
            add_box(bm, (c, y + seg / 2, ROOF_Z + 0.15), (SKY_W + 0.02, seg, 0.3), 0)
            y += seg + SKY_LEN
    for y in range(int(Y0) + 2, int(Y1), 8):   # trusses
        add_box(bm, (0, y, ROOF_Z - 0.5), (2 * WALL_X, 0.18, 0.7), 0)
    top.append(mesh_object('wh_roof', bm, [roofm], sc.collection))

    lamp_power = {'night': 0.0, 'dawn': 0.0, 'day': 40.0}[mode] if 'lamps' not in args else args['lamps']
    housing = mat('lamp_housing', '#3a3d42', rough=0.4, metal=0.8)
    glow = mat('lamp', '#202020', rough=0.3, emit='#fff4e2', power=lamp_power)
    bm = bmesh.new()
    for c in centres:
        for y in range(2, int(LENGTH), 6):
            add_box(bm, (c, y + 0.0, 10.7), (0.5, 0.5, 0.3), 0, bevel=0.03)
            add_box(bm, (c, y + 0.0, 10.54), (0.42, 0.42, 0.02), 1)
    top.append(mesh_object('wh_lamps', bm, [housing, glow], sc.collection))
    # real lights under the lamps: EEVEE does not light the scene from emissive meshes (Cycles does, so it only
    # gets them when asked). One light each, so render.py's camera culling keeps only the ones near the shot.
    if lamp_power > 0 and args.get('lampLights', sc.render.engine != 'CYCLES'):
        for c in centres:
            for y in range(2, int(LENGTH), 6):
                ld = bpy.data.lights.new('lamp', 'AREA')
                ld.energy = lamp_power * args.get('lampWatts', 9)
                ld.size = 0.42
                ld.color = col('#fff1dc')[:3]
                ld.use_shadow = args.get('lampShadows', False)   # shadows on ~30 lamps cost ~8 s/frame in EEVEE; they hang over the aisles anyway
                lo = bpy.data.objects.new('lamp', ld)
                lo.location = (c, y, 10.52)   # area lights point down (-Z) by default
                sc.collection.objects.link(lo)
                top.append(lo)

    # empty pallet stacks and a few loads in the cross aisle (life)
    for (x, y, n) in [(-9.5, -7.5, 6), (-8.2, -7.6, 4), (11.0, -8.5, 7), (17.5, -6.0, 3)]:
        for j in range(n):
            top.append(instancer('stack', loads[0], (x, y, j * 0.144), rng.uniform(-0.05, 0.05), sc.collection))
    for (x, y) in [(6.5, -5.0), (7.8, -5.1), (-14, -4.5)]:
        top.append(instancer('floorload', loads[rng.randrange(1, 9)], (x, y, 0), rng.uniform(-0.1, 0.1), sc.collection))

    # CC0 props from Poly Haven for life in the cross aisle (hand truck, barrels, a ladder against the wall)
    PH = ROOT / 'assets/library/polyhaven'
    for slug, at, rz, n_ in [('hand_truck', (3.4, -4.6, 0), 0.6, 1), ('Barrel_02', (-6.2, -9.8, 0), 0, 1), ('Barrel_02', (-5.6, -10.3, 0), 1.2, 1),
                             ('ladder_sectioned_01', (12.5, -12.4, 0), 0, 1)]:
        f = PH / slug / '1k' / f'{slug}_1k.gltf'
        if not f.exists():
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(f))
        root = bpy.data.objects.new(f'ph_{slug}', None)
        sc.collection.objects.link(root)
        before.add(root)
        for o in set(bpy.data.objects) - before - {root}:
            if o.parent is None:
                o.parent = root
        root.location = at
        root.rotation_euler = (0, 0, rz)
        top.append(root)

    # dock: a graphite pad with an accent ring and a painted landing square
    dx, dy = args.get('dock', [0, -3])
    pad = mat('pad', '#1e2024', rough=0.35, coat=0.6)
    padtop = mat('padtop', '#121316', rough=0.6)
    ring = mat('ring', '#101010', rough=0.3, emit=args.get('ringColor', '#ff7a1f'), power=args.get('ring', 25))
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.62, depth=0.09, location=(dx, dy, 0.045))
    p = bpy.context.active_object; p.name = 'dock'
    bev = p.modifiers.new('b', 'BEVEL'); bev.width = 0.02; bev.segments = 3
    for f in p.data.polygons:
        f.use_smooth = True
    p.data.materials.append(pad)
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.5, depth=0.01, location=(dx, dy, 0.091))
    t = bpy.context.active_object; t.name = 'dock_top'; t.data.materials.append(padtop)
    bpy.ops.mesh.primitive_torus_add(major_radius=0.55, minor_radius=0.008, major_segments=96, minor_segments=8, location=(dx, dy, 0.092))
    r = bpy.context.active_object; r.name = 'dock_ring'; r.data.materials.append(ring)
    bm = bmesh.new()
    for s in (-1, 1):
        add_box(bm, (dx + s * 1.0, dy, 0.0012), (0.08, 2.08, 0.002), 0)
        add_box(bm, (dx, dy + s * 1.0, 0.0012), (2.08, 0.08, 0.002), 0)
    top += [p, t, r, mesh_object('dock_square', bm, [mat('dockpaint', '#c86a1e', rough=0.5)], sc.collection)]
    pulse = args.get('pulse')
    if pulse:   # [frames, period]: the ring breathes like a charging light
        b = ring.node_tree.nodes['Principled BSDF'].inputs['Emission Strength']
        base = args.get('ring', 25)
        for f in range(0, pulse[0] + 1, 2):
            b.default_value = base * (0.35 + 0.65 * (0.5 + 0.5 * math.cos(2 * math.pi * f / pulse[1])))
            b.keyframe_insert('default_value', frame=f)

    # light
    if mode == 'night':
        sun = args.get('sun', {'power': 0.6, 'color': '#8fb4ff', 'dir': [-0.25, -0.35]})
    elif mode == 'dawn':
        sun = args.get('sun', {'power': 6.0, 'color': '#ffb36b', 'dir': [-0.35, -0.55]})
    else:
        sun = args.get('sun', {'power': 4.0, 'color': '#fff1dc', 'dir': [-0.2, -0.3]})
    if sun:
        sd = bpy.data.lights.new('sun', 'SUN')
        sd.energy = sun['power']
        sd.color = col(sun['color'])[:3]
        sd.angle = math.radians(0.6)
        so = bpy.data.objects.new('sun', sd)
        sc.collection.objects.link(so)
        d = Vector((sun['dir'][0], sun['dir'][1], sun['dir'][2] if len(sun['dir']) > 2 else -1)).normalized()
        so.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        top.append(so)
    for i, L in enumerate(args.get('lights', [])):   # extra practicals in Blender coords
        ld = bpy.data.lights.new(f'wl{i}', L.get('type', 'POINT'))
        ld.energy = L['power']
        ld.color = col(L.get('color', '#ffffff'))[:3]
        if L.get('type') == 'AREA':
            ld.size = L.get('size', 1)
        if L.get('type') == 'SPOT':
            ld.spot_size = math.radians(L.get('angle', 40))
            ld.spot_blend = L.get('blend', 0.4)
            ld.shadow_soft_size = L.get('radius', 0.5)
        lo = bpy.data.objects.new(f'wl{i}', ld)
        lo.location = L['at']
        if 'aim' in L:
            lo.rotation_euler = (Vector(L['aim']) - Vector(L['at'])).to_track_quat('-Z', 'Y').to_euler()
        sc.collection.objects.link(lo)
        top.append(lo)

    # haze: one volume box filling the hall (forward-scattering, so shafts glow toward the light)
    hz = args.get('haze', 0.015)
    if hz:
        bm = bmesh.new()
        add_box(bm, (0, (Y0 + Y1) / 2, ROOF_Z / 2), (2 * WALL_X - 0.4, Y1 - Y0 - 0.4, ROOF_Z - 0.05), 0)
        vm = bpy.data.materials.new('haze')
        vm.use_nodes = True
        n = vm.node_tree.nodes
        n.remove(n['Principled BSDF'])
        v = n.new('ShaderNodeVolumePrincipled')
        v.inputs['Density'].default_value = hz
        v.inputs['Anisotropy'].default_value = args.get('aniso', 0.55)
        v.inputs['Color'].default_value = col(args.get('hazeColor', '#ffffff'))
        vm.node_tree.links.new(v.outputs['Volume'], n['Material Output'].inputs['Volume'])
        top.append(mesh_object('haze', bm, [vm], sc.collection))
    return top
