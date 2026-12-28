# ORION Media Center - The first PlayStation 5 (CFI-1000A), lying on its side.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import along, circle, mark, rrect, smooth

VIEW = dict(yaw=30.0, pitch=24.0, far=1800.0, focal=5000.0, look=(4.0, 0.0, 48.0))
LIGHT = dict(size=390.0, rim=1.3, key=0.85, top=0.8)

# It is built standing, as its measures are known: x to its right, z up from
# 0 to 390; and laid down on its right side, its top to the right.
MIDDLE = 58.0


def lay(x, y, z):
    return (z - 195.0, y, MIDDLE - x)


# Where the plates' edges are at their front, from its foot to its top.
LEFT_OUT = [(0, -40.5), (90, -40.0), (180, -41.0), (270, -43.5), (340, -47.5), (390, -53.0)]
LEFT_IN = [(0, -25.0), (90, -25.5), (180, -31.0), (270, -36.0), (340, -40.5), (390, -47.5)]
RIGHT_OUT = [(0, 54.0), (60, 56.0), (120, 55.0), (180, 48.5), (240, 44.5), (300, 45.0),
             (345, 48.0), (390, 53.0)]
RIGHT_IN = [(0, 17.0), (60, 18.5), (120, 23.5), (180, 31.0), (240, 35.5), (300, 38.0),
            (345, 41.0), (390, 47.5)]
CORE = [(0, 16.0), (60, 17.5), (120, 22.5), (180, 29.0), (240, 33.5), (300, 34.5), (345, 33.5),
        (362, 31.0)]


def plate(k, material, out, inner, side):
    """One of its two white shells: its front edge drawn back round the core,
    its outside swelling behind it."""
    rings = []
    heights = [2 + 9 * (1 - math.cos(math.pi / 2 * i / 8)) for i in range(8)]
    heights += [11 + 368 * i / 60 for i in range(61)]
    heights += [379 + 9 * math.sin(math.pi / 2 * i / 8) for i in range(1, 9)]
    for z in heights:
        near = min(z - 2, 388 - z, 9.0)  # its corners are round
        edge = 9.0 - (81.0 - (9.0 - near) ** 2) ** 0.5
        xo, xi = along(out, z), along(inner, z)
        front = -130 + edge
        back = 130 - edge
        ring = []
        for i in range(41):
            t = i / 40
            y = front + (back - front) * t
            swell = smooth((y + 130) / 150) * (48.5 - abs(xo)) if abs(xo) < 48.5 else \
                smooth((y + 130) / 150) * (48.5 - abs(xo))
            ring.append((xo + side * swell, y, z))
        deep = side * 5.5
        ring.append((ring[-1][0] - deep, back - 1, z))
        ring.append((ring[-2][0] - deep, front + 60, z))
        ring.append((xi, front + 30, z))
        ring.append((xi, front + 3.0, z))
        ring.append(((xi + xo) / 2, front - 0.4, z))
        rings.append([lay(*p) for p in ring])
    return k.loft(rings, material, name='plate')


def build(k):
    white = k.plastic('#eceef0', rough=0.42, grain=0.35, bevel=1.4)
    piano = k.gloss('#07080a', rough=0.05, coat=1.0, bevel=1.2)
    matte = k.plastic('#121316', rough=0.5, grain=0.2)
    hole = k.plastic('#020203', rough=0.8, grain=0.0)
    metal = k.metal('#8f949b', rough=0.3)

    plate(k, white, LEFT_OUT, LEFT_IN, -1)
    right = plate(k, white, RIGHT_OUT, RIGHT_IN, 1)
    # The slot for the disc, in the white of its lower plate.
    lo, hi = lay(37.6, -140, 24), lay(34.4, -90, 158)
    k.cut(right, k.box((lo[0], -140, lo[2]), (hi[0], -96, hi[2]), hole, r=0.9, axis='y'))

    # The black between them.
    rings = []
    for i in range(61):
        z = 1 + 361 * i / 60
        half = along(CORE, z)
        crown = max(0.0, (z - 322) / 40.0)
        front = -112 + 34 * crown ** 2.4
        ring = [(x, y, z) for x, y in
                [(px, py) for px, py in rrect(2 * half, 118 - front, [7, 7, 3, 3], 0,
                                              (front + 118) / 2, 6)]]
        rings.append([lay(*p) for p in ring])
    k.loft(rings, piano, name='core')
    # The fins at the sides of its top, where the air goes in.
    for i in range(26):
        z = 196 + i * 6.6
        half = along(CORE, z)
        for s in (-1, 1):
            a, b = lay(s * (half + 0.5), 0, z), lay(s * (half + 8.0), 0, z + 2.6)
            k.box((min(a[0], b[0]), -96, min(a[2], b[2])), (max(a[0], b[0]), 60, max(a[2], b[2])),
                  matte)
    a, b = lay(-22, 0, 6), lay(30, 0, 352)
    k.box((min(a[0], b[0]), -70, min(a[2], b[2])), (max(a[0], b[0]), 116, max(a[2], b[2])), hole)

    # Its sockets and its two keys.
    def at(x, z, y=-112.2):
        return lay(x, y, z)
    for z, wide, tall in ((196, 5.2, 13.2), (174, 3.4, 9.0)):
        p = at(0, z)
        k.box((p[0] - tall / 2, -112.6, p[2] - wide / 2), (p[0] + tall / 2, -108, p[2] + wide / 2),
              metal, r=1.2, axis='y')
        k.box((p[0] - tall / 2 + 0.8, -112.9, p[2] - wide / 2 + 0.8),
              (p[0] + tall / 2 - 0.8, -108, p[2] + wide / 2 - 0.8), hole, r=0.7, axis='y')
    for z, tall in ((62, 22), (34, 12)):
        p = at(-11.5, z)
        k.box((p[0] - tall / 2, -112.7, p[2] - 1.7), (p[0] + tall / 2, -108, p[2] + 1.7),
              k.gloss('#1a1c20', rough=0.15), r=1.2, axis='y')

    # The two lines of light between the white and the black.
    lamps = {}
    for name, material in (('off', k.gloss('#23262c', rough=0.2)), ('on', k.light('#8fc2ff', 11.0))):
        lamps[name] = []
        for s in (-1, 1):
            path = [lay(s * (along(CORE, z) + 1.8), -113.0 + 34 * max(0.0, (z - 322) / 40.0) ** 2.4,
                        z) for z in range(150, 361, 5)]
            lamps[name].append(k.tube(path, 0.8, material))

    # Its mark, cut into the plate, and the stand it lies on.
    p = lay(-49.2, 0, 352)
    mark(k, (p[0], 96, p[2] + 0.3), 1.15, 'top', turn=-90, material=k.metal('#c4c8ce', rough=0.2))
    k.prism(circle(52, 30, 46, n=96), 0.8, 7.0, matte, 1.5)

    def closed():
        k.show(lamps['on'], False)
        k.show(lamps['off'], True)

    def lit():
        k.show(lamps['on'], True)
        k.show(lamps['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed', 'lit'],
        'port': dict(kind='slot', seat=(-104, -68, 22), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0),
                     edge=[(-171, -131, 23.6), (-37, -131, 23.6)]),
    }
