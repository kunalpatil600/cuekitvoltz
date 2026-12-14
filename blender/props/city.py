"""A real street, rebuilt: OpenStreetMap layout (ODbL) + procedural buildings, trees and street furniture.

    { "script": "blender/props/city.py", "anchor": "none",
      "args": { "osm": "src/videos/city-demo/osm.json", "origin": [21.18294, 72.78402], "rotate": -9.53 } }

Blender coordinates (x east along the road, y north, z up; metres). `rotate` turns the map so the main road runs
along +x. The road cross-section, building heights and styles come from the reference video (OSM has footprints but
almost no heights here). Static things only: no vehicles or people.

Detail budget (EEVEE, 4 GB GPU): near buildings get real geometry (slabs, balconies, glass, piers); far buildings are
extruded blocks with a procedural window shader. Trees are leaf-card canopies shared between instances.
"""
import json
import math
import random
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
AC = ROOT / 'assets/library/ambientcg'
R = random.Random(7)

LEAF_DENSITY = 1.0
LEAF_SIZE = 1.0      # leaf-cluster size multiplier (smaller + denser = finer foliage)
TWIGS = 0            # thin twigs per branch tip (spring / bare-ish trees)   # spring/sparse canopies: < 1
HAZE = {'color': (0.72, 0.80, 0.90), 'dist': 1500.0, 'max': 0.7, 'strength': 1.0}


# ------------------------------------------------------------------ colour + materials
def lin(h):
    h = h.lstrip('#')
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c)


def _haze(m, shader_out):
    """distance haze: mix the surface toward the sky colour with camera distance (works in EEVEE and Cycles)."""
    nt = m.node_tree
    N, L = nt.nodes, nt.links
    cam = N.new('ShaderNodeCameraData')
    a = N.new('ShaderNodeMath'); a.operation = 'MULTIPLY'; a.inputs[1].default_value = -1.0 / HAZE['dist']
    e = N.new('ShaderNodeMath'); e.operation = 'EXPONENT'
    f = N.new('ShaderNodeMath'); f.operation = 'MULTIPLY_ADD'; f.inputs[1].default_value = -HAZE['max']; f.inputs[2].default_value = HAZE['max']
    L.new(cam.outputs['View Distance'], a.inputs[0]); L.new(a.outputs[0], e.inputs[0]); L.new(e.outputs[0], f.inputs[0])
    em = N.new('ShaderNodeEmission'); em.inputs['Color'].default_value = (*HAZE['color'], 1); em.inputs['Strength'].default_value = HAZE['strength']
    mx = N.new('ShaderNodeMixShader')
    L.new(f.outputs[0], mx.inputs[0]); L.new(shader_out, mx.inputs[1]); L.new(em.outputs[0], mx.inputs[2])
    return mx.outputs[0]


def _out(m, shader_out, alpha=None):
    nt = m.node_tree
    o = nt.nodes.new('ShaderNodeOutputMaterial')
    s = _haze(m, shader_out)
    if alpha is not None:
        tr = nt.nodes.new('ShaderNodeBsdfTransparent')
        mx = nt.nodes.new('ShaderNodeMixShader')
        nt.links.new(alpha, mx.inputs[0]); nt.links.new(tr.outputs[0], mx.inputs[1]); nt.links.new(s, mx.inputs[2])
        s = mx.outputs[0]
    nt.links.new(s, o.inputs['Surface'])


MATS = {}



GRIME = 0.0          # global weathering for walls (0 = clean); per-material `grime=` overrides


def _grime(m, b, amount):
    """weathering on the Base Color of Principled `b`: dark street-level band (splash/soot) + vertical rain streaks
    + broad blotches, all from object coordinates (meshes sit at the world origin, so z = height above the street)"""
    nt = m.node_tree; N, L = nt.nodes, nt.links
    sock = b.inputs['Base Color']
    if sock.is_linked:
        src = sock.links[0].from_socket
    else:
        rgb = N.new('ShaderNodeRGB'); rgb.outputs[0].default_value = sock.default_value; src = rgb.outputs[0]
    tc = N.new('ShaderNodeTexCoord'); sep = N.new('ShaderNodeSeparateXYZ'); L.new(tc.outputs['Object'], sep.inputs[0])
    band = N.new('ShaderNodeMapRange'); L.new(sep.outputs[2], band.inputs[0])
    band.inputs[1].default_value = 0.0; band.inputs[2].default_value = 4.5; band.inputs[3].default_value = 1.0; band.inputs[4].default_value = 0.0
    mp = N.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1.6, 1.6, 0.08); L.new(tc.outputs['Object'], mp.inputs['Vector'])
    streak = N.new('ShaderNodeTexNoise'); streak.inputs['Scale'].default_value = 1.0; streak.inputs['Detail'].default_value = 4
    L.new(mp.outputs[0], streak.inputs['Vector'])
    sr = N.new('ShaderNodeMapRange'); L.new(streak.outputs['Fac'], sr.inputs[0]); sr.inputs[1].default_value = 0.5; sr.inputs[2].default_value = 0.75
    blot = N.new('ShaderNodeTexNoise'); blot.inputs['Scale'].default_value = 0.15; blot.inputs['Detail'].default_value = 6
    L.new(tc.outputs['Object'], blot.inputs['Vector'])
    br = N.new('ShaderNodeMapRange'); L.new(blot.outputs['Fac'], br.inputs[0]); br.inputs[1].default_value = 0.45; br.inputs[2].default_value = 0.7
    a1 = N.new('ShaderNodeMath'); a1.operation = 'MULTIPLY'; a1.inputs[1].default_value = 0.55; L.new(band.outputs[0], a1.inputs[0])
    a2 = N.new('ShaderNodeMath'); a2.operation = 'MULTIPLY_ADD'; a2.inputs[1].default_value = 0.35; L.new(sr.outputs[0], a2.inputs[0]); L.new(a1.outputs[0], a2.inputs[2])
    a3 = N.new('ShaderNodeMath'); a3.operation = 'MULTIPLY_ADD'; a3.inputs[1].default_value = 0.3; L.new(br.outputs[0], a3.inputs[0]); L.new(a2.outputs[0], a3.inputs[2])
    f = N.new('ShaderNodeMath'); f.operation = 'MULTIPLY'; f.use_clamp = True; f.inputs[1].default_value = amount; L.new(a3.outputs[0], f.inputs[0])
    mx = N.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'
    L.new(f.outputs[0], mx.inputs[0]); L.new(src, mx.inputs[6]); mx.inputs[7].default_value = (*lin('#4a4038'), 1)
    L.new(mx.outputs[2], sock)
    rr = N.new('ShaderNodeMath'); rr.operation = 'MULTIPLY_ADD'; rr.inputs[1].default_value = 0.25; rr.use_clamp = True
    L.new(f.outputs[0], rr.inputs[0]); rr.inputs[2].default_value = b.inputs['Roughness'].default_value
    if not b.inputs['Roughness'].is_linked:
        L.new(rr.outputs[0], b.inputs['Roughness'])


