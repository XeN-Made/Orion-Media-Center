# ORION Media Center - The Game Boy Color (CGB-001), in grape.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, outline, oval, pane, rrect, screen_states, spline

VIEW = dict(yaw=22.0, pitch=12.0, far=1100.0, focal=7000.0, look=(0.0, 0.0, 67.0))
LIGHT = dict(size=180.0, key=1.2, fill=1.6, rim=1.4, front=0.7)


def build(k):
    shell = k.plastic('#5d3b96', rough=0.34, grain=0.2, bevel=1.0)
    deep = k.ink('#452b72')
    black = k.plastic('#141417', rough=0.36, grain=0.0)
    lens = k.gloss('#0c0c0f', rough=0.1, bevel=0.4)
    hole = k.plastic('#120b1c', rough=0.7, grain=0.0)
    y = -13.5

    right = spline([(37.6, 133), (38.6, 100), (38.0, 66), (39.0, 30), (37.4, 12)], 8)
    foot = spline([(37.4, 12), (30, 3.6), (14, 0.6), (0, 0), (-14, 0.6), (-30, 3.6), (-37.4, 12)], 7)
    shape = right + foot[1:] + [(-x, z) for x, z in right[::-1]][1:]
    shape = shape[::-1]
    body = k.prism(shape, 0.2, y, shell, (3.0, 0), axis='y', steps=6)
    k.prism(shape, 13.5, 0.8, shell, (0, 4.0), axis='y', steps=6)

    glass = [(-34.5, 128), (34.5, 128), (34.5, 74)] + \
        spline([(34.5, 74), (24, 69.4), (0, 67.4), (-24, 69.4), (-34.5, 74)], 6)[1:]
    k.prism(outline(glass[::-1], 1.6, 4), y + 1, y - 0.5, lens, (0.35, 0), axis='y')
    screen = pane(k, -22.0, 81.4, 22.0, 121.2, y - 0.55, off='#6f7a72', on='#dfe8dc', strength=1.5,
                  rough=0.3)
    lamp = {'off': [k.decal(circle(1.2, n=20), (-28.8, y - 0.55, 110), k.ink('#4b1414'), 'front')],
            'on': [k.decal(circle(1.3, n=20), (-28.8, y - 0.6, 110), k.light('#ff2b22', 12.0),
                           'front', deep=0.2)]}
    k.text('POWER', 1.5, (-28.8, y - 0.55, 106.4), k.ink('#8c8f96'), 'front', 'bahn')
    pale = k.ink('#b9bcc4', 0.3)
    k.text('GAME BOY', 4.0, (-20.8, y - 0.55, 74.6), pale, 'front', 'GILB____.TTF', align='LEFT',
           stretch=0.92, spacing=0.94)
    x = 5.6
    for letter, colour, wide in (('C', '#c2316f', 3.9), ('O', '#6b4bb3', 4.1), ('L', '#58a83c', 3.2),
                                 ('O', '#e0a92e', 4.1), ('R', '#2f8fc4', 3.6)):
        k.text(letter, 4.0, (x + wide / 2, y - 0.55, 74.6), k.ink(colour, 0.3), 'front', 'GILB____.TTF')
        x += wide
    oval(k, 'Nintendo', (0, y - 0.05, 62.0), 23, deep, 'front')

    k.prism(circle(12.2, -23.4, 46.6, 64), y + 1, y - 0.12, k.plastic('#553588', 0.4), axis='y')
    dpad(k, -23.4, 46.6, 10.2, 7.0, y, 2.8, black, hub=2.6)
    grey = k.ink('#5d5f66')
    for x, z, name in ((13.2, 42.8, 'B'), (28.0, 47.0, 'A')):
        key(k, x, z, 5.4, y, 2.8, black, name, grey, 3.8)
    for x in (-6.4, 6.2):
        k.prism(rrect(8.4, 3.4, 1.6, x, 26.8), y + 1, y - 1.2, black, (0.6, 0), axis='y')
    k.text('SELECT', 1.6, (-6.4, y - 0.02, 22.4), deep, 'front', 'bahn')
    k.text('START', 1.6, (6.2, y - 0.02, 22.4), deep, 'front', 'bahn')
    holes = []
    for i in range(-3, 4):
        for j in range(-3, 4):
            if i * i + j * j < 11:
                holes.append(k.prism(circle(0.95, 26 + i * 3.1, 16 + j * 3.1, 14), y - 1, y + 2, hole,
                                     axis='y'))
    k.cut(body, holes)
    return {
        'states': screen_states(k, screen, lamp), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 6, 99), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), screen=screen['corners']),
    }
