# ORION Media Center - The NES (NES-001), a flap at its front over the cartridge bay.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, rrect, stroke

VIEW = dict(yaw=34.0, pitch=32.0, far=1450.0, focal=5200.0, look=(0.0, 0.0, 40.0))
LIGHT = dict(size=290.0, key=0.95, top=0.9)

HINGE = (0.0, -78.0, 88.0)


def build(k):
    pale = k.plastic('#c6c4bf', rough=0.5, grain=0.5, bevel=0.8)
    grey = k.plastic('#8b8786', rough=0.5, grain=0.5, bevel=0.8)
    black = k.plastic('#141416', rough=0.42, grain=0.4, bevel=0.7)
    hole = k.plastic('#060607', rough=0.7, grain=0.0)
    line = k.ink('#77746f')
    red = k.ink('#c8322b', rough=0.4)

    # The lower half leans in to the foot, the upper stands straight.
    low = k.loft([[(x * 0.875, y * 0.86 + 2, 5) for x, y in rrect(256, 203, 2)],
                  [(x * 0.99, y * 0.985, 42.6) for x, y in rrect(256, 203, 2)]], grey)
    k.box((-104, -80, 0), (104, 82, 6), hole, r=4)
    up = k.box((-128, -101.5, 43.4), (128, 101.5, 89), pale, r=1.6, round=(1.4, 0))
    k.box((-125, -98, 40), (125, 98, 45), hole)

    # The black band over its top and down its front, ribs in its middle.
    x0, x1 = 55.0, 97.5
    up = k.cut(up, k.box((x0, -110, 40), (x1, 110, 100), hole))
    k.box((x0 + 0.4, -101.7, 43.2), (x1 - 0.4, -60, 88.6), black, r=0.5, axis='z')
    k.box((x0 + 0.4, 63, 43.2), (x1 - 0.4, 101.6, 88.6), black)
    k.box((x0, -61, 44), (x1, 64, 84), hole)
    for i in range(17):
        y = -58.5 + i * 7.15
        k.box((x0 + 0.3, y, 80), (x1 - 0.3, y + 5.2, 88.4), pale, r=0.5, axis='x')
    low = k.cut(low, k.box((x0, -110, -5), (x1, -70, 50), hole))
    side = [(-86.5 + 2.4, 6), (-101.6, 43.2), (-60, 43.2), (-60, 6)]
    k.prism(side, x0 + 0.4, x1 - 0.4, black, axis='x')
    lean = (0, -0.93, -0.367)
    for i, x in enumerate((67.0, 86.0)):
        z = 23.0
        y = -84.1 - (z - 6) * 0.47
        shape = [(-6.8, -10), (6.8, -10), (6.8, 6.6), (3.4, 10.4), (-6.8, 10.4)]
        k.decal([stroke(shape, 0.8, True)[0], stroke(shape, 0.8, True)[1]], (x, y - 0.2, z),
                k.ink('#4a4a4f'), lean, deep=0.5)
        k.decal(shape, (x, y - 0.12, z), hole, lean)
        for px, pz in ((-3, 6), (-3, 1), (3, 1), (-3, -4), (3, -4), (-3, -8), (3, -8)):
            k.decal(circle(1.5, n=18), (x + px, y - 0.3 - (pz * 0.40), z + pz * 0.92),
                    k.ink('#5a5a60', 0.3), lean, deep=0.4)
        k.text('12'[i], 4.4, (x, -100.1 + 0.6, 38.6), red, lean, 'bold')

    # The bay behind the flap.
    bay = (-93.5, 47.0)
    up = k.cut(up, [k.box((bay[0], -110, 52), (bay[1], 60, 83.5), hole),
                    k.box((bay[0], -110, 52), (bay[1], -77, 95), hole)])
    k.box((bay[0] + 0.5, -99, 51.5), (bay[1] - 0.5, 58, 54.0), k.plastic('#2c2c2f', 0.5))
    k.box((bay[0] + 4, 40, 54), (bay[1] - 4, 52, 82), black)
    flap = [k.box((bay[0] + 0.7, -102.6, 52.6), (bay[1] - 0.7, -99.0, 88.6), pale, r=0.8, axis='y'),
            k.box((bay[0] + 0.7, -102.0, 85.4), (bay[1] - 0.7, -77.8, 89.1), pale, r=0.6)]
    flap = [k.add(flap[0], flap[1])]
    flap.append(k.text('Nintendo', 7.6, (bay[0] + 8, -102.65, 74.6), red, 'front', 'ARLRDBD.TTF',
                       align='LEFT', spacing=0.94))
    flap.append(k.text('ENTERTAINMENT SYSTEM', 4.0, (bay[0] + 8, -102.65, 65.2), red, 'front',
                       'bahnschrift.ttf', align='LEFT', stretch=1.32))
    flap.append(k.decal(stroke([(bay[0] + 8, 61.2), (bay[0] + 118, 61.2)], 0.55), (0, -102.65, 0), red,
                        'front'))
    flap.append(k.decal(stroke([(bay[0] + 8, 59.8), (bay[0] + 118, 59.8)], 0.35), (0, -102.65, 0), red,
                        'front'))
    flap.append(k.prism(rrect(34, 4.4, 1.6, -23, 53.6), -105.2, -101, pale, axis='y'))
    moving = k.group(flap)

    # Its two keys and the lamp.
    for x, name in ((-76.0, 'POWER'), (-46.5, 'RESET')):
        z = 27.0
        y = -84.1 - (z - 6) * 0.47
        k.decal(rrect(28.5, 14.6, 1.0), (x, y - 0.05, z), k.ink('#5b5857'), lean, deep=0.12)
        key = k.box((x - 12.6, -99.6, 21.2), (x + 12.6, -88, 32.6), k.plastic('#6f6b6b', 0.5), r=0.9,
                    axis='y')
        k.turn(key, -16, 'X', (x, -94, 27))
        k.text(name, 3.3, (x, -99.4, 27.6), k.ink('#c0392f', 0.4), (0, -0.96, -0.28),
               'bahnschrift.ttf', stretch=1.2)
    lamp = {}
    for name, material in (('off', k.ink('#3c1512', 0.3)), ('on', k.light('#ff3526', 12.0))):
        lamp[name] = [k.decal(rrect(4.6, 4.8, 0.4), (-97.5, -84.1 - 21 * 0.47 - 0.15, 27.2), material,
                              lean, deep=0.3)]
    # What shows at its side.
    aside = (0.94, 0, -0.34)
    for y, colour in ((38, '#c9b23a'), (52, '#b4322b')):
        x = 128 * (0.875 + 0.115 * (25 - 5) / 37.6)
        k.decal(circle(5.0, n=32), (x + 0.1, y, 25), hole, aside, deep=0.2)
        k.decal(circle(3.1, n=32), (x + 0.4, y, 25), k.ink(colour), aside, deep=0.3)
    k.decal(stroke([(-96, 0), (96, 0)], 0.4), (128.02, 0, 66), line, 'right')

    def show(on):
        k.show(lamp['on'], on)
        k.show(lamp['off'], not on)

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        show(False)

    def move(t):
        k.pose(moving, k.hinge(HINGE, -88 * t))
        show(False)

    def lit():
        closed()
        show(True)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='flap', seat=(-23.2, -30, 64), face=(0, 0, 1), top=(0, -1, 0),
                     into=(0, 1, 0), edge=[(bay[0], -101.5, 83.5), (bay[1], -101.5, 83.5)]),
    }
