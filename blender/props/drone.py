"""Indoor inventory drone (original industrial design, no brand marks), Blender native z-up metres.

Four ducted fans (indoor safety), a tapered satin shell split by a dark seam, a gimbal camera in the nose, a lidar
dome, side scanner bars with an accent emitter line, skids and an underside battery with charging contacts.
Propellers are real twisted blades that rotate (keyframed, so motion blur smears them), plus a faint blur disc.

    { "script": "blender/props/drone.py", "fit": 0.8,
      "args": { "spin": true, "spinRate": 0.23, "shell": "#ecebe6", "accent": "#ff6a13", "led": 18, "scanGlow": 12,
                "searchlight": { "power": 400, "angle": 30, "down": 0.5 }, "scan": { "power": 600, "side": 1 } } }

Forward is +x. Real size ≈ 0.72 m across the ducts.
"""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector


def _col(h):
    h = h.lstrip('#')
    srgb = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def _mat(name, color, rough=0.4, metal=0.0, coat=0.0, emit=None, emit_power=0.0, alpha=1.0, transmission=0.0, ior=1.45, coat_rough=0.08):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = _col(color)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    b.inputs['Coat Weight'].default_value = coat
    b.inputs['Coat Roughness'].default_value = coat_rough
    b.inputs['Transmission Weight'].default_value = transmission
    b.inputs['IOR'].default_value = ior
    if emit:
        b.inputs['Emission Color'].default_value = _col(emit)
        b.inputs['Emission Strength'].default_value = emit_power
    if alpha < 1:
        b.inputs['Alpha'].default_value = alpha
    return m


def _satin(name, color):
    """painted composite shell: satin base, a faint micro-noise in roughness so highlights aren't plastic-perfect"""
    m = _mat(name, color, rough=0.32, coat=0.5, coat_rough=0.15)
    nt = m.node_tree
    b = nt.nodes['Principled BSDF']
    tc = nt.nodes.new('ShaderNodeTexCoord')
    nz = nt.nodes.new('ShaderNodeTexNoise')
    nz.inputs['Scale'].default_value = 60
    nz.inputs['Detail'].default_value = 4
    nt.links.new(tc.outputs['Object'], nz.inputs['Vector'])
    mr = nt.nodes.new('ShaderNodeMapRange')
    mr.inputs['To Min'].default_value = 0.26
    mr.inputs['To Max'].default_value = 0.4
    nt.links.new(nz.outputs['Fac'], mr.inputs['Value'])
    nt.links.new(mr.outputs['Result'], b.inputs['Roughness'])
    return m


def _carbon(name='carbon'):
    m = _mat(name, '#141518', rough=0.32, coat=0.7)
    nt = m.node_tree
    b = nt.nodes['Principled BSDF']
    tc = nt.nodes.new('ShaderNodeTexCoord')
    chk = nt.nodes.new('ShaderNodeTexChecker')
    chk.inputs['Scale'].default_value = 260
    chk.inputs['Color1'].default_value = _col('#1d1e22')
    chk.inputs['Color2'].default_value = _col('#0c0d0f')
    nt.links.new(tc.outputs['Object'], chk.inputs['Vector'])
    nt.links.new(chk.outputs['Color'], b.inputs['Base Color'])
    return m


def _smooth(ob):
    for p in ob.data.polygons:
        p.use_smooth = True
    return ob


def _obj(name, bm, mat):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def _prim(kind, name, mat, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), **kw):
    getattr(bpy.ops.mesh, f'primitive_{kind}_add')(location=loc, rotation=rot, **kw)
    ob = bpy.context.active_object
    ob.name = name
    ob.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    ob.data.materials.append(mat)
    return ob


def _bevel(ob, width, segments=4, angle=40):
    mod = ob.modifiers.new('bevel', 'BEVEL')
    mod.width = width
    mod.segments = segments
    mod.limit_method = 'ANGLE'
    mod.angle_limit = math.radians(angle)
    mod.harden_normals = False
    return _smooth(ob)


