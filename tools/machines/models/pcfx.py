# ORION Media Center - The PC-FX: a white tower, its lid on top.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=36.0, pitch=27.0, far=1500.0, focal=4900.0, look=(0.0, 0.0, 116.0))
LIGHT = dict(size=300.0, key=0.95, top=0.8)
CD = (0.0, -34.0)
HINGE = (0.0, 48.0, 238.0)


def build(k):
    white = k.plastic('#dcdcda', rough=0.5, grain=0.5, bevel=1.0)
    shade = k.plastic('#c4c4c1', rough=0.5, grain=0.3)
    deep = k.plastic('#1a1a1c', rough=0.6, grain=0.0)
    line = k.ink('#8c8c8a')
    high = 236.0

    core = k.box((-64, -114, 3), (64, 118, high - 2), shade, r=5)
    for s in (-1, 1):  # its two wide sides, that stand before the front
        side = [(-122, 0), (120, 0), (120, high), (-122, high - 0)]
        plate = k.prism(outline(side, [9, 8, 12, 9], 8), min(s * 26, s * 67), max(s * 26, s * 67), white,
                        (3.4, 3.4), axis='x')
        field = outline([(-72, 30), (76, 30), (82, 40), (82, high - 34), (-72, high - 34), (-78, high - 44),
                         (-78, 40)], 4, 5)
        k.decal(stroke(field, 0.9, True), (s * 67.05, 0, 0), line, 'right' if s > 0 else 'left')
        if s > 0:
            slits = []
            for i in range(13):
                for z0 in (40, high - 64):
                    slits.append(k.box((s * 67 - 2, -44 + i * 8.6, z0), (s * 67 + 2, -41.6 + i * 8.6, z0 + 18), line, r=1.0, axis='x'))
            for i in range(17):
                for y0 in (-68, 58):
                    slits.append(k.box((s * 67 - 2, y0, 46 + i * 8.6), (s * 67 + 2, y0 + 14, 48.4 + i * 8.6), line, r=1.0, axis='x'))
            plate = k.cut(plate, slits)
            for i in range(12):
                for j in range(14):
                    k.prism(circle(0.9, -42 + i * 8.0, 66 + j * 8.0, 8), s * 67, s * 67 + 0.12, line, axis='x')
    # The front between them: a name, dots, and a door with two sockets.
    k.box((-25, -118, 6), (25, -100, high - 8), white, r=2, axis='y')
    k.text('PC-FX', 7.6, (0, -118.1, high - 34), k.ink('#6f7278'), 'front', 'bahn', stretch=1.05)
    k.decal(rrect(21, 24, 1.4, 0, 0), (0, -118.1, high - 56), k.ink('#2a2350'), 'front')
    for i, colour in enumerate(('#d2342f', '#3aa35a', '#e0a92e', '#2f79c4')):
        x, z = (-4 if i % 2 else 4), (-4 if i > 1 else 4)
        k.decal(rrect(6.4, 6.4, 1.6, x, z), (0, -118.25, high - 56), k.ink(colour), 'front', 45)
    k.decal(stroke([(-24, 0), (24, 0)], 0.9), (0, -118.1, high - 80), line, 'front')
    for i in range(6):
        for j in range(7):
            k.decal(circle(1.0, -17 + i * 6.8, 0, 10), (0, -118.1, 94 + j * 7.4), line, 'front')
    k.decal(stroke([(-24, 0), (24, 0)], 0.9), (0, -118.1, 84), line, 'front')
    k.box((-17, -119, 24), (17, -106, 78), shade, r=4, axis='y')
    k.box((-8, -119.6, 28), (14, -108, 74), deep, r=3, axis='y')
    for z in (62, 40):
        k.lathe([(9.2, -120.4), (9.2, -112), (0.1, -112)], white, (3, 0, z), 40, 'y')
        k.lathe([(7.2, -120.6), (7.2, -112), (0.1, -112)], deep, (3, 0, z), 40, 'y')
    # The top: ribs behind, and in front the lid over the disc.
    for s in (-1, 1):
        for i in range(7):
            k.box((min(s * 6, s * 58) + 0, 56 + i * 8.4, high - 0.6), (max(s * 6, s * 58), 60 + i * 8.4, high + 1.2), shade, r=1)
    k.prism(circle(61, *CD, 120), high - 14, high - 1, deep)
    k.box((-62, -100, high - 12), (62, 44, high - 8), deep)
    k.lathe([(15, high - 8), (15, high - 5), (7.4, high - 4.4), (7, high - 1), (5.4, high), (0.1, high)], deep,
            (*CD, 0), 64)
    lid = k.box((-66, -121, high - 1.5), (66, 48, high + 6.5), white, r=8, round=(3.4, 0))
    seam = k.decal(stroke([(-60, -84), (60, -84)], 0.9), (0, 0, high + 6.55), line)
    notch = k.box((-2.4, -123, high - 3), (2.4, -100, high + 7.2), deep)
    moving = k.group([lid, seam, notch])

    def move(t):
        k.pose(moving, k.hinge(HINGE, -62 * t))
    return {
        'states': {'closed': lambda: move(0.0), 'open': lambda: move(1.0)}, 'quick': ['closed'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*CD, high - 2.4), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
