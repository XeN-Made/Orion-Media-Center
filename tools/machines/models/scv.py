# ORION Media Center - The Super Cassette Vision: white, black and green, a pad of keys.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1500.0, focal=5000.0, look=(0.0, 0.0, 22.0))
LIGHT = dict(size=340.0, key=1.0, top=0.9)


def build(k):
    white = k.plastic('#d5d5d0', rough=0.5, grain=0.3, bevel=1.0)
    black = k.gloss('#0f1012', rough=0.16, bevel=0.4)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    silver = k.plastic('#b9bcc0', rough=0.34, metal=0.4, grain=0.0, bevel=0.3)
    green = k.ink('#4fa53a', 0.35)
    red = k.ink('#d2342f', 0.3)
    pale = k.ink('#e8e8e6', 0.35)

    def high(y):
        return 32.0 + (y + 112) * 0.115
    slope = (0, -0.115, 1)
    side = [(-118, 6), (-114, 1), (112, 1), (116, 6), (116, 52), (108, high(108)), (-108, high(-108)), (-118, 24)]
    body = k.prism(outline(side, [3, 2, 2, 2, 6, 6, 6, 5], 6), -164, 164, white, (4, 4), axis='x')
    body = k.cut(body, [k.box((-120 + i * 9, 88, 50), (-115 + i * 9, 106, 70), k.ink('#8f8f8a'), r=1) for i in range(12)])

    def band(y0, y1, material, lift, x0=-160, x1=160):
        return k.prism([(y0, high(y0) - 1), (y1, high(y1) - 1), (y1, high(y1) + lift), (y0, high(y0) + lift)], x0, x1, material, axis='x')
    band(-104, -14, black, 0.6)
    band(-8, 74, black, 0.6)
    band(75, 81, green, 0.6)
    at = lambda y: high(y) + 0.7  # noqa: E731
    k.text('EPOCH TV GAME SYSTEM', 3.6, (-70, 78, at(78)), k.ink('#12330c'), slope, 'bold')
    k.text('Super', 9.0, (-104, 62, at(62)), red, slope, 'bolditalic')
    k.text('Cassette Vision', 9.6, (-38, 62, at(62)), pale, slope, 'bolditalic', stretch=0.96)
    frame = band(6, 50, silver, 1.4, -146, -34)
    k.cut(frame, k.box((-136, 16, 30), (-44, 40, 90), deep, r=2))
    k.box((-135, 17, 30), (-45, 39, high(28) - 2), k.plastic('#4b4d52', 0.5, grain=0.0))
    k.text('CASSETTE', 3.0, (-90, 11, at(11) + 0.8), k.ink('#17181a'), slope, 'bahn')
    band(-2, 56, k.plastic('#2a2b2e', 0.4, grain=0.0), 0.9, -26, 24)
    for i, name in enumerate(('POWER', 'START', 'RESET')):
        y = 46 - i * 20
        k.prism([(y - 6, high(y - 6)), (y + 6, high(y + 6)), (y + 6, high(y + 6) + 3), (y - 6, high(y - 6) + 3)], 32, 72,
                k.plastic('#8d8e7c', 0.42, grain=0.0), (0.8, 0.8), axis='x')
        k.text(name, 3.0, (52, y + 9, at(y + 9)), pale, slope, 'bahn')
    band(-2, 62, silver, 1.0, 82, 152)
    for i in range(12):
        x, y = 95 + (i % 3) * 22, 52 - (i // 3) * 15
        k.prism([(y - 5, high(y - 5)), (y + 5, high(y + 5)), (y + 5, high(y + 5) + 3.6), (y - 5, high(y - 5) + 3.6)], x - 8, x + 8,
                k.plastic('#3b3d42', 0.42, grain=0.0), (0.8, 0.8), axis='x')
        k.text(('1', '2', '3', '4', '5', '6', '7', '8', '9', 'CL', '0', 'EN')[i], 4.4, (x, y, high(y) + 3.7), pale, slope, 'bold')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(-90, 28, high(28) + 40), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-146, 16, high(16) + 1.4), (-34, 16, high(16) + 1.4)], floor=high(28) - 8),
    }
