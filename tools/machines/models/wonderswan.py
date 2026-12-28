# ORION Media Center - The WonderSwan Color, in crystal blue.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states, spline

VIEW = dict(yaw=21.0, pitch=12.0, far=1100.0, focal=6800.0, look=(0.0, 0.0, 37.0))
LIGHT = dict(size=170.0, key=1.05, fill=1.5, rim=1.3, front=0.4)


def build(k):
    shell = k.plastic('#1f68c2', rough=0.2, coat=0.5, grain=0.0, bevel=0.9)
    pearl = k.plastic('#d3d6da', rough=0.36, grain=0.0, bevel=0.6)
    pads = k.plastic('#a9c4e4', rough=0.3, grain=0.0)
    deep = k.plastic('#154b93', rough=0.3, grain=0.0)
    white = k.ink('#e4ebf4', 0.3)
    y = -9.0

    left = spline([(-46, 0.6), (-58, 3), (-63.6, 16), (-64.4, 40), (-62, 62), (-52, 73.6)], 8)
    top = spline([(-52, 73.6), (-20, 75), (20, 74.4), (54, 71.6)], 6)
    right = spline([(54, 71.6), (61.4, 62), (64, 40), (62.4, 16), (54, 4.4), (42, 1.4)], 8)
    foot = spline([(42, 1.4), (20, 2.4), (0, 3.0), (-20, 1.6), (-46, 0.6)], 6)
    shape = (left[:-1] + top[:-1] + right[:-1] + foot[:-1])[::-1]
    k.prism(shape, 0.3, y, shell, (3.0, 0), axis='y', steps=6)
    k.prism(shape, 10.5, 0.9, shell, (0, 3.6), axis='y', steps=6)
    # The pale frame round its screen, bowed at both sides.
    frame = spline([(-38, 71.0), (-42.4, 48), (-41, 26), (-34, 13.4)], 7)[:-1] + \
        spline([(-34, 13.4), (0, 11.8), (32, 13.4)], 6)[:-1] + \
        spline([(32, 13.4), (40, 26), (41.4, 48), (36, 69.6)], 7)[:-1] + \
        spline([(36, 69.6), (0, 72.0), (-38, 71.0)], 6)[:-1]
    k.prism(outline(frame, 0.8, 2), y + 1, y - 1.6, pearl, (1.0, 0), axis='y')
    screen = pane(k, -32.0, 21.4, 32.0, 60.4, y - 1.65, off='#2b2b45', on='#dbe6f6', strength=1.4,
                  rough=0.14)
    k.text('WonderSwan', 3.4, (-13.6, y - 1.66, 66.8), k.ink('#6b7280'), 'front', 'round', stretch=1.15)
    k.text('Color', 4.2, (17.6, y - 1.66, 66.4), k.ink('#1c5fb0'), 'front', 'bolditalic')
    # Four keys above and four below at the left, two at the right.
    for cz, names in ((54.6, ('Y1', 'Y2', 'Y3', 'Y4')), (28.6, ('X1', 'X2', 'X3', 'X4'))):
        k.prism(circle(11.0, -52.6, cz, 56), y + 1, y - 0.2, deep, axis='y')
        for (dx, dz), name in zip(((0, 6.4), (6.4, 0), (0, -6.4), (-6.4, 0)), names):
            key(k, -52.6 + dx, cz + dz, 3.2, y, 1.7, pads, name, k.ink('#2b4b77'), 1.8, dish=0.1,
                round=0.4)
    for x, z, name in ((49.0, 20.6, 'B'), (57.0, 27.6, 'A')):
        key(k, x, z, 3.7, y, 1.9, pads, name, k.ink('#2b4b77'), 2.8, dish=0.15, round=0.4)
    k.prism(circle(9.2, 52.6, 57.0, 56), y + 1, y - 0.3, deep, (0.3, 0), axis='y')
    for i in range(3):
        for j in range(3):
            k.prism(circle(0.8, 50 + i * 2.6, 54.4 + j * 2.6, 10), y, y - 0.4, k.ink('#0c2749'), axis='y')
    for x, material, name in ((-26, pads, 'SOUND'), (-14, pads, 'START'), (2, k.plastic('#d4502f', 0.3,
                                                                                      grain=0.0), 'POWER')):
        k.prism(rrect(8.4, 3.6, 1.7, x, 16.6), y - 1, y - 2.8, material, (0.5, 0), axis='y')
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 5, 54), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
