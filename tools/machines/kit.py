# ORION Media Center - Modelling kit for the pictures of the machines: solids, cuts, lettering, light.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs inside Blender. Every measure is in millimetres; x is to the right of
# somebody standing before the machine, y away from them, z up. The machine
# stands on z = 0 about the origin.

import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector

S = 0.01  # a millimetre in Blender's units


def srgb(colour):
    """A colour written as '#rrggbb', as light."""
    text = colour.lstrip('#')
    out = []
    for i in (0, 2, 4):
        v = int(text[i:i + 2], 16) / 255.0
        out.append(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4)
    return (*out, 1.0)


# ---- outlines: lists of points, counter-clockwise ----

def circle(r, cx=0.0, cy=0.0, n=96, from_=0.0, to=360.0):
    steps = n if to - from_ >= 360.0 else n + 1
    span = to - from_
    return [(cx + r * math.cos(math.radians(from_ + span * i / n)),
             cy + r * math.sin(math.radians(from_ + span * i / n))) for i in range(steps)]


def ellipse(rx, ry, cx=0.0, cy=0.0, n=96):
    return [(cx + rx * math.cos(2 * math.pi * i / n), cy + ry * math.sin(2 * math.pi * i / n))
            for i in range(n)]


def superellipse(rx, ry, power=4.0, cx=0.0, cy=0.0, n=128):
    out = []
    for i in range(n):
        a = 2 * math.pi * i / n
        c, s = math.cos(a), math.sin(a)
        out.append((cx + rx * math.copysign(abs(c) ** (2 / power), c),
                    cy + ry * math.copysign(abs(s) ** (2 / power), s)))
    return out


def outline(points, radius=0.0, n=8):
    """A polygon with its corners rounded; radius for all or one per corner."""
    count = len(points)
    radii = list(radius) if isinstance(radius, (list, tuple)) else [radius] * count
    out = []
    for i in range(count):
        p = Vector(points[i])
        a = Vector(points[i - 1]) - p
        b = Vector(points[(i + 1) % count]) - p
        r = radii[i]
        if r <= 0.0 or a.length < 1e-6 or b.length < 1e-6:
            out.append((p.x, p.y))
            continue
        ua, ub = a.normalized(), b.normalized()
        half = math.acos(max(-1.0, min(1.0, ua.dot(ub)))) * 0.5
        if half < 1e-3 or half > math.pi * 0.5 - 1e-3:
            out.append((p.x, p.y))
            continue
        back = min(r / math.tan(half), a.length * 0.499, b.length * 0.499)
        r = back * math.tan(half)
        start, end = p + ua * back, p + ub * back
        middle = p + (ua + ub).normalized() * (r / math.sin(half))
        a0 = math.atan2(start.y - middle.y, start.x - middle.x)
        a1 = math.atan2(end.y - middle.y, end.x - middle.x)
        turn = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        for k in range(n + 1):
            t = a0 + turn * k / n
            out.append((middle.x + r * math.cos(t), middle.y + r * math.sin(t)))
    return out


def rrect(w, h, r=0.0, cx=0.0, cy=0.0, n=8):
    """A rectangle about a point; r one radius or (lower left, lower right, upper right, upper left)."""
    x0, x1, y0, y1 = cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2
    return outline([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], r, n)


def inset(points, by):
    """The outline moved inward by that much."""
    count = len(points)
    area = sum(points[i][0] * points[(i + 1) % count][1] - points[(i + 1) % count][0] * points[i][1]
               for i in range(count))
    side = 1.0 if area > 0 else -1.0
    out = []
    for i in range(count):
        p = Vector(points[i])
        a = (p - Vector(points[i - 1]))
        b = (Vector(points[(i + 1) % count]) - p)
        if a.length < 1e-9:
            a = b
        if b.length < 1e-9:
            b = a
        na = Vector((-a.y, a.x)).normalized() * side
        nb = Vector((-b.y, b.x)).normalized() * side
        m = na + nb
        if m.length < 1e-6:
            m = na
        m = m / max(m.dot(na), 0.25) if abs(m.dot(na)) > 1e-6 else na
        out.append((p.x + m.x * by, p.y + m.y * by))
    return out


