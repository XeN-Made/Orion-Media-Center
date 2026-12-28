# ORION Media Center - The X68000: two black towers side by side.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=36.0, pitch=16.0, far=2300.0, focal=4900.0, look=(0.0, 0.0, 168.0))
LIGHT = dict(size=430.0, rim=2.6, key=2.4, top=2.0, fill=2.8, front=2.2)


def build(k):
    black = k.plastic('#1b1c1f', rough=0.4, grain=0.3, bevel=1.2)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    white = k.ink('#c9ccd1', 0.35)
    high = 340.0
    y = -140.0
    for s in (-1, 1):
        a, b = min(s * 9, s * 76), max(s * 9, s * 76)
        k.box((a, y, 6), (b, 140, high), black, r=5, round=(4, 2))
        k.box((a + 4, y - 3, 14), (b - 4, y + 4, high - 10), black, r=3, axis='y', round=(0, 1.4))
    k.box((-20, -120, 20), (20, 128, high - 26), deep)
    k.box((-70, -132, 0), (70, 134, 10), deep, r=8)
    k.tube([(-34, -20, high - 2), (-34, -20, high + 12), (34, -20, high + 12), (34, -20, high - 2)], 5, black)
    # The drives in the left tower, one over the other: a disk goes in upright
    # and is all but as tall as half the tower.
    for i in range(2):
        z = 241 - i * 146
        k.box((-68, y - 4, z - 71), (-16, y, z + 71), black, r=2, axis='y', round=(0, 1))
        k.box((-45, y - 4.6, z - 67.5), (-39, y - 2, z + 67.5), deep, r=1, axis='y')
        k.box((-34, y - 6, z - 62), (-22, y - 3, z - 46), black, r=1.4, axis='y', round=(0, 1))
    k.text('X68000', 9.0, (42, y - 3.1, high - 40), white, 'front', 'bahn', stretch=0.86)
    k.text('SHARP', 5.0, (-42, y - 3.1, high - 19), white, 'front', 'bold')
    for i in range(14):
        k.box((16, y - 3.6, 60 + i * 9), (69, y - 2, 63.6 + i * 9), deep, r=1, axis='y')
    lamp = {}
    for state, cs in (('off', ('#1b3a1c', '#4a1414', '#1b3a1c')), ('on', (None, None, None))):
        lamp[state] = [k.decal(rrect(9, 4, 1), (26 + i * 16, y - 3.2, high - 66), k.ink(c) if c else
                               k.light(('#4dff66', '#ff3a28', '#4dff66')[i], 9.0), 'front', deep=0.4) for i, c in enumerate(cs)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(-42, y + 66, 241), face=(1, 0, 0), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(-39, y - 4, 173.5), (-39, y - 4, 308.5)]),
    }
