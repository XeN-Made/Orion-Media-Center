# ORION Media Center - The Family Computer on its Disk System.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, spline, stroke

VIEW = dict(yaw=33.0, pitch=30.0, far=1300.0, focal=4700.0, look=(0.0, 0.0, 56.0))
LIGHT = dict(size=290.0, key=0.9, top=0.8)


def famicom(k, z0=0.0):
    """The machine itself, standing at that height."""
    before = set(k.scene.collection.objects)
    white = k.plastic('#e0ddd3', rough=0.48, grain=0.3, bevel=0.9)
    red = k.plastic('#8f1f24', rough=0.36, grain=0.1, bevel=0.7)
    gold = k.ink('#c9a45a', 0.3)
    deep = k.plastic('#1a1414', rough=0.6, grain=0.0)
    line = k.ink('#a9a59a')

    k.box((-74, -108, 0), (74, 108, 13), red, r=3, round=(0, 2))
    side = [(-110, 12), (110, 12), (110, 50), (30, 50), (-46, 42), (-104, 34), (-110, 30)]
    body = k.prism(outline(side, [1, 1, 5, 8, 10, 6, 3], 6), -75, 75, white, (2.4, 2.4), axis='x')
    slats = [k.box((-46 + i * 7.4, 62, 47), (-43 + i * 7.4, 96, 56), k.plastic('#6b675e', 0.6), r=0.8) for i in range(13)]
    k.cut(body, slats)
    k.box((-47, 26, 46), (47, 54, 51.6), red, r=1.5, round=(0.8, 0))
    tilt = (0, -0.118, 1)
    # Its name in gold on a red strip.
    strip = k.prism(rrect(134, 20, 1, 0, -88), 30, 38.2, red)
    k.turn(strip, 7.0, 'X', (0, -88, 36))
    k.text('FAMILY COMPUTER', 9.0, (-4, -86.6, 39.0), gold, tilt, 'bold', stretch=0.94)
    k.text('Nintendo', 4.4, (46, -94.6, 38.0), gold, tilt, 'round')
    # The key that lifts the cartridge out, between two others.
    lever = outline([(-13, -48), (13, -48), (19, -22), (-19, -22)], 2, 4)
    k.prism(lever, 38, 53, red, (1.6, 0))
    k.box((-19, -24, 44), (19, -10, 58), red, r=1.6, round=(1.4, 0))
    for x in (-46, 46):
        k.box((x - 11, -44, 38), (x + 11, -28, 46.4), red, r=1.2, round=(1, 0))
        k.decal(stroke([(x - 9, -8), (x - 9, 4), (x + 9, 4), (x + 9, -8), (x, -17), (x - 9, -8)], 0.8), (0, 0, 46.9), line, tilt)
    # The two pads in their holders at both sides.
    for s in (-1, 1):
        k.box((min(s * 75, s * 92), -62, 16), (max(s * 75, s * 92), 82, 70), red, r=3, round=(2, 2), axis='x')
        k.box((min(s * 91.6, s * 92.6), -52, 22), (max(s * 91.6, s * 92.6), 72, 64), k.plastic('#c1a06a', 0.35, grain=0.0), r=2, axis='x')
        if s > 0:
            x = 92.6
            pad = outline([(-3, -9), (3, -9), (3, -3), (9, -3), (9, 3), (3, 3), (3, 9), (-3, 9), (-3, 3), (-9, 3),
                           (-9, -3), (-3, -3)], 0.6, 3)
            k.prism([(-32 + a, 43 + b) for a, b in pad], x - 1, x + 2, deep, (0.4, 0), axis='x')
            for y in (38, 56):
                k.lathe([(5.4, x - 1), (5.4, x + 1.8), (0.1, x + 1.4)], deep, (0, y, 40), 32, 'x')
            for y in (0, 14):
                k.prism(rrect(8, 3.4, 1.6, y, 34), x - 1, x + 1.2, deep, axis='x')
    parts = [o for o in k.scene.collection.objects if o not in before]
    for part in parts:
        k.move(part, (0, 0, z0))


def build(k):
    red = k.plastic('#8f1f24', rough=0.36, grain=0.1, bevel=0.7)
    black = k.plastic('#1c1b1d', rough=0.4, grain=0.2, bevel=0.7)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    gold = k.ink('#c9a45a', 0.3)
    white = k.ink('#dcd9cf', 0.35)
    high = 48.0
    body = k.box((-75, -110, 1), (75, 110, high), red, r=3, round=(1.6, 2))
    body = k.cut(body, k.box((-46, -130, 21), (38, -40, 30.4), deep, r=0.8, axis='y'))
    # The black front of the drive with its mouth, and its key.
    face = k.box((-70, -112.4, 5), (70, -104, high - 4), black, r=2, axis='y')
    mouth = k.box((-44, -120, 23), (36, -60, 28.4), deep, r=0.8, axis='y')
    k.cut(face, mouth)
    k.box((-22, -113.2, 14), (14, -108, 23.4), black, r=2, axis='y')
    k.box((48, -115, 12), (62, -108, 24), k.plastic('#c7a13d', 0.4, grain=0.0), r=1, axis='y')
    k.text('DISK SYSTEM', 5.0, (-30, -112.5, 37), gold, 'front', 'bold')
    k.text('Nintendo', 3.6, (50, -112.5, 37), gold, 'front', 'round')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(5, 2.6, 0.6), (55, -112.6, 30), m, 'front', deep=0.2)]
    famicom(k, high)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(-4, -64, 25.6), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(-70, -112.4, 28.4), (70, -112.4, 28.4)]),
    }
