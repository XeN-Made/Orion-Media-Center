# ORION Media Center - The CD-i 220: a grey deck with a tray and a red display.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=29.0, far=1900.0, focal=4900.0, look=(0.0, -4.0, 44.0))
LIGHT = dict(size=430.0, rim=1.8, key=1.4, top=1.2, fill=1.7, front=0.6)
OUT = 134.0


def deck(k, shell, name, sub, wide=420.0, deep_=330.0, high=92.0, tray=(-118.0, 62.0), right=True):
    """A deck as for a hi-fi: its body, a tray at the left, a display."""
    grey = k.plastic(shell, rough=0.5, grain=0.5, bevel=0.9)
    dark = k.plastic('#141517', rough=0.36, grain=0.0, bevel=0.6)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    white = k.ink('#d6d8dc', 0.35)
    w, y = wide / 2, -deep_ / 2
    k.box((-w, y + 6, 8), (w, -y, high), grey, r=3, round=(2, 1))
    k.box((-w, y, 8), (w, y + 8, high + 0.4), grey, r=3, axis='y', round=(0, 2))
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.lathe([(17, 0), (17, 9), (0.1, 9)], deep, (sx * (w - 34), sy * (-y - 40), 0), 40)
    slits = [k.box((w - 90 + j * 26 - 36, -y - 120 + i * 6.4, high - 0.4), (w - 90 + j * 26 - 14, -y - 117 + i * 6.4, high + 0.12), deep, r=1.2)
             for i in range(15) for j in range(3)]
    tx, tz = tray
    face = k.box((tx - 74, y - 2.4, tz - 13), (tx + 74, y + 4, tz + 13), grey, r=1.4, axis='y', round=(0, 1))
    k.decal(stroke(rrect(149, 27, 1.8, tx, tz), 0.8, True), (0, y - 0.06, 0), deep, 'front')
    shelf = k.box((tx - 66, y + 2, tz - 8), (tx + 66, y + OUT, tz - 1), k.plastic('#2b2c30', 0.45, grain=0.0), r=2)
    middle = (tx, y + 68.0)
    shelf = k.cut(shelf, [k.prism(circle(60.6, *middle, 128), tz - 3.2, tz + 4), k.prism(circle(20, *middle, 64), tz - 12, tz + 4)])
    moving = k.group([face, shelf])
    k.text(name, 7.0, (-w + 34, y - 0.06, high - 9), white, 'front', 'bold', stretch=1.1)
    k.text(sub, 3.4, (-w + 34, y - 0.06, 18), white, 'front', 'bahn')
    # The display in a dark window, keys round it.
    k.box((20, y - 0.8, 26), (150, y + 4, 80), k.gloss('#1a0b0c', 0.1), r=2, axis='y')
    lamp = {'off': [], 'on': []}
    lamp['on'].append(k.text('0 1   0 0 : 0 0', 13, (85, y - 1.0, 52), k.light('#ff4a30', 5.0), 'front', 'bahn', deep=0.2))
    lamp['off'].append(k.text('- -', 10, (85, y - 1.0, 52), k.ink('#3a1212'), 'front', 'bahn'))
    for i in range(3):
        k.box((-26, y - 2, 62 - i * 15), (-2, y + 2, 70 - i * 15), grey, r=1, axis='y', round=(0, 0.8))
    for i in range(3):
        k.box((160, y - 2, 60 - i * 17), (198, y + 2, 72 - i * 17), grey, r=1, axis='y', round=(0, 0.8))
        k.text(('POWER', 'OPEN', 'PLAY')[i], 3.0, (179, y - 2.1, 66 - i * 17), white, 'front', 'bahn')

    def closed():
        k.pose(moving, k.shift((0, 0, 0)))
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.shift((0, -OUT * t, 0)))

    def lit():
        closed()
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit}, 'quick': ['closed'],
        'move': move, 'moving': moving,
        'port': dict(kind='tray', seat=(*middle, tz - 2.0), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0), out=OUT,
                     edge=[(tx - 75, y - 0.1, tz + 13.4), (tx + 75, y - 0.1, tz + 13.4)]),
    }


def build(k):
    return deck(k, '#4b4d52', 'PHILIPS', 'CD-i INTERACTIVE')
