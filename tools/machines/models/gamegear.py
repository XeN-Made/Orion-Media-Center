# ORION Media Center - The Game Gear (2110).
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states, sega, spline

VIEW = dict(yaw=21.0, pitch=12.0, far=1300.0, focal=5600.0, look=(0.0, 0.0, 55.0))
LIGHT = dict(size=235.0, key=1.5, fill=2.1, rim=1.9, front=1.6)


def build(k):
    shell = k.plastic('#232428', rough=0.4, grain=0.3, bevel=1.0)
    lens = k.gloss('#0b0b0d', rough=0.14, bevel=0.5)
    black = k.plastic('#111113', rough=0.32, grain=0.0)
    hole = k.plastic('#050506', rough=0.7, grain=0.0)
    white = k.ink('#d6d8dc', 0.3)
    y = -19.0

    top = spline([(-96, 100), (-88, 107.6), (-60, 111.4), (0, 113), (60, 111.4), (88, 107.6), (96, 100)], 6)
    right = spline([(96, 100), (101.6, 80), (103.6, 50), (101, 22), (92, 7)], 6)
    foot = spline([(92, 7), (80, 2.4), (40, 0.4), (0, 0), (-40, 0.4), (-80, 2.4), (-92, 7)], 6)
    left = [(-x, z) for x, z in right[::-1]]
    shape = (top[:-1] + right[:-1] + foot[:-1] + left[:-1])[::-1]
    body = k.prism(shape, 0.3, y, shell, (6.5, 0), axis='y', steps=7)
    k.prism(shape, 19, 0.9, shell, (0, 7.0), axis='y', steps=7)
    # The black glass round its screen: wide above, narrow below.
    glass = outline([(-37, 24), (37, 24), (52, 44), (66, 96), (59, 104.5), (-59, 104.5), (-66, 96),
                     (-52, 44)], [8, 8, 14, 7, 6, 6, 7, 14], 8)
    k.prism(glass, y + 1.5, y - 0.5, lens, (0.4, 0), axis='y')
    frame = k.plastic('#4b4d53', rough=0.35, grain=0.0, bevel=0.3)
    outer, inner = rrect(83, 65, 3, 0, 63), rrect(71, 53, 1, 0, 63)
    bezel = k.prism(outer, y, y - 1.1, frame, (0.5, 0), axis='y')
    k.cut(bezel, k.prism(inner, y - 5, y + 4, frame, axis='y'))
    screen = pane(k, -35.4, 36.6, 35.4, 89.4, y - 0.7, off='#4c4f55', on='#cfe0f4', strength=1.4,
                  rough=0.2)
    sega(k, (49.6, y - 0.6, 98.4), 5.0, white, 'front')
    k.text('PORTABLE', 1.6, (49.8, y - 0.55, 92.8), k.ink('#2e8a83'), 'front', 'bahn')
    k.text('VIDEO GAME', 1.6, (49.4, y - 0.55, 90.2), k.ink('#2e8a83'), 'front', 'bahn')
    k.text('SYSTEM', 1.6, (48.8, y - 0.55, 87.6), k.ink('#2e8a83'), 'front', 'bahn')
    k.text('GAME', 4.6, (-51.6, y - 0.55, 84.8), white, 'front', 'black', stretch=0.92)
    k.text('GEAR', 4.6, (-50.4, y - 0.55, 79.0), white, 'front', 'black', stretch=0.92)
    for i, colour in enumerate(('#c0392b', '#2f9e77', '#2c6fb5')):
        k.decal([(-1.2, -3), (0.9, -3), (2.4, 3), (0.3, 3)], (-55.6 + i * 4.4, y - 0.55, 93.0),
                k.ink(colour, 0.3), 'front')
    lamp = {'off': [k.decal(circle(1.2, n=20), (-49.4, y - 0.55, 71.6), k.ink('#4b1414'), 'front')],
            'on': [k.decal(circle(1.4, n=20), (-49.4, y - 0.6, 71.6), k.light('#ff2b22', 12.0),
                           'front', deep=0.2)]}
    k.text('POWER', 1.4, (-48.6, y - 0.55, 67.8), white, 'front', 'bahn')

    # A round pad, two keys and a blue one, and the grid of the speaker.
    k.lathe([(15.4, y + 1), (15.2, y - 0.9), (13.8, y - 1.2), (13.4, y - 0.4)], black, (-79, 0, 62), 72,
            'y')
    k.lathe([(13.0, y + 1), (12.6, y - 1.8), (10.6, y - 3.0), (4, y - 2.0), (0.1, y - 1.9)], black,
            (-79, 0, 62), 72, 'y')
    cross = outline([(-3.2, -11), (3.2, -11), (3.2, -3.2), (11, -3.2), (11, 3.2), (3.2, 3.2), (3.2, 11),
                     (-3.2, 11), (-3.2, 3.2), (-11, 3.2), (-11, -3.2), (-3.2, -3.2)], [1, 1, .4] * 4, 3)
    k.prism([(-79 + a, 62 + b) for a, b in cross], y - 1.4, y - 3.5, black, (0.5, 0), axis='y')
    for x, z, name in ((73.5, 58, '1'), (88.0, 68.5, '2')):
        k.lathe([(8.2, y + 1), (8.0, y - 0.5), (6.9, y - 0.4)], shell, (x, 0, z), 56, 'y')
        key(k, x, z, 6.0, y, 3.4, black, dish=0.5)
        k.text(name, 3.2, (x + 7.0, y - 0.03, z - 8.0), white, 'front', 'bold')
    blue = k.plastic('#2d55c4', rough=0.3, grain=0.0)
    k.prism(outline([(74, 84), (83, 87.6), (74.6, 93.6)], 2.4, 6), y + 1, y - 2.2, blue, (0.8, 0), axis='y')
    k.text('START', 2.2, (89.4, y - 0.03, 91.0), white, 'front', 'bold')
    holes = []
    for i in range(7):
        for j in range(5):
            if (i in (0, 6)) and (j in (0, 4)):
                continue
            holes.append(k.prism(circle(1.15, -76 + i * 3.9, 20 + j * 3.9, 12), y - 1, y + 3, hole,
                                 axis='y'))
    k.cut(body, holes)
    return {
        'states': screen_states(k, screen, lamp), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 9, 74), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
