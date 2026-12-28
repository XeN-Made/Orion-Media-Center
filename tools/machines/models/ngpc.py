# ORION Media Center - The Neo Geo Pocket Color, in carbon black.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states, spline

VIEW = dict(yaw=21.0, pitch=12.0, far=1100.0, focal=7000.0, look=(0.0, 0.0, 37.0))
LIGHT = dict(size=170.0, key=1.4, fill=2.0, rim=1.8, front=1.4)


def build(k):
    shell = k.plastic('#2c3440', rough=0.36, grain=0.6, metal=0.15, bevel=0.8)
    lens = k.gloss('#09090b', rough=0.1, bevel=0.4)
    black = k.plastic('#151619', rough=0.28, grain=0.0)
    hole = k.plastic('#050506', rough=0.7, grain=0.0)
    white = k.ink('#c6c9cf', 0.3)
    y = -10.5

    shape = outline([(-56, 0), (56, 0), (62.6, 16), (62.6, 74), (-62.6, 74), (-62.6, 16)],
                    [18, 18, 20, 5, 5, 20], 12)
    body = k.prism(shape, 0.3, y, shell, (3.0, 0), axis='y', steps=5)
    k.prism(shape, 13, 0.9, shell, (0, 4.0), axis='y', steps=5)
    k.prism(outline([(-31, 14), (31, 14), (31, 72.6), (-31, 72.6)], 2.4, 5), y + 1, y - 0.5, lens,
            (0.35, 0), axis='y')
    screen = pane(k, -23.4, 18.4, 23.4, 65.2, y - 0.55, off='#7e8a80', on='#e2ecdf', strength=1.4,
                  rough=0.3)
    k.text('COLOR', 2.2, (20.6, y - 0.55, 68.9), k.ink('#d2342f', 0.3), 'front', 'impact.ttf',
           stretch=1.5, slant=0.2, spacing=1.2)
    k.text('NEOGEO POCKET', 1.8, (0, y - 0.55, 15.9), white, 'front', 'bahn', stretch=1.1)
    # The stick on its round bed.
    k.lathe([(10.4, y + 1), (10.2, y - 0.6), (9.0, y - 0.8), (8.8, y + 0.2)], black, (-45.6, 0, 42.6), 64,
            'y')
    k.lathe([(7.6, y + 1), (7.4, y - 1.6), (6.4, y - 2.6), (3.4, y - 2.0), (3.0, y - 2.5), (0.1, y - 2.5)],
            black, (-45.6, 0, 42.6), 64, 'y')
    for x, z in ((38.4, 42.0), (50.0, 50.4)):
        key(k, x, z, 4.5, y, 2.6, black, dish=0.4)
    k.text('A', 1.8, (34.6, y - 0.03, 35.6), white, 'front', 'bold')
    k.text('B', 1.8, (46.4, y - 0.03, 43.6), white, 'front', 'bold')
    key(k, 49.6, 66.0, 2.7, y, 1.6, black, dish=0.2, round=0.4)
    k.text('OPTION', 1.4, (39.2, y - 0.03, 66.0), white, 'front', 'bahn')
    k.prism(rrect(9.6, 4.2, 2.0, -52, 61.2), y + 1, y - 1.2, black, (0.5, 0), axis='y')
    k.text('POWER', 1.4, (-52, y - 0.03, 66.2), white, 'front', 'bahn')
    holes = [k.prism(circle(0.75, -50 + i * 2.3, 15 + j * 2.3, 10), y - 1, y + 2, hole, axis='y')
             for i in range(5) for j in range(4)]
    k.cut(body, holes)
    k.text('SNK', 4.2, (0, y - 0.03, 7.0), k.ink('#1b212b', 0.2), 'front', 'bolditalic', stretch=1.8)
    lamp = {'off': [k.decal(circle(0.8, n=16), (-40.2, y - 0.05, 61.2), k.ink('#4b1414'), 'front')],
            'on': [k.decal(circle(0.9, n=16), (-40.2, y - 0.1, 61.2), k.light('#ff2b22', 12.0), 'front',
                           deep=0.2)]}
    return {
        'states': screen_states(k, screen, lamp), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 5, 50), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