FONTS = {
    'sans': 'arial.ttf', 'bold': 'arialbd.ttf', 'black': 'ariblk.ttf', 'italic': 'ariali.ttf',
    'bolditalic': 'arialbi.ttf', 'narrow': 'ARIALN.TTF', 'narrowbold': 'ARIALNB.TTF',
    'wide': 'framd.ttf', 'serif': 'georgiab.ttf', 'times': 'timesbd.ttf', 'light': 'segoeuil.ttf',
    'ui': 'segoeui.ttf', 'semibold': 'seguisb.ttf', 'round': 'ARLRDBD.TTF', 'impact': 'impact.ttf',
    'century': 'GOTHIC.TTF', 'centurybold': 'GOTHICB.TTF', 'bahn': 'bahnschrift.ttf',
    'mono': 'consolab.ttf', 'tre': 'trebucbd.ttf', 'verdana': 'verdanab.ttf',
}


def tangled(points, by):
    """Whether the outline moved inward by that much crosses itself."""
    moved = inset(points, by)
    for i in range(len(points)):
        a = Vector(points[i]) - Vector(points[i - 1])
        b = Vector(moved[i]) - Vector(moved[i - 1])
        if a.length > 1e-6 and a.dot(b) < -1e-9:
            return True
    return False


class Kit:
    """What a machine is built with. Parts are Blender objects."""

    def __init__(self):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.scene = bpy.context.scene
        self.materials = {}
        self.fonts = {}
        self.count = 0
        self.marks = {}

    # ---- what things are made of ----

    def material(self, colour, rough=0.45, metal=0.0, coat=0.0, spec=0.5, bevel=0.7, glow=0.0,
                 grain=0.0, clear=0.0, glow_colour=None, coat_rough=0.05, speck=0.0):
        key = (colour, rough, metal, coat, spec, bevel, glow, grain, clear, glow_colour, coat_rough,
               speck)
        if key in self.materials:
            return self.materials[key]
        m = bpy.data.materials.new(f'm{len(self.materials)}')
        m.use_nodes = True
        nodes, links = m.node_tree.nodes, m.node_tree.links
        shader = nodes.get('Principled BSDF')
        shader.inputs['Base Color'].default_value = srgb(colour)
        shader.inputs['Roughness'].default_value = rough
        shader.inputs['Metallic'].default_value = metal
        shader.inputs['Coat Weight'].default_value = coat
        shader.inputs['Coat Roughness'].default_value = coat_rough
        shader.inputs['Specular IOR Level'].default_value = spec
        if clear > 0.0:
            shader.inputs['Transmission Weight'].default_value = clear
        if glow > 0.0:
            shader.inputs['Emission Color'].default_value = srgb(glow_colour or colour)
            shader.inputs['Emission Strength'].default_value = glow
        normal = None
        if bevel > 0.0:
            # Every edge is a little round, as a moulded one is: it catches the light.
            edge = nodes.new('ShaderNodeBevel')
            edge.samples = 6
            edge.inputs['Radius'].default_value = bevel * S
            normal = edge.outputs['Normal']
        if grain > 0.0:
            noise = nodes.new('ShaderNodeTexNoise')
            noise.inputs['Scale'].default_value = 160.0
            noise.inputs['Detail'].default_value = 3.0
            coords = nodes.new('ShaderNodeTexCoord')
            links.new(coords.outputs['Object'], noise.inputs['Vector'])
            bump = nodes.new('ShaderNodeBump')
            bump.inputs['Strength'].default_value = grain
            bump.inputs['Distance'].default_value = 0.002
            links.new(noise.outputs['Fac'], bump.inputs['Height'])
            if normal is not None:
                links.new(normal, bump.inputs['Normal'])
            normal = bump.outputs['Normal']
        if normal is not None:
            links.new(normal, shader.inputs['Normal'])
        self.materials[key] = m
        return m

    def plastic(self, colour, rough=0.48, **more):
        return self.material(colour, rough=rough, **{'grain': 0.12, **more})

    def gloss(self, colour, rough=0.12, **more):
        return self.material(colour, rough=rough, **{'coat': 0.6, **more})

    def metal(self, colour='#c9ccd1', rough=0.28, **more):
        return self.material(colour, rough=rough, metal=1.0, **more)

    def ink(self, colour, rough=0.5, **more):
        return self.material(colour, rough=rough, **{'bevel': 0.0, **more})

    def light(self, colour, strength=6.0, **more):
        return self.material(colour, rough=0.4, glow=strength, **{'bevel': 0.0, **more})

    # ---- solids ----

    def _object(self, name, mesh, material):
        self.count += 1
        obj = bpy.data.objects.new(f'{name}{self.count}', mesh)
        self.scene.collection.objects.link(obj)
        if material is not None:
            mesh.materials.append(material)
        self._smooth(mesh)
        return obj

    @staticmethod
    def _smooth(mesh, angle=28.0):
        mesh.polygons.foreach_set('use_smooth', [True] * len(mesh.polygons))
        mesh.set_sharp_from_angle(angle=math.radians(angle))
        mesh.update()

    def loft(self, rings, material=None, closed=True, name='loft', caps=True, around=False):
        """A solid through rings of 3D points, all of one count; around: the
        last ring joins the first, as in a hoop."""
        bm = bmesh.new()
        made = [[bm.verts.new(Vector(p) * S) for p in ring] for ring in rings]
        n = len(rings[0])
        if around:
            made.append(made[0])
            caps = False
        for a, b in zip(made, made[1:]):
            for i in range(n if closed else n - 1):
                j = (i + 1) % n
                try:
                    bm.faces.new((a[i], a[j], b[j], b[i]))
                except ValueError:
                    pass
        if caps and closed:
            bm.faces.new(list(reversed(made[0])))
            bm.faces.new(made[-1])
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        return self._object(name, mesh, material)

    @staticmethod
    def _place(axis, p, h):
        if axis == 'z':
            return (p[0], p[1], h)
        if axis == 'y':  # the outline is seen from the front: (x, z)
            return (p[0], h, p[1])
        return (h, p[0], p[1])  # seen from the right: (y, z)

    def prism(self, profile, z0, z1, material=None, round=0.0, axis='z', name='prism', steps=5):
        """An outline drawn out from z0 to z1; round: the radius of its edges
        at z1, or (at z1, at z0)."""
        top, foot = round if isinstance(round, (tuple, list)) else (round, 0.0)
        for by in (top, foot):
            if by > 0.0 and tangled(profile, by):
                print(f'WARNING {name}: an edge of {by} is rounder than a corner of its outline')
        rings = []
        if foot > 0.0:
            for i in range(steps + 1):
                a = math.pi / 2 * i / steps
                rings.append((inset(profile, foot * (1 - math.sin(a))), z0 + foot * (1 - math.cos(a))))
        else:
            rings.append((profile, z0))
        if top > 0.0:
            for i in range(steps + 1):
                a = math.pi / 2 * i / steps
                rings.append((inset(profile, top * (1 - math.cos(a))), z1 - top * (1 - math.sin(a))))
        else:
            rings.append((profile, z1))
        return self.loft([[self._place(axis, p, h) for p in ring] for ring, h in rings], material,
                         name=name)

    def box(self, lo, hi, material=None, r=0.0, round=0.0, name='box', axis='z', n=6):
        """A block between two corners: r rounds the edges along the axis,
        round those at its far end (or both ends, as a pair)."""
        if axis == 'z':
            a, b, h0, h1 = (lo[0], hi[0]), (lo[1], hi[1]), lo[2], hi[2]
        elif axis == 'y':
            a, b, h0, h1 = (lo[0], hi[0]), (lo[2], hi[2]), lo[1], hi[1]
        else:
            a, b, h0, h1 = (lo[1], hi[1]), (lo[2], hi[2]), lo[0], hi[0]
        profile = rrect(a[1] - a[0], b[1] - b[0], r, (a[0] + a[1]) / 2, (b[0] + b[1]) / 2, n)
        return self.prism(profile, h0, h1, material, round, axis, name)

    def lathe(self, shape, material=None, at=(0, 0, 0), n=128, axis='z', name='lathe'):
        """A shape of (radius, height) points turned about an upright line."""
        rings = []
        for r, h in shape:
            ring = []
            for i in range(n):
                a = 2 * math.pi * i / n
                u, v = max(r, 1e-4) * math.cos(a), max(r, 1e-4) * math.sin(a)
                p = self._place(axis, (u, v), h)
                ring.append((p[0] + at[0], p[1] + at[1], p[2] + at[2]))
            rings.append(ring)
        hoop = shape[0][0] > 0.5 and shape[-1][0] > 0.5
        return self.loft(rings, material, name=name, around=hoop)

    def button(self, x, y, z, r, height, material, round=1.0, dish=0.0, axis='z'):
        """A round key; dish: how deep its top is hollowed."""
        shape = [(r, -2.0)]
        for i in range(6):
            a = math.pi / 2 * i / 5
            shape.append((r - round * (1 - math.cos(a)), height - round * (1 - math.sin(a))))
        for i in range(1, 7):
            k = 1 - i / 6
            shape.append(((r - round) * k, height - dish * (1 - k * k)))
        return self.lathe(shape, material, (x, y, z), 72, axis, 'button')

    def tube(self, path, r, material, closed=False, name='tube'):
        curve = bpy.data.curves.new(name, 'CURVE')
        curve.dimensions = '3D'
        curve.bevel_depth = r * S
        curve.bevel_resolution = 6
        curve.use_fill_caps = True
        spline = curve.splines.new('POLY')
        spline.points.add(len(path) - 1)
        for point, p in zip(spline.points, path):
            point.co = (p[0] * S, p[1] * S, p[2] * S, 1.0)
        spline.use_cyclic_u = closed
        return self._from_curve(curve, material, name)

    def _from_curve(self, curve, material, name, place=None):
        holder = bpy.data.objects.new(name, curve)
        self.scene.collection.objects.link(holder)
        bpy.context.view_layer.update()
        mesh = bpy.data.meshes.new_from_object(holder)
        bpy.data.objects.remove(holder)
        bpy.data.curves.remove(curve)
        mesh.materials.clear()
        if place is not None:
            mesh.transform(place)
        return self._object(name, mesh, material)

    # ---- what is on a surface ----

    @staticmethod
    def frame(at, face, turn=0.0):
        """Where a flat thing lies: 'top', 'front', 'back', 'left', 'right' or a normal."""
        normals = {'top': (0, 0, 1), 'front': (0, -1, 0), 'back': (0, 1, 0), 'left': (-1, 0, 0),
                   'right': (1, 0, 0), 'under': (0, 0, -1)}
        n = Vector(normals[face] if isinstance(face, str) else face).normalized()
        if abs(n.z) > 0.98:
            right = Vector((1, 0, 0)) if n.z > 0 else Vector((-1, 0, 0))
            up = n.cross(right)
        else:
            right = Vector((0, 0, 1)).cross(n).normalized()
            up = n.cross(right)
        m = Matrix((right, up, n)).transposed().to_4x4()
        m = Matrix.Translation(Vector(at) * S) @ m @ Matrix.Rotation(math.radians(turn), 4, 'Z')
        return m

    def text(self, words, size, at, material, face='top', font='bold', align='CENTER', turn=0.0,
             deep=0.08, spacing=1.0, stretch=1.0, slant=0.0):
        """Lettering lying on a surface; size is the height of its capitals."""
        curve = bpy.data.curves.new('text', 'FONT')
        curve.body = words
        path = FONTS.get(font, font)
        if not os.path.isabs(path):
            path = os.path.join('C:/Windows/Fonts', path)
        if path not in self.fonts:
            try:
                self.fonts[path] = bpy.data.fonts.load(path)
            except RuntimeError:
                self.fonts[path] = None
        if self.fonts[path] is not None:
            curve.font = self.fonts[path]
        curve.size = size * S / 0.716
        curve.space_character = spacing
        curve.shear = slant
        curve.align_x = align
        curve.align_y = 'CENTER'
        curve.extrude = deep * S
        curve.resolution_u = 6
        place = self.frame(at, face, turn) @ Matrix.Diagonal((stretch, 1.0, 1.0, 1.0))
        return self._from_curve(curve, material, 'text', place)

    def decal(self, shapes, at, material, face='top', turn=0.0, deep=0.08, scale=1.0):
        """Flat shapes on a surface: one outline or several (the holes among them)."""
        if isinstance(shapes[0][0], (int, float)):
            shapes = [shapes]
        curve = bpy.data.curves.new('decal', 'CURVE')
        curve.dimensions = '2D'
        curve.fill_mode = 'BOTH'
        curve.extrude = deep * S
        for shape in shapes:
            spline = curve.splines.new('POLY')
            spline.points.add(len(shape) - 1)
            for point, p in zip(spline.points, shape):
                point.co = (p[0] * S * scale, p[1] * S * scale, 0.0, 1.0)
            spline.use_cyclic_u = True
        return self._from_curve(curve, material, 'decal', self.frame(at, face, turn))

    # ---- cutting and joining ----

    def merge(self, parts, name='merged'):
        """Several solids as one object, their materials kept."""
        parts = [p for p in parts if p is not None]
        if len(parts) == 1:
            return parts[0]
        bpy.ops.object.select_all(action='DESELECT')
        for part in parts:
            part.select_set(True)
        bpy.context.view_layer.objects.active = parts[0]
        bpy.ops.object.join()
        parts[0].name = name
        return parts[0]

    def _boolean(self, target, other, how):
        others = list(other) if isinstance(other, (list, tuple)) else [other]
        tool = self.merge(others, 'tool')
        mod = target.modifiers.new('cut', 'BOOLEAN')
        mod.operation = how
        mod.object = tool
        mod.solver = 'EXACT'
        mod.use_self = True
        mod.material_mode = 'TRANSFER'
        bpy.context.view_layer.objects.active = target
        bpy.context.view_layer.update()
        mesh = bpy.data.meshes.new_from_object(target.evaluated_get(
            bpy.context.evaluated_depsgraph_get()))
        target.modifiers.clear()
        # An exact cut leaves slivers of no width, whose normals point anywhere.
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.02 * S)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=0.02 * S)
        bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(0.2), verts=bm.verts, edges=bm.edges,
                                 delimit={'MATERIAL'})
        bm.to_mesh(mesh)
        bm.free()
        old = target.data
        target.data = mesh
        bpy.data.meshes.remove(old)
        bpy.data.objects.remove(tool)
        self._smooth(mesh)
        return target

    def cut(self, target, other):
        return self._boolean(target, other, 'DIFFERENCE')

    def add(self, target, other):
        return self._boolean(target, other, 'UNION')

    def common(self, target, other):
        return self._boolean(target, other, 'INTERSECT')

    def copy(self, part):
        made = part.copy()
        made.data = part.data.copy()
        self.scene.collection.objects.link(made)
        return made

    def move(self, part, by):
        part.matrix_world = Matrix.Translation(Vector(by) * S) @ part.matrix_world
        return part

    def turn(self, part, degrees, axis='X', about=(0, 0, 0)):
        p = Vector(about) * S
        part.matrix_world = (Matrix.Translation(p) @ Matrix.Rotation(math.radians(degrees), 4, axis)
                             @ Matrix.Translation(-p) @ part.matrix_world)
        return part

    def group(self, parts):
        """Parts that move together; pose(group, matrix) places them."""
        return [(p, p.matrix_world.copy()) for p in parts if p is not None]

    @staticmethod
    def pose(group, matrix):
        for part, home in group:
            part.matrix_world = matrix @ home

    @staticmethod
    def hinge(about, degrees, axis='X'):
        p = Vector(about) * S
        return (Matrix.Translation(p) @ Matrix.Rotation(math.radians(degrees), 4, axis)
                @ Matrix.Translation(-p))

    @staticmethod
    def shift(by):
        return Matrix.Translation(Vector(by) * S)

    def even_out(self):
        """Large flat faces keep their own normals, only what is round bends
        the light: without it a face with a hole in it shows how it was cut."""
        for obj in self.scene.collection.objects:
            if obj.type == 'MESH':
                mod = obj.modifiers.new('even', 'WEIGHTED_NORMAL')
                mod.mode = 'FACE_AREA'
                mod.weight = 90
                mod.keep_sharp = True

    @staticmethod
    def show(parts, visible):
        for p in parts:
            part = p[0] if isinstance(p, tuple) else p
            part.hide_render = not visible


