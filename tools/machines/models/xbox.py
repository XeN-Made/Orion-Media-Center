# ORION Media Center - The first Xbox, its X over the ribs and a green jewel in it.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import bend, circle, power_sign, rrect, spline

VIEW = dict(yaw=33.0, pitch=32.0, far=1550.0, focal=5000.0, look=(2.0, -4.0, 30.0))
LIGHT = dict(size=335.0, rim=2.3, key=2.0, top=1.7, fill=2.0, front=0.4)

OUT = 132.0


def rise(x, y):
    """How much its back swells towards the middle."""
    return 13.0 * max(0.0, 1.0 - (x / 205.0) ** 2 - (y / 190.0) ** 2)


def build(k):
    black = k.plastic('#1d1e20', rough=0.44, grain=0.9, bevel=0.9)
    rib = k.plastic('#141517', rough=0.36, grain=0.2, bevel=0.8)
    front = k.plastic('#17181a', rough=0.4, grain=0.5, bevel=0.7)
    hole = k.plastic('#050506', rough=0.7, grain=0.0)
    silver = k.ink('#c3c6cb', rough=0.3)
    green = k.gloss('#1f9a12', rough=0.14)

    # Ribs across it, from side to side; they show between the arms of the X.
    k.box((-150, -112, 3), (150, 114, 72), hole)
    ribs = []
    for i in range(26):
        y = -101 + i * 8.0
        ribs.append(k.box((-157.5, y, 8), (157.5, y + 5.2, 76.5), rib, r=11, axis='y'))
    slabs = k.merge(ribs)
    bend(k, slabs, lambda x, y, z: (x, y, z + rise(x, y) * 0.75), (12.0, 0), above=40)

    # The X: one piece, its arms reaching down at the corners.
    edge = [(-160.5, -98), (-160.5, -118), (-157, -124)]
    edge += spline([(-150, -126.5), (-95, -130), (-31, -131.5)], 6)
    edge += [(0, -95), (31, -131.5)]
    edge += spline([(31.5, -131.5), (95, -130), (150, -126.5)], 6)
    edge += [(157, -124), (160.5, -118), (160.5, -98), (64, 0), (160.5, 98), (160.5, 116),
             (156, 121)]
    edge += spline([(150, 123), (95, 127), (31, 129)], 6)
    edge += [(0, 95), (-31, 129)]
    edge += spline([(-31.5, 129), (-95, 127), (-150, 123)], 6)
    edge += [(-156, 121), (-160.5, 116), (-160.5, 98), (-64, 0)]
    cross = k.prism(edge, 70.5, 81.5, black, (2.6, 0), steps=4)
    bend(k, cross, lambda x, y, z: (x, y, z + rise(x, y)), (12.0, 12.0))
    # The little roofs in the notches at front and back.
    for s in (-1, 1):
        roof = k.prism([(0, s * 97.5), (29.5, s * 131), (-29.5, s * 131)][::s], 66, 78.2, front,
                       (1.2, 0))
        bend(k, roof, lambda x, y, z: (x, y, z + rise(x, y) * 0.8), (10.0, 10.0), above=74)

    # The jewel.
    high = 81.5 + 13.0 + 2.6
    k.lathe([(43.2, high - 4.2), (41.5, high - 1.6), (37.0, high - 2.6), (34.6, high - 3.6)],
            rib, (0, 0, 0), 96)
    k.lathe([(34.8, high - 5), (34.8, high - 1.8), (33.6, high - 0.4), (26, high + 1.0),
             (14, high + 1.9), (0.1, high + 2.2)], green, (0, 0, 0), 96)
    shade = k.ink('#0f5c0a', rough=0.2)
    for words, x, wide in (('X', -18.5, 1.35), ('B', -6.4, 1.3), ('O', 6.0, 1.3), ('X', 18.3, 1.35)):
        lift = 2.1 - (x / 34.0) ** 2 * 1.6
        k.text(words, 9.6, (x, 0, high + lift + 0.05), shade, font='AGENCYR.TTF', stretch=wide * 1.35,
               deep=0.16)

    # The corners under the X, and the front.
    for x0, x1 in ((-160, -31.4), (31.4, 160)):
        lower = k.box((x0, -129.5, 3), (x1, -98, 57.6), front, r=3)
        upper = k.box((x0, -129.8, 58.8), (x1, -98, 71.2), front, r=3)
        for part in (lower, upper):
            bend(k, part, lambda x, y, z: (x, y + (0.0016 * (abs(x) - 31) ** 1.6 if y < -110 else 0), z),
                 (14.0, 0))
        if x0 < 0:
            left_upper, left_lower = upper, lower
        k.box((x0, 98, 3), (x1, 121, 71), front, r=3)
    column = k.box((-30.2, -127.6, 3), (30.2, -98, 57.6), front, r=1)
    head = k.box((-30.2, -127.8, 58.8), (30.2, -98, 71.6), front, r=1)
    # The sockets for its controllers.
    for x, number in ((-96, '1'), (-58.5, '2'), (58.5, '3'), (96, '4')):
        y = -129.6 + 0.0016 * (abs(x) - 31) ** 1.6
        nest = [(-11.4, 0), (-8.2, 5.6), (8.2, 5.6), (11.4, 0), (8.2, -5.6), (-8.2, -5.6)]
        k.prism([(x + p, 21.5 + q) for p, q in nest], y - 0.25, y + 2, hole, axis='y')
        k.prism([(x + p * 1.22, 21.5 + q * 1.35) for p, q in nest], y - 0.12, y + 2, rib, axis='y')
        k.box((x - 7.6, y - 0.6, 19.6), (x + 7.6, y + 1, 23.4), front, r=0.8, axis='y')
        k.text(number, 4.2, (x, y - 0.1, 36.5), k.ink('#050506', 0.25), 'front', 'bahnschrift.ttf')
    # The two keys of the column.
    metal = k.metal('#b9bcc1', rough=0.3)
    for z, r in ((36.0, 7.6), (16.5, 4.8)):
        k.lathe([(r + 1.4, -127.7), (r + 1.0, -128.2), (r + 0.2, -127.6)], rib, (0, 0, z), 64, 'y')
        k.lathe([(r, -127.4), (r, -129.0), (r - 0.8, -129.7), (0.1, -129.7)], metal, (0, 0, z), 64,
                'y')
    ink = k.ink('#5b5e64')
    k.decal([(-2.0, 0), (2.0, 0), (0, 2.3)], (0, -129.75, 35.8), ink, 'front')
    k.decal(rrect(4.0, 0.8, 0, 0, -1.4), (0, -129.75, 35.8), ink, 'front')
    power_sign(k, (0, -129.75, 16.3), 1.7, ink, 'front')
    ring = {'off': [], 'on': [k.lathe([(9.2, -128.3), (8.4, -128.6), (7.8, -128.3)],
                                      k.light('#5dff4a', 9.0), (0, 0, 36.0), 64, 'y')]}

    # The tray: a bar left of the middle, over the edge of the column.
    gap_l = k.box((-131.5, -140, 59.2), (-31.0, -120, 70.8), hole)
    gap_m = k.box((-31.4, -140, 59.2), (1.8, -112, 70.8), hole)
    shaft = k.box((-128, -124, 60.0), (0.6, -90, 70.0), hole)
    left_upper = k.cut(left_upper, [gap_l, shaft])
    head = k.cut(head, gap_m)
    head = k.cut(head, k.box((-31.4, -124, 60.0), (0.6, -90, 70.0), hole))
    bar = k.box((-130.9, -129.4, 59.8), (-31.7, -126.4, 70.2), front, r=0.8, axis='y')
    bend(k, bar, lambda x, y, z: (x, y + 0.0016 * max(0, abs(x) - 31) ** 1.6, z), (14.0, 0))
    bar2 = k.box((-31.0, -127.9, 59.8), (1.2, -125.6, 70.2), front, r=0.8, axis='y')
    logo = []
    for words, x in (('X', -121.5), ('B', -109.0), ('O', -96.3), ('X', -83.6)):
        y = -129.5 + 0.0016 * (abs(x) - 31) ** 1.6
        logo.append(k.text(words, 6.9, (x, y - 0.05, 65), silver, 'front', 'AGENCYR.TTF',
                           stretch=2.05, deep=0.14))
    bed = k.box((-126.5, -127, 61.0), (-1.0, 4, 66.4), k.plastic('#232427', 0.45, grain=0.0), r=2)
    middle = (-63.5, -61.0)
    bed = k.cut(bed, [k.prism(circle(61.0, *middle, n=140), 64.4, 72, k.plastic('#1f2023', 0.4)),
                      k.prism(circle(41.0, *middle, n=100), 63.2, 72, k.plastic('#1c1d20', 0.4)),
                      k.box((middle[0] - 16, middle[1] - 18, 50), (middle[0] + 16, 30, 72), hole)])
    moving = k.group([bar, bar2, bed, *logo])

    def closed():
        k.pose(moving, k.shift((0, 0, 0)))
        k.show(ring['on'], False)

    def move(t):
        closed()
        k.pose(moving, k.shift((0, -OUT * t, 0)))

    def lit():
        closed()
        k.show(ring['on'], True)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='tray', seat=(*middle, 65.2), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 1, 0), out=OUT, edge=[(-131, -129, 70.8), (1.8, -127.8, 70.8)]),
    }
