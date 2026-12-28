# ORION Media Center - The first PlayStation 3 (CECHA01), a slot in its chrome.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import along, mark, rrect, spline, stroke

VIEW = dict(yaw=33.0, pitch=29.0, far=1500.0, focal=5000.0, look=(2.0, 0.0, 40.0))
LIGHT = dict(size=330.0, rim=1.7, key=1.5, top=1.3, fill=2.0, front=0.4)

HALF = 162.5


def build(k):
    piano = k.gloss('#08090b', rough=0.045, coat=1.0, bevel=0.9)
    dark = k.plastic('#141517', rough=0.4, grain=0.2)
    hole = k.plastic('#030304', rough=0.8, grain=0.0)
    chrome = k.metal('#f2f4f7', rough=0.3)
    silver = k.ink('#a9adb4', rough=0.3)

    # Its back is one long curve from the chrome to the far edge.
    arch = spline([(-101, 63.0), (-70, 77.5), (-30, 89.5), (20, 96.8), (70, 97.0), (112, 91.5),
                   (137, 84.5)], 14)
    belly = spline([(137, 82), (133, 52), (112, 22), (78, 6.5), (40, 1.2), (-20, 0.8),
                    (-72, 6.0), (-104, 16.0), (-128, 26.0)], 10)
    shell = [(y, z) for y, z in arch] + [(y, z) for y, z in belly] + [(-101, 34.0)]
    body = k.prism(shell, -HALF, HALF, piano, (1.6, 1.6), axis='x', steps=4)
    # The band that runs round it under the curve.
    side = spline([(-134, 33.5), (-90, 47), (-30, 62), (40, 74), (100, 80), (137, 80.5)], 10)

    # The lip at its foot, with the shelf behind it.
    lip = [(-137, 25.5), (-138.5, 30.5), (-137, 35.5), (-101, 41.0), (-98, 41.0), (-98, 24.0),
           (-128, 24.0)]
    k.prism(lip, -HALF, HALF, piano, (1.4, 1.4), axis='x', steps=3)
    # The foot under it: a mesh, and a line of chrome.
    foot = [(-116, 2), (-122, 25), (-90, 25), (-90, 2)]
    grille = k.prism(foot, -146, 146, dark, axis='x')
    holes = []
    for row in range(3):
        for col in range(56):
            x = -141 + col * 5.05
            z = 7.0 + row * 5.2
            holes.append(k.box((x, -126, z), (x + 3.5, -100, z + 3.6)))
    k.cut(grille, holes)
    k.prism([(-113, 3), (-119, 24), (-95, 24), (-95, 3)], -145, 145, hole, axis='x')
    k.prism([(-121, 0.6), (-122, 2.6), (-88, 2.6), (-88, 0.6)], -154, 154, chrome, axis='x')

    # The chrome that crosses it, and the face the disc goes in at.
    k.prism([(-104.6, 59.8), (-104.0, 63.6), (-99.2, 66.2), (-96.0, 64.6), (-99.5, 59.0)], -HALF,
            HALF, chrome, (0.6, 0.6), axis='x', steps=2)
    k.prism([(-105.2, 38.5), (-104.2, 61.5), (-98, 61.5), (-98, 38.5)], -12.5, HALF - 0.4, chrome,
            (0.5, 0.5), axis='x', steps=2)
    k.box((-6, -105.9, 52.4), (148, -100, 56.6), hole, r=0.8, axis='y')
    mark(k, (68, -105.2, 46.4), 0.62, (0, -1, 0.04))
    # The shelf before it mirrors it; two signs to touch.
    shelf = (0, -0.151, 0.988)
    k.decal([(-2.6, -0.4), (2.6, -0.4), (0, 2.6)], (62.5, -118, 38.55), silver, shelf)
    k.decal(rrect(5.2, 1.0, 0, 0, -2.0), (62.5, -118, 38.55), silver, shelf)
    ring = [(2.2 * x, 2.2 * y) for x, y in
            [(0.5, 0.87), (0.87, 0.5), (1, 0), (0.87, -0.5), (0.5, -0.87), (0, -1), (-0.5, -0.87),
             (-0.87, -0.5), (-1, 0), (-0.87, 0.5), (-0.5, 0.87)]]
    sign = {}
    for name, material in (('off', silver), ('on', k.light('#5dff7a', 6.0))):
        sign[name] = [k.decal(stroke(ring, 0.65), (127, -118, 38.55), material, shelf),
                      k.decal(rrect(0.65, 2.6, 0, 0, 1.8), (127, -118, 38.55), material, shelf),
                      k.decal(rrect(0.7, 4.6), (116, -118, 38.55), material, shelf),
                      k.decal(stroke([(118.6 - 120, -2.3), (121 - 120, 2.3)], 0.65),
                              (120.5, -118, 38.55), material, shelf)]
    k.text('SONY', 3.6, (148.5, -121.0, 38.1), silver, shelf, 'ROCKB.TTF', turn=-90, stretch=1.25)

    # The door over its card slots: a glossy block left of the slot.
    block = [(-137.2, 35.2), (-104.6, 62.6), (-98, 62.6), (-98, 34)]
    k.prism(block, -HALF, -19.5, piano, (1.2, 1.2), axis='x', steps=3)
    k.prism([(-128, 37), (-104.4, 58), (-98, 58), (-98, 37)], -20.5, -11.5, piano, (4.0, 0),
            axis='x', steps=4)
    for i in (-1, 0, 1):
        k.box((-90 + i * 3.4, -138.6, 29.6), (-88.6 + i * 3.4, -136, 30.8), silver)
    for x in (139.5, 146):
        k.box((x, -138.7, 28.4), (x + 0.8, -136, 32.2), silver)

    # The holes in its side, in rows between the curves.
    vents = []
    for i in range(38):
        y = -92 + i * 5.6
        for j in range(13):
            z = 14 + j * 5.2
            over = along([(p[0], p[1]) for p in arch], y) - 7.5
            under = 60 if y < -72 else along(sorted((p[0], p[1]) for p in belly), y) + 7.5
            line = along([(p[0], p[1]) for p in side], y)
            if under < z < over and abs(z - line) > 5.0:
                vents.append(k.box((HALF - 0.45, y, z), (HALF + 0.2, y + 3.2, z + 3.2), hole))
    k.merge(vents)
    k.prism(stroke(side, 0.5)[0], HALF - 0.05, HALF + 0.06, hole, axis='x')
    for y, z, words in ((-34, 60.5, 'SACD'), (-8, 66, 'Blu-ray'), (20, 71, 'DVD VIDEO'),
                        (52, 75.5, 'HDMI')):
        k.text(words, 2.6, (HALF + 0.05, y, z), silver, 'right', 'bolditalic', turn=9)

    # The name along its back, read with the machine stood on its side.
    path = arch
    word = 'PLAYSTATION 3'
    step = 13.4
    for i, letter in enumerate(word):
        y = 98 - i * step
        z = along([(p[0], p[1]) for p in path], y)
        rise = (along([(p[0], p[1]) for p in path], y + 2) - along([(p[0], p[1]) for p in path], y - 2)) / 4
        k.text(letter, 7.4, (3, y, z + 0.05), silver, (0, -rise, 1), 'bahnschrift.ttf', turn=-90,
               stretch=1.45)

    def closed():
        k.show(sign['on'], False)
        k.show(sign['off'], True)

    def lit():
        k.show(sign['on'], True)
        k.show(sign['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(71, -44, 54.5), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0),
                     edge=[(-6, -105.9, 56.6), (148, -105.9, 56.6)]),
    }
