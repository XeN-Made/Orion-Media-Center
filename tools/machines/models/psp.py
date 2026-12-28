# ORION Media Center - The first PSP (PSP-1001), black with a bright rim.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, mark, outline, pane, rrect, screen_states, spline, stroke

VIEW = dict(yaw=22.0, pitch=12.0, far=1200.0, focal=6200.0, look=(0.0, 0.0, 38.0))
LIGHT = dict(size=205.0, key=1.4, fill=2.0, rim=1.9, front=1.3)


def shapes(k, ink, x, z, size, y):
    """The four signs of the maker's keys."""
    s = size
    tri = [(-s, -s * 0.8), (s, -s * 0.8), (0, s)]
    return {
        'tri': lambda px, pz: k.decal(stroke(tri, 0.55, True), (px, y, pz), ink, 'front'),
        'ring': lambda px, pz: k.decal(stroke(circle(s, n=32), 0.55, True), (px, y, pz), ink, 'front'),
        'cross': lambda px, pz: [k.decal(stroke([(-s, -s), (s, s)], 0.55), (px, y, pz), ink, 'front'),
                                 k.decal(stroke([(-s, s), (s, -s)], 0.55), (px, y, pz), ink, 'front')],
        'box': lambda px, pz: k.decal(stroke(rrect(2 * s, 2 * s, 0), 0.55, True), (px, y, pz), ink,
                                      'front'),
    }


def build(k):
    piano = k.gloss('#0c0c0e', rough=0.08, bevel=1.0)
    chrome = k.metal('#c9ccd2', rough=0.2)
    black = k.gloss('#121214', rough=0.2, bevel=0.5)
    ink = k.ink('#a4a8af', 0.3)
    y = -9.0

    right = spline([(52, 0.6), (66, 2.2), (78, 10), (84.4, 25), (85, 40), (80.6, 56), (70, 68),
                    (54, 73.4)], 8)
    shape = right + [(-x, z) for x, z in right[::-1]]
    k.prism(shape, 2.0, y, piano, (1.8, 0), axis='y', steps=4)
    k.prism([(x * 1.002, (z - 37) * 1.004 + 37) for x, z in shape], 6.6, 2.2, chrome, (0.5, 0.8),
            axis='y')
    k.prism([(x * 0.985, (z - 37) * 0.98 + 37) for x, z in shape], 12.5, 6.8, piano, (0, 2.6), axis='y')
    for s in (-1, 1):  # clear shoulder keys
        edge = [(s * 79.4, 57.4), (s * 70, 68.4), (s * 54, 74.0), (s * 54, 70.6), (s * 67, 65.8),
                (s * 75.4, 56)]
        k.prism(edge[::s], 5.8, -7.0, chrome, (1.0, 1.0), axis='y')

    k.prism(outline([(-52, 8.6), (52, 8.6), (52, 71), (-52, 71)], 2.0, 5), y + 1, y - 0.12, black,
            axis='y')
    screen = pane(k, -47.8, 14.4, 47.8, 68.6, y - 0.18, off='#33363b', on='#cfe0f4', strength=1.4,
                  r=0.4)
    k.text('SONY', 3.0, (68.5, y - 0.05, 59.4), ink, 'front', 'ROCKB.TTF', stretch=1.35)
    mark(k, (-62.6, y - 0.05, 64.4), 0.36, 'front', material=ink)
    # The word under its screen, in straight strokes.
    for line in ([(-9, -2), (-9, 2), (-3.4, 2), (-3.4, 0), (-8, 0)],
                 [(-2.4, -2), (3.0, -2), (3.0, 0), (-2.4, 0), (-2.4, 2), (3.2, 2)],
                 [(4.4, -2), (4.4, 2), (10, 2), (10, 0), (5.4, 0)]):
        k.decal(stroke([(a * 0.78, b * 0.72) for a, b in line], 0.6), (0, y - 0.05, 9.9), ink, 'front')

    cx, cz = -67.0, 42.0
    for dx, dz, turn in ((0, 8.6, 0), (8.6, 0, -90), (0, -8.6, 180), (-8.6, 0, 90)):
        pad = outline([(-4.4, 4.4), (-4.4, -1.6), (0, -5.0), (4.4, -1.6), (4.4, 4.4)][::1], 1.0, 4)
        import math
        a = math.radians(turn)
        shape2 = [(cx + dx + p * math.cos(a) - q * math.sin(a), cz + dz + p * math.sin(a) + q * math.cos(a))
                  for p, q in pad]
        k.prism(shape2[::-1], y + 1, y - 1.5, black, (0.5, 0), axis='y')
        k.decal([(-1.2, -0.9), (1.2, -0.9), (0, 1.2)], (cx + dx * 1.05, y - 1.55, cz + dz * 1.05), ink,
                'front', turn=turn)
    signs = shapes(k, ink, 0, 0, 1.7, y - 2.0)
    for (dx, dz), sign in zip(((0, 9.0), (9.0, 0), (0, -9.0), (-9.0, 0)),
                              ('tri', 'ring', 'cross', 'box')):
        key(k, 67.6 + dx, 41.6 + dz, 4.4, y, 2.1, black, dish=0.12, round=0.5)
        signs[sign](67.6 + dx, 41.6 + dz)
    k.lathe([(6.6, y + 0.4), (6.6, y - 1.5), (5.6, y - 2.0), (0.1, y - 1.7)],
            k.plastic('#2b2c30', 0.5), (-70.0, 0, 20.4), 48, 'y')
    for x in (-40, -31, -22, 22, 31, 40):
        k.prism(rrect(6.8, 2.6, 1.2, x, 4.9), y + 1, y - 0.7, black, (0.3, 0), axis='y')
    k.text('POWER', 1.3, (76.0, y - 0.05, 22.0), k.ink('#2fae72'), 'front', 'bahn')
    lamp = {'off': [k.decal(rrect(1.6, 1.0, 0.4), (81.0, y - 0.05, 22.0), k.ink('#173d28'), 'front')],
            'on': [k.decal(rrect(1.8, 1.2, 0.5), (81.0, y - 0.1, 22.0), k.light('#48ff7c', 12.0),
                           'front', deep=0.2)]}
    return {
        'states': screen_states(k, screen, lamp), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 6, 40), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
