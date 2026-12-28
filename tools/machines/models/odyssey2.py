# ORION Media Center - The Odyssey2: silver with a flat keyboard.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=34.0, far=1500.0, focal=4900.0, look=(0.0, 0.0, 30.0))
LIGHT = dict(size=340.0, rim=1.6, key=1.1, top=1.0, fill=1.4)


def build(k):
    silver = k.plastic('#b4b6b8', rough=0.38, metal=0.25, grain=0.3, bevel=1.0)
    black = k.plastic('#141416', rough=0.34, grain=0.0, bevel=0.6)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    chrome = k.metal('#cfd1d4', rough=0.24)
    white = k.ink('#e8e8e8', 0.35)
    red = k.ink('#c8322b', 0.3)
    ink = k.ink('#17181a')

    def high(y):
        return 34.0 + (y + 130) * 0.075 if y < 58 else 48.1 + (y - 58) * 0.42
    slope = (0, -0.075, 1)
    k.prism(outline([(-128, 2), (134, 2), (138, 40), (-134, 24)], [3, 3, 4, 4], 4), -158, 158, black, (3, 3), axis='x')
    side = [(-138, 22), (138, 34), (140, 70), (128, high(128)), (62, high(62)), (52, high(52)), (-128, high(-128)), (-139, 28)]
    body = k.prism(outline(side, [3, 2, 6, 8, 8, 8, 8, 4], 6), -164, 164, silver, (4, 4), axis='x')
    # The black bay of the keys, sunk in the silver.
    bay = k.prism([(-112, high(-112) - 4.5), (44, high(44) - 4.5), (44, 90), (-112, 90)], -140, 140, black, axis='x')
    body = k.cut(body, bay)
    k.prism([(-111, high(-111) - 5), (43, high(43) - 5), (43, high(43) - 4.0), (-111, high(-111) - 4.0)], -139, 139,
            k.gloss('#0e0e10', 0.24), axis='x')
    rows = [('0123456789', 26, -116, white), ('+-×÷=', 4, -116, red), ('QWERTYUIOP', -20, -122, white),
            ('ASDFGHJKL', -43, -110, white), ('ZXCVBNM.', -66, -98, white)]
    for names, y, x0, colour in rows:
        step = 23.6
        for i, name in enumerate(names):
            x = x0 + 12 + i * step
            z = high(y) - 3.95
            k.decal(rrect(15.6, 12.6, 2), (x, y, z), k.ink('#c9cacc', 0.4), slope, deep=0.15)
            k.decal(rrect(13.8, 10.8, 1.4), (x, y, z + 0.2), k.ink('#2a2b2e', 0.4), slope, deep=0.15)
            k.text(name, 5.4, (x, y, z + 0.45), white, slope, 'bold')
    for i, name in enumerate(('YES', 'NO', 'CLEAR', 'ENTER')):
        x, y = 22 + i * 27, 4
        z = high(y) - 3.95
        k.decal(rrect(22, 12.6, 2), (x, y, z), k.ink('#b8322c' if i == 3 else '#c9cacc', 0.4), slope, deep=0.15)
        k.text(name, 3.6, (x, y, z + 0.3), ink, slope, 'bold')
    k.decal(rrect(92, 10, 2), (-6, -90, high(-90) - 3.95), k.ink('#c9cacc', 0.4), slope, deep=0.15)
    k.text('SPACE', 3.4, (-6, -90, high(-90) - 3.7), ink, slope, 'bold')
    # Above it the hood: chrome lines, the slot, a red key, the names.
    steep = (0, -0.42, 1)
    k.prism([(70, high(70) - 1), (120, high(120) - 1), (120, high(120) + 0.8), (70, high(70) + 0.8)], -60, 150,
            k.gloss('#101012', 0.24), axis='x')
    for x0, x1 in ((-56, -14), (62, 104)):
        for i in range(9):
            y = 74 + i * 5
            k.prism([(y, high(y)), (y + 2.6, high(y + 2.6)), (y + 2.6, high(y + 2.6) + 2), (y, high(y) + 2)], x0, x1, chrome, axis='x')
    well = k.prism([(76, high(76) + 0.6), (114, high(114) + 0.6), (114, high(114) + 1.4), (76, high(76) + 1.4)], -10, 58, deep, axis='x')
    k.prism([(80, high(80)), (102, high(102)), (102, high(102) + 5.6), (80, high(80) + 5.6)], 92, 112, k.plastic('#c8322b', 0.3, grain=0.0), (1, 1), axis='x')
    k.text('MAGNAVOX', 7.4, (112, 121, high(121) + 0.9), white, steep, 'bold')
    k.text('ODYSSEY', 11.0, (-114, 104, high(104) + 0.15), ink, steep, 'light', stretch=0.9)
    k.text('2', 8.0, (-76, 108, high(108) + 0.15), red, steep, 'bold')
    k.text('Computer Video Game System', 3.4, (-112, 92, high(92) + 0.15), ink, steep, 'sans')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(24, 96, 118), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-14, 78, high(78) + 1.4), (62, 78, high(78) + 1.4)], floor=70),
    }
