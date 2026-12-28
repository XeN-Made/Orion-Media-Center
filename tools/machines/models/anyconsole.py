# ORION Media Center - A console for the systems without a picture of their own.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1300.0, focal=5000.0, look=(0.0, 0.0, 26.0))
LIGHT = dict(size=300.0, rim=1.8, key=1.4, top=1.2, fill=1.6)


def build(k):
    shell = k.plastic('#34373d', rough=0.44, grain=0.4, bevel=0.9)
    dark = k.plastic('#1b1c1f', rough=0.44, grain=0.2, bevel=0.8)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    key = k.plastic('#6b7078', rough=0.42, grain=0.0)
    top = 50.0
    k.box((-124, -92, 1), (124, 92, 20), dark, r=8, round=(0, 3))
    body = k.box((-126, -94, 19), (126, 94, top), shell, r=10, round=(6, 0))
    body = k.cut(body, [k.box((-110 + i * 9.4, 66, top - 3), (-105.4 + i * 9.4, 84, top + 3), deep, r=1) for i in range(24)])
    rise = k.box((-80, 0, top - 4), (80, 54, top + 7), dark, r=9, round=(4, 0))
    k.cut(rise, k.box((-62, 18, 20), (62, 37, top + 12), deep, r=2))
    k.box((-61, 19, 30), (61, 36, top + 1), key)
    for x in (-86, 86):
        k.prism(rrect(44, 17, 7, x, -46), top - 1, top + 3.4, key, (1.6, 0))
    for x in (-34, 34):
        k.box((x - 22, -96, 24), (x + 22, -90, 41), deep, r=4, axis='y')
        k.box((x - 17, -97, 27), (x + 17, -92, 38), dark, r=3, axis='y')
    lamp = {}
    for state, m in (('off', k.ink('#1d2f4a')), ('on', k.light('#5aa8ff', 10.0))):
        lamp[state] = [k.decal(rrect(44, 2.4, 1.2, 0, -46), (0, 0, top + 0.1), m, deep=0.3)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, 27, top + 36), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-80, 18, top + 7), (80, 18, top + 7)], floor=top - 10),
    }