def mat(name, col='#cccccc', rough=0.6, metal=0.0, tex=None, scale=2.0, tint=None, bump=0.0, emit=None, transmit=0.0, coat=0.0, gain=1.0, grime=None):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes, nt.links
    b = N.new('ShaderNodeBsdfPrincipled')
    b.inputs['Base Color'].default_value = (*lin(col), 1)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    if transmit:
        b.inputs['Transmission Weight'].default_value = transmit
    if coat:
        b.inputs['Coat Weight'].default_value = coat
    if emit:
        b.inputs['Emission Color'].default_value = (*lin(emit[0]), 1)
        b.inputs['Emission Strength'].default_value = emit[1]
    if tex:
        tc = N.new('ShaderNodeTexCoord')
        mp = N.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / scale,) * 3
        L.new(tc.outputs['Object'], mp.inputs['Vector'])

        def img(kind, colour=False):
            p = next(iter(sorted((AC / tex).glob(f'*_{kind}.jpg'))), None)
            if not p:
                return None
            t = N.new('ShaderNodeTexImage')
            t.image = bpy.data.images.load(str(p), check_existing=True)
            if not colour:
                t.image.colorspace_settings.name = 'Non-Color'
            t.projection = 'BOX'; t.projection_blend = 0.25
            L.new(mp.outputs['Vector'], t.inputs['Vector'])
            return t
        c = img('Color', True)
        if c:
            if tint:
                mx = N.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'
                mx.inputs[0].default_value = 1.0
                L.new(c.outputs['Color'], mx.inputs[6]); mx.inputs[7].default_value = (*[v * gain for v in lin(tint)], 1)   # gain > 1 lifts a dark map
                L.new(mx.outputs[2], b.inputs['Base Color'])
            else:
                L.new(c.outputs['Color'], b.inputs['Base Color'])
        r = img('Roughness')
        if r:
            L.new(r.outputs['Color'], b.inputs['Roughness'])
        n = img('NormalGL')
        if n:
            nm = N.new('ShaderNodeNormalMap'); nm.inputs['Strength'].default_value = 0.8
            L.new(n.outputs['Color'], nm.inputs['Color']); L.new(nm.outputs['Normal'], b.inputs['Normal'])
    elif bump:
        tc = N.new('ShaderNodeTexCoord')
        nz = N.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 3.0; nz.inputs['Detail'].default_value = 8
        L.new(tc.outputs['Object'], nz.inputs['Vector'])
        bp = N.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = bump
        L.new(nz.outputs['Fac'], bp.inputs['Height']); L.new(bp.outputs['Normal'], b.inputs['Normal'])
    g = GRIME if grime is None and tex else (grime or 0)
    if g:
        _grime(m, b, g)
    _out(m, b.outputs[0])
    MATS[name] = m
    return m


def mat_windows(name, wall, glass='#3d4a55', floor_h=3.1, bay=3.4, fz=(0.32, 0.86), fx=(0.18, 0.82), metal=0.0, glass_rough=0.15):
    """far buildings: a window grid from object coordinates (floors x bays), no geometry. fz/fx = the glass share of
    each floor / bay (curtain walls: wide shares); metal + glass_rough set the glass reflection."""
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear(); N, L = nt.nodes, nt.links
    tc = N.new('ShaderNodeTexCoord'); sep = N.new('ShaderNodeSeparateXYZ'); L.new(tc.outputs['Object'], sep.inputs[0])

    def frac_band(src, period, lo, hi):
        d = N.new('ShaderNodeMath'); d.operation = 'DIVIDE'; d.inputs[1].default_value = period; L.new(src, d.inputs[0])
        fr = N.new('ShaderNodeMath'); fr.operation = 'FRACT'; L.new(d.outputs[0], fr.inputs[0])
        a = N.new('ShaderNodeMath'); a.operation = 'GREATER_THAN'; a.inputs[1].default_value = lo; L.new(fr.outputs[0], a.inputs[0])
        b_ = N.new('ShaderNodeMath'); b_.operation = 'LESS_THAN'; b_.inputs[1].default_value = hi; L.new(fr.outputs[0], b_.inputs[0])
        mm = N.new('ShaderNodeMath'); mm.operation = 'MULTIPLY'; L.new(a.outputs[0], mm.inputs[0]); L.new(b_.outputs[0], mm.inputs[1])
        return mm.outputs[0]
    xy = N.new('ShaderNodeMath'); xy.operation = 'ADD'; L.new(sep.outputs[0], xy.inputs[0]); L.new(sep.outputs[1], xy.inputs[1])
    fz = frac_band(sep.outputs[2], floor_h, fz[0], fz[1])
    fx = frac_band(xy.outputs[0], bay, fx[0], fx[1])
    w = N.new('ShaderNodeMath'); w.operation = 'MULTIPLY'; L.new(fz, w.inputs[0]); L.new(fx, w.inputs[1])
    b = N.new('ShaderNodeBsdfPrincipled')
    mx = N.new('ShaderNodeMix'); mx.data_type = 'RGBA'
    L.new(w.outputs[0], mx.inputs[0]); mx.inputs[6].default_value = (*lin(wall), 1); mx.inputs[7].default_value = (*lin(glass), 1)
    # each window cell gets its own interior: dark room / blinds / lit, from a hash of the cell index
    cell = N.new('ShaderNodeCombineXYZ')
    fl = N.new('ShaderNodeMath'); fl.operation = 'DIVIDE'; fl.inputs[1].default_value = floor_h; L.new(sep.outputs[2], fl.inputs[0])
    fl2 = N.new('ShaderNodeMath'); fl2.operation = 'FLOOR'; L.new(fl.outputs[0], fl2.inputs[0])
    bx = N.new('ShaderNodeMath'); bx.operation = 'DIVIDE'; bx.inputs[1].default_value = bay; L.new(xy.outputs[0], bx.inputs[0])
    bx2 = N.new('ShaderNodeMath'); bx2.operation = 'FLOOR'; L.new(bx.outputs[0], bx2.inputs[0])
    L.new(bx2.outputs[0], cell.inputs[0]); L.new(fl2.outputs[0], cell.inputs[1])
    wn = N.new('ShaderNodeTexWhiteNoise'); wn.noise_dimensions = '3D'; L.new(cell.outputs[0], wn.inputs['Vector'])
    ramp = N.new('ShaderNodeValToRGB'); L.new(wn.outputs['Value'], ramp.inputs[0])
    els = ramp.color_ramp.elements
    els[0].position = 0.0; els[0].color = (*[c * 0.6 for c in lin(glass)], 1)
    els[1].position = 0.55; els[1].color = (*lin(glass), 1)
    e3 = els.new(0.8); e3.color = (*[min(1, c * 2.2) for c in lin(glass)], 1)
    e4 = els.new(0.93); e4.color = (*lin('#b9ad94'), 1)          # blinds / curtains
    ramp.color_ramp.interpolation = 'CONSTANT'
    L.new(ramp.outputs[0], mx.inputs[7])
    L.new(mx.outputs[2], b.inputs['Base Color'])
    if GRIME:
        _grime(m, b, GRIME * 0.7)
    rr = N.new('ShaderNodeMapRange'); L.new(w.outputs[0], rr.inputs[0]); rr.inputs[3].default_value = 0.75; rr.inputs[4].default_value = glass_rough
    L.new(rr.outputs[0], b.inputs['Roughness'])
    if metal:
        mm_ = N.new('ShaderNodeMath'); mm_.operation = 'MULTIPLY'; mm_.inputs[1].default_value = metal; L.new(w.outputs[0], mm_.inputs[0])
        L.new(mm_.outputs[0], b.inputs['Metallic'])
    _out(m, b.outputs[0])
    MATS[name] = m
    return m


