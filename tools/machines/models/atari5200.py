# ORION Media Center - The Atari 5200: a black wedge with a band of silver.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import outline, rrect, stroke
from models.atari2600 import atari
from models.genesis import nine_pins

VIEW = dict(yaw=33.0, pitch=31.0, far=1700.0, focal=4900.0, look=(0.0, 0.0, 44.0))
LIGHT = dict(size=390.0, rim=2.0, key=1.7, top=1.4, fill=1.9)


def build(k):
    black = k.plastic('#1b1c1e', rough=0.42, grain=0.4, bevel=0.8)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    silver = k.plastic('#9aa3a5', rough=0.34, metal=0.35, grain=0.0, bevel=0.3)
    white = k.ink('#e2e2df', 0.35)

    def high(y):
        return 44.0 + (y + 130) * 0.21
    slope = (0, -0.21, 1)
    side = [(-138, 6), (-134, 2), (134, 2), (138, 6), (138, 92), (128, high(128)), (-128, high(-128)), (-139, 38)]
    body = k.prism(outline(side, [2, 2, 2, 2, 6, 8, 8, 5], 6), -172, 172, black, (3, 3), axis='x')
    grooves = []
    for s in (-1, 1):
        for i in range(12):
            x = s * (74 + i * 7.6)
            grooves.append(k.prism([(-6, high(-6) - 1.6), (92, high(92) - 1.6), (92, high(92) + 5), (-6, high(-6) + 5)],
                                   x - 1.6, x + 1.6, deep, axis='x'))
    body = k.cut(body, grooves)

    def band(y0, y1, material, lift, x0=-170, x1=170):
        k.prism([(y0, high(y0) - 1), (y1, high(y1) - 1), (y1, high(y1) + lift), (y0, high(y0) + lift)], x0, x1, material, axis='x')
    band(-58, -8, silver, 0.7)
    band(-66, -58.6, k.gloss('#101012', 0.2), 0.5)
    band(100, 132, k.gloss('#101012', 0.24), 0.4)
    at = lambda y: high(y) + 0.8  # noqa: E731
    atari(k, (-140, -33, at(-33)), 9, k.ink('#2b2d30'), slope)
    k.text('ATARI 5200', 8.4, (-96, -33, at(-33)), k.ink('#2b2d30'), slope, 'bahn', stretch=1.15)
    # The slot, and the key at the right.
    y0 = 40.0
    frame = k.prism([(y0 - 20, high(y0 - 20) - 3), (y0 + 20, high(y0 + 20) - 3), (y0 + 20, high(y0 + 20) + 3.4),
                     (y0 - 20, high(y0 - 20) + 3.4)], -62, 62, black, (1.4, 1.4), axis='x')
    k.cut(frame, k.box((-54, y0 - 10, 30), (54, y0 + 11, 120), deep, r=1.4))
    k.box((-53, y0 - 9, 40), (53, y0 + 10, high(y0) - 3), deep)
    k.prism([(-92, high(-92) - 1), (-74, high(-74) - 1), (-74, high(-74) + 2.4), (-92, high(-92) + 2.4)], 112, 150, black, (0.8, 0.8), axis='x')
    k.text('POWER', 3.0, (131, -83, high(-83) + 2.5), k.ink('#c0392b'), slope, 'bold')
    for i, x in enumerate((-66, -22, 22, 66)):
        k.box((x - 16, -140.4, 14), (x + 16, -134, 32), deep, r=2, axis='y')
        nine_pins(k, x, 23, -140.4, black)
        k.text(str(i + 1), 4.0, (x, -139.2, 36), white, 'front', 'bold')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, y0, 112), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-62, y0 - 10, high(y0 - 10) + 3.4), (62, y0 - 10, high(y0 - 10) + 3.4)], floor=70),
    }
