# ORION Media Center - An MSX computer with a slot for cartridges on its top.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke

VIEW = dict(yaw=30.0, pitch=33.0, far=1800.0, focal=4700.0, look=(0.0, 0.0, 24.0))
LIGHT = dict(size=410.0, rim=1.8, key=1.4, top=1.3, fill=1.7)


def build(k):
    black = k.plastic('#232427', rough=0.44, grain=0.4, bevel=0.9)
    cream = k.plastic('#c9c7bd', rough=0.46, grain=0.0)
    grey = k.plastic('#77787a', rough=0.46, grain=0.0)
    red = k.plastic('#b8362c', rough=0.42, grain=0.0)
    dark = k.plastic('#141517', rough=0.5, grain=0.0)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    white = k.ink('#e4e6e9', 0.35)
    ink = k.ink('#1d1e21', 0.45)

    side = [(-120, 5), (-116, 1), (116, 1), (120, 5), (120, 52), (112, 58), (18, 55), (-108, 24), (-118, 18)]
    body = k.prism(outline(side, [3, 2, 2, 2, 7, 7, 12, 8, 4], 6), -200, 200, black, (3, 3), axis='x')
    slope = 31.0 / 126.0
    bay = k.prism([(-102, 21), (12, 21 + 114 * slope), (12, 90), (-102, 90)], -188, 188, dark, axis='x')
    body = k.cut(body, bay)
    k.prism([(-102, 17), (12, 17 + 114 * slope), (12, 22.4 + 114 * slope), (-102, 22.4)], -187.4, 187.4, dark, axis='x')
    keys = Keys(k, (-180, -98, 22.6), 19.0, slope, 10.5, cream, ink, 5.0)
    for i in range(5):
        keys.key(0.2 + i * 2.0, 5.1, 1.9, f'F{i + 1}', grey, white, deep=0.7)
    for i, name in enumerate(('STOP', 'HOME', 'SEL', 'INS', 'DEL')):
        keys.key(10.7 + i * 1.5, 5.1, 1.4, name, red if i == 0 else grey, white, deep=0.7)
    keys.key(0, 4, 1.0, 'ESC', grey, white)
    keys.row(4, 1.0, '1234567890-=\\')
    keys.key(14.0, 4, 1.4, 'BS', grey, white)
    keys.key(0, 3, 1.5, 'TAB', grey, white)
    keys.row(3, 1.5, 'QWERTYUIOP[]')
    keys.key(13.5, 3, 1.9, 'RETURN', grey, white)
    keys.key(0, 2, 1.8, 'CTRL', grey, white)
    keys.row(2, 1.8, "ASDFGHJKL;'~")
    keys.key(13.8, 2, 1.6, None, grey)
    keys.key(0, 1, 2.3, 'SHIFT', grey, white)
    keys.row(1, 2.3, 'ZXCVBNM,./')
    keys.key(12.3, 1, 2.2, 'SHIFT', grey, white)
    keys.key(2.0, 0, 1.4, 'CAPS', grey, white)
    keys.key(3.4, 0, 1.4, 'GRPH', grey, white)
    keys.key(4.8, 0, 6.4)
    keys.key(11.2, 0, 1.4, 'CODE', grey, white)
    for i, name in enumerate('←↑↓→'):
        keys.key(15.7 + (0, 1, 1, 2)[i] * 0.98, (1, 1.9, 0.4, 1)[i], 0.95, name, grey, white)
    at = lambda y: 55.2 + (y - 18) * 0.032  # noqa: E731
    tilt = (0, -0.032, 1)
    k.decal(rrect(120, 18, 1.4), (-124, 80, at(80) + 0.1), k.plastic('#b9bcc0', 0.34, metal=0.4, grain=0.0), tilt, deep=0.3)
    k.text('MSX', 12.0, (-146, 80, at(80) + 0.5), ink, tilt, 'black', stretch=1.3)
    k.text('PERSONAL COMPUTER', 3.4, (-96, 80, at(80) + 0.5), ink, tilt, 'bahn')
    y0 = 72.0
    frame = k.box((44, y0 - 22, 40), (176, y0 + 24, at(y0) + 4), black, r=3, round=(2, 0))
    k.cut(frame, k.box((56, y0 - 10, 20), (164, y0 + 12, 100), deep, r=1.4))
    k.box((57, y0 - 9, 30), (163, y0 + 11, at(y0) - 3), grey)
    k.text('CARTRIDGE SLOT 1', 3.4, (110, y0 - 16, at(y0) + 4.05), white, font='bahn')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(9, 3, 0.8), (-30, 80, at(80) + 0.2), m, tilt, deep=0.3)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(110, y0 + 1, 92), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(44, y0 - 10, at(y0) + 4), (176, y0 - 10, at(y0) + 4)], floor=48),
    }