def mat_leaf(name, col, col2):
    """leaf cards: a cluster of leaves cut from each card with Voronoi cells inside a soft disc"""
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear(); N, L = nt.nodes, nt.links
    tc = N.new('ShaderNodeTexCoord')
    vo = N.new('ShaderNodeTexVoronoi'); vo.feature = 'DISTANCE_TO_EDGE'; vo.inputs['Scale'].default_value = 9.0
    L.new(tc.outputs['UV'], vo.inputs['Vector'])
    edge = N.new('ShaderNodeMath'); edge.operation = 'GREATER_THAN'; edge.inputs[1].default_value = 0.07
    L.new(vo.outputs['Distance'], edge.inputs[0])
    # radial mask
    sub = N.new('ShaderNodeVectorMath'); sub.operation = 'SUBTRACT'; sub.inputs[1].default_value = (0.5, 0.5, 0)
    L.new(tc.outputs['UV'], sub.inputs[0])
    ln = N.new('ShaderNodeVectorMath'); ln.operation = 'LENGTH'; L.new(sub.outputs[0], ln.inputs[0])
    nz = N.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 6.0
    L.new(tc.outputs['UV'], nz.inputs['Vector'])
    rad = N.new('ShaderNodeMath'); rad.operation = 'MULTIPLY_ADD'; rad.inputs[1].default_value = 0.25; rad.inputs[2].default_value = 0.28
    L.new(nz.outputs['Fac'], rad.inputs[0])
    inside = N.new('ShaderNodeMath'); inside.operation = 'LESS_THAN'
    L.new(ln.outputs['Value'], inside.inputs[0]); L.new(rad.outputs[0], inside.inputs[1])
    alpha = N.new('ShaderNodeMath'); alpha.operation = 'MULTIPLY'
    L.new(edge.outputs[0], alpha.inputs[0]); L.new(inside.outputs[0], alpha.inputs[1])
    # colour: per-cell + per-object variation
    oi = N.new('ShaderNodeObjectInfo')
    mixf = N.new('ShaderNodeMath'); mixf.operation = 'MULTIPLY_ADD'; mixf.inputs[1].default_value = 0.6
    nz2 = N.new('ShaderNodeTexNoise'); nz2.inputs['Scale'].default_value = 1.7
    L.new(tc.outputs['Object'], nz2.inputs['Vector'])
    L.new(nz2.outputs['Fac'], mixf.inputs[0]); mixf.inputs[1].default_value = 0.9
    oir = N.new('ShaderNodeMath'); oir.operation = 'MULTIPLY_ADD'; oir.inputs[1].default_value = 0.35; oir.inputs[2].default_value = -0.3
    L.new(oi.outputs['Random'], oir.inputs[0]); L.new(oir.outputs[0], mixf.inputs[2])
    cm = N.new('ShaderNodeMix'); cm.data_type = 'RGBA'
    L.new(mixf.outputs[0], cm.inputs[0]); cm.inputs[6].default_value = (*lin(col), 1); cm.inputs[7].default_value = (*lin(col2), 1)
    b = N.new('ShaderNodeBsdfPrincipled')
    L.new(cm.outputs[2], b.inputs['Base Color'])
    b.inputs['Roughness'].default_value = 0.55
    b.inputs['Subsurface Weight'].default_value = 0.0
    tl = N.new('ShaderNodeBsdfTranslucent'); L.new(cm.outputs[2], tl.inputs['Color'])
    ms = N.new('ShaderNodeMixShader'); ms.inputs[0].default_value = 0.25
    L.new(b.outputs[0], ms.inputs[1]); L.new(tl.outputs[0], ms.inputs[2])
    _out(m, ms.outputs[0])
    MATS[name] = m
    return m


# ------------------------------------------------------------------ mesh builder
class MB:
    """collects boxes / quads / polygons per material, then makes ONE object per (builder, material)"""

    def __init__(self, name):
        self.name = name
        self.parts = {}  # mat -> [verts, faces, uvs]

    def _p(self, m):
        return self.parts.setdefault(m, [[], [], []])

    def quad(self, m, a, b, c, d, uv=None):
        v, f, u = self._p(m)
        i = len(v)
        v.extend([a, b, c, d]); f.append((i, i + 1, i + 2, i + 3))
        u.append(uv or ((0, 0), (1, 0), (1, 1), (0, 1)))

    def poly(self, m, pts):
        v, f, u = self._p(m)
        i = len(v)
        v.extend(pts); f.append(tuple(range(i, i + len(pts))))
        u.append(tuple((0, 0) for _ in pts))

    def box(self, m, o, d, n, a0, a1, b0, b1, z0, z1):
        """oriented box: o + d*[a0,a1] + n*[b0,b1] + z*[z0,z1] (d, n unit 2-D vectors)"""
        def P(a, b, z):
            return (o[0] + d[0] * a + n[0] * b, o[1] + d[1] * a + n[1] * b, z)
        c = [P(a0, b0, z0), P(a1, b0, z0), P(a1, b1, z0), P(a0, b1, z0),
             P(a0, b0, z1), P(a1, b0, z1), P(a1, b1, z1), P(a0, b1, z1)]
        v, f, u = self._p(m)
        i = len(v)
        v.extend(c)
        for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            f.append(tuple(i + k for k in q)); u.append(((0, 0), (1, 0), (1, 1), (0, 1)))

    def abox(self, m, x0, x1, y0, y1, z0, z1):
        self.box(m, (0, 0), (1, 0), (0, 1), x0, x1, y0, y1, z0, z1)

    def prism(self, m, pts, z0, z1, top=True, bottom=False, side_mat=None):
        n = len(pts)
        for i in range(n):
            (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
            self.quad(side_mat or m, (x0, y0, z0), (x1, y1, z0), (x1, y1, z1), (x0, y0, z1))
        if top:
            self.poly(m, [(x, y, z1) for x, y in pts])
        if bottom:
            self.poly(m, [(x, y, z0) for x, y in reversed(pts)])

    def build(self, coll):
        obs = []
        for m, (v, f, u) in self.parts.items():
            if not f:
                continue
            me = bpy.data.meshes.new(f'{self.name}_{m.name}')
            me.from_pydata(v, [], f)
            uvl = me.uv_layers.new()
            uvl.data.foreach_set('uv', [c for uu in u for p in uu for c in p])
            me.validate(); me.update()
            me.materials.append(m)
            for p in me.polygons:
                p.use_smooth = False
            ob = bpy.data.objects.new(me.name, me)
            coll.objects.link(ob)
            obs.append(ob)
        return obs


# ------------------------------------------------------------------ OSM
def load_osm(path, origin, rot_deg):
    j = json.loads(Path(path).read_text())
    L0, O0 = origin
    a = math.radians(rot_deg)
    c, s = math.cos(a), math.sin(a)
    kx = 111320 * math.cos(math.radians(L0))

    def xy(p):
        x, y = (p['lon'] - O0) * kx, (p['lat'] - L0) * 110574
        return (x * c - y * s, x * s + y * c)
    bld, trees = {}, []
    for e in j['elements']:
        t = e.get('tags', {})
        if e['type'] == 'node' and t.get('natural') == 'tree':
            trees.append(xy(e))
        elif e['type'] == 'way' and 'building' in t:
            pts = [xy(p) for p in e['geometry']]
            if pts[0] == pts[-1] or (abs(pts[0][0] - pts[-1][0]) < 1e-6 and abs(pts[0][1] - pts[-1][1]) < 1e-6):
                pts = pts[:-1]
            bld[e['id'] % 1000] = {'pts': ccw(simplify(pts)), 'tags': t}
    return bld, trees


def area(pts):
    return sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts))) / 2


