# ORION Media Center - The Vectrex: its own screen, upright in a black case.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, inset, outline, rrect, screen_states, stroke, superellipse

VIEW = dict(yaw=25.0, pitch=14.0, far=1900.0, focal=4600.0, look=(0.0, 0.0, 178.0))
LIGHT = dict(size=400.0, key=1.7, top=1.3, rim=2.0, fill=2.0, front=1.0)


def build(k):
    black = k.plastic('#1d1d1f', rough=0.44, grain=0.5, bevel=1.0)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    pale = k.ink('#b9bcc2', 0.35)
    y = -140.0

    # The case: a tall front frame, and behind it the body that narrows.
    k.loft([[(x, -110, z) for x, z in rrect(236, 262, 6, 0, 226)], [(x, 40, z) for x, z in rrect(230, 256, 8, 0, 224)],
            [(x, 118, z) for x, z in rrect(170, 180, 16, 0, 200)]], black)
    front = k.prism(rrect(240, 268, 6, 0, 224), -100, y, black, (3, 0), axis='y')
    opening = rrect(204, 216, 8, 0, 214)
    front = k.cut(front, k.prism(opening, y - 5, -104, black, axis='y'))
    # The frame falls back to the screen.
    k.loft([[(x, y + 1, z) for x, z in rrect(204, 216, 8, 0, 214)], [(x, y + 34, z) for x, z in rrect(168, 200, 12, 0, 214)]],
           black, caps=False)
    k.prism(rrect(172, 204, 12, 0, 214), y + 40, y + 33.5, black, axis='y')

    def bulge(grow, at):
        return [(x, at, 214 + z) for x, z in superellipse(74 * grow, 92 * grow, 7, n=120)]
    off, on = k.gloss('#5b5f58', 0.1, bevel=0.0), k.light('#b9d8ff', 1.3)
    glass = {}
    for state, m in (('off', off), ('on', on)):
        glass[state] = [k.loft([bulge(1.0, y + 34), bulge(1.0, y + 32), bulge(0.8, y + 29.4), bulge(0.5, y + 27.4),
                                bulge(0.1, y + 26.6)], m)]
    k.decal(stroke(superellipse(76, 94, 7, n=120), 3, True), (0, y + 33.0, 214), deep, 'front', deep=0.5)
    # The band over it with its name, the hood on top.
    k.box((-118, y - 0.8, 336), (118, y + 4, 346), k.gloss('#0e0e10', 0.2), axis='y')
    k.text('VECTREX', 7.6, (-90, y - 0.9, 341), pale, 'front', 'bold', stretch=1.05)
    for z in (338.6, 341, 343.4):
        k.box((-58, y - 1.0, z - 0.4), (112, y, z + 0.4), pale, axis='y')
    k.loft([[(x, y0, 357) for x, y0 in rrect(240, 150, 6, 0, -65)], [(x, y0, 366) for x, y0 in rrect(236, 146, 8, 0, -64)],
            [(x, y0, 382) for x, y0 in rrect(212, 116, 10, 0, -52)]], black)
    # Below it the place of the controller, between two feet.
    for s in (-1, 1):
        side = [(-138, 0), (90, 0), (96, 100), (-138, 100), (-140, 20)]
        k.prism(outline(side, 4, 4), min(s * 104, s * 119), max(s * 104, s * 119), black, (2, 2), axis='x')
    k.box((-104, -96, 6), (104, 90, 96), k.plastic('#121214', 0.5, grain=0.3))
    k.box((117, -112, 52), (120.4, -8, 80), k.plastic('#2a2b2e', 0.42, grain=0.0), r=2, axis='x', round=(0.6, 0))
    k.box((119, -106, 57), (121, -14, 75), deep, r=1, axis='x')
    k.box((-104, -138, 2), (104, -92, 8), black)
    for i in range(11):
        k.box((-52 + i * 6, -97.2, 24), (-48.6 + i * 6, -94, 78), deep, axis='y')
    for x in (34, 62):
        k.lathe([(11, -98), (10, -113), (8.6, -114), (0.1, -113)], black, (x, 0, 50), 48, 'y')
        for a in range(0, 360, 20):
            pass
    k.text('RESET', 3, (34, -96.4, 32), pale, 'front', 'bahn')
    k.text('OFF/ON VOLUME', 3, (66, -96.4, 32), pale, 'front', 'bahn')
    states = screen_states(k, {'off': glass['off'], 'on': glass['on']})
    return {
        'states': states, 'quick': ['closed'],
        'port': dict(kind='side', seat=(70, -60, 66), face=(0, 0, 1), top=(0, 1, 0), into=(-1, 0, 0),
                     edge=[(121, -112, 75), (121, -8, 75)],
                     screen=[(-68, y + 31, 300), (68, y + 31, 300), (68, y + 31, 128), (-68, y + 31, 128)]),
    }