# ---- shapes made of lines ----

def stroke(path, width, closed=False):
    """The outline of a line of this width through some points, its corners
    mitred: one shape, or two (the outer and the inner edge) for a loop."""
    pts = [Vector(p) for p in path]
    pts = [p for i, p in enumerate(pts) if i == 0 or (p - pts[i - 1]).length > 1e-4]
    if closed and (pts[0] - pts[-1]).length < 1e-4:
        pts.pop()
    n = len(pts)
    left, right = [], []
    for i in range(n):
        before = pts[i] - pts[i - 1] if (i > 0 or closed) else pts[1] - pts[0]
        after = pts[(i + 1) % n] - pts[i] if (i < n - 1 or closed) else pts[-1] - pts[-2]
        a = Vector((-before.y, before.x)).normalized()
        b = Vector((-after.y, after.x)).normalized()
        m = a + b
        m = a if m.length < 1e-6 else m.normalized()
        long = width * 0.5 / max(m.dot(a), 0.35)
        left.append(tuple(pts[i] + m * long))
        right.append(tuple(pts[i] - m * long))
    if closed:
        return [left, right]
    return [left + right[::-1]]


def smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def along(table, at):
    """A value between those of a table of (place, value), eased by a cubic
    that passes through each without overshooting."""
    if at <= table[0][0]:
        return table[0][1]
    if at >= table[-1][0]:
        return table[-1][1]
    for i in range(len(table) - 1):
        x0, y0 = table[i]
        x1, y1 = table[i + 1]
        if x0 <= at <= x1:
            def slope(j):
                if j <= 0 or j >= len(table) - 1:
                    return 0.0
                a = (table[j][1] - table[j - 1][1]) / (table[j][0] - table[j - 1][0])
                b = (table[j + 1][1] - table[j][1]) / (table[j + 1][0] - table[j][0])
                return 0.0 if a * b <= 0 else 2 * a * b / (a + b)
            h = x1 - x0
            t = (at - x0) / h
            m0, m1 = slope(i) * h, slope(i + 1) * h
            return ((2 * t ** 3 - 3 * t ** 2 + 1) * y0 + (t ** 3 - 2 * t ** 2 + t) * m0
                    + (-2 * t ** 3 + 3 * t ** 2) * y1 + (t ** 3 - t ** 2) * m1)
    return table[-1][1]