def ccw(pts):
    return pts if area(pts) > 0 else list(reversed(pts))


def simplify(pts, tol=0.4):
    out = []
    n = len(pts)
    for i in range(n):
        a, b, c = pts[i - 1], pts[i], pts[(i + 1) % n]
        if math.hypot(b[0] - a[0], b[1] - a[1]) < 0.8:
            continue
        cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        if abs(cr) / max(1e-6, math.hypot(c[0] - a[0], c[1] - a[1])) < tol:
            continue
        out.append(b)
    return out


def inset(pts, d):
    """offset a CCW polygon inward by d (straight skeleton not needed for these simple shapes)"""
    n = len(pts)
    lines = []
    for i in range(n):
        (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
        L = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (x1 - x0) / L, (y1 - y0) / L
        nx, ny = -dy, dx  # inward normal for CCW
        lines.append(((x0 + nx * d, y0 + ny * d), (dx, dy)))
    out = []
    for i in range(n):
        (p, u), (q, v) = lines[i - 1], lines[i]
        den = u[0] * v[1] - u[1] * v[0]
        if abs(den) < 1e-6:
            out.append(q)
            continue
        t = ((q[0] - p[0]) * v[1] - (q[1] - p[1]) * v[0]) / den
        out.append((p[0] + u[0] * t, p[1] + u[1] * t))
    return out


def rect(cx, cy, w, d, ang=0.0):
    a = math.radians(ang)
    c, s = math.cos(a), math.sin(a)
    pts = [(-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2)]
    return [(cx + x * c - y * s, cy + x * s + y * c) for x, y in pts]


# ------------------------------------------------------------------ buildings
FLOOR = 3.1


def facade(B, M, pts, floors, style, z0=0.0, fh=FLOOR, podium=0, rng=None):
    """real facade geometry around a CCW footprint: piers, windows, balconies, slab bands"""
    rng = rng or R
    core = inset(pts, 1.4)
    top = z0 + floors * fh
    B.prism(M['core'], core, z0, top)
    n = len(pts)
    for i in range(n):
        (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
        L = math.hypot(x1 - x0, y1 - y0)
        if L < 2:
            continue
        d = ((x1 - x0) / L, (y1 - y0) / L)
        nrm = (d[1], -d[0])  # outward for CCW
        o = (x0, y0)
        bw = style.get('bay', 3.4)
        nb = max(1, round(L / bw))
        bw = L / nb
        pattern = style['pattern']
        for f in range(floors):
            zb = z0 + f * fh
            # slab band (sticks out a little)
            bh, bo = style.get('band_h', 0.32), style.get('band_out', 0.18)
            B.box(M['band'], o, d, nrm, -0.15 - bo, L + 0.15 + bo, -1.45, bo, zb, zb + bh)
            for b in range(nb):
                a0, a1 = b * bw, (b + 1) * bw
                k = pattern[(b + (i * 3)) % len(pattern)] if f >= podium else 'S'
                if f < podium:
                    k = 'S'
                if k == 'P':      # solid pier
                    B.box(M['wall'], o, d, nrm, a0, a1, -1.4, 0.0, zb + 0.32, zb + fh)
                elif k == 'W':    # window with sill + lintel + recessed glass
                    B.box(M['wall'], o, d, nrm, a0, a1, -1.4, 0.0, zb + 0.32, zb + 1.0)
                    B.box(M['wall'], o, d, nrm, a0, a1, -1.4, 0.0, zb + fh - 0.45, zb + fh)
                    B.box(M['wall'], o, d, nrm, a0, a0 + 0.35, -1.4, 0.0, zb + 1.0, zb + fh - 0.45)
                    B.box(M['wall'], o, d, nrm, a1 - 0.35, a1, -1.4, 0.0, zb + 1.0, zb + fh - 0.45)
                    B.box(M['glass'], o, d, nrm, a0 + 0.35, a1 - 0.35, -0.3, -0.18, zb + 1.0, zb + fh - 0.45)
                    B.box(M['frame'], o, d, nrm, (a0 + a1) / 2 - 0.03, (a0 + a1) / 2 + 0.03, -0.2, -0.12, zb + 1.0, zb + fh - 0.45)
                elif k == 'B':    # recessed balcony: back wall + door glass + railing
                    B.box(M['wall'], o, d, nrm, a0, a1, -1.4, -1.25, zb + 0.32, zb + fh)
                    B.box(M['glass'], o, d, nrm, a0 + 0.4, a1 - 0.4, -1.26, -1.2, zb + 0.32, zb + fh - 0.35)
                    B.box(M['rail'], o, d, nrm, a0, a1, -0.08, 0.0, zb + 0.32, zb + 1.35)
                    B.box(M['wall'], o, d, nrm, a0, a0 + 0.12, -1.25, 0.0, zb + 0.32, zb + fh)
                elif k == 'C':    # cantilevered balcony: deep white slab edge + glass railing in front of the face
                    B.box(M['wall'], o, d, nrm, a0, a1, -1.4, -1.25, zb + 0.32, zb + fh)
                    B.box(M['glass'], o, d, nrm, a0 + 0.3, a1 - 0.3, -1.26, -1.2, zb + 0.32, zb + fh - 0.35)
                    B.box(M['band'], o, d, nrm, a0, a1, -1.3, 1.6, zb, zb + 0.42)
                    B.box(M['rail'], o, d, nrm, a0, a1, 1.5, 1.58, zb + 0.42, zb + 1.4)
                elif k == 'T':    # textured stone strip, full height, standing proud
                    B.box(M.get('stone2', M['wall']), o, d, nrm, a0, a1, -1.4, 0.35, zb, zb + fh)
                elif k == 'D':    # deep dark slot (service shaft / duct)
                    B.box(M['slot'], o, d, nrm, a0, a1, -1.4, -1.3, zb + 0.32, zb + fh)
                elif k == 'G':    # glass curtain bay
                    B.box(M['glass'], o, d, nrm, a0, a1, -0.12, 0.0, zb + style.get('band_h', 0.32), zb + fh)
                    B.box(M['frame'], o, d, nrm, a0, a0 + 0.08, -0.05, 0.08, zb + 0.32, zb + fh)
                else:             # 'S' solid podium (stone)
                    B.box(M['podium'], o, d, nrm, a0, a1, -1.4, 0.0, zb + 0.32, zb + fh)
    # parapet + roof + crown
    B.prism(M['roof'], core, top, top + 0.05)
    edge = pts
    for i in range(n):
        (x0, y0), (x1, y1) = edge[i], edge[(i + 1) % n]
        L = math.hypot(x1 - x0, y1 - y0)
        if L < 1:
            continue
        d = ((x1 - x0) / L, (y1 - y0) / L); nrm = (d[1], -d[0])
        B.box(M['crown'] if style.get('crown') else M['band'], (x0, y0), d, nrm, -0.15, L + 0.15, -1.45, 0.18, top, top + 1.2)
    if style.get('crown'):
        # dark crown frame: tall fins on the long faces + machine room
        cx = sum(p[0] for p in core) / len(core); cy = sum(p[1] for p in core) / len(core)
        B.abox(M['crown'], cx - 4, cx + 4, cy - 3, cy + 3, top, top + 5.5)
        B.abox(M['wall'], cx - 6, cx - 2, cy + 3.5, cy + 6.5, top, top + 3.2)
        for i in range(n):
            (x0, y0), (x1, y1) = edge[i], edge[(i + 1) % n]
            L = math.hypot(x1 - x0, y1 - y0)
            if L < 8:
                continue
            d = ((x1 - x0) / L, (y1 - y0) / L); nrm = (d[1], -d[0])
            B.box(M['crown'], (x0, y0), d, nrm, L * 0.25, L * 0.75, -0.6, 0.1, top + 1.2, top + 4.5)
    else:
        cx = sum(p[0] for p in core) / len(core); cy = sum(p[1] for p in core) / len(core)
        B.abox(M['wall'], cx - 3, cx + 3, cy - 2.5, cy + 2.5, top, top + 3.0)
        B.abox(M['tank'], cx + 3.5, cx + 6, cy - 2, cy + 0.5, top, top + 1.6)
    return top


def block(B, mt, pts, h, roofm):
    B.prism(mt, pts, 0, h, top=False)
    B.poly(roofm, [(x, y, h) for x, y in pts])


# ------------------------------------------------------------------ trees
def tree_mesh(name, kind, leafm, barkm, seed, basem=None):
    rnd = random.Random(seed)
    B = MB(name)
    h, rx, ry, rz, cz, cards, cs = {
        'neem': (7.5, 3.6, 3.6, 2.6, 6.0, 3200, 0.42),
        'wide': (8.0, 5.0, 5.0, 2.2, 6.6, 3800, 0.45),
        'young': (4.5, 1.6, 1.6, 1.6, 3.6, 1000, 0.32),
        'tall': (11.0, 3.0, 3.0, 4.0, 8.5, 3400, 0.42),
        'bush': (0.0, 0.75, 0.75, 0.65, 0.7, 320, 0.28),
        'street': (6.5, 2.4, 2.4, 2.0, 5.2, 2000, 0.36),
    }[kind]
    if kind != 'bush':
        # trunk: tapered 8-gon with a slight lean, then 4 branches into the canopy
        segs = 6
        lean = (rnd.uniform(-0.4, 0.4), rnd.uniform(-0.4, 0.4))
        r0 = 0.16 if kind != 'young' else 0.08
        trunk_top = cz - rz * 0.4
        for s_ in range(segs):
            t0, t1 = s_ / segs, (s_ + 1) / segs
            for k in range(8):
                a0, a1 = 2 * math.pi * k / 8, 2 * math.pi * (k + 1) / 8
                ra, rb = r0 * (1 - 0.45 * t0), r0 * (1 - 0.45 * t1)
                za, zb = trunk_top * t0, trunk_top * t1
                la, lb = (lean[0] * t0, lean[1] * t0), (lean[0] * t1, lean[1] * t1)
                B.quad(basem if (basem and za < 1.6) else barkm, (la[0] + ra * math.cos(a0), la[1] + ra * math.sin(a0), za), (la[0] + ra * math.cos(a1), la[1] + ra * math.sin(a1), za),
                       (lb[0] + rb * math.cos(a1), lb[1] + rb * math.sin(a1), zb), (lb[0] + rb * math.cos(a0), lb[1] + rb * math.sin(a0), zb))
        for k in range(5):
            a = rnd.uniform(0, 2 * math.pi)
            ln = rx * rnd.uniform(0.5, 0.85)
            base = (lean[0], lean[1], trunk_top * rnd.uniform(0.75, 1.0))
            tip = (base[0] + math.cos(a) * ln, base[1] + math.sin(a) * ln, cz + rnd.uniform(-0.3, 0.8))
            w = r0 * 0.4
            px, py = -math.sin(a) * w, math.cos(a) * w
            B.quad(barkm, (base[0] - px, base[1] - py, base[2]), (base[0] + px, base[1] + py, base[2]),
                   (tip[0] + px * 0.3, tip[1] + py * 0.3, tip[2]), (tip[0] - px * 0.3, tip[1] - py * 0.3, tip[2]))
            B.quad(barkm, (base[0], base[1], base[2] - w), (base[0], base[1], base[2] + w), (tip[0], tip[1], tip[2] + w * 0.3), (tip[0], tip[1], tip[2] - w * 0.3))
            mid = ((base[0] + tip[0]) / 2, (base[1] + tip[1]) / 2, (base[2] + tip[2]) / 2)
            for j in range(TWIGS):                      # thin twigs fanning out from the branch's middle and tip
                src = tip if j % 2 else mid
                a2 = a + rnd.uniform(-1.2, 1.2)
                l2 = rx * rnd.uniform(0.25, 0.5)
                t2_ = (src[0] + math.cos(a2) * l2, src[1] + math.sin(a2) * l2, src[2] + rnd.uniform(0.2, 1.2))
                w2 = w * 0.35
                B.quad(barkm, (src[0], src[1], src[2] - w2), (src[0], src[1], src[2] + w2), (t2_[0], t2_[1], t2_[2] + w2 * 0.2), (t2_[0], t2_[1], t2_[2] - w2 * 0.2))
                B.quad(barkm, (src[0] - math.sin(a2) * w2, src[1] + math.cos(a2) * w2, src[2]), (src[0] + math.sin(a2) * w2, src[1] - math.cos(a2) * w2, src[2]),
                       (t2_[0], t2_[1], t2_[2]), (t2_[0], t2_[1], t2_[2]))
    # canopy: several lobes of leaf cards, denser outside (silhouette), with gaps for sky
    lobes = [(0, 0, 0, 1.0)] + [(rnd.uniform(-0.55, 0.55) * rx, rnd.uniform(-0.55, 0.55) * ry, rnd.uniform(-0.3, 0.4) * rz, rnd.uniform(0.5, 0.75)) for _ in range(4 if kind != 'bush' else 2)]
    for i in range(int(cards * (LEAF_DENSITY if kind != 'bush' else 1.0))):
        lx, ly, lz, ls = lobes[i % len(lobes)]
        while True:
            u = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1)))
            if 0.35 < u.length <= 1:
                break
        u.length = u.length ** 0.5
        c = Vector((lx + u.x * rx * ls, ly + u.y * ry * ls, cz + lz + u.z * rz * ls))
        nrm = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-0.2, 1.0))).normalized()
        t1 = nrm.cross(Vector((0, 0, 1)))
        if t1.length < 1e-3:
            t1 = Vector((1, 0, 0))
        t1.normalize(); t2 = nrm.cross(t1).normalized()
        s = cs * LEAF_SIZE * rnd.uniform(0.7, 1.3) / 2
        # opaque leaf cluster: an irregular 6-gon (alpha-cut cards cost ~200x more in EEVEE on this GPU)
        ph = rnd.uniform(0, 6.28)
        B.poly(leafm, [tuple(c + (t1 * math.cos(ph + k * 1.047) + t2 * math.sin(ph + k * 1.047)) * s * rnd.uniform(0.55, 1.0)) for k in range(6)])
    tmp = bpy.data.collections.new('_tmp_' + name)
    obs = B.build(tmp)
    # join into one mesh with two materials
    me = bpy.data.meshes.new(name)
    import bmesh
    bm = bmesh.new()
    mats = []
    for ob in obs:
        m = ob.data.materials[0]
        mats.append(m)
        ob.data.polygons.foreach_set('material_index', [len(mats) - 1] * len(ob.data.polygons))
        bm.from_mesh(ob.data)
    bm.to_mesh(me); bm.free()
    for m in mats:
        me.materials.append(m)
    for ob in obs:
        d = ob.data
        bpy.data.objects.remove(ob)
        bpy.data.meshes.remove(d)
    bpy.data.collections.remove(tmp)
    return me