def _taper(ob, factor, axis='X'):
    mod = ob.modifiers.new('taper', 'SIMPLE_DEFORM')
    mod.deform_method = 'TAPER'
    mod.factor = factor
    mod.deform_axis = axis
    return ob


def _rounded_box(name, mat, loc, size, bevel, taper=0.0, segs=6, rot=(0, 0, 0), axis='Z'):
    ob = _prim('cube', name, mat, loc=loc, rot=rot, scale=(size[0] / 2, size[1] / 2, size[2] / 2))
    # subdivide so the taper can bend it
    if taper:
        mod = ob.modifiers.new('sub', 'SUBSURF')
        mod.subdivision_type = 'SIMPLE'
        mod.levels = mod.render_levels = 3
    _bevel(ob, bevel, segs, angle=30)
    if taper:
        # taper applies after the bevel, so the rounded edges keep their shape
        _taper(ob, taper, axis)
    return ob


def _spun(name, mat, profile, center, segs=72):
    """revolve a closed (r, z) profile around the z axis at center"""
    bm = bmesh.new()
    vs = [bm.verts.new((r, 0, z)) for r, z in profile]
    edges = [bm.edges.new((vs[i], vs[(i + 1) % len(vs)])) for i in range(len(vs))]
    bmesh.ops.spin(bm, geom=vs + edges, axis=(0, 0, 1), cent=(0, 0, 0), angle=2 * math.pi, steps=segs, use_duplicate=False)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.translate(bm, verts=bm.verts, vec=Vector(center))
    ob = _obj(name, bm, mat)
    return _smooth(ob)


