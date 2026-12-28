# ORION Media Center - The Neo Geo AES.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, ellipse, outline, rrect, spline, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1500.0, focal=5000.0, look=(0.0, -4.0, 24.0))
LIGHT = dict(size=350.0, rim=2.2, key=1.9, top=1.6, fill=2.0, front=0.6)


def build(k):
    black = k.plastic('#17181a', rough=0.36, grain=0.3, bevel=1.0)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    gold = k.ink('#b98b3a', 0.3)
    white = k.ink('#cfd1d5', 0.35)

    def high(y):  # it rises towards its back
        return 36.0 + (y + 110) * 0.118
    slope = (0, -0.118, 1)
    side = [(-116, 4), (-112, 1), (112, 1), (116, 4), (118, 62), (110, high(110)), (-108, high(-108)), (-117, 29)]
    body = k.prism(outline(side, [2, 1, 1, 2, 4, 6, 7, 5], 6), -162, 162, black, (4.6, 4.6), axis='x', steps=6)
    k.cut(body, [k.box((-170, -120, 24.6), (170, -100, 25.4), deep)])
    # The long bay of the cartridge: a ridge round it.
    y0 = 34.0
    ridge = rrect(250, 82, 34, 6, y0 + 2, 14)
    rise = k.prism(ridge, 30, 78, black, (9, 0), steps=7)
    k.turn(rise, 6.7, 'X', (0, y0, 55))
    rise2 = k.cut(rise, k.box((-78, y0 - 14, 20), (92, y0 + 22, 120), deep, r=3))
    k.box((-77, y0 - 13, 30), (91, y0 + 21, high(y0) + 1.0), k.plastic('#0e0e10', 0.5), r=2)
    for x in (-60, 7, 74):
        k.box((x - 28, y0 - 12, high(y0) - 1), (x + 28, y0 + 20, high(y0) + 3.4), k.plastic('#1b1c1f', 0.45), r=1)
    for i in range(3):
        k.box((-46, 88 + i * 7, high(88 + i * 7) - 3), (84, 91 + i * 7, high(88 + i * 7) + 1.6), deep, r=1)
    # Its key in a round hollow at the left, the names at the front.
    k.lathe([(17, 0), (16, 1.6), (12.6, 0.6)], black, (-122, -36, high(-36)), 64)
    k.button(-122, -36, high(-36) - 1, 12, 2.6, black, round=1.2, dish=0.8)
    k.text('RESET', 2.6, (-146, -46, high(-46) + 0.1), white, slope, 'bahn')
    k.text('SNK', 9.0, (-132, 94, high(94) + 0.5), white, slope, 'bolditalic', stretch=1.7)
    at = lambda y: high(y) + 0.15  # noqa: E731
    k.text('NEO', 15.0, (-6, -38, at(-38)), gold, slope, 'times', stretch=0.98, spacing=0.92)
    k.decal(circle(1.6, 16.4, 0, 16), (0, -38, at(-38)), gold, slope)
    k.text('GEO', 15.0, (39, -38, at(-38)), gold, slope, 'times', stretch=0.98, spacing=0.92)
    k.text('MAX 330 MEGA', 4.4, (17, -54, at(-54)), white, slope, 'bold', stretch=1.2)
    k.text('PRO-GEAR SPEC', 3.4, (17, -62, at(-62)), white, slope, 'bahn', stretch=1.2)
    k.text('ADVANCED ENTERTAINMENT SYSTEM', 3.0, (17, -69.4, at(-69.4)), white, slope, 'bahn')
    for a, b in (((-160, -98), (-160, 30)), ):
        pass
    for x in (-84, 96):
        k.decal(stroke([(x, -106), (x, -60)], 0.7), (0, 0, high(-83) + 0.1), deep, slope)
    # The front: a switch, two sockets, a slit for a card.
    k.box((-150, -118.4, 10), (-128, -112, 21), deep, r=1, axis='y')
    k.box((-148, -120.4, 11.6), (-139, -113, 19.4), black, r=1, axis='y')
    for x in (-72, 36):
        k.box((x - 15, -118.6, 9), (x + 15, -112, 22), deep, r=2, axis='y')
        k.box((x - 11.6, -119.4, 11.6), (x + 11.6, -114, 19.6), black, r=1.4, axis='y')
        for i in range(8):
            k.box((x - 9 + i * 2.5, -119.8, 14.2), (x - 7.8 + i * 2.5, -118, 17), k.metal('#b8bbc0'), axis='y')
    k.box((92, -118.2, 6), (150, -112, 11.6), deep, r=0.8, axis='y')
    k.text('MEMORY CARD', 3.0, (122, -96, at(-96)), white, slope, 'bahn')
    k.text('POWER', 2.6, (-139, -96, at(-96)), white, slope, 'bahn')
    lamp = {}
    for state, m in (('off', k.ink('#3f0f0d')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [k.decal(circle(2.0, n=24), (-20, -117.2, 16), m, 'front', deep=0.2)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(7, y0 + 4, 104), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-110, y0 - 14, 70), (120, y0 - 14, 70)], floor=44),
    }
