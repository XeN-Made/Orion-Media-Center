# ORION Media Center - The Pokemon Mini, the smallest of them.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, outline, oval, pane, rrect, screen_states, spline

VIEW = dict(yaw=22.0, pitch=12.0, far=900.0, focal=9000.0, look=(0.0, 0.0, 37.0))
LIGHT = dict(size=110.0, key=1.05, fill=1.5, rim=1.3, front=0.5)


def build(k):
    shell = k.plastic('#7d9fd1', rough=0.34, grain=0.0, bevel=0.8)
    pale = k.plastic('#d9dce2', rough=0.36, grain=0.0, bevel=0.5)
    dark = k.plastic('#2f3f66', rough=0.36, grain=0.0)
    ink = k.ink('#2b3a60', 0.35)
    y = -11.0
    shape = spline([(0, 0.4), (17, 1.4), (26, 9), (28.6, 24), (28.4, 48), (26.6, 64), (18, 72.6), (0, 74)], 7)
    shape = shape + [(-x, z) for x, z in shape[::-1]][1:-1]
    k.prism(shape, 0.3, y, shell, (3.6, 0), axis='y', steps=6)
    k.prism(shape, 11, 0.9, shell, (0, 4), axis='y', steps=6)
    k.prism(outline([(-21, 36), (21, 36), (23, 44), (22, 66), (-22, 66), (-23, 44)], 4, 6), y + 1, y - 0.6, pale, (0.4, 0), axis='y')
    screen = pane(k, -16, 41, 16, 62, y - 0.65, off='#8d9a86', on='#dbe7cf', strength=1.3, rough=0.3)
    k.text('Pokémon', 3.0, (-5, y - 0.03, 69.6), ink, 'front', 'round')
    k.text('mini', 3.0, (8.6, y - 0.03, 69.6), ink, 'front', 'round')
    dpad(k, -14.6, 22.4, 7.6, 5.2, y, 2.2, dark, hub=1.8)
    key(k, 9.4, 17.4, 4.0, y, 2.2, dark, 'B', k.ink('#93a7d6'), 3.0)
    key(k, 18.4, 25.0, 4.0, y, 2.2, dark, 'A', k.ink('#93a7d6'), 3.0)
    key(k, 0, 9.0, 1.9, y, 1.0, pale, dish=0.1, round=0.3)
    oval(k, 'Nintendo', (0, y - 0.03, 33.2), 11, ink, 'front')
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 5, 52), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