def spline(points, n=12, closed=False):
    """A curve through points (Catmull-Rom)."""
    pts = [Vector(p) for p in points]
    count = len(pts)
    out = []
    last = count if closed else count - 1
    for i in range(last):
        p1, p2 = pts[i], pts[(i + 1) % count]
        p0 = pts[i - 1] if (i > 0 or closed) else p1 + (p1 - p2)
        p3 = pts[(i + 2) % count] if (i + 2 < count or closed) else p2 + (p2 - p1)
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * ((2 * p1) + (p2 - p0) * t
                                    + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                                    + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3)))
    if not closed:
        out.append(tuple(pts[-1]))
    return out


def fade_ink(kit, colours, axis, lo, hi, rough=0.35, glow=0.0):
    """Ink whose colour changes along an axis, from lo to hi millimetres."""
    m = bpy.data.materials.new('fade')
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    shader = nodes.get('Principled BSDF')
    shader.inputs['Roughness'].default_value = rough
    coords = nodes.new('ShaderNodeTexCoord')
    split = nodes.new('ShaderNodeSeparateXYZ')
    span = nodes.new('ShaderNodeMapRange')
    ramp = nodes.new('ShaderNodeValToRGB')
    links.new(coords.outputs['Object'], split.inputs[0])
    links.new(split.outputs['XYZ'.index(axis.upper())], span.inputs['Value'])
    span.inputs['From Min'].default_value = lo * S
    span.inputs['From Max'].default_value = hi * S
    links.new(span.outputs['Result'], ramp.inputs[0])
    elements = ramp.color_ramp.elements
    while len(elements) < len(colours):
        elements.new(0.5)
    for i, colour in enumerate(colours):
        elements[i].position = i / (len(colours) - 1)
        elements[i].color = srgb(colour)
    links.new(ramp.outputs[0], shader.inputs['Base Color'])
    if glow > 0.0:
        links.new(ramp.outputs[0], shader.inputs['Emission Color'])
        shader.inputs['Emission Strength'].default_value = glow
    return m


