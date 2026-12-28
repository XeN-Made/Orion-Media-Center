# ORION Media Center - The Jaguar: a rounded wedge with a hollow for a disc drive.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import along, circle, drape, ellipse, outline, spline
from models.atari2600 import atari

VIEW = dict(yaw=35.0, pitch=34.0, far=1300.0, focal=4900.0, look=(0.0, 0.0, 26.0))
LIGHT = dict(size=290.0, rim=2.2, key=1.9, top=1.6, fill=2.1, front=0.4)


def build(k):
    black = k.plastic('#26272a', rough=0.46, grain=0.7, bevel=1.0)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    red = k.ink('#c8322b', 0.3)
    white = k.ink('#c9ccd1', 0.35)

    def ring(z, grow, front):
        shape = outline([(-66, front), (66, front), (118, -40), (126, 20), (118, 118), (-118, 118), (-126, 20), (-118, -40)],
                        [40, 40, 40, 60, 14, 14, 60, 40], 8)
        return [(x * grow, 10 + (y - 10) * grow, z) for x, y in shape]
    k.loft([ring(2, 0.97, -112), ring(8, 1.0, -114), ring(17, 1.0, -114), ring(26, 0.985, -110),
            ring(38, 0.93, -98), ring(46, 0.86, -84), ring(49, 0.80, -72), ring(50.2, 0.72, -58)], black)
    top = 50.2
    # The hollow, the slot with its hood behind, the ribs at both sides.
    k.lathe([(56, top + 0.02), (56.6, top + 1.6), (52, top + 1.0), (49, top + 0.02)], black, (0, -6, 0), 120)
    k.prism(circle(50, 0, -6, 120), top - 1, top + 0.15, k.plastic('#1b1c1e', 0.4, grain=0.5))
    hood = k.box((-64, 44, top - 6), (64, 96, top + 6.5), black, r=6, round=(4, 0))
    k.cut(hood, k.box((-54, 50, 30), (54, 74, 90), deep, r=2))
    k.box((-53, 51, 40), (53, 73, top - 1), deep)
    for s in (-1, 1):
        for i in range(8):
            k.box((min(s * 70, s * 104), 46 + i * 7, top - 9), (max(s * 70, s * 104), 49.6 + i * 7, top + 3.4 - i * 0.2), black, r=1.4, round=(1.2, 0))
    # The plate at its front with the maker's name and the red key.
    plate = spline([(-58, -66), (0, -60), (58, -66)], 10) + spline([(56, -88), (30, -100), (0, -103.5), (-30, -100), (-56, -88)], 8)
    def ground(x, y):
        reach = y + max(0.0, abs(x) - 40) ** 1.6 * 0.02 * -1
        return along([(-114, 17), (-108.2, 26), (-90.4, 38), (-70.8, 46), (-55.6, 49), (-39, 50.2)], reach)

    def lay(part, lift):
        return drape(k, part, lambda x, y: ground(x, y) + lift, (6, 4))
    lay(k.prism(plate, 0, 1.0, k.gloss('#0e0e10', 0.2)), 0.2)
    lay(k.prism(ellipse(13, 5.0, 0, -65), 0, 1.6, k.gloss('#d2302b', 0.15), (0.8, 0)), 1.0)
    lay(k.text('JAGUAR', 13.5, (-66, -50, 0), red, 'top', 'impact.ttf', turn=-24, stretch=1.15, slant=0.24), 0.4)
    for part in atari(k, (-12, -78, 0), 6, white):
        lay(part, 1.4)
    lay(k.text('ATARI', 4.8, (4, -78, 0), white, font='narrowbold'), 1.4)
    lay(k.text('64-BIT INTERACTIVE MULTIMEDIA SYSTEM', 2.5, (0, -90, 0), white, font='bahn'), 1.4)
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [lay(k.decal(circle(1.8, n=20), (0, -72.6, 0), m, deep=0.3), 1.4)]
    for x in (-34, 34):
        k.box((x - 22, -107, 9), (x + 22, -96, 21), deep, r=2, axis='y')

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, 62, top + 34), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-64, 50, top + 6.5), (64, 50, top + 6.5)], floor=top - 8),
    }
