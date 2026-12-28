# ORION Media Center - The Amstrad CPC 6128 and its drive for three-inch disks.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke

VIEW = dict(yaw=30.0, pitch=33.0, far=1900.0, focal=4500.0, look=(4.0, 0.0, 22.0))
LIGHT = dict(size=440.0, rim=1.8, key=1.3, top=1.2, fill=1.6)


def build(k):
    grey = k.plastic('#3f4246', rough=0.48, grain=0.4, bevel=0.9)
    pale = k.plastic('#b3b6b6', rough=0.46, grain=0.0)
    teal = k.plastic('#4f8f97', rough=0.46, grain=0.0)
    dark = k.plastic('#1d1e21', rough=0.5, grain=0.0)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    white = k.ink('#e4e6e9', 0.35)
    ink = k.ink('#1d1e21', 0.45)

    side = [(-86, 5), (-82, 1), (84, 1), (88, 5), (88, 43), (80, 48), (36, 46), (-76, 21), (-86, 15)]
    body = k.prism(outline(side, [3, 2, 2, 2, 6, 6, 10, 7, 4], 6), -252, 252, grey, (3, 3), axis='x')
    slope = 25.0 / 112.0
    bay = k.prism([(-70, 18), (30, 18 + 100 * slope), (30, 90), (-70, 90)], -238, 128, dark, axis='x')
    body = k.cut(body, bay)
    k.prism([(-70, 14), (30, 14 + 100 * slope), (30, 19.4 + 100 * slope), (-70, 19.4)], -237.4, 127.4, dark, axis='x')
    keys = Keys(k, (-232, -67, 19.6), 19.0, slope, 10.0, pale, ink, 5.0)
    keys.key(0, 4, 1.0, 'ESC', teal)
    keys.row(4, 1.0, '1234567890-↑')
    keys.key(13.0, 4, 1.0, 'CLR', teal)
    keys.key(14.0, 4, 1.0, 'DEL', teal)
    keys.key(0, 3, 1.4, 'TAB', teal)
    keys.row(3, 1.4, 'QWERTYUIOP@[')
    keys.key(13.4, 3, 1.6, 'RETURN', teal)
    keys.key(0, 2, 1.7, 'CAPS', teal)
    keys.row(2, 1.7, 'ASDFGHJKL:;]')
    keys.key(13.7, 2, 1.3, None, teal)
    keys.key(0, 1, 2.2, 'SHIFT', teal)
    keys.row(1, 2.2, 'ZXCVBNM,./\\')
    keys.key(13.2, 1, 1.8, 'SHIFT', teal)
    keys.key(0, 0, 2.4, 'CONTROL', teal)
    keys.key(2.4, 0, 1.6, 'COPY', teal)
    keys.key(4.0, 0, 7.0)
    keys.key(11.0, 0, 4.0, 'ENTER', teal)
    for r, names in enumerate(('0.', '123', '456', '789')):
        for i, name in enumerate(names):
            keys.key(15.5 + i, 1 + r, 1.0, 'f' + name if name.isdigit() else name, pale)
    # At the right: the drive in the slope, its sign, the names.
    k.text('AMSTRAD', 7.6, (-190, 64, 47.4), white, (0, -0.04, 1), 'bold', stretch=1.1)
    k.text('128K COLOUR PERSONAL COMPUTER', 5.0, (-60, 64, 47.4), white, (0, -0.04, 1), 'bahn', stretch=1.1)
    for i, colour in enumerate(('#c8322b', '#3f9a4b', '#2f6fc4')):
        k.decal(rrect(18, 6, 1), (56 + i * 20, 64, 47.4), k.ink(colour, 0.35), (0, -0.04, 1))
    tilt = (0, -slope, 1)
    at = lambda y: 21.0 + (y + 76) * slope  # noqa: E731
    k.decal(rrect(104, 70, 3), (188, -14, at(-14) + 0.1), k.plastic('#2a2c30', 0.46), tilt, deep=0.4)
    k.text('CPC 6128', 8.0, (188, 8, at(8) + 0.7), white, tilt, 'bahn', stretch=1.1)
    k.box((252, -52, 12), (253.6, 60, 36), k.plastic('#2a2c30', 0.46), r=2, axis='x')
    k.box((252.4, -44, 21.6), (254.6, 46, 27.4), deep, r=1, axis='x')
    k.box((253, 50, 14), (256.4, 57, 21), pale, r=1, axis='x')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(9, 3, 0.8), (222, 34, at(34) + 0.2), m, tilt, deep=0.3)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='side', seat=(206, 1, 24.5), face=(0, 0, 1), top=(1, 0, 0), into=(-1, 0, 0),
                     edge=[(253.6, -52, 27.4), (253.6, 60, 27.4)]),
    }
