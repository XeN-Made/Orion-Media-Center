# ORION Media Center - The GameCube (DOL-001), its lid springing up at a key.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, ellipse, oval, rrect, spline, stroke

VIEW = dict(yaw=36.0, pitch=33.0, far=1250.0, focal=5600.0, look=(2.0, 8.0, 54.0))
LIGHT = dict(size=235.0, key=1.15, rim=1.2)

TOP = 110.0
HINGE = (0.0, 66.0, 107.0)


def build(k):
    indigo = k.plastic('#564a94', rough=0.42, grain=0.35, bevel=0.8)
    deep = k.plastic('#463b7c', rough=0.45)
    grey = k.plastic('#b4b4b1', rough=0.42)
    black = k.plastic('#101013', rough=0.45)
    gloss = k.gloss('#0b0b0d', rough=0.12)
    line = k.ink('#2b2360')
    pale = k.ink('#b9bbc4', rough=0.3)

    body = k.box((-75, -80.5, 22.8), (75, 80.5, TOP), indigo, r=2.4, round=(1.6, 0))
    k.box((-74.4, -80, 3), (74.4, 80, 22.2), indigo, r=2.4, round=(0, 1.2))
    for x, y in ((-60, -76), (60, -76), (-60, 74), (60, 74)):
        k.box((x - 6, y - 5.4, 0), (x + 6, y + 5, 9), black, r=1.2)

    # The lid: straight at its sides, round to the front between two keys.
    front = spline([(-61, -30), (-57, -45), (-44, -58), (-23, -67), (0, -70), (23, -67),
                    (44, -58), (57, -45), (61, -30)], 8)
    notch = [(-61 + 0.0, 44), (-52, 46.5), (-45.5, 53), (-43, 62), (-43, 68)]
    shape = front + [(61, 68)] + notch[::-1]
    seam = [(x * 1.012, y * 1.012) for x, y in shape]
    body = k.cut(body, k.prism(seam, 90, 120, deep))
    well = k.prism(circle(50.5, 0, -8, n=120), 78, 112, deep)
    body = k.cut(body, well)
    lid = k.prism(shape, 101.5, TOP + 0.1, indigo, (0.9, 0))
    lid = k.cut(lid, k.prism(circle(29.4, 0, 3, n=120), TOP - 0.8, TOP + 5, line))
    jewel = k.lathe([(28.4, TOP - 1.4), (28.4, TOP + 0.5), (27.4, TOP + 1.2), (20, TOP + 1.5),
                     (0.1, TOP + 1.6)], gloss, (0, 3, 0), 120)
    words = [k.text('NINTENDO', 3.3, (0, 8.6, TOP + 1.6), pale, font='bahnschrift.ttf',
                    spacing=1.35, stretch=1.1),
             k.text('GAMECUBE', 6.0, (0, 1.2, TOP + 1.65), pale, font='ariblk.ttf',
                    spacing=0.86, stretch=0.98, slant=0.0)]
    under = k.prism([(x * 0.86, y * 0.86) for x, y in shape], 95, 101.8, deep)
    ring = k.lathe([(12, 91), (12, 96), (0.1, 96)], grey, (0, -8, 0), 48)
    moving = k.group([lid, jewel, under, ring, *words,
                      *oval(k, 'Nintendo', (43, 55, TOP + 0.1), 25, line)])

    # The well for its small disc.
    k.prism(circle(50.3, 0, -8, n=120), 76, 79, black)
    k.lathe([(45, 79), (45, 82.5), (43.6, 83.4), (0.1, 83.4)], k.plastic('#17171a', 0.5),
            (0, -8, 0), 120)
    k.box((-6, 8, 83.2), (6, 33, 83.9), k.ink('#050506'))
    k.lathe([(9, 83), (9, 86), (7.4, 87.2), (4.2, 87.6), (4.2, 90)], black, (0, -8, 0), 48)
    k.lathe([(4.0, 88), (4.0, 90.4), (3.2, 91), (0.1, 91)], grey, (0, -8, 0), 48)

    # Its three keys.
    for x, y, material, name in ((-60.5, 58, grey, 'OPEN'), (-62, -64.5, indigo, 'POWER'),
                                 (62, -64.5, indigo, 'RESET')):
        body = k.cut(body, k.prism(circle(9.7, x, y, n=64), TOP - 1.2, TOP + 3, line))
        k.button(x, y, TOP - 0.6, 9.1, 1.8, material, round=0.7, dish=0.6)
        k.text(name, 1.9, (x + (15 if x < 0 else -15), y, TOP), line, font='sans')

    # The front with four sockets and two doors for memory cards.
    side = spline([(-61.5, 23.5), (-63.0, 38), (-63.4, 53), (-63.0, 68), (-61.5, 82.5)], 8)
    plate = [(-x, z) for x, z in side] + side[::-1]
    face = k.prism(plate, -80, -84.6, grey, (1.0, 0), axis='y')
    holes = [k.prism(circle(10.2, x, 59.5, n=64), -90, -80, k.plastic('#8f8f8d', 0.5), axis='y')
             for x in (-43.5, -14.5, 14.5, 43.5)]
    face = k.cut(face, holes)
    for i, x in enumerate((-43.5, -14.5, 14.5, 43.5)):
        k.lathe([(10.4, -83.4), (8.9, -83.8), (8.3, -81.8), (8.3, -80.4)], black, (x, 0, 59.5), 64,
                'y')
        k.prism(circle(9, x, 59.5, n=48), -80.8, -80.3, k.ink('#060607'), axis='y')
        k.prism(circle(4.6, x, 59.5, n=40), -83.2, -80.5, black, axis='y')
        for j in range(i + 1):
            k.decal(circle(0.75, n=16), (x + (j - i / 2) * 2.7, -84.65, 73.6), k.ink('#83837f'),
                    'front')
    for x, name in ((-29, 'SLOT A'), (29, 'SLOT B')):
        k.decal(stroke(rrect(49, 14.5, 1.2, x, 38), 0.55, True), (0, -84.62, 0), k.ink('#8a8a86'),
                'front')
        k.text(name, 1.8, (x, -84.64, 27.6), k.ink('#8a8a86'), 'front', 'sans')

    # The grid at its side, over a ledge, and the doors in its foot.
    cells = []
    for row in range(9):
        for col in range(7):
            y, z = -23 + col * 8.1, 35 + row * 6.15
            cells.append(k.box((71, y, z), (78, y + 6.4, z + 4.4), black))
    body = k.cut(body, cells)
    ledge = [(5 + 34 * c, 4.6 * s) for c, s in ellipse(1, 1, n=48)]
    k.prism([(75 + max(0.0, q), p) for p, q in ledge], 29.2, 31.0, indigo, (0.8, 0.8))
    for y0, y1 in ((-55, -28), (3, 22)):
        k.decal(stroke([(y0, 2.5), (y0, 20.5), (y1, 20.5), (y1, 2.5)], 0.6), (74.5, 0, 0), line,
                'right')

    # The handle behind it.
    outer = [p for p in ellipse(60, 44, 0, 80, 96) if p[1] >= 79.9]
    inner = [p for p in ellipse(46, 31, 0, 80, 96) if p[1] >= 79.9]
    k.prism(outer + inner[::-1], 62, 88, k.plastic('#2b2b31', 0.32), (2.2, 2.2))

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))

    def move(t):
        k.pose(moving, k.hinge(HINGE, -52 * t))

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0)},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(0, -8, 88.5), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 0, -1)),
    }