def mark(kit, at, scale=1.0, face='top', colours=('#c8372f', '#e0a92e', '#3f8f86', '#2f6fae'),
         turn=0.0, material=None):
    """The mark of the family of machines a disc like this goes into: a
    standing letter on a lying one."""
    tall = [(-2.6, -6.4), (0.6, -5.4), (0.6, 5.0), (1.4, 5.2), (2.2, 4.4), (2.2, 0.6), (4.4, 1.2),
            (5.4, 2.8), (5.2, 5.0), (3.8, 6.4), (1.0, 7.2), (-2.6, 8.2)]
    left = [(-3.2, -0.4), (-8.4, -2.2), (-9.6, -3.6), (-7.8, -4.8), (-3.2, -4.6), (-3.2, -3.2),
            (-6.0, -3.2), (-3.2, -2.2)]
    low = [(-3.2, -4.8), (-7.6, -5.0), (-5.6, -5.8), (-3.2, -6.2)]
    right = [(1.2, -0.6), (4.6, -0.2), (8.6, -1.4), (9.2, -2.8), (7.0, -4.2), (1.2, -6.0),
             (1.2, -4.2), (5.4, -2.6), (3.8, -2.0), (1.2, -2.6)]
    parts = []
    for shape, colour in zip((tall, left, low, right), colours):
        parts.append(kit.decal(shape, at, material or kit.ink(colour), face, turn, scale=scale))
    return parts


