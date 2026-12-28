# ORION Media Center - A handheld for the systems without a picture of their own.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, outline, pane, rrect, screen_states

VIEW = dict(yaw=22.0, pitch=12.0, far=1100.0, focal=6400.0, look=(0.0, 0.0, 70.0))
LIGHT = dict(size=190.0, key=1.3, fill=1.8, rim=1.6, front=0.9)


def build(k):
    shell = k.plastic('#3d4149', rough=0.42, grain=0.3, bevel=1.0)
    lens = k.gloss('#0c0c0f', rough=0.1, bevel=0.4)
    dark = k.plastic('#17181b', rough=0.4, grain=0.0)
    hole = k.plastic('#0b0b0c', rough=0.7, grain=0.0)
    y = -14.0
    front = rrect(86, 140, 12, 0, 70, 12)
    body = k.prism(front, 0.2, y, shell, (3.6, 0), axis='y', steps=6)
    k.prism(front, 14, 0.8, shell, (0, 4.4), axis='y', steps=6)
    k.prism(rrect(76, 62, 6, 0, 101, 8), y + 1, y - 0.5, lens, (0.35, 0), axis='y')
    screen = pane(k, -30, 78, 30, 124, y - 0.55, off='#3b4148', on='#cfe0f4', strength=1.4)
    dpad(k, -22, 45, 10.4, 7.2, y, 2.8, dark, hub=2.6)
    for x, z in ((14, 40), (29, 49)):
        key(k, x, z, 5.8, y, 3.0, dark, dish=0.4)
    for x in (-9, 9):
        k.prism(rrect(10, 3.4, 1.6, x, 20), y + 1, y - 1.2, dark, (0.6, 0), axis='y')
    holes = [k.prism(circle(0.9, 25 + i * 3.4, 14 + j * 3.4, 12), y - 1, y + 2, hole, axis='y') for i in range(4) for j in range(4)]
    k.cut(body, holes)
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 7, 104), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
