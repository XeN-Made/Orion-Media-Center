# ORION Media Center - The Dreamcast (HKT-3020), a round lid on a white box.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import bend, circle, rrect, sega

VIEW = dict(yaw=35.0, pitch=33.0, far=1350.0, focal=5600.0, look=(0.0, 0.0, 34.0))
LIGHT = dict(size=260.0, key=0.85, top=0.75, rim=1.1)

HINGE = (0.0, 90.0, 66.0)
MIDDLE = (0.0, 6.0)


def deck(x, y):
    return 53.0 + (y + 95.0) / 190.0 * 16.0


def build(k):
    white = k.plastic('#dcdddf', rough=0.4, grain=0.3, bevel=1.0)
    shade = k.ink('#a3a5a9')
    grey = k.ink('#8f9296')
    dark = k.plastic('#17181a', rough=0.5, grain=0.0)
    inner = k.plastic('#b9bbbe', rough=0.45)

    k.prism(rrect(166, 168, 12), 0, 22, white, (0, 1.5))
    body = k.prism(rrect(190, 192, 9, n=10), 19, 60, white, (2.2, 4.5), steps=6)
    body = bend(k, body, lambda x, y, z: (x, y, z - 60 + deck(x, y)), (16.0, 12.0), above=54)

    # The lid: a circle, and behind it a piece out to both corners.
    cx, cy = MIDDLE
    arc = circle(74.5, cx, cy, 72, -219, 39)
    shape = arc + [(90, 86), (90, 93), (-90, 93), (-90, 86)]
    seam = [(x * 1.007, (y - cy) * 1.008 + cy) for x, y in shape]
    pit = k.prism(circle(72, cx, cy, 120), 40, 90, inner)
    groove = k.prism(seam, 50, 90, shade)
    groove = bend(k, groove, lambda x, y, z: (x, y, deck(x, y) - 1.6 if z < 60 else z), (14, 12))
    body = k.cut(body, groove)
    body = k.cut(body, pit)
    lid = k.prism(shape, 50, 60, white, (1.3, 0))

    def dome(x, y, z):
        r = math.hypot(x - cx, y - cy)
        swell = 2.6 * max(0.0, 1 - (r / 80.0) ** 2)
        return (x, y, (deck(x, y) + 1.2 + swell) - (60 - z) * (1.0 if z > 55 else 0.62))
    lid = bend(k, lid, dome, (11.0, 11.0))
    lid = k.cut(lid, k.prism([(-14.5, -46), (14.5, -46), (2.6, -66.5), (-2.6, -66.5)], 57.4, 80, shade))
    wedge = k.prism([(-13.2, -46.9), (13.2, -46.9), (0, -62.5)], 52, 58.6, k.plastic('#b4b6b9', 0.35))
    lamp = {'off': [k.decal([(-2.4, 1.6), (2.4, 1.6), (0, -2.6)], (0, -64.2, 57.6),
                            k.ink('#c98d5a', 0.3))],
            'on': [k.decal([(-2.4, 1.6), (2.4, 1.6), (0, -2.6)], (0, -64.2, 57.7),
                           k.light('#ff7a1f', 14.0), deep=0.3)]}

    # The swirl, wound out of a line that grows as it goes round.
    tilt = (0, -16.0 / 190.0, 1)
    high = deck(0, 29) + 1.2 + 2.75
    curl = []
    outer, inside = [], []
    for i in range(121):
        a = math.radians(-60 + i * 7.2)
        r = 1.2 + 9.4 * i / 120
        w = 0.35 + 1.05 * min(1.0, i / 40) * (1.0 if i < 104 else (120 - i) / 16 + 0.05)
        outer.append(((r + w) * math.cos(a), (r + w) * math.sin(a)))
        inside.append(((r - w) * math.cos(a), (r - w) * math.sin(a)))
    curl.append(k.decal(outer + inside[::-1], (0, 29, high), k.ink('#dd5a2a', 0.35), tilt, turn=20))
    words = k.text('Dreamcast', 5.4, (0, 12.0, high - 1.45), k.ink('#6f7276', 0.35), tilt,
                   'GIL_____.TTF', stretch=1.1)
    under = k.prism(circle(66, cx, cy, 96), 48, 57, inner)
    clamp = k.lathe([(15, 47), (15, 51), (0.1, 51)], dark, (cx, cy, 0), 64)
    moving = k.group([lid, wedge, under, clamp, words, *curl, *lamp['off'], *lamp['on']])

    # The well under it.
    k.prism(circle(72.2, cx, cy, 120), 38, 41, k.plastic('#3d3f43', 0.5))
    k.lathe([(63, 40), (64.4, 40), (64.4, 42.2), (63, 42.2)], inner, (cx, cy, 0), 120)
    k.lathe([(15, 40.5), (15, 43.6), (13.4, 44.6), (7.4, 44.6), (7.0, 47.4), (5.4, 48.2),
             (0.1, 48.2)], dark, (cx, cy, 0), 72)
    k.box((-8, cy - 58, 40.6), (8, cy - 20, 41.8), dark, r=2)
    k.lathe([(4.6, 41.5), (4.6, 43.4), (3.6, 44), (0.1, 44.2)], k.gloss('#27304c', 0.05),
            (0, cy - 36, 0), 48)

    # Its two keys.
    for x, name in ((-76, 'POWER'), (76, 'OPEN')):
        y = -72
        z = deck(x, y)
        body = k.cut(body, k.prism(circle(11.0, x, y, 64), z - 1.6, 80, shade))
        k.button(x, y, z - 0.8, 10.3, 2.2, white, round=1.0, dish=0.7)
        k.text(name, 2.1, (x, y, z + 0.9), shade, tilt, 'sans')
    for i in range(3):
        k.decal(circle(0.7, n=16), (-70 + i * 5, -52, deck(0, -52) + 0.05), shade, tilt)

    # The plate at its front: four sockets under the maker's name.
    plate = [(-66, 13), (57, 13), (52, 47), (-61, 47)]
    k.prism(plate, -92, -98.6, white, (1.8, 0), axis='y')
    sega(k, (-5, -98.7, 41.6), 5.8, grey, 'front')
    for i, x in enumerate((-46.5, -19, 8.5, 36)):
        k.lathe([(9.9, -98.4), (9.0, -99.2), (8.0, -98.0), (7.6, -95)], white, (x, 0, 24.5), 64, 'y')
        k.prism(circle(8.2, x, 24.5, 48), -98.75, -96, shade, axis='y')
        shape = [(x - 5.9, 19.6), (x + 5.9, 19.6), (x + 5.9, 27.0), (x + 4.2, 29.6), (x - 4.2, 29.6),
                 (x - 5.9, 27.0)]
        k.prism(shape, -98.9, -96, dark, axis='y')
        k.prism([(x - 3.6, 21.2), (x + 3.6, 21.2), (x + 3.6, 25.4), (x - 3.6, 25.4)], -99.1, -96,
                k.plastic('#3f4146', 0.5), axis='y')
        k.text('ABCD'[i], 2.0, (x, -98.7, 36.2), shade, 'front', 'sans')
    k.text('Compatible with', 2.0, (77, -96.1, 33.4), shade, 'front', 'italic')
    k.text('Windows CE', 3.0, (77, -96.1, 29.0), shade, 'front', 'bolditalic')
    # Slits at its side.
    slits = [k.box((90, y, 24), (97, y + 3.6, 24 + 25), shade, r=0.6) for y in
             [-74 + i * 7.4 for i in range(8)]]
    body = k.cut(body, slits)

    def show(on):
        k.show(lamp['on'], on)
        k.show(lamp['off'], not on)

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        show(False)

    def move(t):
        k.pose(moving, k.hinge(HINGE, -66 * t))
        show(False)

    def lit():
        closed()
        show(True)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(cx, cy, 45.4), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 0, -1)),
    }
