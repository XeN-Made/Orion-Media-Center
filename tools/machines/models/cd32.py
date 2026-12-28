# ORION Media Center - The Amiga CD32: a grey box with a round window in its lid.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, ellipse, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1400.0, focal=5000.0, look=(0.0, -2.0, 32.0))
LIGHT = dict(size=320.0, rim=1.8, key=1.4, top=1.3, fill=1.6)
CD = (-78.0, 14.0)
HINGE = (0.0, 96.0, 64.0)


def build(k):
    grey = k.plastic('#3f4146', rough=0.48, grain=0.5, bevel=0.8)
    dark = k.plastic('#222327', rough=0.48, grain=0.3, bevel=0.6)
    deep = k.plastic('#08080a', rough=0.7, grain=0.0)
    white = k.ink('#d9dbe0', 0.35)
    red = k.ink('#d0302b', 0.3)
    top = 64.0

    k.box((-150, -96, 0), (150, 100, 8), dark, r=4)
    body = k.box((-157, -103, 7), (157, 104, top), grey, r=5, round=(3.2, 1.6))
    body = k.cut(body, [k.box((-170, -110, 27), (170, -101.5, 27.9), deep), k.box((155.6, -110, 27), (170, 120, 27.9), deep),
                        k.box((-1.2, -110, top - 2.4), (0.2, 120, top + 4), deep)])
    # Slats at the right behind its names.
    body = k.cut(body, [k.box((8, 2 + i * 7.6, top - 2.6), (150, 6 + i * 7.6, top + 3), deep) for i in range(9)])
    well = k.prism(circle(67, *CD, 144), top - 17, top + 4, deep)
    body = k.cut(body, well)
    k.prism(circle(64, *CD, 144), top - 17.4, top - 15.4, k.plastic('#2a2b2f', 0.5))
    k.lathe([(15, top - 16), (15, top - 12.6), (7.4, top - 12), (7, top - 8.4), (5.4, top - 7.6), (0.1, top - 7.6)],
            deep, (*CD, 0), 64)
    # The lid: a wide round plate, half of it a dark window.
    lid = k.prism(circle(71, *CD, 160), top - 1.6, top + 3.6, grey, (1.6, 0))
    lid = k.cut(lid, k.prism(circle(63, *CD, 144), top - 5, top + 1.2, deep))
    arch = [(CD[0] + x, CD[1] + y) for x, y in
            circle(62, 0, 0, 60, 183, 357)] + [(CD[0] + x, CD[1] + y) for x, y in
                                               [(58, 4), (30, -6), (0, -9), (-30, -6), (-58, 4)]]
    window = k.prism(outline(arch, 0.5, 2), top + 3, top + 3.95, k.gloss('#0b0b0d', 0.08), (0.3, 0))
    wing = k.prism([(CD[0] - 26, CD[1] - 47), (CD[0] - 4, CD[1] - 14), (CD[0] - 2, CD[1] - 49)], top + 3.8, top + 4.05,
                   k.plastic('#3a3c41', 0.3))
    wing2 = k.prism([(CD[0] + 4, CD[1] - 49), (CD[0] + 8, CD[1] - 14), (CD[0] + 30, CD[1] - 44)], top + 3.8, top + 4.05,
                    k.plastic('#2c2e32', 0.3))
    clamp = k.lathe([(16, top - 8), (16, top + 1.4), (0.1, top + 1.4)], deep, (*CD, 0), 64)
    words = k.text('32bit', 13, (CD[0], CD[1] + 28, top + 3.7), white, font='round', stretch=1.05)
    moving = k.group([lid, window, wing, wing2, clamp, words])

    k.text('Commodore', 9.0, (104, 90, top + 0.1), white, font='bold')
    k.text('AMIGA', 13.0, (54, -20, top + 0.1), red, font='timesbi.ttf', stretch=1.2)
    k.text('CD', 13.0, (105, -20, top + 0.1), white, font='black', stretch=0.9)
    k.text('32', 9.0, (128, -18, top + 0.1), red, font='black', stretch=1.2)
    k.button(26, -62, top - 0.6, 13.6, 2.4, grey, round=1.0, dish=0.6)
    k.text('RESET', 2.4, (26, -82, top + 0.1), white, font='bahn')
    k.box((86, -66, top - 1), (112, -58, top + 0.8), deep, r=1)
    k.box((93, -70, top), (101, -54, top + 4), grey, r=1, round=(1, 0))
    k.text('VOLUME', 2.4, (99, -77, top + 0.1), white, font='bahn')
    k.lathe([(5, top), (5, top + 1), (3.2, top + 1), (3.2, top)], k.metal('#b8bbc0'), (134, -62, 0), 32)
    k.box((-120, -106.4, 34), (-14, -98, 44), grey, r=2, axis='y')
    lamp = {}
    for state, a, b in (('off', k.ink('#143a18'), k.ink('#4a1414')), ('on', k.light('#4dff66', 12.0), k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(9, 2.4, 0.6), (60, -52, top + 0.1), a, deep=0.2),
                       k.decal(rrect(9, 2.4, 0.6), (60, -66, top + 0.1), b, deep=0.2)]

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.hinge(HINGE, -64 * t))

    def lit():
        closed()
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit}, 'quick': ['closed', 'open'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*CD, top - 10.6), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
