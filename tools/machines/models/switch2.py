# ORION Media Center - The Switch 2 (BEE-001), dark, a stripe of colour at each grip.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states
from machines import switch

VIEW = dict(yaw=24.0, pitch=12.0, far=1500.0, focal=5600.0, look=(0.0, 0.0, 58.0))
LIGHT = dict(size=280.0, key=1.5, fill=2.2, rim=1.9, front=1.5)


def build(k):
    coal = k.plastic('#25262a', rough=0.42, grain=0.25, bevel=0.6)
    slate = k.plastic('#1d1e21', rough=0.42, grain=0.25, bevel=0.6)
    dark = k.plastic('#121315', rough=0.4, grain=0.0)
    lens = k.gloss('#09090b', rough=0.08, bevel=0.4)
    blue = k.plastic('#2f9fd2', rough=0.4, grain=0.0)
    red = k.plastic('#e2503f', rough=0.4, grain=0.0)
    ink = k.ink('#a9acb2')
    y = -6.2

    k.prism(rrect(200, 115.4, 1.2, 0, 58), 6.8, y, slate, (0.7, 0.9), axis='y')
    k.prism(rrect(193.5, 109, 2.6, 0, 58), y + 1, y - 0.5, lens, (0.3, 0), axis='y')
    screen = pane(k, -86.5, 9.4, 86.5, 106.6, y - 0.52, off='#26292e', on='#cfe0f4', strength=1.4)
    for s, colour in ((-1, blue), (1, red)):
        k.box((min(s * 100.0, s * 101.6), y + 0.3, 1.2), (max(s * 100.0, s * 101.6), 6.4, 114.8), colour)
    left = switch.grip(k, -1, coal, dark, dark, ink, y, 116, 34.4, 101.4, 27, (82, 52))
    right = switch.grip(k, 1, coal, dark, dark, ink, y, 116, 34.4, 101.4, 27, (82, 52))
    for cx, z, colour in ((left, 82, blue), (right, 52, red)):
        k.lathe([(8.3, y - 0.65), (7.6, y - 0.75), (6.6, y - 0.5)], colour, (cx, 0, z), 56, 'y')
    k.prism(rrect(5.4, 1.5, 0.3, left + 9.4, 103.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(5.4, 1.5, 0.3, right - 9.4, 103.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(1.5, 5.4, 0.3, right - 9.4, 103.6), y + 0.5, y - 0.8, dark, axis='y')
    k.prism(rrect(5.6, 5.6, 0.8, left + 5.0, 33.0), y + 0.5, y - 0.8, dark, (0.3, 0), axis='y')
    key(k, right - 5.0, 33.0, 3.2, y, 0.9, dark, dish=0.05, round=0.3)
    k.prism(rrect(5.4, 5.4, 1.2, right - 5.0, 22.6), y + 0.5, y - 0.8, dark, (0.3, 0), axis='y')
    k.text('C', 2.6, (right - 5.0, y - 0.85, 22.6), ink, 'front', 'bold')
    k.box((-74, -3.2, 115.3), (-46, 4.2, 116.1), k.plastic('#151619', 0.4), r=1)
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='top', seat=(-60, 0.5, 104), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(-100, -6, 115.8), (100, -6, 115.8)],
                     screen=screen['corners']),
    }