def bend(kit, part, how, step=(8.0, 8.0), above=None):
    """Moves every point of a solid by a rule in millimetres, how(x, y, z) ->
    (x, y, z), after cutting its faces into a grid fine enough to follow."""
    bm = bmesh.new()
    bm.from_mesh(part.data)
    bm.transform(part.matrix_world)
    lo = [min(v.co[i] for v in bm.verts) / S for i in range(3)]
    hi = [max(v.co[i] for v in bm.verts) / S for i in range(3)]
    for axis in (0, 1):
        if not step[axis]:
            continue
        count = int((hi[axis] - lo[axis]) / step[axis])
        for i in range(1, count + 1):
            co, no = [0.0, 0.0, 0.0], [0.0, 0.0, 0.0]
            co[axis] = (lo[axis] + (hi[axis] - lo[axis]) * i / (count + 1)) * S
            no[axis] = 1.0
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:],
                                   plane_co=co, plane_no=no, dist=1e-6)
    for v in bm.verts:
        p = v.co / S
        if above is None or p.z > above:
            v.co = Vector(how(p.x, p.y, p.z)) * S
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bm.to_mesh(part.data)
    bm.free()
    part.matrix_world = Matrix.Identity(4)
    kit._smooth(part.data)
    return part


def drape(kit, part, height, step=(5.0, 5.0)):
    """Lays a flat thing made at z = 0 on a curved surface, height(x, y)."""
    return bend(kit, part, lambda x, y, z: (x, y, z + height(x, y)), step)


