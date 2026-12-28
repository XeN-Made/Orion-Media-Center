# ORION Media Center - The Game Boy (DMG-01).
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import circle, dpad, key, outline, pane, rrect, screen_states

VIEW = dict(yaw=22.0, pitch=12.0, far=1100.0, focal=6400.0, look=(0.0, 0.0, 74.0))
LIGHT = dict(size=190.0, key=1.15, fill=1.5, rim=1.3, front=0.35)


def build(k):
    shell = k.plastic('#b9b7af', rough=0.48, grain=0.4, bevel=1.0)
    lens = k.plastic('#77747f', rough=0.32, grain=0.0, bevel=0.4)
    black = k.plastic('#17171a', rough=0.4, grain=0.0)
    plum = k.plastic('#92215a', rough=0.32, grain=0.0)
    rubber = k.plastic('#7f7e80', rough=0.55, grain=0.0)
    blue = k.ink('#2b2f86', 0.4)
    line = k.ink('#7c7a74')
    hole = k.plastic('#0b0b0c', rough=0.7, grain=0.0)
    y = -16.0

    front = outline([(-45, 0), (45, 0), (45, 148), (-45, 148)], [3.5, 23, 3.5, 3.5], 14)
    shape = k.prism(front, 0.2, y, shell, (2.2, 0), axis='y', steps=5)
    k.prism(front, 15.5, 0.8, shell, (0, 3.2), axis='y', steps=5)
    shape = k.cut(shape, [k.box((-50, y - 1, 137.2), (50, y + 0.7, 137.8), line),
                          k.box((-36.6, y - 1, 137.4), (-36.0, y + 0.7, 150), line),
                          k.box((36.0, y - 1, 137.4), (36.6, y + 0.7, 150), line)])
    slits = []
    for i in range(6):
        slit = k.prism(rrect(1.9, 21, 0.9, 17.5 + i * 4.9, 17.5), y - 1, y + 2.4, hole, axis='y')
        k.turn(slit, 27, 'Y', (28.0, 0, 18.5))
        slits.append(slit)
    k.cut(shape, slits)

    glass = outline([(-39, 78.5), (39, 78.5), (39, 132), (-39, 132)], [4, 13, 4, 4], 10)
    k.prism(glass, y + 1, y - 0.45, lens, (0.3, 0), axis='y')
    k.text('DOT MATRIX WITH STEREO SOUND', 1.75, (5.5, y - 0.5, 128.6), k.ink('#c9c7cc'), 'front',
           'bahn', stretch=1.12)
    for z, ink in ((129.3, '#8c2656'), (127.6, '#2b2f86')):
        for x0, x1 in ((-37, -18.5), (29.5, 37)):
            k.decal(rrect(x1 - x0, 0.7, 0, (x0 + x1) / 2, 0), (0, y - 0.5, z), k.ink(ink), 'front')
    screen = pane(k, -23.6, 83.0, 23.6, 125.4, y - 0.5, off='#7f8c21', on='#b3c72c', strength=1.15,
                  rough=0.3)
    lamp = {'off': [k.prism(circle(1.35, -32.4, 113, 24), y, y - 0.7, k.ink('#3c1114'), axis='y')],
            'on': [k.prism(circle(1.35, -32.4, 113, 24), y, y - 0.7, k.light('#ff2b22', 12.0),
                           axis='y')]}
    k.text('BATTERY', 1.45, (-32.4, y - 0.5, 109.2), k.ink('#c9c7cc'), 'front', 'sans')

    k.text('Nintendo', 3.9, (-39.5, y - 0.02, 73.6), blue, 'front', 'ARLRDBD.TTF', align='LEFT',
           spacing=0.92)
    k.text('GAME BOY', 5.0, (-19.2, y - 0.02, 73.9), blue, 'front', 'GILBI___.TTF', align='LEFT',
           stretch=1.04, spacing=0.95)
    k.text('TM', 1.2, (13.6, y - 0.02, 71.6), blue, 'front', 'sans')

    k.prism(circle(12.6, -28.5, 48.6, 64), y + 1, y - 0.12, k.plastic('#afada5', 0.5), axis='y')
    dpad(k, -28.5, 48.6, 10.6, 7.4, y, 3.0, black, hub=2.8)
    for x, z, name in ((14.6, 43.6, 'B'), (31.4, 50.6, 'A')):
        key(k, x, z, 6.1, y, 3.4, plum, dish=0.5)
        k.text(name, 2.6, (x + 3.6, y - 0.02, z - 9.6), blue, 'front', 'bold', turn=24)
    for x, name in ((-13.6, 'SELECT'), (3.4, 'START')):
        z = 24.0
        pad = k.prism(rrect(10.6, 3.6, 1.75, x, z), y + 1, y - 1.2, rubber, (0.7, 0), axis='y')
        k.turn(pad, -24, 'Y', (x, 0, z))
        k.text(name, 2.0, (x + 2.2, y - 0.02, z - 5.2), blue, 'front', 'bold', turn=24)
    # The wheel for the contrast at its side.
    wheel = k.lathe([(5, 43.6), (5, 46.2), (0.1, 46.2)], black, (0, 3, 88), 40, 'x')
    states = screen_states(k, screen, lamp)
    return {
        'states': states, 'quick': ['closed', 'lit'],
        'port': dict(kind='behind', seat=(0, 7, 112), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), screen=screen['corners']),
    }
