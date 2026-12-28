# ORION Media Center - The Wii (RVL-001) on its stand, a slot that lights up blue.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import oval, power_sign, rrect, stroke

VIEW = dict(yaw=37.0, pitch=17.0, far=1400.0, focal=5600.0, look=(0.0, 4.0, 96.0))
LIGHT = dict(size=260.0, key=0.8, top=0.7, rim=1.1)

LEAN = -3.0


def build(k):
    white = k.plastic('#e8e9ec', rough=0.3, coat=0.25, grain=0.0, bevel=0.9)
    seam = k.ink('#a9adb3')
    grey = k.ink('#8c9097')
    faint = k.ink('#d3d6da', rough=0.35)
    silver = k.plastic('#7f8285', rough=0.4, metal=0.25, grain=0.3)
    dark = k.plastic('#0a0b0d', rough=0.4, grain=0.0)

    k.prism([(-103, 3), (-99, 45), (97, 57), (104, 3)], -31.5, 31.5, silver, (2.0, 2.0), axis='x',
            steps=3)
    k.box((-26, -90, 0), (26, 92, 4), dark, r=3)

    parts = []
    body = k.box((-22, -107.5, 0), (22, 107.5, 157), white, r=1.2, axis='y', round=(1.4, 1.4))
    body = k.cut(body, [k.box((-30, -97.6, -5), (-21.6, -97.0, 170), seam),
                        k.box((21.6, -97.6, -5), (30, -97.0, 170), seam),
                        k.box((-30, -97.6, 156.6), (30, -97.0, 170), seam)])
    body = k.cut(body, k.prism(rrect(9.2, 131, 4.5, 7.2, 84), -110, -98, dark, axis='y'))
    parts.append(body)
    rim = {}
    for name, material in (('off', k.plastic('#b9bcc2', 0.35)), ('on', k.light('#58c8ff', 12.0))):
        shape = stroke(rrect(9.4, 131.2, 4.6, 7.2, 84), 1.0, True)
        rim[name] = [k.decal(shape, (0, -107.55, 0), material, 'front', deep=0.35)]
        parts += rim[name]
    # The keys and the little door beside the slot.
    for z, name in ((143.5, 'POWER'), (127.5, 'RESET'), (27.5, 'EJECT')):
        parts.append(k.box((-18.6, -108.5, z - 3.7), (-4.4, -107, z + 3.7), white, r=0.9, axis='y'))
        parts.append(k.decal(stroke(rrect(14.8, 8.0, 1.1, -11.5, z), 0.4, True), (0, -107.6, 0), seam,
                             'front'))
        parts.append(k.text(name, 1.7, (-11.5, -107.6, z - 6.4 if z > 50 else z + 6.4), grey, 'front',
                            'sans'))
    parts += power_sign(k, (-9.6, -108.55, 143.3), 1.5, grey, 'front')
    parts.append(k.decal(rrect(1.7, 1.7, 0.8), (-15.4, -108.55, 143.4), k.light('#53ff66', 1.6),
                         'front'))
    parts.append(k.decal([(-1.9, 0), (1.9, 0), (0, 2.2)], (-11.5, -108.55, 27.2), grey, 'front'))
    parts.append(k.decal(rrect(3.8, 0.7, 0, 0, -1.2), (-11.5, -108.55, 27.2), grey, 'front'))
    parts.append(k.decal(stroke(rrect(12.6, 66, 1.4, -11.5, 82), 0.45, True), (0, -107.6, 0), seam,
                         'front'))
    parts.append(k.text('Wii', 6.6, (-10.2, -107.6, 12.2), grey, 'front', 'GILB____.TTF',
                        stretch=1.05))
    # Its side: a line round it, a faint sweep, two names.
    parts.append(k.decal(stroke([(-96, 154), (104, 154), (104, 3)], 0.4), (22.02, 0, 0), seam,
                         'right'))
    parts.append(k.decal(stroke(rrect(11, 11, 0.6, -84, 144), 0.8, True), (22.02, 0, 0), faint,
                         'right'))
    parts.append(k.text('ATi', 4.6, (22.02, -84, 144), faint, 'right', 'GILB____.TTF'))
    parts += oval(k, 'Nintendo', (22.02, 80, 144), 26, faint, 'right')
    # All of it leans back in the stand.
    lean = k.hinge((0, 0, 30), LEAN) @ k.shift((0, 0, 9.5))
    for part in parts:
        part.matrix_world = lean @ part.matrix_world

    def closed():
        k.show(rim['on'], False)
        k.show(rim['off'], True)

    def lit():
        k.show(rim['on'], True)
        k.show(rim['off'], False)

    def there(x, y, z):
        from kit import S
        from mathutils import Vector
        p = lean @ (Vector((x, y, z)) * S)
        return tuple(v / S for v in p)
    into = [a - b for a, b in zip(there(0, 1, 0), there(0, 0, 0))]
    top = [a - b for a, b in zip(there(0, 0, 1), there(0, 0, 0))]
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed', 'lit'],
        'port': dict(kind='slot', seat=there(7.2, -40, 84), face=(1, 0, 0), top=top, into=into,
                     edge=[there(11.6, -107.6, 19), there(11.6, -107.6, 149)]),
    }