def _blade_mesh(bm, r0, r1, chord0, chord1, twist0, twist1, thick, phase, n=14):
    """one twisted, tapered aerofoil blade from radius r0 to r1 (in the xy plane, rotating about z)"""
    rings = []
    for i in range(n + 1):
        t = i / n
        r = r0 + (r1 - r0) * t
        c = chord0 + (chord1 - chord0) * t
        c *= 1 - 0.55 * max(0, t - 0.8) / 0.2   # rounded tip
        tw = math.radians(twist0 + (twist1 - twist0) * t)
        th = thick * (1 - 0.6 * t)
        # lens section: leading edge round, trailing edge thin (6 points)
        sec = [(-c * 0.5, 0), (-c * 0.25, th * 0.9), (c * 0.2, th * 0.6), (c * 0.5, 0), (c * 0.2, -th * 0.25), (-c * 0.25, -th * 0.35)]
        ring = []
        for (u, w) in sec:
            # rotate the section by the twist around the blade's radial axis, then place it at radius r
            uu = u * math.cos(tw) - w * math.sin(tw)
            ww = u * math.sin(tw) + w * math.cos(tw)
            x, y = r, uu
            ring.append(bm.verts.new((x * math.cos(phase) - y * math.sin(phase), x * math.sin(phase) + y * math.cos(phase), ww)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for k in range(6):
            bm.faces.new((a[k], a[(k + 1) % 6], b[(k + 1) % 6], b[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])


def build(args=None):
    args = args or {}
    sc = bpy.context.scene
    shell = _satin('shell', args.get('shell', '#ecebe6'))
    graphite = _mat('graphite', '#2a2c31', rough=0.42, coat=0.3)
    darkm = _mat('dark', '#16171a', rough=0.5)
    accent = _mat('accent', args.get('accent', '#ff6a13'), rough=0.3, coat=0.8)
    rubber = _mat('rubber', '#0c0c0d', rough=0.85)
    carbon = _carbon()
    anod = _mat('anodized', '#30333a', rough=0.26, metal=1.0)
    steel = _mat('steel', '#c3c6cc', rough=0.16, metal=1.0)
    gold = _mat('gold', '#d9a64a', rough=0.2, metal=1.0)
    glass = _mat('glass', '#05060a', rough=0.02, coat=1.0, coat_rough=0.0)
    led = args.get('led', 18)
    green = _mat('nav_green', '#0b0b0b', emit='#38ff9a', emit_power=led)
    red = _mat('nav_red', '#0b0b0b', emit='#ff2a2a', emit_power=led)
    white = _mat('nav_white', '#0b0b0b', emit='#eef4ff', emit_power=led * 0.8)
    scanm = _mat('scan_emitter', '#0b0b0b', emit=args.get('accent', '#ff6a13'), emit_power=args.get('scanGlow', 12))
    ductm = _mat('duct', args.get('duct', '#3a3d43'), rough=0.38, coat=0.4)
    obs = []

    # ---------------------------------------------------------------- fuselage
    # upper shell: a long rounded box, tapered toward the nose; lower graphite tub; a dark seam between
    top = _rounded_box('shell_top', shell, (0, 0, 0.072), (0.34, 0.15, 0.05), 0.022, taper=-0.8, axis='X')
    obs.append(top)
    seam = _rounded_box('seam', darkm, (0, 0, 0.046), (0.332, 0.142, 0.008), 0.004)
    obs.append(seam)
    tub = _rounded_box('tub', graphite, (-0.005, 0, 0.026), (0.32, 0.13, 0.034), 0.014)
    obs.append(tub)
    # sculpted nose cap and tail cap (rounded, sloped)
    nose = _prim('uv_sphere', 'nose', shell, loc=(0.16, 0, 0.058), scale=(0.055, 0.074, 0.038), segments=48, ring_count=24)
    obs.append(_smooth(nose))
    tail = _prim('uv_sphere', 'tail', shell, loc=(-0.165, 0, 0.062), scale=(0.035, 0.07, 0.032), segments=48, ring_count=24)
    obs.append(_smooth(tail))
    # accent stripe along the spine + a raised spine fairing
    spine = _rounded_box('spine', shell, (-0.02, 0, 0.1), (0.2, 0.07, 0.016), 0.007)
    obs.append(spine)
    obs.append(_rounded_box('stripe', accent, (0.07, 0, 0.1085), (0.075, 0.012, 0.002), 0.0008, segs=2))
    # vent slots on the rear of the spine
    for k in range(6):
        obs.append(_rounded_box(f'vent{k}', darkm, (-0.085 + k * 0.011, 0, 0.1085), (0.004, 0.05, 0.002), 0.0008, segs=2))
    # lidar: collar + dark glass dome + status ring
    obs.append(_bevel(_prim('cylinder', 'lidar_base', graphite, loc=(-0.04, 0, 0.115), radius=0.03, depth=0.016, vertices=64), 0.003, 3))
    dome = _prim('uv_sphere', 'lidar_dome', glass, loc=(-0.04, 0, 0.123), scale=(0.026, 0.026, 0.02), segments=48, ring_count=24)
    obs.append(_smooth(dome))
    obs.append(_prim('torus', 'lidar_ring', _mat('status', '#0b0b0b', emit=args.get('accent', '#ff6a13'), emit_power=led), loc=(-0.04, 0, 0.1235),
                     major_radius=0.0305, minor_radius=0.0016, major_segments=96, minor_segments=8))
    # side scanner bars: dark glass with an accent emitter line
    for s in (-1, 1):
        obs.append(_rounded_box(f'scanbar{s}', glass, (0.04, s * 0.076, 0.07), (0.12, 0.008, 0.022), 0.004))
        obs.append(_rounded_box(f'scanline{s}', scanm, (0.04, s * 0.0805, 0.07), (0.1, 0.0015, 0.0025), 0.0006, segs=2))
        # small screws on the shell flank
        for x in (-0.12, 0.12):
            obs.append(_prim('cylinder', f'screw{s}{x}', steel, loc=(x, s * 0.0752, 0.058), rot=(math.pi / 2, 0, 0), radius=0.003, depth=0.002, vertices=16))

    # ---------------------------------------------------------------- arms + ducted fans
    duct_r, duct_h = 0.115, 0.06
    span = 0.25  # body centre to duct centre
    # duct profile (r, z): bellmouth lip at the top, thin trailing edge at the bottom
    R = duct_r
    prof = [(R, -duct_h / 2), (R + 0.003, -duct_h / 2 + 0.001), (R + 0.007, 0.0), (R + 0.009, duct_h / 2 - 0.005),
            (R + 0.006, duct_h / 2), (R + 0.0, duct_h / 2 - 0.001), (R - 0.004, duct_h / 2 - 0.007), (R - 0.002, duct_h / 2 - 0.013)]
    props = []
    for i, a in enumerate((45, 135, 225, 315)):
        r = math.radians(a)
        d = Vector((math.cos(r), math.sin(r), 0))
        c = d * span
        cz = 0.07
        duct = _spun(f'duct{i}', ductm, prof, (c.x, c.y, cz))
        obs.append(duct)
        # graphite inner liner band + accent lip on the front ducts
        obs.append(_spun(f'liner{i}', graphite, [(R - 0.0005, -duct_h / 2 + 0.004), (R + 0.0015, -duct_h / 2 + 0.004), (R + 0.0015, duct_h / 2 - 0.024), (R - 0.0005, duct_h / 2 - 0.024)], (c.x, c.y, cz)))
        # arm: a tapered, rounded beam from the body to the duct wall
        L = span - duct_r - 0.035
        mid = d * (0.09 + L / 2)
        arm = _rounded_box(f'arm{i}', shell if i < 2 else shell, (mid.x, mid.y, 0.07), (L + 0.03, 0.036, 0.026), 0.011, rot=(0, 0, r))
        obs.append(arm)
        obs.append(_rounded_box(f'armseam{i}', darkm, (mid.x, mid.y, 0.0565), (L + 0.02, 0.03, 0.004), 0.0015, rot=(0, 0, r)))
        # motor pod with 3 aerofoil struts to the duct (below the prop)
        mz = cz - 0.008
        obs.append(_bevel(_prim('cylinder', f'motor{i}', anod, loc=(c.x, c.y, mz), radius=0.024, depth=0.03, vertices=64), 0.003, 3))
        obs.append(_bevel(_prim('cylinder', f'bell{i}', steel, loc=(c.x, c.y, mz + 0.019), radius=0.02, depth=0.008, vertices=64), 0.002, 2))
        for k in range(3):
            sa = r + math.pi + k * 2 * math.pi / 3
            sd = Vector((math.cos(sa), math.sin(sa), 0))
            sm = c + sd * (0.024 + (duct_r - 0.024) / 2)
            obs.append(_rounded_box(f'strut{i}{k}', graphite, (sm.x, sm.y, mz - 0.01), (duct_r - 0.02, 0.006, 0.014), 0.0025, rot=(0, 0, sa)))
        # nav light strip on the outer duct rim (front white/green, rear red)
        navm = (green if d.x > 0 else red)
        ang = r
        obs.append(_rounded_box(f'nav{i}', navm, (c.x + d.x * (R + 0.0095), c.y + d.y * (R + 0.0095), cz + 0.006), (0.004, 0.03, 0.006), 0.0015, segs=2, rot=(0, 0, ang)))
        # the propeller: hub + 2 twisted blades, its own object so it can spin
        bm = bmesh.new()
        for ph in (0, math.pi):
            _blade_mesh(bm, 0.012, duct_r - 0.006, 0.026, 0.018, 28, 11, 0.004, ph)
        pr = _obj(f'prop{i}', bm, carbon)
        _smooth(pr)
        hub = _prim('cylinder', f'hub{i}', steel, radius=0.011, depth=0.012, vertices=32)
        cap = _prim('uv_sphere', f'cap{i}', darkm, loc=(0, 0, 0.006), radius=0.009, segments=24, ring_count=12)
        bpy.ops.object.select_all(action='DESELECT')
        for o in (pr, hub, cap):
            o.select_set(True)
        bpy.context.view_layer.objects.active = pr
        bpy.ops.object.join()
        pr.location = (c.x, c.y, mz + 0.03)
        props.append((pr, 1 if i % 2 == 0 else -1))
        if args.get('spin', True):
            disc = _prim('cylinder', f'blur{i}', _mat(f'blur{i}', '#1c1d20', rough=0.4, alpha=0.07), loc=(c.x, c.y, mz + 0.03),
                         radius=duct_r - 0.006, depth=0.0012, vertices=96)
            obs.append(disc)

    # ---------------------------------------------------------------- nose gimbal camera
    obs.append(_rounded_box('yoke', graphite, (0.17, 0, 0.012), (0.03, 0.06, 0.03), 0.008))
    ball = _prim('uv_sphere', 'gimbal', _mat('gimbal', '#24262b', rough=0.3, coat=0.6), loc=(0.19, 0, -0.008), radius=0.03, segments=64, ring_count=32)
    obs.append(_smooth(ball))
    obs.append(_bevel(_prim('cylinder', 'lens_barrel', darkm, loc=(0.214, 0, -0.008), rot=(0, math.pi / 2, 0), radius=0.017, depth=0.014, vertices=64), 0.002, 2))
    obs.append(_prim('uv_sphere', 'lens', glass, loc=(0.221, 0, -0.008), scale=(0.004, 0.0145, 0.0145), segments=96, ring_count=48))
    coat = _mat('lens_coat', '#2a1a5e', rough=0.04, metal=0.7, coat=1.0, coat_rough=0.0)
    obs.append(_prim('uv_sphere', 'lens_inner', coat, loc=(0.2195, 0, -0.008), scale=(0.003, 0.009, 0.009), segments=64, ring_count=32))
    obs.append(_prim('torus', 'lens_iris', darkm, loc=(0.2205, 0, -0.008), rot=(0, math.pi / 2, 0), major_radius=0.0115, minor_radius=0.0012, major_segments=64))
    obs.append(_prim('torus', 'lens_ring', steel, loc=(0.2215, 0, -0.008), rot=(0, math.pi / 2, 0), major_radius=0.0155, minor_radius=0.0014, major_segments=64))
    obs.append(_prim('cylinder', 'tof', glass, loc=(0.207, 0.024, 0.052), rot=(0, math.pi / 2, 0), radius=0.004, depth=0.004, vertices=24))
    obs.append(_prim('cylinder', 'tof2', glass, loc=(0.207, -0.024, 0.052), rot=(0, math.pi / 2, 0), radius=0.004, depth=0.004, vertices=24))
    obs.append(_rounded_box('headlight', white, (0.205, 0, 0.03), (0.004, 0.05, 0.004), 0.0015, segs=2))

    # ---------------------------------------------------------------- battery + skids
    obs.append(_rounded_box('battery', graphite, (-0.02, 0, -0.002), (0.2, 0.09, 0.03), 0.008))
    for k in range(7):
        obs.append(_rounded_box(f'grip{k}', darkm, (-0.09 + k * 0.012, 0, -0.0175), (0.005, 0.07, 0.002), 0.0008, segs=2))
    for s in (-1, 1):
        obs.append(_rounded_box(f'contact{s}', gold, (0.06, s * 0.02, -0.0175), (0.016, 0.008, 0.002), 0.0008, segs=2))
    for s in (-1, 1):
        y = s * 0.085
        # two angled struts per side and a skid tube with rounded ends
        for x in (-0.09, 0.09):
            # strut from the battery's lower edge out and down to the skid
            obs.append(_prim('cylinder', f'strut{s}{x}', carbon, loc=(x, s * 0.0625, -0.037), rot=(s * 0.733, 0, 0), radius=0.0055, depth=0.07, vertices=20))
        obs.append(_smooth(_prim('cylinder', f'skid{s}', carbon, loc=(0, y, -0.062), rot=(0, math.pi / 2, 0), radius=0.007, depth=0.26, vertices=24)))
        for x in (-0.13, 0.13):
            obs.append(_smooth(_prim('uv_sphere', f'skidend{s}{x}', rubber, loc=(x, y, -0.062), radius=0.0075, segments=16, ring_count=8)))

    # ---------------------------------------------------------------- join the static parts
    bpy.ops.object.select_all(action='DESELECT')
    for o in obs:
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            bpy.ops.object.modifier_apply(modifier=mod.name)
        o.select_set(True)
    bpy.context.view_layer.objects.active = top
    bpy.ops.object.join()
    body = top
    body.name = 'drone'
    out = [body]

    # spinning props: children of the body, one key per frame. Speed ramps with spinUp [start, dur] / spinDown [start, dur]
    # (rev per frame; opposite directions per diagonal), so a motor visibly starts or stops.
    rate = args.get('spinRate', 0.23) if args.get('spin', True) else 0
    N = sc.frame_end + 1
    up, down = args.get('spinUp'), args.get('spinDown')

    def speed(f):
        v = 1.0
        if up:
            t = min(1, max(0, (f - up[0]) / up[1]))
            v *= t * t * (3 - 2 * t)
        if down:
            t = min(1, max(0, (f - down[0]) / down[1]))
            v *= 1 - t * t * (3 - 2 * t)
        return v
    angle, acc = [], 0.0
    for f in range(N + 1):
        angle.append(acc)
        acc += rate * speed(f + 0.5) * 2 * math.pi
    for pr, sgn in props:
        pr.parent = body
        pr.matrix_parent_inverse = body.matrix_world.inverted()
        pr.rotation_euler = (0, 0, 0)
        if rate:
            for f in range(N + 1):
                pr.rotation_euler = (0, 0, sgn * angle[f])
                pr.keyframe_insert('rotation_euler', index=2, frame=f)
            for fc in pr.animation_data.action.fcurves:
                for kp in fc.keyframe_points:
                    kp.interpolation = 'LINEAR'

    # wake [start, dur]: every light on the drone fades up from off (LEDs, scan emitter, lidar ring)
    wake = args.get('wake')
    if wake:
        for m in (green, red, white, scanm, bpy.data.materials['status']):
            inp = m.node_tree.nodes['Principled BSDF'].inputs['Emission Strength']
            full = inp.default_value
            for f, v in ((0, 0), (wake[0], 0), (wake[0] + 2, full * 1.6), (wake[0] + 4, full * 0.3), (wake[0] + wake[1], full)):
                inp.default_value = v
                inp.keyframe_insert('default_value', frame=f)

    def light(name, kind, power, color, loc, aim, size=None, scale=None, blend=0.15):
        ld = bpy.data.lights.new(name, kind)
        ld.energy = power
        ld.color = _col(color)[:3]
        if kind == 'SPOT':
            ld.spot_size = math.radians(size or 40)
            ld.spot_blend = blend
            ld.shadow_soft_size = 0.01
        ob = bpy.data.objects.new(name, ld)
        sc.collection.objects.link(ob)
        ob.location = loc
        ob.rotation_euler = (Vector(aim) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        if scale:
            ob.scale = scale
        ob.parent = body
        ob.matrix_parent_inverse = body.matrix_world.inverted()
        if wake:   # lights come on with the LEDs
            for f, v in ((0, 0), (wake[0] + 2, 0), (wake[0] + wake[1], power)):
                ld.energy = v
                ld.keyframe_insert('energy', frame=f)
        out.append(ob)

    sl = args.get('searchlight')
    if sl:
        light('searchlight', 'SPOT', sl.get('power', 400), sl.get('color', '#fff2e0'), (0.225, 0, -0.008),
              (1.0, 0, -0.008 - sl.get('down', 0.5)), size=sl.get('angle', 30))
    sc_ = args.get('scan')
    if sc_:
        # lidar fan: a vertical row of thin laser spots thrown sideways; in haze each is a ray, on boxes a dotted line
        side = sc_.get('side', 1)
        n, spread = sc_.get('beams', 11), math.radians(sc_.get('spread', 70))
        for k in range(n):
            a = -spread / 2 + spread * k / max(1, n - 1)
            o = (0.04, 0.085 * side, 0.07)
            light(f'scan{k}', 'SPOT', sc_.get('power', 250), sc_.get('color', args.get('accent', '#ff6a13')), o,
                  (0.04, o[1] + side * math.cos(a), 0.07 + math.sin(a)), size=sc_.get('angle', 1.2), blend=0.3)
    return out
