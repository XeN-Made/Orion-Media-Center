# ORION Media Center - The TurboGrafx-16 (HES-TGX-01).
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import circle, ellipse, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1300.0, focal=4900.0, look=(0.0, 4.0, 18.0))
LIGHT = dict(size=310.0, rim=2.2, key=1.9, top=1.5, fill=2.0, front=0.7)


def build(k):
    black = k.plastic('#212226', rough=0.44, grain=0.5, bevel=0.8)
    deep = k.plastic('#08080a', rough=0.7, grain=0.0)
    shade = k.plastic('#151518', rough=0.5, grain=0.2)
    orange = k.ink('#e2742c', 0.3)
    yellow = k.ink('#d9a52f', 0.3)
    top = 41.0

    k.box((-134, -70, 1), (134, 66, 19), black, r=4, round=(0, 2.6))
    k.box((-133, -69, 18), (133, 65, 20.5), deep, r=4)
    upper = k.box((-135, -71, 20), (135, 67, top), black, r=4.4, round=(3.4, 0))
    # The cover of the port at its back.
    back = k.box((-50, 60, 4), (56, 98, top - 5), black, r=5, round=(3, 2))
    k.cut(back, [k.box((-60, y, top - 6.6), (66, y + 1.2, top), deep) for y in (74, 80, 86, 92)])
    bay = k.box((18, -90, top - 10), (76, 22, top + 6), shade, r=1)
    thumb = k.lathe([(17, top - 16), (18.5, top + 8), (0.1, top + 8)], shade, (47, -54, 0), 64)
    grooves = []
    for i in range(6):
        grooves.append(k.box((-140, -26 + i * 4.8, top - 1), (14, -24.4 + i * 4.8, top + 3), deep))
        grooves.append(k.box((80, -26 + i * 4.8, top - 1), (140, -24.4 + i * 4.8, top + 3), deep))
    upper = k.cut(upper, [bay, thumb])
    upper = k.cut(upper, grooves)
    k.box((16, 14, top - 6), (78, 46, top + 0.6), black, r=2, round=(0.5, 0))
    k.box((18.4, 10.4, top - 7), (75.6, 15, top - 1.6), deep)
    for i in range(9):
        k.box((26 + i * 5, -22, top - 10), (28.2 + i * 5, 6, top - 9.2), deep)
    k.text('TURBO', 9.4, (-66, 26, top + 0.05), orange, font='AGENCYB.TTF', stretch=1.12)
    k.text('GRAFX', 9.4, (-26, 26, top + 0.05), yellow, font='AGENCYB.TTF', stretch=1.12)
    k.decal(ellipse(7.2, 5.4, 3, 26, 48), (0, 0, top + 0.05), orange)
    k.text('16', 5.6, (3, 26, top + 0.16), k.ink('#17181a'), font='black')
    k.prism(rrect(26, 11, 1.4, -6, 28), -74.6, -68, deep, axis='y')
    k.box((-17, -77.4, 23.6), (-6, -70, 32.4), black, r=1.2, axis='y')
    for i in range(4):
        k.box((-15.8 + i * 2.6, -78.2, 24.4), (-14.6 + i * 2.6, -77, 31.6), black, r=0.4, axis='y')
    k.lathe([(10.4, -72.2), (10.0, -73.4), (7.8, -73.6), (7.6, -71)], shade, (104, 0, 26), 56, 'y')
    k.lathe([(7.7, -72.4), (7.7, -66), (0.1, -66)], deep, (104, 0, 26), 48, 'y')
    pin = k.metal('#b8bbc0')
    for i in range(8):
        a = math.radians(-90 + i * 300 / 7 - 60)
        k.lathe([(0.6, -73.2), (0.6, -66), (0.1, -66)], pin,
                (104 + 4.9 * math.cos(a), 0, 26 + 4.9 * math.sin(a)), 10, 'y')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(47, 12, top - 8), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(16, 14, top + 0.6), (78, 14, top + 0.6)]),
    }
