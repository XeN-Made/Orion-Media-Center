# ORION Media Center - The Atari 7800: black, silver, and a line in the colours of the rainbow.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import fade_ink, outline, rrect, stroke
from models.atari2600 import atari

VIEW = dict(yaw=33.0, pitch=33.0, far=1400.0, focal=4900.0, look=(0.0, 0.0, 26.0))
LIGHT = dict(size=310.0, rim=2.0, key=1.6, top=1.4, fill=1.8)


def build(k):
    black = k.plastic('#1b1c1e', rough=0.4, grain=0.4, bevel=0.8)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    silver = k.plastic('#c2c4c6', rough=0.34, metal=0.3, grain=0.0, bevel=0.3)
    white = k.ink('#e2e2df', 0.35)

    def high(y):
        return 40.0 + (y + 100) * 0.09
    slope = (0, -0.09, 1)
    side = [(-110, 14), (-96, 3), (106, 3), (110, 8), (110, 54), (102, high(102)), (-62, high(-62)), (-70, high(-70) - 4), (-104, 33), (-112, 28)]
    body = k.prism(outline(side, [6, 2, 2, 2, 6, 7, 2, 2, 6, 4], 6), -142, 142, black, (3, 3), axis='x')
    body = k.cut(body, [k.box((-130 + i * 9.4, 90, high(96) - 4), (-125 + i * 9.4, 120, high(96) + 8), deep) for i in range(28)])

    def band(y0, y1, material, lift, x0=-140, x1=140):
        return k.prism([(y0, high(y0) - 1), (y1, high(y1) - 1), (y1, high(y1) + lift), (y0, high(y0) + lift)], x0, x1, material, axis='x')
    band(-36, 24, silver, 0.6)
    at = lambda y: high(y) + 0.75  # noqa: E731
    rainbow = fade_ink(k, ('#d8a02c', '#d2342f', '#8a2f86', '#2f55b5', '#2f9e8a'), 'x', -138, 138)
    k.decal(rrect(277, 2.2, 0, 0, 0), (0, -12, at(-12)), rainbow, slope)
    atari(k, (-90, 5, at(5)), 8, k.ink('#3a3c40'), slope)
    k.text('ATARI', 7.0, (-66, 5, at(5)), k.ink('#3a3c40'), slope, 'bold')
    k.text('7800', 9.0, (-86, -24, at(-24)), k.ink('#3a3c40'), slope, 'bahn', stretch=1.2)
    k.text('PRO SYSTEM', 4.6, (-46, -24, at(-24)), k.ink('#3a3c40'), slope, 'bold')
    y0 = 48.0
    frame = band(26, 76, black, 1.6, -36, 74)
    k.cut(frame, k.box((-28, y0 - 10, 20), (66, y0 + 14, 100), deep, r=1.4))
    k.box((-27, y0 - 9, 30), (65, y0 + 13, high(y0) - 3), deep)
    for x, name in ((-108, 'POWER'), (-62, 'PAUSE'), (62, 'SELECT'), (108, 'RESET')):
        k.prism([(-92, 33), (-76, 35.4), (-76, 38.6), (-92, 36.4)], x - 17, x + 17, black, (0.8, 0.8), axis='x')
        k.text(name, 2.8, (x, -70.4, high(-70) - 1.4), white, (0, -0.5, 1), 'bold')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(rrect(6, 2, 0.6), (-134, -84, 37.9), m, (0, -0.2, 1), deep=0.3)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(19, y0 + 2, 82), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-36, y0 - 10, high(y0 - 10) + 1.6), (74, y0 - 10, high(y0 - 10) + 1.6)], floor=44),
    }