class Keys:
    """A keyboard: rows of keys with hollowed tops, on a deck that may slope."""

    def __init__(self, kit, at, pitch=19.0, slope=0.0, high=9.0, material=None, ink=None, size=3.6,
                 top=0.76, font='bold'):
        self.kit, self.at, self.pitch, self.slope = kit, at, pitch, slope
        self.high, self.material, self.ink, self.size, self.top, self.font = high, material, ink, size, top, font
        self.parts, self.words = [], []

    def key(self, column, row, wide=1.0, name=None, material=None, ink=None, deep=1.0):
        """column and row count keys from the left end of the front row."""
        k, p = self.kit, self.pitch
        x0 = self.at[0] + column * p
        y0 = self.at[1] + row * p
        z0 = self.at[2] + (row * p) * self.slope
        w, d = wide * p - 1.6, deep * p - 1.6
        cx, cy = x0 + wide * p / 2, y0 + deep * p / 2
        lift = z0 + self.slope * d / 2
        def ring(share_x, share_y, z, back=0.0):
            return [(cx + a, cy + b + back, z + self.slope * b) for a, b in
                    rrect(w * share_x, d * share_y, 1.6, 0, 0, 3)]
        tw = 1 - (1 - self.top) / max(wide, 1.0)
        td = 1 - (1 - self.top) / max(deep, 1.0)
        rings = [ring(1, 1, lift), ring(tw + (1 - tw) * 0.3, td + (1 - td) * 0.3, lift + self.high * 0.75, 0.6),
                 ring(tw, td, lift + self.high, 1.0),
                 ring(tw * 0.8, td * 0.8, lift + self.high - 0.35, 1.0)]
        self.parts.append(k.loft(rings, material or self.material))
        if name:
            self.words.append(k.text(name, self.size if len(name) < 3 else self.size * 0.56,
                                     (cx, cy + 1.0, lift + self.high - 0.1), ink or self.ink,
                                     (0, -self.slope, 1), self.font, deep=0.3))

    def row(self, row, start, names, wide=1.0):
        for i, name in enumerate(names):
            self.key(start + i * wide, row, wide, name if name.strip() else None)
        return start + len(names) * wide


# ---- the names of the makers, drawn as lines ----

def sega(kit, at, size, ink, face='top', turn=0.0, deep=0.08, gap=1.5):
    """Four letters of even strokes, as on the maker's machines."""
    letters = [
        [(4.6, 5), (1.6, 5), (0.5, 4.2), (0.5, 3.5), (1.4, 2.7), (3.7, 2.3), (4.5, 1.5),
         (4.5, 0.8), (3.5, 0), (0.4, 0)],
        [(4.6, 5), (1.7, 5), (0.5, 3.8), (0.5, 1.2), (1.7, 0), (4.6, 0)],
        [(4.6, 5), (1.7, 5), (0.5, 3.8), (0.5, 1.2), (1.7, 0), (4.5, 0), (4.5, 2.5), (2.6, 2.5)],
        [(0.0, 0), (1.9, 5), (2.9, 5), (4.8, 0)],
    ]
    k = size / 6.0
    parts = []
    wide = 4 * 5.0 + 3 * gap
    for i, line in enumerate(letters):
        x0 = -wide / 2 + i * (5.0 + gap)
        pts = [((x + x0) * k, (y - 2.5) * k) for x, y in line]
        parts.append(kit.decal(stroke(pts, 1.25 * k), at, ink, face, turn, deep))
    pts = [((x - wide / 2 + 5.0 + gap) * k, (2.5 - 2.5) * k) for x in (1.6, 4.5)]
    parts.append(kit.decal(stroke(pts, 1.0 * k), at, ink, face, turn, deep))
    return parts


