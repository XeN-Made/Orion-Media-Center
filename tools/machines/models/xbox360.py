# ORION Media Center - The first Xbox 360, drawn in at its waist, a silver tray.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import circle, power_sign, rrect, stroke

VIEW = dict(yaw=34.0, pitch=29.0, far=1550.0, focal=5000.0, look=(4.0, -2.0, 30.0))
LIGHT = dict(size=325.0, key=0.85, top=0.7, rim=1.1)

OUT = 134.0


def top_of(x):
    return 83.0 - 4.6 * (1 - (x / 155.0) ** 2)


def front_of(z):
    return -129.0 + 5.0 * (1 - ((z - 42.0) / 41.0) ** 2)


def section(x, by=0.0):
    """Its outline seen from the right at a place along it: (y, z)."""
    hi, lo = top_of(x) - by, 1.5 + 4.6 * (1 - (x / 155.0) ** 2) + by
    pts = []
    r = 7.0
    for i in range(25):  # up the front, hollow
        z = lo + r * 0.6 + (hi - lo - r * 1.2) * i / 24
        pts.append((front_of(z) + by, z))
    for i in range(1, 8):
        a = math.pi / 2 * i / 8
        y0 = front_of(hi - r * 0.6) + by
        pts.append((y0 + r * (1 - math.cos(a)), hi - r * 0.6 + r * 0.6 * math.sin(a)))
    pts.append((front_of(hi) + by + r + 2, hi))
    for y in (-60, 0, 60, 110):
        pts.append((y, hi))
    pts += [(125 - by, hi - 1.2), (128.5 - by, hi - 5), (128.5 - by, lo + 5), (125 - by, lo + 1.2)]
    for y in (110, 60, 0, -60):
        pts.append((y, lo))
    pts.append((front_of(lo) + by + r + 2, lo))
    for i in range(1, 8):
        a = math.pi / 2 * i / 8
        y0 = front_of(lo + r * 0.6) + by
        pts.append((y0 + r * (1 - math.sin(a)), lo + r * 0.6 * (1 - math.cos(a))))
    return pts


