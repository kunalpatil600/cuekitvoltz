"""A stylised barracuda for the mascot sticker (original toon design): a long body bent into a C, open jaw with
teeth, dark fins, big eye. Blender z-up metres, ~1 m long, lying in the x-z plane facing the camera (-y).

    { "script": "blender/props/fish.py", "anchor": "center", "fit": 1.0 }
"""
import math

import bmesh
import bpy
from mathutils import Vector


def _col(h):
    h = h.lstrip('#')
    srgb = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def _mat(name, color, rough=0.5, emit=None, power=0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = _col(color)
    b.inputs['Roughness'].default_value = rough
    if emit:
        b.inputs['Emission Color'].default_value = _col(emit)
        b.inputs['Emission Strength'].default_value = power
    return m


def _spine(t):
    """point and tangent on the bent spine, t 0 (tail) .. 1 (snout): an arc of ~150°"""
    a0, a1, R = math.radians(-160), math.radians(-15), 0.42
    a = a0 + (a1 - a0) * t
    p = Vector((R * math.cos(a), 0, R * math.sin(a) * 0.85 + 0.1 * t))
    da = Vector((-R * math.sin(a), 0, R * math.cos(a) * 0.85 + 0.1))
    return p, da.normalized()


def _radius(t):
    if t < 0.08:
        return 0.03 + 0.25 * t
    if t < 0.75:
        return 0.05 + 0.07 * math.sin(math.pi * (t - 0.08) / 0.9)
    return max(0.004, 0.11 * (1 - (t - 0.75) / 0.25) ** 0.8)


def build(args=None):
    sc = bpy.context.scene
    body_top = _mat('fish_back', '#5a6670', rough=0.4)
    body_low = _mat('fish_belly', '#e9eef2', rough=0.4)
    fin = _mat('fish_fin', '#22262c', rough=0.5)
    mouth = _mat('fish_mouth', '#c94a52', rough=0.5)
    tooth = _mat('fish_tooth', '#ffffff', rough=0.3)
    stripe = _mat('fish_stripe', '#4fb3e8', rough=0.4)
    bm = bmesh.new()
    rings = []
    N, S = 40, 16
    for i in range(N + 1):
        t = i / N
        p, tan = _spine(t)
        side = Vector((0, 1, 0))
        up = tan.cross(side).normalized()
        r = _radius(t)
        ring = []
        for k in range(S):
            a = 2 * math.pi * k / S
            ring.append(bm.verts.new(p + up * math.cos(a) * r * 1.15 + side * math.sin(a) * r * 0.7))
        rings.append(ring)
    for i in range(N):
        for k in range(S):
            f = bm.faces.new((rings[i][k], rings[i][(k + 1) % S], rings[i + 1][(k + 1) % S], rings[i + 1][k]))
            f.smooth = True
    bm.faces.new(list(reversed(rings[0])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    # back dark / belly light by the face normal relative to the spine's outside
    for f in bm.faces:
        c = f.calc_center_median()
        f.material_index = 0 if (Vector((c.x, 0, c.z)).length > 0.40) else 1
    me = bpy.data.meshes.new('fish')
    bm.to_mesh(me)
    bm.free()
    for m in (body_top, body_low, fin, mouth, tooth, stripe):
        me.materials.append(m)
    ob = bpy.data.objects.new('fish', me)
    sc.collection.objects.link(ob)
    out = [ob]

    def plate(name, pts, m, thick=0.012):
        bm2 = bmesh.new()
        vs = [bm2.verts.new(p) for p in pts]
        f = bm2.faces.new(vs)
        bmesh.ops.solidify(bm2, geom=[f], thickness=thick)
        me2 = bpy.data.meshes.new(name)
        bm2.to_mesh(me2)
        bm2.free()
        me2.materials.append(m)
        o = bpy.data.objects.new(name, me2)
        sc.collection.objects.link(o)
        o.parent = ob
        out.append(o)
        return o

    # dorsal fins on the outside of the curve, tail fin, pectoral fin
    for t0, h in ((0.45, 0.17), (0.25, 0.12)):
        p0, tan = _spine(t0)
        outw = Vector((p0.x, 0, p0.z)).normalized()
        base0 = p0 + outw * _radius(t0)
        p1, _ = _spine(t0 - 0.08)
        base1 = p1 + Vector((p1.x, 0, p1.z)).normalized() * _radius(t0 - 0.08)
        tip = base0 + outw * h - tan * 0.12
        plate('dorsal', [tuple(base0), tuple(tip), tuple(base1)], fin)
    p, tan = _spine(0.0)
    side_n = tan.cross(Vector((0, 1, 0))).normalized()
    plate('tail', [tuple(p), tuple(p - tan * 0.2 + side_n * 0.16), tuple(p - tan * 0.1), tuple(p - tan * 0.2 - side_n * 0.16)], fin)
    p, tan = _spine(0.62)
    plate('pectoral', [tuple(p + Vector((0, -0.07, 0))), tuple(p + Vector((0, -0.08, 0)) - tan * 0.16 + Vector((0, 0, -0.1))), tuple(p + Vector((0, -0.07, 0)) - tan * 0.08)], fin, 0.008)
    # blue lateral stripe along the side facing the camera
    pts = []
    for i in range(6, 33):
        t = i / N
        p, tan = _spine(t)
        pts.append(p + Vector((0, -_radius(t) * 0.72, 0)))
    bm3 = bmesh.new()
    vs = [bm3.verts.new(q) for q in pts]
    vs2 = [bm3.verts.new(q + Vector((0, -0.002, 0)) + (Vector((q.x, 0, q.z)).normalized() * 0.02)) for q in pts]
    for i in range(len(pts) - 1):
        bm3.faces.new((vs[i], vs[i + 1], vs2[i + 1], vs2[i]))
    me3 = bpy.data.meshes.new('stripe'); bm3.to_mesh(me3); bm3.free(); me3.materials.append(stripe)
    st = bpy.data.objects.new('stripe', me3); sc.collection.objects.link(st); st.parent = ob; st['no_outline'] = True; out.append(st)
    # open jaw: a lower jaw wedge hinged under the snout, red mouth inside, teeth along both
    p, tan = _spine(0.86)
    nrm = tan.cross(Vector((0, 1, 0))).normalized()   # toward the inside of the curve
    jaw_tip = p + tan * 0.19 - nrm * 0.13
    plate('jaw', [tuple(p + nrm * 0.0), tuple(jaw_tip), tuple(p - tan * 0.04 - nrm * 0.04)], body_low, 0.05)
    plate('mouth', [tuple(p + tan * 0.0 - nrm * 0.01 + Vector((0, -0.03, 0))), tuple(jaw_tip + Vector((0, -0.03, 0))),
                    tuple(p + tan * 0.17 + Vector((0, -0.03, 0)))], mouth, 0.004)
    for k in range(7):   # teeth: little white triangles on both jaws
        u = 0.15 + k * 0.12
        a = p + (p + tan * 0.18 - p) * u + Vector((0, -0.035, 0))
        b = p + (jaw_tip - p) * u + Vector((0, -0.035, 0))
        plate(f'tooth_u{k}', [tuple(a), tuple(a + tan * 0.018), tuple(a - nrm * 0.03 + tan * 0.009)], tooth, 0.003)
        plate(f'tooth_l{k}', [tuple(b), tuple(b + tan * 0.018), tuple(b + nrm * 0.028 + tan * 0.009)], tooth, 0.003)
    # eye
    p, tan = _spine(0.8)
    e = p + Vector((0, -_radius(0.8) * 0.68, 0)) + Vector((p.x, 0, p.z)).normalized() * 0.03
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.026, location=e, segments=24, ring_count=12)
    eye = bpy.context.active_object; eye.data.materials.append(tooth); eye.parent = ob; out.append(eye)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.014, location=e + Vector((0, -0.016, 0)), segments=24, ring_count=12)
    pu = bpy.context.active_object; pu.data.materials.append(fin); pu.parent = ob; out.append(pu)
    return [ob]
