# ORION Media Center - The Switch (HAC-001), a blue and a red grip on a dark tablet.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states, stroke

VIEW = dict(yaw=24.0, pitch=12.0, far=1500.0, focal=6200.0, look=(0.0, 0.0, 51.0))
LIGHT = dict(size=260.0, key=1.1, fill=1.6, rim=1.5, front=1.0)


def grip(k, side, material, dark, stick, ink, y, high, wide, inner, corner, keys):
    """One of the two grips: side -1 left, 1 right."""
    x0, x1 = inner, inner + wide
    shape = outline([(x0, 0.6), (x1, 0.6), (x1, high - 0.6), (x0, high - 0.6)],
                    [0.6, corner, corner, 0.6], 16)
    if side < 0:
        shape = [(-x, z) for x, z in shape][::-1]
    k.prism(shape, 6.6, y, material, (1.7, 2.6), axis='y', steps=5)
    cx = side * (x0 + wide * 0.49)
    upper, lower = keys
    if side < 0:
        sz, bz = upper, lower
    else:
        sz, bz = lower, upper
    k.lathe([(9.4, y + 0.2), (9.0, y - 0.7), (8.2, y - 0.4)], dark, (cx, 0, sz), 56, 'y')
    k.lathe([(4.8, y + 1), (4.8, y - 4.4), (7.0, y - 5.2), (7.1, y - 6.4), (6.2, y - 6.9),
             (3.4, y - 6.4), (0.1, y - 6.3)], stick, (cx, 0, sz), 56, 'y')
    names = 'XABY' if side > 0 else ('', '', '', '')
    for (dx, dz), name in zip(((0, 7.6), (7.6, 0), (0, -7.6), (-7.6, 0)), names):
        key(k, cx + dx, bz + dz, 3.4, y, 1.3, dark, name or None, ink, 2.7, dish=0.12, round=0.4)
        if side < 0:
            tip = {(0, 7.6): 0, (7.6, 0): -90, (0, -7.6): 180, (-7.6, 0): 90}[(dx, dz)]
            k.decal([(-1.0, -0.7), (1.0, -0.7), (0, 1.0)], (cx + dx, y - 1.3, bz + dz), ink, 'front',
                    turn=tip)
    return cx


def build(k):
    blue = k.plastic('#159ab8', rough=0.42, grain=0.2, bevel=0.6)
    red = k.plastic('#d8413f', rough=0.42, grain=0.2, bevel=0.6)
    slate = k.plastic('#232427', rough=0.44, grain=0.3, bevel=0.6)
    dark = k.plastic('#17181a', rough=0.42, grain=0.0)
    lens = k.gloss('#0a0a0c', rough=0.09, bevel=0.4)
    ink = k.ink('#a9acb2')
    y = -6.0

    k.prism(rrect(173, 101.4, 1.0, 0, 51), 6.8, y, slate, (0.7, 0.9), axis='y')
    k.prism(rrect(166.5, 95.5, 1.6, 0, 51), y + 1, y - 0.5, lens, (0.3, 0), axis='y')
    screen = pane(k, -68.4, 12.6, 68.4, 89.4, y - 0.52, off='#26292e', on='#cfe0f4', strength=1.4)
    left = grip(k, -1, blue, dark, dark, ink, y, 102, 33.0, 86.6, 26, (71, 43))
    right = grip(k, 1, red, dark, dark, ink, y, 102, 33.0, 86.6, 26, (71, 43))
    # The small keys: minus and plus, the picture key and home.
    k.prism(rrect(5.4, 1.5, 0.3, left + 9.4, 90.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(5.4, 1.5, 0.3, right - 9.4, 90.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(1.5, 5.4, 0.3, right - 9.4, 90.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(5.6, 5.6, 0.8, left + 5.0, 25.4), y + 0.5, y - 0.8, dark, (0.3, 0), axis='y')
    key(k, right - 5.0, 25.4, 3.2, y, 0.9, dark, dish=0.05, round=0.3)
    # The door for the game card on its upper edge.
    k.box((34, -3.2, 101.3), (62, 4.2, 102.1), k.plastic('#1b1c1f', 0.4), r=1)
    return {
        'states': screen_states(k, screen), 'quick': ['closed', 'lit'],
        'port': dict(kind='top', seat=(48, 0.5, 90), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-86, -6, 101.8), (86, -6, 101.8)], screen=screen['corners']),
    }
