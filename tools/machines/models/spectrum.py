# ORION Media Center - The ZX Spectrum with a tape recorder beside it.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke

VIEW = dict(yaw=30.0, pitch=34.0, far=1500.0, focal=4900.0, look=(18.0, 4.0, 18.0))
LIGHT = dict(size=310.0, rim=1.8, key=1.4, top=1.3, fill=1.7)


def recorder(k, x0, y0, wide=118.0, deep=200.0):
    """A flat recorder: a window for the tape at its back, five keys in front."""
    black = k.plastic('#1f2023', rough=0.44, grain=0.4, bevel=0.8)
    silver = k.plastic('#b9bcc0', rough=0.34, metal=0.4, grain=0.0, bevel=0.4)
    dark = k.plastic('#0b0b0c', rough=0.6, grain=0.0)
    white = k.ink('#d9dbdf', 0.35)
    x1, y1, high = x0 + wide, y0 + deep, 42.0
    body = k.box((x0, y0, 1), (x1, y1, high), black, r=6, round=(3.4, 2.4))
    k.box((x0 + 4, y0 + 4, high - 1), (x1 - 4, y1 - 4, high + 0.8), silver, r=4)
    slits = [k.box((x0 + 12, y0 + 40 + i * 5.2, high), (x1 - 12, y0 + 42.6 + i * 5.2, high + 1.4), dark, r=1) for i in range(9)]
    for i in range(5):
        x = x0 + 9 + i * (wide - 18) / 5
        key = k.box((x + 0.8, y0 + 8, high - 1), (x + (wide - 18) / 5 - 0.8, y0 + 28, high + 7), black if i != 4 else
                    k.plastic('#a32a25', 0.4, grain=0.0), r=1.4, round=(1.2, 0))
        k.text(('■', '«', '»', '►', '●')[i], 4.6, (x + (wide - 18) / 10, y0 + 18, high + 7.05), white)
    mid = ((x0 + x1) / 2, y1 - 50)
    door = k.box((x0 + 8, y1 - 86, high), (x1 - 8, y1 - 12, high + 4.4), black, r=3, round=(1.2, 0))
    glass = k.box((mid[0] - 40, y1 - 66, high + 4.2), (mid[0] + 40, y1 - 34, high + 4.7), k.gloss('#101113', 0.1), r=3)
    k.text('TAPE', 4.0, (mid[0], y0 + 34, high + 0.9), dark, font='bahn')
    return body, [door, glass], mid, high


def build(k):
    black = k.plastic('#1b1b1e', rough=0.44, grain=0.4, bevel=0.8)
    rubber = k.plastic('#7e8894', rough=0.62, grain=0.0)
    white = k.ink('#e4e6e9', 0.35)
    red = k.ink('#c8322b', 0.35)
    ox = -46.0
    top = 24.0
    side = [(-73, 4), (-70, 1), (70, 1), (73, 4), (73, 26), (66, 30), (44, 28), (-66, 17), (-73, 12)]
    body = k.prism(outline(side, [1.6, 1, 1, 2, 5, 6, 8, 7, 4], 6), ox - 116, ox + 116, black, (2.4, 2.4), axis='x')
    slope = 11.0 / 110.0
    # Its name, and the four stripes across the right corner.
    k.text('sinclair', 7.0, (ox - 86, 54, 29.3), white, (0, -0.06, 1), 'round', stretch=0.98)
    k.text('ZX Spectrum', 7.0, (ox + 12, 54, 29.3), white, (0, -0.06, 1), 'round', stretch=0.98)
    for i, colour in enumerate(('#c8322b', '#d9b62b', '#3f9a4b', '#2f9fc4')):
        x = 62 + i * 9
        pts = [(ox + x, -72), (ox + x + 9, -72), (ox + x + 9 + 24, -8), (ox + x + 24, -8)]
        pts = [(min(a, ox + 115), b) for a, b in pts]
        k.loft([[(a, b, 17.0 + (b + 66) * slope - 2) for a, b in pts], [(a, b, 17.0 + (b + 66) * slope + 0.22) for a, b in pts]], k.ink(colour, 0.35))
    keys = Keys(k, (ox - 108, -54, 18.2), 20.0, slope, 4.6, rubber, white, 4.4, top=0.9)
    for r, names, start in ((3, '1234567890', 0.0), (2, 'QWERTYUIOP', 0.45), (1, 'ASDFGHJKL', 0.7)):
        for i, name in enumerate(names):
            keys.key(start + i, r, 0.82, name, deep=0.72)
    keys.key(9.7, 1, 0.94, 'ENTER', deep=0.72)
    keys.key(0.0, 0, 1.05, 'CAPS', deep=0.72)
    for i, name in enumerate('ZXCVBNM'):
        keys.key(1.2 + i, 0, 0.82, name, deep=0.72)
    keys.key(8.2, 0, 0.82, 'SYM', None, red, deep=0.72)
    keys.key(9.2, 0, 1.4, 'SPACE', deep=0.72)
    case, door, mid, high = recorder(k, 88, -92)
    moving = k.group(door)

    def move(t):
        k.pose(moving, k.hinge((mid[0], mid[1] + 38, high + 1), -58 * t))
    return {
        'states': {'closed': lambda: move(0.0), 'open': lambda: move(1.0)}, 'quick': ['closed'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*mid, high + 1.4), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
