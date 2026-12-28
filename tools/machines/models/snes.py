# ORION Media Center - The Super NES (SNS-001), two violet switches before the slot.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, oval, rrect, spline

VIEW = dict(yaw=36.0, pitch=33.0, far=1450.0, focal=5600.0, look=(0.0, 4.0, 34.0))
LIGHT = dict(size=265.0, key=0.9, top=0.85)


def build(k):
    grey = k.plastic('#c3c2c6', rough=0.46, grain=0.45, bevel=1.0)
    shade = k.plastic('#a3a2a8', rough=0.48, grain=0.3)
    violet = k.plastic('#5b3fa6', rough=0.3, grain=0.1, bevel=0.9)
    deep = k.ink('#46307f')
    line = k.ink('#8d8c92')
    ink = k.ink('#8f8e96')
    hole = k.plastic('#0b0b0d', rough=0.5, grain=0.0)

    # The body from the side: a low deck, a shoulder, a level back.
    rise = spline([(-14, 44.2), (4, 51), (26, 60.5), (48, 67.4), (66, 70)], 8)
    shape = [(-121, 9), (-121, 37.5), (-118.5, 41)] + rise + [(119.5, 70), (121, 68.4), (121, 9)]
    body = k.prism(shape, -100, 100, grey, (1.8, 1.8), axis='x', steps=4)
    body = k.cut(body, [k.box((-66, -16, 42.6), (66, 74, 90), line)])
    mid = spline([(-3, 44), (10, 54), (26, 62.5), (38, 66.8)], 8)
    house = k.prism([(-3, 30)] + mid + [(52, 69.4), (73.6, 70.1), (73.6, 30)], -65.4, 65.4, grey, (0.8, 0.8),
            axis='x', steps=3)
    body = k.cut(body, [k.box((-120, -130, 25.6), (120, 130, 26.1), line)])
    # The waves round its foot.
    waves = []
    for i in range(26):
        x = -100 + i * 8.0
        waves.append(k.prism(circle(3.0, x, 8.6, 20), -124, -112, line, axis='y'))
    for i in range(30):
        y = -118 + i * 8.0
        waves.append(k.prism(circle(3.0, y, 8.6, 20), 92, 104, line, axis='x'))
    body = k.cut(body, waves)
    k.box((-93, -113, 0), (93, 114, 11), shade, r=3)

    # Two raised strips that end in the sockets.
    for x0, x1, keys in ((-69.5, -17.5, (4, 3)), (13.0, 66.5, (4, 3))):
        side = [(-124.6, 12), (-124.6, 37), (-121.6, 42.4), (-57, 46.6), (-57, 36), (-112, 30),
                (-112, 12)]
        k.prism(side, x0, x1, grey, (1.0, 1.0), axis='x', steps=3)
        cx = (x0 + x1) / 2
        k.prism(rrect(42, 13.4, 5.2, cx, 25.4), -125.1, -122, shade, (0.5, 0), axis='y')
        k.prism(rrect(38, 9.6, 3.9, cx, 25.4), -125.35, -122, hole, axis='y')
        for j in range(4):
            k.lathe([(1.9, -125.8), (1.9, -123), (0.1, -123)], shade, (cx - 15.0 + j * 4.7, 0, 25.4),
                    20, 'y')
        for j in range(3):
            k.lathe([(1.9, -125.8), (1.9, -123), (0.1, -123)], shade, (cx + 5.0 + j * 4.7, 0, 25.4),
                    20, 'y')
    k.prism(circle(1.6, -84, 27, 24), -121.6, -119, k.ink('#7b1d1d', 0.3), axis='y')
    lamp = [k.prism(circle(1.7, -84, 27, 24), -121.9, -119, k.light('#ff3a2c', 16.0), axis='y')]

    # The grey key between them, and the violet ones.
    k.box((-16.6, -91, 40), (12.2, -20, 44.9), shade, r=1.0, round=(0.6, 0))
    k.text('EJECT', 5.0, (-2.2, -76, 44.95), k.ink('#d9d8dd'), 'top', 'bahnschrift.ttf', stretch=1.25)
    for x0, x1, name in ((-70.5, -16.5, 'POWER'), (12.0, 67.5, 'RESET')):
        cx = (x0 + x1) / 2
        key = k.box((x0, -57, 42), (x1, -37, 52.5), violet, r=1.6, round=(1.4, 0))
        key = k.cut(key, k.prism(rrect(x1 - x0 - 9, 10.5, 5, cx, -46.6), 51.3, 60, violet, 0))
        k.box((x0 - 0.3, -59.4, 41), (x1 + 0.3, -57.2, 48), deep)
        k.text(name, 3.4, (cx + 8, -46.6, 51.35), k.ink('#8f78cf'), 'top', 'bahnschrift.ttf',
               stretch=1.25)

    # The lid over the slot, and the names.
    k.cut(house, [k.box((-65.6, 37.8, 60), (65.6, 38.4, 80), line),
                  k.box((-65.6, 57.6, 60), (65.6, 58.2, 80), line),
                  k.box((-48, 38, 60), (-47.4, 58, 80), line),
                  k.box((47.4, 38, 60), (48, 58, 80), line),
                  k.box((-47.6, 47.2, 60), (47.6, 47.7, 80), line)])
    slope = (0, -0.62, 0.785)
    k.text('SUPER NINTENDO', 7.4, (-29, 12.6, 56.0), ink, slope, 'impact.ttf', stretch=0.86,
           spacing=0.98)
    k.decal(rrect(57, 3.3, 0.3), (-29, 5.4, 51.0), ink, (0, -0.72, 0.69))
    k.text('ENTERTAINMENT SYSTEM', 2.0, (-29, 5.3, 51.15), k.ink('#c3c2c6'), (0, -0.72, 0.69), 'bold',
           stretch=1.42)
    oval(k, 'Nintendo', (66, 96, 70.05), 34, line)
    k.text('OFF', 1.8, (-84, -49, 43.0), ink, 'top', 'sans')
    k.text('ON', 1.8, (-84, -40, 43.4), ink, 'top', 'sans')

    def closed():
        k.show(lamp, False)

    def lit():
        k.show(lamp, True)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, 48, 74), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-66, 39, 67.4), (66, 39, 67.4)], floor=46),
    }
