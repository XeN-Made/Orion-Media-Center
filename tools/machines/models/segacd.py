# ORION Media Center - The second Sega CD (MK-4102A) beside a second Genesis on one base.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, ellipse, outline, rrect, sega, spline, stroke
from machines import genesis2

VIEW = dict(yaw=30.0, pitch=33.0, far=1700.0, focal=5000.0, look=(10.0, -6.0, 26.0))
LIGHT = dict(size=390.0, rim=2.3, key=2.0, top=1.6, fill=2.0, front=0.9)
CD = (118.0, 8.0)
HINGE = (0.0, 92.0, 62.0)


def build(k):
    black = k.plastic('#1b1b1e', rough=0.42, grain=0.4, bevel=0.8)
    shine = k.gloss('#0d0d0f', rough=0.16, bevel=0.6)
    deep = k.plastic('#070709', rough=0.7, grain=0.0)
    white = k.ink('#d9dadd', 0.35)

    base = outline([(-222, -112), (120, -112), (222, -60), (222, 110), (-222, 110)], [8, 90, 40, 8, 8], 14)
    k.prism(base, 1, 19, black, (3, 2))
    parts, deck, lamp = genesis2.body(k, at=(-108, 0, 19))

    # The drive: its housing, wide and round at the front right.
    x0, x1 = 6.0, 222.0
    house = outline([(x0, -104), (138, -104), (x1, -52), (x1, 106), (x0, 106)], [7, 78, 40, 8, 6], 14)
    top = 60.0
    shell = k.prism(house, 18, top, black, (4.5, 0), steps=6)
    fall = spline([(-105, 30), (-101, 40), (-88, 49), (-72, 56), (-54, top + 0.5)], 7)
    slope = k.prism(fall + [(-54, 90), (-130, 90), (-130, 30)], -10, 240, black, axis='x')
    shell = k.cut(shell, slope)
    ribs = [k.box((22 + i * 7.6, 92, top - 5), (25.8 + i * 7.6, 112, top + 4), deep) for i in range(25)]
    shell = k.cut(shell, ribs)
    well = k.prism(circle(66, *CD, 144), top - 14, top + 9, deep)
    shell = k.cut(shell, well)
    dish = k.prism(circle(63, *CD, 144), top - 14.5, top - 12.4, k.plastic('#2b2c30', 0.5))
    hub = k.lathe([(15, top - 13), (15, top - 9.6), (7.4, top - 9), (7, top - 5.4), (5.4, top - 4.6),
                   (0.1, top - 4.6)], deep, (*CD, 0), 64)

    # Its lid: near square with a round front, a smoked window in it.
    form = outline([(CD[0] - 78, -52), (CD[0] + 42, -58), (CD[0] + 78, -30), (CD[0] + 78, 90),
                    (CD[0] - 78, 90)], [10, 40, 22, 5, 5], 12)
    lid = k.prism(form, top - 2.5, top + 6.5, black, (3.4, 0), steps=6)
    lid = k.cut(lid, k.prism(circle(61, *CD, 144), top - 8, top + 2.4, deep))
    clamp = k.lathe([(16, top - 5.4), (16, top + 2.6), (0.1, top + 2.6)], deep, (*CD, 0), 64)
    glass = k.prism(ellipse(39, 15, CD[0] + 6, CD[1] - 36, 72), top + 4, top + 6.9, shine, (0.6, 0))
    high = top + 6.55
    words = [k.text('CD', 8.0, (CD[0] + 27, 62, high), white, font='black', stretch=1.3, slant=0.14)]
    words += sega(k, (CD[0] - 10, 62, high), 8.0, white)
    words.append(k.decal(stroke(rrect(24, 11, 2, CD[0] + 27, 62), 0.7, True), (0, 0, high), white))
    words.append(k.text('COMPACT DISC DIGITAL AUDIO', 1.7, (CD[0] - 54, CD[1] - 22, high), white,
                        font='bahn'))
    moving = k.group([lid, clamp, glass, *words])

    # The key that opens it, and its lights.
    slant = (0, -0.62, 1)
    k.decal(rrect(21, 9, 3.6), (CD[0] + 52, -80, 52.6), black, (0.12, -0.62, 1), deep=1.4)
    k.text('OPEN', 2.5, (CD[0] + 52, -80, 54.2), white, (0.12, -0.62, 1), 'bahn')
    for x, name in ((42, 'READY'), (66, 'ACCESS')):
        k.text(name, 2.3, (x, -87, 45.0), white, slant, 'bahn')
    lamps = {}
    for state, a, b in (('off', '#40110f', '#143a18'), ('on', None, None)):
        first = k.ink(a) if a else k.light('#ff3a28', 14.0)
        second = k.ink(b) if b else k.light('#4dff66', 12.0)
        lamps[state] = [k.decal(rrect(5, 2, 0.8), (42, -81.6, 48.6), first, slant, deep=0.3),
                        k.decal(rrect(5, 2, 0.8), (66, -81.6, 48.6), second, slant, deep=0.3)]

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        for one in (lamp, lamps):
            k.show(one['on'], False)
            k.show(one['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.hinge(HINGE, -66 * t))

    def lit():
        closed()
        for one in (lamp, lamps):
            k.show(one['on'], True)
            k.show(one['off'], False)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit}, 'quick': ['closed', 'open'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*CD, top - 7.6), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
