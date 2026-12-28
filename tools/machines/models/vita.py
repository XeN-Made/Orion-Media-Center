# ORION Media Center - The first PS Vita (PCH-1101).
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import dpad, key, mark, pane, rrect, screen_states, stroke
from models.psp import shapes

VIEW = dict(yaw=22.0, pitch=12.0, far=1200.0, focal=5900.0, look=(0.0, 0.0, 42.0))
LIGHT = dict(size=215.0, key=1.4, fill=2.0, rim=1.9, front=1.3)


def build(k):
    piano = k.gloss('#0b0b0d', rough=0.07, bevel=0.8)
    chrome = k.metal('#b9bcc3', rough=0.22)
    black = k.gloss('#141416', rough=0.22, bevel=0.5)
    hole = k.ink('#020203')
    ink = k.ink('#a4a8af', 0.3)
    y = -8.0
    outer = rrect(182, 83.4, 41.2, 0, 41.8, 40)
    k.prism(outer, 4.0, y, piano, (1.2, 0), axis='y', steps=4)
    k.prism([(x * 1.001, (z - 41.8) * 1.004 + 41.8) for x, z in outer], y + 5.4, y + 3.4, chrome,
            (0.3, 0.3), axis='y')
    k.prism([(x * 0.985, (z - 41.8) * 0.97 + 41.8) for x, z in outer], 9.6, 4.2, black, (0, 2.6),
            axis='y')
    for s in (-1, 1):
        edge = [(s * 88.6, 58), (s * 80, 73.6), (s * 64, 82.6), (s * 50, 84.2), (s * 50, 81.4),
                (s * 63, 79.4), (s * 77, 71), (s * 85, 57)]
        k.prism(edge[::s], 3.6, -5.4, chrome, (0.8, 0.8), axis='y')
    screen = pane(k, -55.4, 10.6, 55.4, 73.2, y - 0.1, off='#2f3237', on='#cfe0f4', strength=1.4, r=0.4)
    k.text('SONY', 2.6, (-66, y - 0.05, 75.6), ink, 'front', 'ROCKB.TTF', stretch=1.35)
    for line in ([(-13, -2), (-13, 2), (-8.4, 2), (-8.4, 0), (-12, 0)],
                 [(-7.4, -2), (-3.0, -2), (-3.0, 0), (-7.0, 0), (-7.0, 2), (-2.6, 2)],
                 [(-0.6, 2), (1.8, -2), (4.2, 2)], [(5.8, -2), (5.8, 2)],
                 [(7.2, 2), (11.4, 2)], [(9.3, 2), (9.3, -2)],
                 [(11.8, -2), (14.0, 2), (16.2, -2)]):
        k.decal(stroke([(a * 0.72, b * 0.72) for a, b in line], 0.5), (-1, y - 0.05, 5.6), ink, 'front')
    dpad(k, -70.5, 56.0, 8.2, 5.6, y, 1.6, black, round=0.4)
    signs = shapes(k, ink, 0, 0, 1.5, y - 1.7)
    for (dx, dz), sign in zip(((0, 7.4), (7.4, 0), (0, -7.4), (-7.4, 0)),
                              ('tri', 'ring', 'cross', 'box')):
        key(k, 70.5 + dx, 56.0 + dz, 3.6, y, 1.8, black, dish=0.1, round=0.4)
        signs[sign](70.5 + dx, 56.0 + dz)
    for x in (-72.5, 72.5):
        k.lathe([(8.2, y - 0.02), (7.6, y - 0.5), (7.0, y - 0.1)], chrome, (x, 0, 35.0), 56, 'y')
        k.lathe([(4.2, y + 1), (4.2, y - 2.8), (5.7, y - 3.4), (5.7, y - 4.2), (4.8, y - 4.6),
                 (0.1, y - 4.2)], black, (x, 0, 35.0), 56, 'y')
    for i in range(3):
        for j in range(2):
            for x in (-83 + i * 3.0, 77 + i * 3.0):
                k.prism(rrect(1.4, 1.4, 0.6, x, 33.6 + j * 3.0), y, y - 0.12, hole, axis='y')
    k.prism(rrect(9.6, 4.8, 2.3, -70.5, 20.6), y + 1, y - 0.8, black, (0.3, 0), axis='y')
    mark(k, (-70.5, y - 0.85, 20.6), 0.2, 'front', material=ink)
    for x, name in ((66.4, 'SELECT'), (76.6, 'START')):
        k.prism(rrect(8.0, 3.6, 1.7, x, 21.0 + (x - 66.4) * 0.12), y + 1, y - 0.8, black, (0.3, 0), axis='y')
        k.text(name, 1.2, (x, y - 0.85, 21.0 + (x - 66.4) * 0.12), ink, 'front', 'bahn')
    k.box((-38, -3.4, 83.2), (-10, 2.6, 84.3), black, r=0.8)
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='top', seat=(-24, 0, 72), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-60, -8, 83.6), (60, -8, 83.6)], screen=screen['corners']),
    }
