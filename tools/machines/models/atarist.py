# ORION Media Center - The Atari ST: grey, slanted function keys, the drive in its side.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke
from models.amiga import side_drive
from models.atari2600 import atari

VIEW = dict(yaw=30.0, pitch=33.0, far=1900.0, focal=4700.0, look=(4.0, 2.0, 26.0))
LIGHT = dict(size=430.0, key=0.95, top=0.9)


def build(k):
    grey = k.plastic('#b9b8b2', rough=0.5, grain=0.4, bevel=1.0)
    white = k.plastic('#cfcec8', rough=0.46, grain=0.0)
    mid = k.plastic('#8a8a86', rough=0.46, grain=0.0)
    dark = k.plastic('#5d5d5a', rough=0.5, grain=0.0)
    deep = k.plastic('#101010', rough=0.7, grain=0.0)
    ink = k.ink('#2f2f2d', 0.45)

    side = [(-142, 6), (-136, 1), (138, 1), (142, 6), (142, 60), (134, 64), (6, 59), (-130, 26), (-140, 20)]
    body = k.prism(outline(side, [3, 2, 2, 2, 6, 6, 14, 8, 6], 6), -235, 235, grey, (3, 3), axis='x')
    slope = 33.0 / 136.0
    bay = k.prism([(-118, 25), (-2, 25 + 116 * slope), (-2, 90), (-118, 90)], -222, 224, dark, axis='x')
    body = k.cut(body, bay)
    k.prism([(-118, 21), (-2, 21 + 116 * slope), (-2, 26.4 + 116 * slope), (-118, 26.4)], -221.4, 223.4, grey, axis='x')
    # Slanting vents over the whole back, and the function keys as rhombs.
    vents = [k.prism([(-214 + i * 13, 88), (-208 + i * 13, 88), (-192 + i * 13, 128), (-198 + i * 13, 128)], 56, 80, dark) for i in range(31)]
    body = k.cut(body, vents)
    for i in range(10):
        x = -204 + i * 32 + (10 if i > 4 else 0)
        shape = outline([(x, 12), (x + 26, 12), (x + 34, 26), (x + 8, 26)], 1.6, 4)
        key = k.prism(shape, 54, 67, mid, (1.4, 0))
        k.text(f'F{i + 1}', 4.4, (x + 17, 19, 67.05), k.ink('#e6e6e2'), font='bold')
    keys = Keys(k, (-216, -112, 26.4), 19.0, slope, 11.0, white, ink, 5.0)
    keys.key(0, 4, 1.0, 'ESC', mid)
    keys.row(4, 1.0, '1234567890-=`')
    keys.key(14.0, 4, 1.0, 'BS', mid)
    keys.key(0, 3, 1.5, 'TAB', mid)
    keys.row(3, 1.5, 'QWERTYUIOP[]')
    keys.key(13.5, 3, 1.5, 'DEL', mid)
    keys.key(0, 2, 1.75, 'CONTROL', mid)
    keys.row(2, 1.75, "ASDFGHJKL;'")
    keys.key(12.75, 2, 2.25, 'RETURN', mid)
    keys.key(0, 1, 2.25, 'SHIFT', mid)
    keys.row(1, 2.25, 'ZXCVBNM,./')
    keys.key(12.25, 1, 2.75, 'SHIFT', mid)
    keys.key(1.4, 0, 1.6, 'ALT', mid)
    keys.key(3.0, 0, 8.6)
    keys.key(11.6, 0, 1.6, 'CAPS', mid)
    for names, r in (('HU', 4), ('IH', 3)):
        pass
    keys.key(15.5, 4, 1.5, 'HELP', mid)
    keys.key(17.0, 4, 1.5, 'UNDO', mid)
    for i, name in enumerate('↑←↓→'):
        keys.key((16.5, 15.5, 16.5, 17.5)[i], (3, 2, 2, 2)[i], 1.0, name, mid)
    for r, names in enumerate(('0.E', '123', '456', '789', '()/')):
        for i, name in enumerate(names):
            keys.key(19.5 + i, r, 1.0, name, white if name.isdigit() else mid)
    atari(k, (150, 48, 60.7), 12, ink)
    k.text('ATARI', 9.0, (176, 47, 60.7), ink, font='narrowbold')
    k.text('1040 ST', 8.0, (-190, 48, 60.7), ink, font='bahn', stretch=1.1)
    side_drive(k, body, 235, -66, 28, 34, grey, deep)
    lamp = {'off': [k.box((235, -58, 24), (238.2, -50, 27), k.ink('#4a1414'), axis='x')],
            'on': [k.box((235, -58, 24), (238.2, -50, 27), k.light('#ff3a28', 10.0), axis='x')]}

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='side', seat=(191, -19, 34.3), face=(0, 0, 1), top=(1, 0, 0), into=(-1, 0, 0),
                     edge=[(236.2, -73, 36.4), (236.2, 35, 36.4)]),
    }
