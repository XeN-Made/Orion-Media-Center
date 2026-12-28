# ORION Media Center - The Channel F System II: a ribbed black wedge on wood, five keys.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke
from models.atari2600 import wood

VIEW = dict(yaw=33.0, pitch=33.0, far=1500.0, focal=5000.0, look=(0.0, 0.0, 32.0))
LIGHT = dict(size=330.0, rim=2.0, key=1.7, top=1.4, fill=1.9)


def build(k):
    black = k.plastic('#1c1c1e', rough=0.44, grain=0.4, bevel=0.9)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    white = k.ink('#e4e4e4', 0.35)
    red = k.ink('#c8322b', 0.3)
    yellow = k.ink('#d9b62b', 0.3)

    k.box((-150, -112, 2), (150, 112, 27), wood(k, '#6d3d24', '#34190e'), r=3)
    side = [(-116, 26), (116, 26), (116, 74), (64, 76), (-112, 44), (-117, 38)]
    body = k.prism(outline(side, [1, 1, 8, 24, 6, 3], 7), -154, 154, black, (4, 4), axis='x')
    slope = 32.0 / 176.0

    def high(y):
        return 44.0 + (y + 112) * slope if y < 60 else 75.0
    tilt = (0, -slope, 1)
    body = k.cut(body, [k.box((-160, 6 + i * 12, high(6 + i * 12) - 2), (160, 8.4 + i * 12, 100), deep) for i in range(9)])
    body = k.cut(body, k.prism([(-92, high(-92) - 9), (-6, high(-6) - 9), (-6, 110), (-92, 110)], 24, 140, deep, axis='x'))
    k.prism([(-90, high(-90) - 12), (-8, high(-8) - 12), (-8, high(-8) - 5), (-90, high(-90) - 5)], 26, 138, black, axis='x')
    for i in range(11):
        y = -84 + i * 5
        k.prism([(y, high(y) - 6), (y + 2, high(y + 2) - 6), (y + 2, high(y + 2) - 3.6), (y, high(y) - 3.6)], 32, 132, black, axis='x')
    k.prism([(-20, high(-20) - 8), (-7, high(-7) - 8), (-7, high(-7) - 1), (-20, high(-20) - 1)], 28, 136, deep, axis='x')
    # The plate with its names, the five keys under it.
    k.prism([(-46, high(-46) - 1), (4, high(4) - 1), (4, high(4) + 0.7), (-46, high(-46) + 0.7)], -140, 14, k.gloss('#0f0f11', 0.2), axis='x')
    at = lambda y: high(y) + 0.8  # noqa: E731
    k.text('CHANNEL', 10.0, (-98, -8, at(-8)), white, tilt, 'black', stretch=0.9, slant=0.18)
    k.decal(rrect(13, 13, 1, 0, 0), (-56, -8, at(-8)), red, tilt)
    k.text('F', 10.0, (-56, -8, at(-8) + 0.15), white, tilt, 'black')
    k.text('System II', 6.6, (-24, -8, at(-8)), white, tilt, 'bolditalic')
    k.text('FAIRCHILD VIDEO ENTERTAINMENT', 3.0, (-94, -18.6, at(-18.6)), yellow, tilt, 'bahn')
    for i in range(4):
        k.text(str(i + 1), 9.0, (-66 + i * 19, -33, at(-33)), white, tilt, 'bahn', stretch=1.2)
    k.text('RESET', 3.4, (-108, -33, at(-33)), yellow, tilt, 'bahn')
    for i in range(5):
        x = -122 + i * 26
        k.prism([(-76, high(-76) - 2), (-58, high(-58) - 2), (-58, high(-58) + 4), (-76, high(-76) + 5)], x - 11, x + 11, black, (1, 1), axis='x')
    # A controller behind it: a grip with its knob.
    k.prism(circle(12, 104, 82, 40), -76, 56, black, (2, 2), axis='x')
    k.lathe([(10, 56), (6, 74), (15, 82), (14, 96), (6, 99), (0.1, 99)], black, (0, 104, 82), 48, 'x')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(82, -4, high(-10) - 4), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(24, -20, high(-20) - 0.6), (140, -20, high(-20) - 0.6)]),
    }
