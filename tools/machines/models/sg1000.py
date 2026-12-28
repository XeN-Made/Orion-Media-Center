# ORION Media Center - The SG-1000: white, a blue plate with red stripes.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import outline, rrect, sega, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1300.0, focal=5000.0, look=(0.0, -4.0, 22.0))
LIGHT = dict(size=300.0)


def build(k):
    white = k.plastic('#d9d8d2', rough=0.5, grain=0.3, bevel=1.0)
    grey = k.plastic('#9b9a96', rough=0.5, grain=0.2)
    deep = k.plastic('#3f3f40', rough=0.6, grain=0.0)
    blue = k.plastic('#27459b', rough=0.3, grain=0.0, bevel=0.2)
    red = k.plastic('#d8402c', rough=0.34, grain=0.0)
    pale = k.ink('#e6e6e6', 0.35)

    def high(y):  # it rises from the front to the back
        return 30.0 + (y + 80) * 0.165
    side = [(-86, 5), (-82, 1), (84, 1), (86, 5), (86, 50), (80, 56.4), (-80, 30), (-87, 22)]
    house = k.prism(outline([(p[0], p[1]) for p in side], [2, 1, 1, 2, 3, 4, 5, 3], 5), -132, 132, white,
                    (5, 5), axis='x', steps=6)
    slope = (0, -0.165, 1)
    ribs = []
    for s in (-1, 1):
        for i in range(8):
            rib = k.box((min(s * 72, s * 122), 24 + i * 6.4, 0), (max(s * 72, s * 122), 27 + i * 6.4, 2.6),
                        grey, r=1.0)
            k.move(rib, (0, 0, high(25 + i * 6.4) - 1.6))
            ribs.append(rib)
    k.cut(house, ribs)
    # The slot in its grey frame.
    y0 = 46.0
    frame = k.prism([(y0 - 24, high(y0 - 24) - 3), (y0 + 26, high(y0 + 26) - 3),
                     (y0 + 26, high(y0 + 26) + 3.4), (y0 - 24, high(y0 - 24) + 3.4)], -62, 62, grey,
                    (1, 1), axis='x')
    k.cut(frame, k.box((-55, y0 - 8, 30), (55, y0 + 7, 80), deep, r=1))
    k.box((-54.6, y0 - 7.6, 40), (54.6, y0 + 6.6, high(y0) - 0.6), k.plastic('#6e6d6b', 0.5))
    # The plate: blue, two red stripes, the names.
    def plate(x0, y0_, x1, y1_, material, lift):
        k.prism([(y0_, high(y0_) - 1), (y1_, high(y1_) - 1), (y1_, high(y1_) + lift),
                 (y0_, high(y0_) + lift)], x0, x1, material, axis='x')
    plate(-122, -56, 122, 14, pale, 0.5)
    plate(-120.6, -54.6, 120.6, -7, blue, 0.8)
    plate(-120.6, 8.6, 120.6, 12.6, blue, 0.8)
    plate(-120.6, -4.2, 120.6, 5.4, red, 0.8)
    plate(-28, -10, 40, 9.4, blue, 1.0)
    sega(k, (6, 0, high(0) + 1.1), 11.0, pale, slope)
    k.text('SG-1000', 7.4, (-72, 0.4, high(0) + 0.9), pale, slope, 'bahn', stretch=1.35)
    k.text('Computer Video Game', 8.4, (0, -28, high(-28) + 0.9), pale, slope, 'bold')
    # The switch at the front, and the light.
    k.box((74, -76, high(-70) - 6), (102, -66, high(-70) + 3.2), red, r=1.2, round=(1, 0))
    k.text('POWER', 2.4, (60, -70, high(-70) + 0.1), k.ink('#55565a'), slope, 'bahn')
    k.box((-20, -88.0, 10), (20, -86.2, 18), deep, r=2, axis='y')
    k.lathe([(6.4, 131.0), (6.4, 133), (0.1, 133)], deep, (0, 34, 27), 40, 'x')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, y0, high(y0) + 40), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(-62, y0 - 8, high(y0 - 8) + 3.4), (62, y0 - 8, high(y0 - 8) + 3.4)],
                     floor=high(y0) - 18),
    }
