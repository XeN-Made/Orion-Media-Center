# ORION Media Center - Two halves on a hinge: the DS Lite and the 3DS.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Each half is modelled flat on the table, its face up; the upper one is then
# raised about the hinge.

from kit import S, circle, outline, rrect, screen_states, stroke

VIEW = dict(yaw=27.0, pitch=33.0, far=1100.0, focal=6400.0, look=(0.0, 24.0, 34.0))
LIGHT = dict(size=200.0, key=0.95, fill=1.4, rim=1.3, top=0.8)
RAISED = 112.0


def flat_pane(k, x0, y0, x1, y1, z, off, on='#d9e6f4', strength=1.5):
    shape = rrect(x1 - x0, y1 - y0, 0.6, (x0 + x1) / 2, (y0 + y1) / 2)
    dark = k.prism(shape, z - 0.6, z + 0.05, k.gloss(off, 0.14, bevel=0.0))
    glow = k.prism(shape, z - 0.6, z + 0.05, k.light(on, strength))
    return {'off': [dark], 'on': [glow],
            'corners': [(x0, y1, z + 0.1), (x1, y1, z + 0.1), (x1, y0, z + 0.1), (x0, y0, z + 0.1)]}


def cross(k, x, y, arm, wide, z, lift, material):
    a, b = arm, wide / 2
    shape = outline([(-b, -a), (b, -a), (b, -b), (a, -b), (a, b), (b, b), (b, a), (-b, a), (-b, b),
                     (-a, b), (-a, -b), (-b, -b)], [0.8, 0.8, 0.2] * 4, 3)
    return k.prism([(x + p, y + q) for p, q in shape], z - 1, z + lift, material, (0.4, 0))


def make(k, wide, deep, low, high, shell, inner, black_top, pads, ink, screens, named, accent,
         off='#3d4147', on='#d9e6f4', small=False):
    """wide x deep millimetres, the halves low and high thick."""
    hinge_y, hinge_z = deep / 2 - 5.0, low + 1.0
    hole = k.plastic('#08080a', rough=0.7, grain=0.0)
    line = k.ink('#77797f' if ink == 'dark' else '#1a1a1c')
    k.prism(rrect(wide, deep, 6.5, 0, 0, 10), 0.4, low, shell, (1.6, 2.6), steps=5)
    k.prism(rrect(wide - 3.4, deep - 12.5, 4.5, 0, -4.4, 10), low - 1, low + 0.35, inner, (0.3, 0))
    # The hinge: a bar in three pieces.
    r = 5.0
    for x0, x1, material in ((-wide / 2 + 2, -wide / 2 + 17, shell),
                             (-wide / 2 + 17.6, wide / 2 - 17.6, inner),
                             (wide / 2 - 17, wide / 2 - 2, shell)):
        k.prism(circle(r, hinge_y, hinge_z, 40), x0, x1, material, (0.8, 0.8), axis='x')

    # The upper half lies beyond the hinge, its face up, and is raised.
    upper = []
    far = deep - 8.0
    top = low + 0.6
    upper.append(k.prism(outline([(-wide / 2, hinge_y + 4.4), (wide / 2, hinge_y + 4.4),
                                  (wide / 2, hinge_y + far), (-wide / 2, hinge_y + far)],
                                 [1, 1, 6.5, 6.5], 10), top - high, top, shell, (1.4, 2.0), steps=5))
    face = outline([(-wide / 2 + 2, hinge_y + 5.6), (wide / 2 - 2, hinge_y + 5.6),
                    (wide / 2 - 2, hinge_y + far - 2), (-wide / 2 + 2, hinge_y + far - 2)],
                   [1, 1, 5, 5], 10)
    upper.append(k.prism(face, top - 0.6, top + 0.3, black_top, (0.25, 0)))
    (ux0, ux1, uy0, uy1), (lx0, lx1, ly0, ly1) = screens
    second = flat_pane(k, ux0, hinge_y + uy0, ux1, hinge_y + uy1, top + 0.32, off, on)
    upper += second['off'] + second['on']
    for s in () if small else (-1, 1):
        for i in range(3):
            for j in range(2):
                spot = (s * (wide / 2 - 14) + (i - 1) * 3.6, hinge_y + (uy0 + uy1) / 2 + (j - 0.5) * 3.6)
                upper.append(k.prism(circle(0.8, *spot, 14), top, top + 0.36, hole))
    raise_it = k.hinge((0, hinge_y, hinge_z), 180.0 - RAISED - 0.0, 'X')
    for part in upper:
        part.matrix_world = raise_it @ part.matrix_world

    first = flat_pane(k, lx0, ly0, lx1, ly1, low + 0.4, off, on)
    k.decal(stroke(rrect(lx1 - lx0 + 3.4, ly1 - ly0 + 3.4, 1.4, (lx0 + lx1) / 2, (ly0 + ly1) / 2), 0.5,
                   True), (0, 0, low + 0.36), line)
    z = low + 0.35
    cross(k, pads['x'], pads['y'], 7.0, 5.0, z, 1.5, accent)
    for (dx, dy), name in zip(((0, 0),) if small else ((0, 7.4), (7.4, 0), (0, -7.4), (-7.4, 0)), 'XABY'):
        bx, by = pads['bx'] + dx, pads['by'] + dy
        k.button(bx, by, z - 0.4, 5.0 if small else 3.5, 1.9, accent, round=0.5, dish=0.15)
        if not small:
            k.text(name, 2.2, (bx, by, z + 1.45), k.ink('#8c8f95' if ink == 'dark' else '#d5d7da'),
                   font='bold')
    from mathutils import Vector
    corners = [tuple(v / S for v in (raise_it @ (Vector(c) * S))) for c in second['corners']]
    states = screen_states(k, first, second)
    back = [(raise_it @ (Vector((0, hinge_y + far / 2, top - high)) * S))]
    seat = tuple(v / S for v in back[0])
    return z, states, dict(kind='behind', seat=(seat[0], seat[1] + 6, seat[2] - 6), face=(0, -1, 0),
                           top=(0, 0, 1), into=(0, 0, -1), screen=corners, second=first['corners'])


def build(k):
    raise NotImplementedError('a helper of ds.py and n3ds.py')
