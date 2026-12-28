# ORION Media Center - The Nintendo 64 (NUS-001), four feet under a wave of charcoal.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import bend, circle, ellipse, outline, oval, rrect, smooth, spline, stroke

VIEW = dict(yaw=35.0, pitch=33.0, far=1450.0, focal=5000.0, look=(0.0, 0.0, 32.0))
LIGHT = dict(size=300.0, key=1.4, rim=1.8, top=1.2, fill=1.4)


def deck(x, y):
    """Its back: high behind, falling to the front in a wave with a hump."""
    t = smooth((y + 92.0) / 120.0)
    z = 47.0 + 26.0 * t
    front = 1.0 - smooth((y + 80.0) / 95.0)
    z += 9.0 * front * math.exp(-(x / 40.0) ** 2)
    z -= 3.0 * math.exp(-((abs(x) - 62.0) / 26.0) ** 2) * front
    z -= 5.0 * max(0.0, (abs(x) - 96.0) / 28.0) ** 2
    return z


def build(k):
    coal = k.plastic('#36363a', rough=0.44, grain=0.7, bevel=1.4)
    dark = k.plastic('#1a1a1d', rough=0.5, grain=0.3)
    hole = k.plastic('#070708', rough=0.7, grain=0.0)
    pale = k.plastic('#a9abb1', rough=0.42, grain=0.2)
    line = k.ink('#18181a')

    half = [(0, -77), (30, -78), (52, -82), (78, -86), (102, -82), (118, -66), (124, -34), (122, 14),
            (116, 58), (108, 84), (92, 94), (54, 92), (0, 89)]
    ring = half + [(-x, y) for x, y in half[-2:0:-1]]
    top_line = spline(ring, 6, closed=True)
    shell = k.prism(top_line, 36, 73, coal, (4.0, 0), steps=6)

    def shape(x, y, z):
        d = deck(x, y)
        return (x, y, d - (73 - z)) if z > 60 else (x, y, 36.0)
    shell = bend(k, shell, shape, (7.0, 7.0))
    low = [(x * 0.985, y * 0.985) for x, y in top_line]
    k.prism(low, 9, 35.4, coal, (0, 3.0))
    k.prism([(x * 0.97, y * 0.97) for x, y in top_line], 30, 40, hole)
    # The feet: lobes at the corners, each on a black ring.
    for x, y, rx, ry, high in ((-108, -64, 25, 27, 41), (108, -64, 25, 27, 41), (-100, 66, 25, 27, 30),
                               (100, 66, 25, 27, 30)):
        lobe = [(p[0], p[1]) for p in ellipse(rx, ry, x, y, 64)]
        k.prism(lobe, 11.5, high, coal, (6.0, 0), steps=6)
        k.prism([((p[0] - x) * 0.97 + x, (p[1] - y) * 0.97 + y) for p in lobe], 0, 10.6, dark,
                (0, 2.0))

    # The slot: two pale flaps in a hollow, slits before it.
    pit = outline([(-58, 24), (58, 24), (54, 52), (-54, 52)], [3, 3, 6, 6])
    shell = k.cut(shell, k.prism(pit, 62.5, 90, dark))
    shell = k.cut(shell, k.box((-55, 27.5, 40), (55, 47.5, 90), hole, r=1))
    for x0, x1 in ((-54.4, -20.3), (-19.9, 19.9), (20.3, 54.4)):
        flap = k.box((x0, 28, 59.5), (x1, 47, 61.6), pale, r=0.4)
        k.turn(flap, 17, 'X', (0, 47, 61))
    slits = []
    for i in range(17):
        x = -52 + i * 6.5
        slits.append(k.prism([(x - 1.9, 13.6), (x + 1.5, 13.6), (x + 2.3, 20.4), (x - 1.1, 20.4)], 50,
                             90, hole))
    shell = k.cut(shell, slits)
    oval(k, 'Nintendo', (0, 68, deck(0, 68) + 0.06), 32, line, (0, -0.02, 1))

    def lying(points, material, lift=0.08, width=0.5):
        """A line that follows the wave of its back."""
        path = [(x, y, deck(x, y) + lift) for x, y in points]
        k.tube(path, width, material, closed=True)
    door = outline([(-26, -50), (26, -50), (31, -14), (-31, -14)], [5, 5, 7, 7], 6)
    fine = []
    for i, p in enumerate(door):
        q = door[(i + 1) % len(door)]
        steps = max(1, int(math.hypot(q[0] - p[0], q[1] - p[1]) / 3))
        fine += [(p[0] + (q[0] - p[0]) * j / steps, p[1] + (q[1] - p[1]) * j / steps)
                 for j in range(steps)]
    lying(fine, line, 0.0, 0.32)
    k.box((-6, -15.4, 60), (6, -10.4, deck(0, -13) + 0.7), dark, r=1.2)
    k.text('MEMORY EXPANSION', 2.2, (0, -41, deck(0, -41) + 0.1), line, (0, -0.24, 1), 'bahn')
    # The switches left and right.
    for s, name in ((-1, 'POWER'), (1, 'RESET')):
        x, y = s * 74, -30
        z = deck(x, y)
        well = [(px, py) for px, py in rrect(22, 34, 10, x, y + 2)]
        shell = k.cut(shell, k.prism(well, z - 3.0, 95, dark))
        k.prism(rrect(17, 20, 7, x, y + (-3 if s < 0 else 0)), z - 6, z + 1.8, coal, (2.0, 0))
        k.text(name, 2.4, (x, y - 3, z + 1.85), line, (0, -0.1, 1), 'bahn')

    # The front: a dark plate with its name, two sockets to each side.
    plate = outline([(-25, 25), (25, 25), (32, 54), (-32, 54)], [6, 6, 7, 7])
    k.prism(plate, -70, -80.6, k.gloss('#08080a', 0.1), (1.0, 0), axis='y')
    k.prism([(p[0] * 1.05, (p[1] - 40) * 1.05 + 40) for p in plate], -70, -79.4, coal, (0.8, 0),
            axis='y')
    white = k.ink('#d5d7dc', 0.35)
    k.text('NINTENDO', 4.4, (-3.4, -80.7, 48.0), white, 'front', 'ariblk.ttf', stretch=0.98,
           spacing=0.94)
    k.text('64', 3.0, (22.6, -80.7, 49.2), white, 'front', 'ariblk.ttf')
    for points, colour in (
            ([(-8, -5), (-4.6, -7), (-4.6, 2.2), (-8, 4.2)], '#1f9e49'),
            ([(-8, 4.2), (-4.6, 2.2), (-1.2, -8.2), (-1.2, -4.8), (-4.2, 5.4)], '#2553b8'),
            ([(-3.6, -8.6), (0, -9.6), (0, 0.8), (-3.6, 2.6)], '#1f9e49'),
            ([(8, -5), (4.6, -7), (4.6, 2.2), (8, 4.2)], '#2553b8'),
            ([(8, 4.2), (4.6, 2.2), (1.2, -8.2), (1.2, -4.8), (4.2, 5.4)], '#c9302a'),
            ([(3.6, -8.6), (0, -9.6), (0, 0.8), (3.6, 2.6)], '#c9302a'),
            ([(-8, 4.6), (-4, 6.8), (-0.4, 5.0), (-4.4, 3.0)], '#e2b32c'),
            ([(8, 4.6), (4, 6.8), (0.4, 5.0), (4.4, 3.0)], '#e2b32c')):
        k.decal([(x * 0.86, y * 0.86) for x, y in points], (0, -80.72, 36.0), k.ink(colour, 0.35),
                'front')
    for i, x in enumerate((-73.0, -45.5, 45.5, 73.0)):
        y = -82.6 if abs(x) < 60 else -84.6
        k.lathe([(13.0, y + 4), (13.0, y - 3.0), (12.0, y - 4.0), (9.4, y - 4.0), (8.6, y - 2.6),
                 (8.6, y + 4)], pale, (x, 0, 26.5), 72, 'y')
        k.prism(circle(9.0, x, 26.5, 48), y - 2.8, y + 3, dark, axis='y')
        shape3 = [(x - 7.0, 24.2), (x + 7.0, 24.2), (x + 7.0, 28.6), (x + 4.6, 31.6), (x - 4.6, 31.6),
                  (x - 7.0, 28.6)]
        k.prism(shape3, y - 3.4, y + 1, pale, axis='y')
        k.prism([(x + (a - x) * 0.86, 27.6 + (b - 27.6) * 0.8) for a, b in shape3], y - 3.6, y + 1,
                hole, axis='y')
        for j in (-1, 0, 1):
            k.prism(circle(1.25, x + j * 3.2, 27.0, 16), y - 3.9, y, pale, axis='y')
        for j in range(i + 1):
            k.decal(circle(0.6, n=12), (x + (j - i / 2) * 2.2, y - 4.05, 15.4), line, 'front')
    lamp = {}
    for name, material in (('off', k.ink('#2b0d0c', 0.3)), ('on', k.light('#ff2f22', 14.0))):
        lamp[name] = [k.decal(ellipse(5.6, 1.9, n=40), (0, -78.4, 17.5), material, (0, -1, 0.0),
                              deep=0.5)]
    vents = []
    for i in range(13):
        vents.append(k.box((117, -6 + i * 5.8, 17), (128, -3 + i * 5.8, 31), hole))
    for v in vents:
        pass
    k.merge([k.box((119.4, -6 + i * 5.8, 17), (122.2, -3 + i * 5.8, 31), hole) for i in range(12)])
    for v in vents:
        k.show([v], False)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, 38, 76), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-56, 28, 64), (56, 28, 64)], floor=44),
    }
