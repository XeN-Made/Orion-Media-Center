# ORION Media Center - The second Lynx (PAG-0401).
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, outline, pane, rrect, screen_states, spline, stroke

VIEW = dict(yaw=21.0, pitch=12.0, far=1500.0, focal=5600.0, look=(0.0, 0.0, 53.0))
LIGHT = dict(size=260.0, key=1.5, fill=2.1, rim=1.9, front=1.6)


def build(k):
    shell = k.plastic('#34363a', rough=0.42, grain=0.4, bevel=1.0)
    core = k.plastic('#17181a', rough=0.4, grain=0.2, bevel=0.8)
    black = k.plastic('#141517', rough=0.36, grain=0.0)
    hole = k.plastic('#060607', rough=0.7, grain=0.0)
    orange = k.ink('#e07a26', 0.3)
    white = k.ink('#c9ccd1', 0.3)
    y = -20.0

    left = spline([(-96, 0.6), (-106, 4), (-113, 16), (-117.5, 53), (-113, 90), (-106, 102), (-96, 105.6)], 6)
    shape = (left + [(-x, z) for x, z in left[::-1]])[::-1]
    body = k.prism(shape, 0.3, y, shell, (4.0, 0), axis='y', steps=6)
    k.prism(shape, 20, 0.9, shell, (0, 4.0), axis='y', steps=6)
    middle = outline([(-62, 1.4), (62, 1.4), (68, 30), (68, 76), (62, 105.4), (-62, 105.4), (-68, 76),
                      (-68, 30)], 3, 5)
    k.prism(middle, y + 2, y - 1.4, core, (1.0, 0), axis='y')
    on = y - 1.45
    outer = outline([(-46, 21), (46, 21), (49, 30), (49, 84), (46, 89), (-46, 89), (-49, 84), (-49, 30)],
                    4, 5)
    bezel = k.prism(outer, y, y - 3.4, k.gloss('#0c0c0e', 0.2), (1.4, 0), axis='y')
    k.decal(stroke(inset_of(outer), 0.8, True), (0, y - 3.42, 0), k.ink('#6b6e74', 0.3), 'front')
    screen = pane(k, -38.4, 30.4, 38.4, 79.6, y - 3.5, off='#24262b', on='#cfe0f4', strength=1.4,
                  rough=0.14)
    # LYNX in wide strokes, and the maker's name.
    for line in ([(-20, 3), (-20, -3), (-10.6, -3)], [(-9.6, 3), (-5.6, 0), (-1.6, 3)], [(-5.6, 0), (-5.6, -3)],
                 [(0, -3), (0, 3), (8.6, -3), (8.6, 3)], [(10.4, 3), (19.6, -3)], [(10.4, -3), (19.6, 3)]):
        k.decal(stroke([(a, b) for a, b in line], 1.9), (0, on, 96.6), orange, 'front')
    k.text('ATARI', 4.4, (4.2, on, 11.2), white, 'front', 'narrowbold')
    for line in ([(0, -2.4), (0, 2.4)], [(-1.2, 2.4), (-1.6, 0), (-3, -2.4)], [(1.2, 2.4), (1.6, 0), (3, -2.4)]):
        k.decal(stroke(line, 0.9), (-7.6, on, 11.2), white, 'front')
    for s, names in ((-1, ('ON', 'POWER', 'BACKLIGHT')), (1, ('OPTION 1', 'PAUSE', 'OPTION 2'))):
        for i, name in enumerate(names):
            z = 74 - i * 18
            k.prism(rrect(5.6, 12, 1.0, s * 57.6, z), y, y - 3.2, black, (0.6, 0), axis='y')
            k.text(name, 1.6, (s * 57.6, on, z + 8.2), orange, 'front', 'bahn')
    # The pad, four keys, and the slits of the speaker.
    k.prism(circle(17.5, -92, 55, 72), y + 1, y - 0.2, core, axis='y')
    dpad(k, -92, 55, 14.6, 11.0, y, 3.0, black, round=1.4)
    for x, z, name in ((80.4, 90, 'B'), (99, 93, 'A'), (80.4, 19, 'B'), (99, 16, 'A')):
        k.lathe([(8.6, y + 1), (8.4, y - 0.3), (7.8, y - 0.3)], core, (x, 0, z), 56, 'y')
        key(k, x, z, 7.4, y, 3.0, black, name, k.ink('#55585e'), 4.0, dish=0.5)
    slits = []
    for i in range(6):
        arc = [(77 + i * 5.4 + 4.2 * (1 - ((z - 54) / 26) ** 2) - 2, z) for z in range(30 + abs(i - 2), 79 - abs(i - 2), 4)]
        shape2 = stroke(arc, 1.7)[0]
        slits.append(k.prism(shape2[::-1], y - 1, y + 3, hole, axis='y'))
    k.cut(body, slits)
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 9, 74), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }


def inset_of(points):
    from kit import inset
    return inset(points, 3.4)