def build(k):
    white = k.plastic('#dfe0dc', rough=0.42, grain=0.3, bevel=0.8)
    mesh = k.plastic('#5a6664', rough=0.42, metal=0.1, grain=0.0, bevel=0.3)
    hole = k.plastic('#101413', rough=0.7, grain=0.0)
    silver = k.metal('#c9ccce', rough=0.34)
    line = k.ink('#a4a6a3')
    grey = k.ink('#7d8180')

    def shell(x0, x1, by=0.0, material=white, n=40):
        rings = [[(x0 + (x1 - x0) * i / n, y, z) for y, z in section(x0 + (x1 - x0) * i / n, by)]
                 for i in range(n + 1)]
        return k.loft(rings, material)

    body = shell(-154.5, 151.5)
    shell(-148, 150, 3.0, hole)
    # The mesh at its right end, a frame round small holes.
    end = shell(151.7, 155.0, 0.6, mesh, 3)
    holes = []
    for i in range(38):
        for j in range(12):
            y = -118 + i * 6.35 + (j % 2) * 3.1
            z = 9.5 + j * 5.9
            if y < 119 and front_of(z) + 7 < y:
                holes.append(k.prism(circle(2.05, y, z, n=8), 153.4, 157, hole, axis='x'))
    k.cut(end, holes)

    # The rows of slits on its top, near both ends.
    slits = []
    for first in (-139, 100):
        for row in range(4):
            for col in range(17):
                x = first + row * 8.6 + (col % 2) * 2.0
                y = -78 + col * 10.4
                if first > 0 or True:
                    slits.append(k.box((x, y, top_of(x) - 2.6), (x + 5.0, y + 3.4, 90), hole))
    body = k.cut(body, slits)

    # The tray's place and its bar.
    mid, tall = 62.5, 16.4
    y = front_of(mid)
    body = k.cut(body, k.prism(rrect(165, tall, tall / 2 - 0.1, -67, mid, 12), y - 8, y + 9, hole,
                               axis='y'))
    bar = k.prism(rrect(163.4, tall - 1.5, tall / 2 - 0.9, -67, mid, 12), y + 4, y - 1.2, silver,
                  (1.2, 0), axis='y')
    key = k.lathe([(6.0, y - 1.1), (6.0, y - 1.9), (5.2, y - 2.3), (0.1, y - 2.3)], silver,
                  (-140, 0, mid), 48, 'y')
    ring = k.lathe([(6.9, y - 1.25), (6.3, y - 1.25)], grey, (-140, 0, mid), 48, 'y')
    words = [k.text('XBOX 360', 4.4, (-13, y - 1.25, mid), k.ink('#9a9d9f', 0.3), 'front',
                    'AGENCYR.TTF', stretch=1.5)]
    bed = k.box((-133, y + 2, mid - 5.4), (-4, y + 134, mid - 0.4), k.plastic('#b9bbb8', 0.4), r=2)
    middle = (-68.5, y + 68)
    bed = k.cut(bed, [k.prism(circle(61.0, *middle, n=140), mid - 2.2, 80, k.plastic('#a9aba8', 0.4)),
                      k.prism(circle(41.0, *middle, n=100), mid - 3.6, 80, k.plastic('#9d9f9c', 0.4)),
                      k.box((middle[0] - 16, middle[1] - 18, 40), (middle[0] + 16, y + 150, 80), hole)])
    moving = k.group([bar, key, ring, bed, *words])

    # What sits under it on the front.
    def on(x, z, shape, material, lift=0.05, deep=0.08):
        return k.decal(shape, (x, front_of(z) - lift, z), material, 'front', deep=deep)
    on(-128, 34, rrect(18, 9.5, 4.2), k.gloss('#15100f', 0.08), 0.25, 0.3)
    for x, z in ((-88, 33), (-42, 32.5)):
        k.prism(rrect(38, 7.6, 3.6, x, z), front_of(z) + 2, front_of(z) - 0.5, white, (0.4, 0),
                axis='y')
        on(x, z, stroke(rrect(39.4, 9.0, 4.3), 0.5, True), line)
    on(-11, 32.5, stroke(circle(4.6, n=40), 0.5, True), line)
    k.lathe([(4.0, front_of(32) + 1), (4.0, front_of(32) - 0.5), (0.1, front_of(32) - 0.5)], white,
            (-11, 0, 32.5), 40, 'y')
    z = 40.0
    on(58, z, stroke(circle(15.2, n=72), 0.8, True), line)
    k.lathe([(14.6, front_of(z) + 1), (14.4, front_of(z) - 0.9), (12.4, front_of(z) - 0.9),
             (12.2, front_of(z) + 1)], white, (58, 0, z), 72, 'y')
    k.lathe([(11.2, front_of(z) + 1), (11.0, front_of(z) - 1.0), (10.0, front_of(z) - 1.5),
             (0.1, front_of(z) - 1.5)], silver, (58, 0, z), 72, 'y')
    power_sign(k, (58, front_of(z) - 1.6, z - 0.3), 2.6, grey, 'front')
    k.prism(rrect(13.5, 50, 5.8, 118, 41), front_of(41) + 3, front_of(41) - 0.2, white, (0.4, 0),
            axis='y')
    on(118, 41, stroke(rrect(14.8, 51.4, 6.4), 0.55, True), line, 0.3)
    glow = k.light('#63ff3f', 8.0)
    lamp = []
    for q in (0,):
        a0 = 95 + q
        arc = [(13.4 * math.cos(math.radians(a0 + t * 4)), 13.4 * math.sin(math.radians(a0 + t * 4)))
               for t in range(21)]
        lamp.append(on(58, z, stroke(arc, 1.8), glow, 1.0, 0.2))
    lamp.append(on(58, z, stroke(circle(11.9, n=64), 0.7, True), glow, 0.9, 0.2))

    # Its hard drive: a cap of silver and grey over the left end.
    k.prism(rrect(178, 70, 8, 30, 44), -154, -163, k.plastic('#c6c9ca', 0.35), (4, 0), axis='x')
    k.box((-162, 20, 62), (-120, 119, 86.6), silver, r=7, axis='x', round=(0, 3))

    def closed():
        k.pose(moving, k.shift((0, 0, 0)))
        k.show(lamp, False)

    def move(t):
        closed()
        k.pose(moving, k.shift((0, -OUT * t, 0)))

    def lit():
        closed()
        k.show(lamp, True)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='tray', seat=(*middle, mid - 1.2), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 1, 0), out=OUT, edge=[(-149, y - 0.2, mid + 8), (15, y - 0.2, mid + 8)]),
    }
