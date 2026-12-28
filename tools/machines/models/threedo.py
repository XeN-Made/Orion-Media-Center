# ORION Media Center - The 3DO of 1993 (FZ-1): four round corners, a tray at the front.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=34.0, pitch=31.0, far=1300.0, focal=4900.0, look=(0.0, -4.0, 36.0))
LIGHT = dict(size=320.0, rim=2.2, key=1.9, top=1.6, fill=2.0, front=0.5)
OUT = 134.0


def build(k):
    black = k.plastic('#27282b', rough=0.46, grain=0.5, bevel=0.9)
    dark = k.plastic('#131416', rough=0.42, grain=0.2, bevel=0.6)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    gold = k.ink('#c9a45a', 0.3)
    pale = k.ink('#a9acb2', 0.35)
    bronze = k.metal('#a4785c', rough=0.3)
    top = 78.0

    k.box((-126, -116, 10), (126, 122, top - 9), black, r=4)
    # The four corners: ribbed columns with a pale line across the front ones.
    for sx in (-1, 1):
        for y in (-104, 108):
            x = sx * 116
            r = 28
            col = k.lathe([(r - 2, 0), (r, 3), (r, top - 17), (r - 3, top - 13), (0.1, top - 13)], black, (x, y, 0), 72)
            flutes = [k.prism(circle(0.9, x + r * __import__('math').cos(a * 0.1745), y + r * __import__('math').sin(a * 0.1745), 8), 6, top - 22, deep)
                      for a in range(0, 36)]
            k.cut(col, flutes)
            if y < 0:
                k.lathe([(r + 0.5, 47), (r + 0.5, 52.4), (r - 1, 52.4), (r - 1, 47)], bronze, (x, y, 0), 72)
    # The wide lid of the shell.
    k.prism(outline([(-138, -112), (-112, -128), (112, -128), (138, -112), (138, 118), (112, 134),
                     (-112, 134), (-138, 118)], [14, 14, 14, 14, 14, 14, 14, 14], 8), top - 14, top - 7, black, (1.6, 1.6))
    k.box((-122, -112, top - 8), (122, 118, top), black, r=14, round=(4.6, 0))
    ink = k.ink('#141517', 0.3)
    k.text('Panasonic', 17, (0, 18, top + 0.04), ink, font='bold', stretch=1.18)
    k.text('R·E·A·L', 9, (0, -8, top + 0.04), pale, font='bahn', stretch=1.7, spacing=1.2)
    k.text('3DO INTERACTIVE MULTIPLAYER', 3.0, (0, -19, top + 0.04), pale, font='bahn', stretch=1.1)

    # The front between the columns, and the tray in it.
    y = -118.0
    k.box((-92, y, 8), (92, y + 20, top - 14), dark, r=1.5, axis='y')
    front = k.box((-66, y - 2.2, 45.4), (66, y + 6, 61.4), k.gloss('#0d0d0f', 0.14), r=1.4, axis='y',
                  round=(0, 0.6))
    name = k.text('Panasonic', 6.4, (0, y - 2.25, 53.4), gold, 'front', 'bold', stretch=1.05)
    shelf = k.box((-63, y + 2, 47), (63, y + 134, 52.4), k.plastic('#2b2c30', 0.45, grain=0.0), r=2)
    middle = (0.0, y + 68.0)
    shelf = k.cut(shelf, [k.prism(circle(60.6, *middle, 128), 50.4, 56), k.prism(circle(20, *middle, 64), 40, 60)])
    moving = k.group([front, name, shelf])
    k.text('R·E·A·L', 5.0, (0, y - 0.1, 34), pale, 'front', 'bahn', stretch=1.7, spacing=1.2)
    k.text('3DO INTERACTIVE MULTIPLAYER', 2.2, (0, y - 0.1, 27.6), pale, 'front', 'bahn')
    k.text('FZ-1', 2.6, (0, y - 0.1, 23), pale, 'front', 'bahn')
    for x, name_ in ((-78, 'READY'), (78, 'ACCESS')):
        k.text(name_, 2.6, (x, y - 0.1, 53), pale, 'front', 'bahn')
    k.box((-80.6, y - 3.4, 34), (-75.4, y + 3, 46), dark, r=0.8, axis='y')
    k.box((14, y - 1.4, 12), (40, y + 2, 20.4), deep, r=1.4, axis='y')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(7, 2.0, 0.6), (78, y - 0.1, 48.2), m, 'front', deep=0.2)]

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
        'port': dict(kind='tray', seat=(*middle, 51.6), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0), out=OUT,
                     edge=[(-66, y - 0.1, 61.6), (66, y - 0.1, 61.6)]),
    }
