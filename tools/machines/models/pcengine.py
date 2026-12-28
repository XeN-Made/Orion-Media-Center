# ORION Media Center - The PC Engine: a white square, a card goes into its front.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, ellipse, outline, rrect, spline, stroke

VIEW = dict(yaw=34.0, pitch=33.0, far=1000.0, focal=6400.0, look=(0.0, -2.0, 16.0))
LIGHT = dict(size=170.0)


def build(k):
    white = k.plastic('#dcdcd8', rough=0.5, grain=0.4, bevel=0.8)
    deep = k.plastic('#1c1c1e', rough=0.6, grain=0.0)
    shade = k.plastic('#c3c3be', rough=0.5, grain=0.2)
    green = k.plastic('#1f9a63', rough=0.35, grain=0.0)
    red = k.ink('#c8442c', 0.35)
    line = k.ink('#8e8e8a')
    top = 36.0

    foot = k.box((-69, -69, 1), (69, 69, 17), white, r=4, round=(0, 2.4))
    k.box((-68, -68, 16), (68, 68, 18.5), shade, r=4)
    upper = k.box((-70, -70, 18), (70, 70, top), white, r=4.6, round=(3.4, 0))
    # The bay of the card: wide, with a hollow for a thumb.
    bay = k.box((-28.5, -80, top - 9.5), (28.5, 26, top + 6), shade, r=1)
    thumb = k.lathe([(17, top - 15), (18.5, top + 8), (0.1, top + 8)], shade, (0, -52, 0), 64)
    upper = k.cut(upper, [bay, thumb])
    hood = k.box((-29.5, 8, top - 6.4), (29.5, 30, top), white, r=0.8)
    slit = k.box((-27.4, 4, top - 8.6), (27.4, 9.4, top - 5.0), deep)
    k.box((-28.4, 1.4, top - 6.2), (28.4, 8.4, top - 1.0), deep)
    # The raised round that carries its name.
    k.prism(ellipse(42, 30, 0, 38, 96), top - 1, top + 0.9, white, (0.8, 0))
    words = [k.text('PC', 11.0, (-14, 43.5, top + 0.95), red, font='bolditalic', stretch=0.95),
             k.text('Engine', 8.6, (6, 33.6, top + 0.95), red, font='bolditalic', stretch=0.95)]
    k.decal(stroke(ellipse(29, 9.6, 1, 34.5, 72), 1.0, True), (0, 0, top + 0.95), red)
    ribs = []
    for s in (-1, 1):
        for i in range(5):
            ribs.append(k.box((min(s * 40, s * 63), -4 + i * 5.2, top - 1), (max(s * 40, s * 63), -1.6 + i * 5.2, top + 2),
                              line, r=1.0))
    k.cut(upper, ribs)
    # The green switch at the left of its front, the socket at the right.
    k.box((-60, -72.4, 21), (-34, -66, 32.6), deep, r=1.4, axis='y')
    k.box((-59, -73.6, 22), (-44, -66, 31.6), green, r=1.2, axis='y')
    for i in range(4):
        k.box((-57.6 + i * 3.4, -74.6, 22.6), (-55.8 + i * 3.4, -73, 31), green, r=0.4, axis='y')
    k.lathe([(9.4, -71.4), (9.0, -72.4), (7.0, -72.6), (6.8, -70)], white, (45, 0, 22), 56, 'y')
    k.lathe([(6.9, -71.6), (6.9, -66), (0.1, -66)], deep, (45, 0, 22), 48, 'y')
    pin = k.metal('#b8bbc0')
    import math
    for i in range(8):
        a = math.radians(-60 + i * 300 / 7 - 90 + 60)
        k.lathe([(0.55, -72.4), (0.55, -66), (0.1, -66)], pin, (45 + 4.4 * math.cos(a), 0, 22 + 4.4 * math.sin(a)),
                10, 'y')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(0, 6, top - 7), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(-29.5, 8, top), (29.5, 8, top)]),
    }
