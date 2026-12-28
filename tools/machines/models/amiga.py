# ORION Media Center - The Amiga 500: a wide keyboard, the disk drive in its right side.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke

VIEW = dict(yaw=30.0, pitch=33.0, far=1900.0, focal=4700.0, look=(4.0, 4.0, 26.0))
LIGHT = dict(size=430.0, key=0.95, top=0.9)


def side_drive(k, body, x, y0, y1, z, shell, deep, light=True):
    """A drive for small disks in the right side of a machine."""
    k.box((x - 1, y0 - 7, z - 13), (x + 1.2, y1 + 7, z + 11), shell, r=2, axis='x')
    k.box((x, y0, z - 1.8), (x + 1.8, y1, z + 2.4), deep, r=0.8, axis='x')
    k.box((x, y0 + 6, z - 10), (x + 3.0, y0 + 20, z - 5), shell, r=1, axis='x', round=(0.8, 0))


def build(k):
    cream = k.plastic('#cfcab9', rough=0.5, grain=0.4, bevel=1.0)
    white = k.plastic('#d9d5c8', rough=0.46, grain=0.0)
    grey = k.plastic('#99958a', rough=0.46, grain=0.0)
    dark = k.plastic('#6b675d', rough=0.5, grain=0.0)
    deep = k.plastic('#12110f', rough=0.7, grain=0.0)
    ink = k.ink('#3b382f', 0.45)

    side = [(-162, 6), (-156, 1), (156, 1), (160, 6), (160, 56), (152, 61), (20, 61), (-150, 26), (-160, 20)]
    body = k.prism(outline(side, [3, 2, 2, 2, 8, 8, 16, 8, 6], 6), -236, 236, cream, (3, 3), axis='x')
    slope = 35.0 / 170.0
    bay = k.prism([(-134, 24), (4, 24 + 138 * slope), (4, 90), (-134, 90)], -222, 226, dark, axis='x')
    body = k.cut(body, bay)
    body = k.cut(body, [k.box((-226, 34 + i * 7.4, 57.4), (96, 38 + i * 7.4, 66), dark, r=1.4) for i in range(15)])
    k.prism([(-134, 20), (4, 20 + 138 * slope), (4, 25.4 + 138 * slope), (-134, 25.4)], -221.4, 225.4, cream, axis='x')
    keys = Keys(k, (-218, -128, 25.6), 19.0, slope, 11.0, white, ink, 5.0)
    keys.key(0, 5.35, 1.0, 'ESC', grey)
    for i in range(10):
        keys.key(1.6 + i * 1.28 + (0.5 if i > 4 else 0), 5.35, 1.25, f'F{i + 1}', grey)
    keys.row(4, 0.0, '~1234567890-=\\')
    keys.key(14.0, 4, 1.0, '←', grey)
    keys.key(0, 3, 1.5, 'TAB', grey)
    keys.row(3, 1.5, 'QWERTYUIOP[]')
    keys.key(13.5, 3, 1.5, 'RETURN', grey)
    keys.key(0, 2, 1.0, 'CTRL', grey)
    keys.key(1.0, 2, 0.9, 'CAPS', grey)
    keys.row(2, 1.9, "ASDFGHJKL;' ")
    keys.key(13.9, 2, 1.1, None, grey)
    keys.key(0, 1, 1.6, 'SHIFT', grey)
    keys.row(1, 1.6, '<ZXCVBNM,./')
    keys.key(12.6, 1, 2.4, 'SHIFT', grey)
    keys.key(0.5, 0, 1.2, 'ALT', grey)
    keys.key(1.7, 0, 1.2, 'A', grey)
    keys.key(2.9, 0, 9.0)
    keys.key(11.9, 0, 1.2, 'A', grey)
    keys.key(13.1, 0, 1.2, 'ALT', grey)
    for i, name in enumerate('↑←↓→'):
        keys.key((16.4, 15.4, 16.4, 17.4)[i], (2, 1, 1, 1)[i], 1.0, name, grey)
    keys.key(15.4, 4, 1.5, 'DEL', grey)
    keys.key(16.9, 4, 1.5, 'HELP', grey)
    for r, names in enumerate(('0.E', '123', '456', '789', '()/')):
        for i, name in enumerate(names):
            keys.key(19.0 + i, r, 1.0, name, white if name.isdigit() else grey)
    k.text('AMIGA', 9.0, (138, 100, 61.1), ink, font='timesi.ttf', stretch=1.4)
    k.text('Commodore', 5.0, (196, 100, 61.1), ink, font='bold')
    lamp = {}
    for state, a, b in (('off', '#4a1414', '#1b3a1c'), ('on', None, None)):
        lamp[state] = [k.decal(rrect(14, 4, 0.8), (150, 70, 61.1), k.ink(a) if a else k.light('#ff3a28', 10.0), deep=0.3),
                       k.decal(rrect(14, 4, 0.8), (184, 70, 61.1), k.ink(b) if b else k.light('#4dff66', 10.0), deep=0.3)]
    k.text('POWER', 3.0, (150, 63, 61.1), ink, font='bahn')
    k.text('DRIVE', 3.0, (184, 63, 61.1), ink, font='bahn')
    side_drive(k, body, 236, -30, 64, 36, cream, deep)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='side', seat=(192, 17, 36.3), face=(0, 0, 1), top=(1, 0, 0), into=(-1, 0, 0),
                     edge=[(237.2, -37, 38.4), (237.2, 71, 38.4)]),
    }