# ------------------------------------------------------------------ the scene
# Cross-section measured from the reference video (kerb lines vs camera height ~2.5 m): the eastbound carriageway is
# ~17.5 m (4 lanes); left of it a paver footpath with trees + green-based lamps, an asphalt service road, a second
# footpath and a low pink-stone wall with a hedge on top. Right: B/W kerb, dark railing, topiary + trees, BRTS lanes.
K = 11.4         # y of the left kerb face: the Google pano at the clip's end (= origin) is 11.4 m right of it (kerb lines)
CW = 17.5        # carriageway width


def build(args):
    coll = bpy.context.scene.collection
    X0, X1 = args.get('x0', -500), args.get('x1', 1400)
    BAR_X = args.get('barsTo', 350)
    bld, osm_trees = load_osm(ROOT / args['osm'], args['origin'], args.get('rotate', -9.53))

    asphalt = mat('asphalt', tex='Road012A', scale=4.0, tint='#e6e3dc')
    asphalt2 = mat('asphalt_service', tex='Road012A', scale=4.0, tint='#9e9b95')
    pavers = mat('pavers', tex='PavingStones081', scale=1.4, tint='#e0c6b6')
    plaza = mat('plaza', tex='PavingStones081', scale=1.8, tint='#d9cbbd')
    grass = mat('grass', tex='Grass004', scale=2.5, tint='#b8c48a')
    soil = mat('soil', col='#6d5a44', rough=0.95, bump=0.3)
    concrete = mat('concrete', tex='Concrete034', scale=3.0, tint='#d8d2c6')
    ground = mat('ground', tex='Concrete034', scale=6.0, tint='#cdbfa6')
    paint = mat('paint', col='#f2f2ee', rough=0.5)
    kerb_w = mat('kerb_white', col='#ecebe6', rough=0.6)
    kerb_b = mat('kerb_black', col='#232323', rough=0.6)
    rail = mat('railing', col='#2e3533', rough=0.45, metal=0.6)
    pole = mat('pole', col='#a9aeb1', rough=0.35, metal=0.8)
    pole_g = mat('pole_green', col='#2d7a3c', rough=0.5)
    lamp = mat('lamp', col='#e8e8e8', rough=0.3)
    pink = mat('stone_pink', col='#c79a86', rough=0.7, bump=0.08)
    white = mat('white_wall', col='#f1f1ee', rough=0.5)

    B = MB('street')
    Y = lambda v: K + v   # noqa: E731  (offsets from the left kerb)
    mall_x = (-92, -18)   # open plaza in front of the mall (no service road, no wall)

    # ---- ground + corridor
    B.abox(ground, X0 - 400, X1 + 400, Y(13.6), 700, -0.05, 0.0)
    B.abox(grass, X0 - 400, X1 + 400, -700, Y(-CW - 34), -0.05, 0.02)
    B.abox(asphalt, X0, X1, Y(-CW), Y(0), -0.02, 0.0)                        # eastbound, 4 lanes
    B.abox(pavers, X0, X1, Y(0.3), Y(4.0), 0, 0.2)                           # footpath with trees + lamps
    for xa, xb in ((X0, mall_x[0]), (mall_x[1], X1)):
        B.abox(asphalt2, xa, xb, Y(4.0), Y(10.5), -0.02, 0.05)               # service road
        B.abox(pavers, xa, xb, Y(10.5), Y(13.0), 0, 0.2)                     # inner footpath
        B.abox(pink, xa, xb, Y(13.0), Y(13.6), 0, 0.75)                      # low pink stone wall
    B.abox(plaza, mall_x[0], mall_x[1], Y(4.0), 26.6, 0, 0.2)                 # mall plaza (up to the mall front)
    # median, BRTS, westbound
    B.abox(soil, X0, X1, Y(-CW - 2.4), Y(-CW - 0.3), 0, 0.25)
    B.abox(concrete, X0, X1, Y(-CW - 9.4), Y(-CW - 2.6), -0.02, 0.02)
    B.abox(soil, X0, X1, Y(-CW - 11.8), Y(-CW - 9.6), 0, 0.25)
    B.abox(asphalt, X0, X1, Y(-CW - 29.0), Y(-CW - 12.0), -0.02, 0.0)
    B.abox(pavers, X0, X1, Y(-CW - 33.0), Y(-CW - 29.0), 0, 0.18)

    def kerb(y0, y1, z1=0.26, seg=0.6):
        x, k = X0, 0
        while x < X1:
            B.abox(kerb_w if k % 2 == 0 else kerb_b, x, x + seg, y0, y1, 0, z1)
            x += seg; k += 1
    kerb(Y(0), Y(0.3))
    kerb(Y(-CW - 0.3), Y(-CW))
    for yy in (-CW - 2.6, -CW - 9.6, -CW - 12.0):
        kerb(Y(yy), Y(yy + 0.2))
    kerb(Y(-CW - 29.2), Y(-CW - 29.0))
    # markings: edge lines + 3 dashed lane lines (4.3 m lanes)
    for yy in (-0.45, -CW + 0.45):
        B.abox(paint, X0, X1, Y(yy) - 0.08, Y(yy) + 0.08, 0.0, 0.006)
    for yy in (-4.6, -8.75, -12.9):
        x = X0
        while x < X1:
            B.abox(paint, x, x + 3.0, Y(yy) - 0.08, Y(yy) + 0.08, 0.0, 0.006); x += 9.0
    for yy in (-CW - 16.3, -CW - 20.5, -CW - 24.7):
        x = X0 + 4
        while x < X1:
            B.abox(paint, x, x + 3.0, Y(yy) - 0.08, Y(yy) + 0.08, 0.0, 0.006); x += 9.0

    # railings: posts every 2.5 m, panel of vertical bars between two rails
    def railing(y, h=1.15, gap=0.13):
        B.abox(rail, X0, X1, y - 0.03, y + 0.03, h - 0.06, h)
        B.abox(rail, X0, X1, y - 0.025, y + 0.025, 0.35, 0.40)
        x = X0
        while x < min(X1, BAR_X):
            B.abox(rail, x, x + 0.02, y - 0.01, y + 0.01, 0.35, h); x += gap
        x = X0
        while x < X1:
            B.abox(rail, x, x + 0.08, y - 0.04, y + 0.04, 0.25, h + 0.05); x += 2.5
    railing(Y(-CW - 0.45))
    railing(Y(-CW - 2.45))
    railing(Y(-CW - 9.75))
    railing(Y(-CW - 11.65))

    # street lights: green base, tapered grey pole, one arm over the road; twin arms in the median
    def streetlight(x, y, arms, h=11.0):
        steps = 8
        for s_ in range(steps):
            r0 = 0.13 - 0.06 * s_ / steps; r1 = 0.13 - 0.06 * (s_ + 1) / steps
            z0, z1 = h * s_ / steps, h * (s_ + 1) / steps
            m = pole_g if z1 <= 2.8 else pole
            for k in range(8):
                a0, a1 = 2 * math.pi * k / 8, 2 * math.pi * (k + 1) / 8
                B.quad(m, (x + r0 * math.cos(a0), y + r0 * math.sin(a0), z0), (x + r0 * math.cos(a1), y + r0 * math.sin(a1), z0),
                       (x + r1 * math.cos(a1), y + r1 * math.sin(a1), z1), (x + r1 * math.cos(a0), y + r1 * math.sin(a0), z1))
        B.abox(pole_g, x - 0.2, x + 0.2, y - 0.2, y + 0.2, 0.2, 0.9)
        for sg in arms:
            # rising arm: two segments
            B.box(pole, (x, y), (1, 0), (0, 1), -0.04, 0.04, 0, sg * 1.2, h - 0.6, h - 0.5)
            B.box(pole, (x, y + sg * 1.2), (1, 0), (0, 1), -0.04, 0.04, 0, sg * 1.3, h - 0.5, h - 0.3)
            B.box(lamp, (x, y + sg * 2.5), (1, 0), (0, 1), -0.2, 0.2, -0.4, 0.4, h - 0.45, h - 0.2)
    x = X0 + 6
    while x < X1:
        streetlight(x, Y(1.0), [-1])
        x += 31
    x = X0 + 20
    while x < X1:
        streetlight(x, Y(-CW - 1.4), [1, -1], 10.0)
        x += 38

    B.build(coll)

    # ---- buildings
    BM = MB('buildings')
    core = mat('core', col='#3b3732', rough=0.9)
    cream = dict(core=core, wall=mat('wall_cream', col='#d6c3a5', rough=0.85, bump=0.03),
                 band=mat('band_cream', col='#e4d6be', rough=0.8), glass=mat('glass_dark', col='#2a2f33', rough=0.06, metal=0.3, coat=0.5),
                 frame=mat('frame_dark', col='#3a3a3a', rough=0.4, metal=0.5), rail=mat('rail_glass', col='#5b6468', rough=0.08, metal=0.2),
                 slot=mat('slot', col='#4a443c', rough=0.9), podium=pink, stone2=mat('stone_texture', col='#cdbb9d', rough=0.9, bump=0.8),
                 roof=mat('roof', col='#9c9a94', rough=0.9), crown=mat('crown_dark', col='#4a4540', rough=0.6), tank=mat('tank', col='#2a2a2a', rough=0.5))
    beige = dict(cream, wall=mat('wall_beige', col='#c4ad8c', rough=0.85, bump=0.03), band=mat('band_beige', col='#d9c8aa', rough=0.8))
    whiteT = dict(cream, wall=mat('wall_whiteT', col='#efebe3', rough=0.7), band=mat('band_whiteT', col='#f6f4ef', rough=0.6))
    greenish = dict(cream, wall=mat('wall_green', col='#9fb0a2', rough=0.5), band=mat('band_green', col='#b9c6b8', rough=0.6),
                    glass=mat('glass_green', col='#5d7468', rough=0.08, metal=0.5))
    mallM = dict(cream, glass=mat('glass_blue', col='#3f73b8', rough=0.05, metal=0.6, coat=0.6), band=white, wall=white,
                 frame=mat('mullion', col='#c9d0d8', rough=0.3, metal=0.6), podium=white)

    # Marvella Mall: the front bar of its OSM L (4 floors of blue ribbon glass between deep white bands)
    mall = [(-90.0, 26.6), (-21.6, 26.6), (-19.7, 50.9), (-90.0, 50.5)]
    top = facade(BM, mallM, ccw(mall), 4, dict(pattern='GGGGG', bay=1.7, band_h=1.35, band_out=0.25), fh=4.5)
    BM.abox(white, -90.5, -19.5, 26.0, 51.3, top, top + 2.2)                 # deep white parapet
    BM.abox(mat('shopfront', col='#283038', rough=0.1, metal=0.3), -89, -21, 26.2, 26.5, 0, 3.6)
    BM.abox(white, -91, -19, 23.6, 26.6, 4.0, 4.4)                          # ground-floor canopy
    BM.abox(mat('sign_panel', col='#f4f4f2', rough=0.4), -70, -52, 26.0, 26.3, top - 2.6, top + 1.4)   # blank sign boards (no names)
    BM.abox(mat('sign_green', col='#2f8f4e', rough=0.4), -46, -34, 26.0, 26.3, top - 2.2, top + 0.2)
    # Heights/positions triangulated from the reference stills (pano FOV 60 deg from the Google Earth URL):
    # two ~30-floor towers rise straight behind the mall; a cluster of three right after it (slab, slender with the
    # dark crown, white with deep balconies = the tower beside the road at the clip's end).
    # triangulated from the first reference still (camera -120,-3, pitch 14.8, f = 535 px @1280): angle to each tower +
    # elevation of its roof -> distance for a plausible floor count; t77 (the URL pose) fixes the white tower's east edge
    facade(BM, beige, ccw(rect(-66, 76, 20, 20)), 24, dict(pattern='PCCPWWTWWPCCP', bay=3.3, crown=True))   # tower A (left, lower)
    facade(BM, cream, ccw(rect(-42, 76, 20, 22)), 28, dict(pattern='PWWBBDBBWWP', bay=3.3, crown=True))     # tower B
    facade(BM, beige, ccw(rect(-12, 74, 24, 18)), 27, dict(pattern='PWWPWWP', bay=3.3, crown=True))         # slab
    facade(BM, beige, ccw(rect(-8, 44, 20, 20)), 32, dict(pattern='PWWDWWP', bay=3.0, crown=True))          # slender, dark crown
    T1 = [(5, 30), (50, 30), (50, 54), (5, 54)]                                                              # white, deep balconies
    facade(BM, whiteT, T1, 27, dict(pattern='CCCTWWWPWWTCC', bay=3.4, crown=True, band_h=0.42), podium=2)
    BM.abox(pink, 2, 54, 27.0, 30.0, 0, 7.0)                                # podium front
    BM.abox(white, 8, 28, 25.2, 31.0, 4.6, 5.0)                             # entrance canopy
    for px in (8.5, 27.5):
        BM.abox(white, px - 0.25, px + 0.25, 25.4, 25.9, 0.2, 4.6)

    TOWER = dict(pattern='PBBPWWPDPWWPBBP', bay=3.3, crown=True)
    SLAB = dict(pattern='PBWBWPD', bay=3.4)
    MID = dict(pattern='PWWBWWP', bay=3.5)
    plan = {
        860: (24, TOWER, beige), 611: (24, TOWER, cream), 861: (22, TOWER, whiteT),   # second row
        920: (14, MID, beige),                                              # mid-rise with the roof sign
        921: (18, dict(pattern='WWWW', bay=3.0), greenish),                 # green-glass tower behind it
        914: (14, SLAB, cream), 915: (15, SLAB, beige), 923: (12, MID, cream), 922: (12, MID, beige),
        917: (15, SLAB, cream), 916: (15, SLAB, cream), 918: (20, TOWER, beige), 919: (20, TOWER, cream),
        912: (16, SLAB, greenish), 913: (18, SLAB, cream), 911: (18, SLAB, beige),
        859: (14, MID, cream), 858: (16, MID, beige), 857: (15, MID, cream), 856: (13, MID, beige),
    }
    for bid, b in bld.items():
        if bid == 732:
            continue
        pts = b['pts']
        if bid in plan:
            fl, st, M = plan[bid]
            t = facade(BM, M, pts, fl, st)
            if bid == 920:   # blank roof sign board on two posts
                cx = sum(p[0] for p in pts) / len(pts); ys = min(p[1] for p in pts)
                BM.abox(mat('sign_brown', col='#6a4a32', rough=0.5), cx - 4, cx + 4, ys + 2, ys + 2.3, t + 3.0, t + 6.0)
                for px in (cx - 3, cx + 3):
                    BM.abox(cream['frame'], px - 0.1, px + 0.1, ys + 2.3, ys + 2.5, t, t + 3.0)
        else:
            fl = R.choice([4, 5, 6, 8, 10])
            block(BM, mat_windows(f'far_{fl % 3}', ['#dfd0b6', '#d2c3a8', '#e6dccb'][fl % 3]), pts, fl * FLOOR, cream['roof'])

    sky_rng = random.Random(11)
    for i in range(70):
        x = sky_rng.uniform(260, 1600) if i % 4 else sky_rng.uniform(-1400, -300)
        y = sky_rng.uniform(40, 420)
        if any(abs(x - sum(p[0] for p in b['pts']) / len(b['pts'])) < 45 and abs(y - sum(p[1] for p in b['pts']) / len(b['pts'])) < 45 for b in bld.values()):
            continue
        w, dd = sky_rng.uniform(18, 34), sky_rng.uniform(16, 30)
        fl = sky_rng.choice([10, 12, 14, 16, 18, 20, 22])
        k = sky_rng.randrange(3)
        block(BM, mat_windows(f'far_{k}', ['#dfd0b6', '#d2c3a8', '#e6dccb'][k]), rect(x, y, w, dd, sky_rng.uniform(-5, 5)), fl * FLOOR, cream['roof'])
    BM.build(coll)

    if args.get('noTrees'):
        return
    # ---- vegetation
    leafA = mat_leaf('leaf_neem', '#5d7a30', '#a2b85a')
    leafB = mat_leaf('leaf_dark', '#476628', '#86a044')
    leafH = mat_leaf('leaf_hedge', '#4a6e26', '#88a63e')
    bark = mat('bark', col='#5a4b3e', rough=0.9, bump=0.4)
    blue = mat('trunk_blue', col='#2f5fb0', rough=0.6)
    kinds = {k: [tree_mesh(f'tree_{k}_{s}', k, leafA if s % 2 else leafB, bark, 100 + s * 7 + len(k), blue if k == 'street' else None) for s in range(3)]
             for k in ('neem', 'wide', 'young', 'tall', 'street')}
    tcoll = bpy.data.collections.new('trees'); coll.children.link(tcoll)

    def plant(kind, x, y, z=0.0, s=1.0):
        me = R.choice(kinds[kind])
        ob = bpy.data.objects.new('t', me)
        ob.location = (x, y, z)
        ob.rotation_euler = (0, 0, R.uniform(0, 2 * math.pi))
        sc = s * R.uniform(0.85, 1.15)
        ob.scale = (sc, sc, sc * R.uniform(0.9, 1.1))
        tcoll.objects.link(ob)
    x = X0
    while x < X1:                          # footpath trees (blue-painted trunks)
        plant(R.choice(['street', 'neem', 'neem']), x, Y(2.3), 0.2, R.uniform(1.0, 1.35))
        x += R.uniform(8, 13)
    x = X0
    while x < X1:                          # inside the compounds, behind the low walls
        if not (mall_x[0] - 5 < x < mall_x[1] + 5):
            plant(R.choice(['neem', 'young', 'tall']), x, Y(R.uniform(15, 19)))
        x += R.uniform(16, 30)
    for yy in (-CW - 1.4, -CW - 10.7):     # median trees
        x = X0
        while x < X1:
            plant(R.choice(['young', 'neem', 'street']), x, Y(yy), 0.25, 0.9)
            x += R.uniform(11, 18)
    x = X0
    while x < X1:                          # south footpath + park edge
        plant(R.choice(['neem', 'wide', 'tall']), x, Y(R.uniform(-CW - 32, -CW - 40)))
        x += R.uniform(6, 10)
    park = random.Random(5)
    for i in range(650):
        x, y = park.uniform(X0, X1 + 300), Y(park.uniform(-CW - 44, -CW - 260))
        plant(park.choice(['neem', 'wide', 'tall', 'tall']), x, y, 0, park.uniform(1.0, 1.6))
    for (x, y) in osm_trees:
        if X0 < x < X1 and y > Y(14):
            plant('neem', x, y)

    # topiary (round clipped bushes) in the medians + hedge on the pink walls; merged per 60 m chunk
    import bmesh
    from mathutils import Matrix
    bush = [tree_mesh(f'bush_{s}', 'bush', leafH, bark, 400 + s) for s in range(3)]
    hedge = mat('hedge_solid', col='#4d6f2a', rough=0.9, bump=1.0)

    def bush_row(y, z, step, scale, xr=(X0, X1), squash=1.0):
        x = xr[0]
        while x < xr[1]:
            bm = bmesh.new()
            xe = min(xr[1], x + 60)
            xx = x
            while xx < xe:
                tmp = bmesh.new(); tmp.from_mesh(R.choice(bush))
                sc = scale * R.uniform(0.85, 1.15)
                bmesh.ops.scale(tmp, vec=(sc, sc, sc * squash), verts=tmp.verts)
                bmesh.ops.rotate(tmp, verts=tmp.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(R.uniform(0, 6.28), 3, 'Z'))
                bmesh.ops.translate(tmp, vec=(xx, y + R.uniform(-0.15, 0.15), z), verts=tmp.verts)
                me_t = bpy.data.meshes.new('_t'); tmp.to_mesh(me_t); tmp.free()
                bm.from_mesh(me_t); bpy.data.meshes.remove(me_t)
                xx += step * R.uniform(0.9, 1.1)
            me = bpy.data.meshes.new('hedge'); bm.to_mesh(me); bm.free()
            me.materials.append(leafH)
            tcoll.objects.link(bpy.data.objects.new('hedge', me))
            x = xe
    bush_row(Y(-CW - 1.4), 0.25, 2.6, 1.9)
    bush_row(Y(-CW - 10.7), 0.25, 2.6, 1.9)
    H = MB('wallhedge')
    for xa, xb in ((X0, mall_x[0]), (mall_x[1], X1)):
        H.abox(hedge, xa, xb, Y(13.0), Y(13.6), 0.75, 1.35)
    H.build(tcoll)

    # masts beyond the park on the right (lattice-like monopoles with a head frame)
    F = MB('masts')
    for (x, y, h) in ((140, -75, 32), (300, -95, 38), (520, -85, 36)):
        for s_ in range(10):
            r0 = 0.55 - 0.03 * s_; r1 = 0.55 - 0.03 * (s_ + 1)
            for k in range(6):
                a0, a1 = 2 * math.pi * k / 6, 2 * math.pi * (k + 1) / 6
                z0, z1 = h / 10 * s_, h / 10 * (s_ + 1)
                F.quad(pole, (x + r0 * math.cos(a0), y + r0 * math.sin(a0), z0), (x + r0 * math.cos(a1), y + r0 * math.sin(a1), z0),
                       (x + r1 * math.cos(a1), y + r1 * math.sin(a1), z1), (x + r1 * math.cos(a0), y + r1 * math.sin(a0), z1))
        F.box(pole, (x, y), (1, 0), (0, 1), -1.4, 1.4, -1.4, 1.4, h - 2.5, h - 2.3)
        for dx, dy in ((-1.3, -1.3), (1.3, -1.3), (-1.3, 1.3), (1.3, 1.3)):
            F.abox(pole, x + dx - 0.15, x + dx + 0.15, y + dy - 0.1, y + dy + 0.1, h - 2.5, h + 0.5)
    F.build(coll)