def oval(kit, words, at, wide, ink, face='top', turn=0.0, deep=0.08, font='GILB____.TTF'):
    """A name in a long rounded frame."""
    tall = wide * 0.27
    line = wide * 0.022
    outer = rrect(wide, tall, tall / 2 - 0.01, n=16)
    inner = rrect(wide - 2 * line, tall - 2 * line, tall / 2 - line - 0.01, n=16)
    return [kit.decal([outer, inner], at, ink, face, turn, deep),
            kit.text(words, tall * 0.5, at, ink, face, font, turn=turn, deep=deep)]


def power_sign(kit, at, size, ink, face='top', turn=0.0):
    """A ring open at its top with a bar in the gap."""
    ring = [(size * math.cos(a), size * math.sin(a)) for a in
            [math.radians(60 - 300 * i / 28) for i in range(29)]]
    return [kit.decal(stroke(ring, size * 0.3), at, ink, face, turn),
            kit.decal(rrect(size * 0.3, size * 1.1, 0, 0, size * 0.75), at, ink, face, turn)]


# ---- things on the front of a handheld: (x, z) on a plane at y, the eye before it ----

def dpad(kit, x, z, arm, wide, y, lift, material, round=0.6, hub=0.0):
    """A cross-shaped key: arm from its middle to an end, wide across an arm."""
    a, b = arm, wide / 2
    shape = outline([(-b, -a), (b, -a), (b, -b), (a, -b), (a, b), (b, b), (b, a), (-b, a), (-b, b),
                     (-a, b), (-a, -b), (-b, -b)], [1, 1, 0.3] * 4, 3)
    parts = [kit.prism([(x + p, z + q) for p, q in shape], y + 1.5, y - lift, material, (round, 0),
                       axis='y')]
    if hub:
        parts.append(kit.lathe([(hub, y - lift - 0.02), (hub * 0.5, y - lift + 0.25),
                                (0.1, y - lift + 0.3)], material, (x, 0, z), 32, 'y'))
    return parts


def key(kit, x, z, r, y, lift, material, label=None, ink=None, size=None, dish=0.3, font='bold',
        round=0.7):
    """A round key that stands out of the front."""
    shape = [(r, y + 1.5)]
    for i in range(6):
        a = math.pi / 2 * i / 5
        shape.append((r - round * (1 - math.cos(a)), y - lift + round * (1 - math.sin(a))))
    for i in range(1, 6):
        q = (r - round) * (1 - i / 5)
        shape.append((max(q, 0.05), y - lift + dish * (1 - (q / (r - round)) ** 2)))
    parts = [kit.lathe(shape, material, (x, 0, z), 56, 'y')]
    if label:
        parts.append(kit.text(label, size or r * 0.85, (x, y - lift + dish * 0.9, z), ink, 'front',
                              font))
    return parts


def pane(kit, x0, z0, x1, z1, y, off='#23262b', on='#cfe0f2', strength=1.6, r=0.6, rough=0.12):
    """A screen: dark glass, and the same one lit. Its corners go to the scene."""
    shape = rrect(x1 - x0, z1 - z0, r, (x0 + x1) / 2, (z0 + z1) / 2)
    dark = kit.prism(shape, y + 1.0, y - 0.05, kit.gloss(off, rough, bevel=0.0), axis='y')
    glow = kit.prism(shape, y + 1.0, y - 0.05, kit.light(on, strength), axis='y')
    corners = [(x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0)]
    return {'off': [dark], 'on': [glow], 'corners': corners}


def screen_states(kit, *panes):
    """closed and lit for a machine whose light is its screen."""
    def set_to(on):
        for p in panes:
            kit.show(p['on'], on)
            kit.show(p['off'], not on)
    return {'closed': lambda: set_to(False), 'lit': lambda: set_to(True)}
