# ORION Media Center - The Intellivision: gold and wood, a round pad in each controller.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke
from models.atari2600 import wood

VIEW = dict(yaw=33.0, pitch=33.0, far=1500.0, focal=4900.0, look=(0.0, 0.0, 28.0))
LIGHT = dict(size=350.0, rim=1.8, key=1.4, top=1.2, fill=1.6)


def build(k):
    brown = k.plastic('#2e2620', rough=0.46, grain=0.4, bevel=0.8)
    dark = k.plastic('#1b1613', rough=0.5, grain=0.2, bevel=0.5)
    deep = k.plastic('#080706', rough=0.7, grain=0.0)
    gold = k.plastic('#b79a63', rough=0.34, metal=0.3, grain=0.0, bevel=0.3)
    disc = k.metal('#d2b678', rough=0.3)
    ink = k.ink('#211a14')
    top = 56.0

    k.box((-172, -100, 0), (172, 104, 9), dark, r=4)
    k.box((-178, -106, 8), (178, 108, top), brown, r=4, round=(3.0, 1.4))
    k.prism([(-107.4, 12), (-105, 12), (-105, 38), (-107.4, 38)], -174, 174, wood(k, '#7c4a2c', '#3c2013'), axis='x')
    k.box((-172, 58, top - 1), (172, 92, top + 0.6), gold, r=1)
    k.box((-172, -96, top - 1), (172, -44, top + 0.6), gold, r=1)
    k.text('MATTEL ELECTRONICS', 4.0, (-128, -58, top + 0.7), ink, font='bold')
    k.text('INTELLIVISION', 8.4, (-52, -70, top + 0.7), ink, font='black', stretch=1.14)
    k.text('INTELLIGENT TELEVISION', 3.4, (24, -58, top + 0.7), ink, font='bahn')
    # The bay between the bands: two controllers, and a grille in the middle.
    k.box((-172, -40, top - 1), (172, 54, top + 0.3), dark, r=1)
    for s in (-1, 1):
        x0 = s * 118
        k.box((x0 - 50, -36, top - 1), (x0 + 50, 50, top + 5.4), brown, r=6, round=(2.4, 0))
        k.lathe([(19.4, top + 5), (19, top + 6.4), (17.4, top + 6.2)], dark, (x0 + s * 24, 6, 0), 72)
        k.lathe([(17.2, top + 5), (17, top + 7.4), (15, top + 8), (8, top + 7), (0.1, top + 6.8)], disc,
                (x0 + s * 24, 6, 0), 72)
        k.box((x0 - s * 12 - 27, -30, top + 5), (x0 - s * 12 + 27, 44, top + 6.4), gold, r=2)
        for i in range(12):
            x, y = x0 - s * 12 - 17 + (i % 3) * 17, 34 - (i // 3) * 15.4
            k.box((x - 6.6, y - 5.2, top + 6), (x + 6.6, y + 5.2, top + 7.2), k.plastic('#cbb27c', 0.36, grain=0.0), r=2, round=(0.6, 0))
            k.text(('1', '2', '3', '4', '5', '6', '7', '8', '9', 'C', '0', 'E')[i], 4.4, (x, y, top + 7.25), ink)
    for y0 in (-32, 12):
        for i in range(8):
            k.box((-54, y0 + 2 + i * 4.4, top), (54, y0 + 4.4 + i * 4.4, top + 1.4), deep, r=1)
    for x0, x1 in ((86, 122), (128, 164)):
        k.box((x0, -92, top), (x1, -82, top + 1.4), dark, r=2)
        k.box((x0 + 4, -90.6, top), (x0 + 18, -83.4, top + 4), black_of(k), r=1.2, round=(1, 0))
    k.text('OFF   ON', 3.0, (104, -77.6, top + 0.7), ink, font='bold')
    k.text('RESET', 3.0, (146, -77.6, top + 0.7), ink, font='bold')
    # The mouth for the cartridge is in its right side; from here the edge shows.
    k.box((176, -34, 16), (180, 44, 44), deep, r=2, axis='x')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='side', seat=(150, 5, 30), face=(0, 0, 1), top=(0, 1, 0), into=(-1, 0, 0),
                     edge=[(178, -34, 44), (178, 44, 44)]),
    }


def black_of(k):
    return k.plastic('#141210', rough=0.4, grain=0.0)
