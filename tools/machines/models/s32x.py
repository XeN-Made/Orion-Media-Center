# ORION Media Center - The 32X, standing in the slot of a second Genesis.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import ellipse, outline, rrect, stroke, superellipse
from machines import genesis2

VIEW = dict(yaw=31.0, pitch=28.0, far=1200.0, focal=4700.0, look=(0.0, 2.0, 46.0))
LIGHT = dict(size=290.0, rim=2.4, key=2.1, top=1.6, fill=2.0, front=0.5)


def build(k):
    parts, deck, lamp = genesis2.body(k, slot=False)
    black = k.plastic('#1b1b1e', rough=0.36, grain=0.3, bevel=0.8)
    shine = k.gloss('#0d0d0f', rough=0.14, bevel=0.6)
    deep = k.plastic('#070709', rough=0.7, grain=0.0)
    white = k.ink('#dfe0e3', 0.35)
    y0 = 30.0
    # Its neck, and the wide cap over it.
    k.prism(ellipse(70, 34, 0, y0, 96), deck - 6, deck + 16, black)
    low, high = deck + 12, deck + 48

    def ring(z, grow, sink=0.0):
        a, b = 104 * grow, 57 * grow
        return [(x, y0 + y - sink, z) for x, y in superellipse(a, b, 2.5, n=120)]
    k.loft([ring(low, 0.80), ring(low + 5, 0.93), ring(low + 12, 0.985), ring(low + 18, 1.0),
            ring(low + 23, 0.99), ring(low + 28, 0.965), ring(low + 32, 0.92), ring(high - 1.3, 0.85),
            ring(high, 0.78)], black)
    k.decal(stroke(superellipse(104.6, 57.6, 2.5, n=120), 0.8, True), (0, y0, low + 17.6), deep, deep=0.4)
    slot_y = y0 + 16
    bar = k.prism(rrect(142, 25, 11, 0, slot_y), high - 8, high + 2.6, black, (1.8, 0))
    mouth = k.box((-61, slot_y - 8, high - 20), (61, slot_y + 8.5, high + 8), deep, r=2)
    k.cut(bar, mouth)
    for a, b in ((-60.5, -0.4), (0.4, 60.5)):
        k.box((a, slot_y - 7.6, high - 3), (b, slot_y + 8.1, high - 0.2),
              k.plastic('#232327', 0.4, grain=0.0), r=0.8)
    plate = outline([(-27, -13), (27, -13), (31, 9), (-31, 9)], 5, 6)
    k.decal(plate, (0, y0 - 19, high - 0.3), shine, deep=0.7)
    k.text('32X', 9.4, (0, y0 - 22, high + 0.5), white, 'top', 'black', stretch=1.25, slant=0.16)
    k.decal(rrect(38, 4.6, 0.8), (0, y0 - 13.0, high + 0.5), white, deep=0.08)
    k.text('GENESIS', 2.7, (0, y0 - 13.0, high + 0.65), k.ink('#111113'), 'top', 'impact.ttf',
           stretch=1.6, spacing=1.3)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, slot_y, high + 24), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(-70, slot_y - 8, high + 2.6), (70, slot_y - 8, high + 2.6)],
                     floor=high - 14),
    }
