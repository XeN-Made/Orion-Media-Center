# ORION Media Center - The Neo Geo CD, the one with the lid on top.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import bend, circle, ellipse, outline, rrect, smooth, spline, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1500.0, focal=5000.0, look=(0.0, 0.0, 34.0))
LIGHT = dict(size=340.0, rim=2.2, key=1.9, top=1.6, fill=2.0, front=0.6)
CD = (0.0, 18.0)
HINGE = (0.0, 94.0, 76.0)


def build(k):
    black = k.plastic('#1a1b1e', rough=0.42, grain=0.4, bevel=1.0)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    white = k.ink('#d6d8dc', 0.35)
    gold = k.ink('#c9b98e', 0.35)
    top = 62.0

    shape = outline([(-150, -118), (150, -118), (150, 118), (-150, 118)], 16, 10)
    body = k.prism(shape, 2, top, black, (6, 3), steps=6)
    # Waves along both sides, as if folded.
    folds = []
    for s in (-1, 1):
        for i in range(9):
            folds.append(k.prism(circle(5.4, s * 154, -78 + i * 22, 24), 10, 90, black))
    body = k.cut(body, folds)

    def hill(x, y):
        """The raised middle that runs to the front and ends in two waves."""
        across = smooth((112 - abs(x)) / 34)
        along_ = smooth((y + 108 + 16 * smooth(abs(x) / 70)) / 46)
        return 15.0 * across * along_
    bend(k, body, lambda x, y, z: (x, y, z + (hill(x, y) if z > top - 1 else 0)), (7, 7), above=40)
    high = top + 15
    well = k.prism(circle(66, *CD, 144), high - 16, high + 6, deep)
    body = k.cut(body, well)
    k.prism(circle(63, *CD, 144), high - 16.4, high - 14.4, k.plastic('#26272b', 0.5))
    k.lathe([(15, high - 15), (15, high - 11.6), (7.4, high - 11), (7, high - 7.4), (5.4, high - 6.6),
             (0.1, high - 6.6)], deep, (*CD, 0), 64)
    lid = k.prism(outline([(-74, -56), (74, -56), (80, -40), (80, 90), (-80, 90), (-80, -40)],
                          [22, 22, 14, 5, 5, 14], 10), high - 3, high + 5.0, black, (3.0, 0), steps=6)
    lid = k.cut(lid, k.prism(circle(62, *CD, 144), high - 8, high + 1.2, deep))
    clamp = k.lathe([(16, high - 7.4), (16, high + 1.6), (0.1, high + 1.6)], deep, (*CD, 0), 64)
    dent = k.prism(ellipse(52, 12, 0, -40, 72), high + 3, high + 5.3, k.gloss('#0d0d0f', 0.2), (0.5, 0))
    on = high + 5.1
    words = [k.text('SNK', 8.0, (-20, 56, on), white, font='bolditalic', stretch=1.7),
             k.text('NEO-GEO', 12.0, (-14, 36, on), gold, font='times', stretch=1.0),
             k.text('CD', 12.0, (46, 36, on), gold, font='light', stretch=1.1),
             k.text('COMPACT DISC SYSTEM', 3.4, (0, 22, on), white, font='bahn')]
    moving = k.group([lid, clamp, dent, *words])
    ribs = [k.box((-84, 96 + i * 5.0, high - 5), (100, 98.4 + i * 5.0, high + 8), deep) for i in range(3)]
    # The round key at the left, and the sockets.
    k.lathe([(15, top), (14.4, top + 1.4), (12.6, top + 0.8)], black, (-122, -92, 0), 56)
    k.button(-122, -92, top - 1, 12.2, 3.0, k.plastic('#73767c', 0.35, metal=0.3), round=1.0, dish=0.6)
    k.text('OPEN', 2.6, (-122, -92, top + 2.1), deep, font='bahn')
    for x in (-86, 64):
        k.box((x - 16, -121, 22), (x + 16, -112, 37), deep, r=3, axis='y')
        k.box((x - 12, -121.8, 25.4), (x + 12, -115, 33.6), black, r=1.6, axis='y')
        for i in range(8):
            k.box((x - 9 + i * 2.5, -122.2, 28), (x - 7.8 + i * 2.5, -120, 31), k.metal('#b8bbc0'), axis='y')
    k.box((-152, -119.4, 47.6), (152, -110, 48.4), deep)
    lamp = {}
    for state, m in (('off', k.ink('#3f0f0d')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [k.decal(circle(2.2, n=24), (0, -118.2, 38), m, 'front', deep=0.3)]

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.hinge(HINGE, -66 * t))

    def lit():
        closed()
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit}, 'quick': ['closed'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*CD, high - 9.6), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
