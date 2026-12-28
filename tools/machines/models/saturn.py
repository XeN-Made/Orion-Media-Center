# ORION Media Center - The first Saturn (MK-80000), a lid with a ridge, black all over.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import bend, circle, ellipse, outline, rrect, sega, stroke

VIEW = dict(yaw=35.0, pitch=33.0, far=1500.0, focal=5000.0, look=(0.0, 0.0, 34.0))
LIGHT = dict(size=310.0, rim=2.3, key=2.3, top=1.9, fill=2.2, front=0.4)

HINGE = (0.0, 72.0, 66.0)
MIDDLE = (0.0, 8.0)


def deck(x, y):
    """Its top: level behind, rolling down at the front."""
    t = max(0.0, (-58.0 - y) / 57.0)
    return 66.0 - 13.0 * t * t


def build(k):
    black = k.plastic('#202124', rough=0.42, grain=0.5, bevel=1.2)
    gloss = k.gloss('#0e0f11', rough=0.12, bevel=1.2)
    dark = k.plastic('#0b0b0d', rough=0.5, grain=0.0)
    line = k.ink('#060607')
    white = k.ink('#cfd2d7', rough=0.35)
    grey = k.ink('#777a80')

    k.prism(rrect(240, 208, 14), 0, 16, dark, (0, 1.0))
    body = k.prism(rrect(260, 230, 15, n=12), 11, 66, black, (4.0, 5.0), steps=6)
    body = bend(k, body, lambda x, y, z: (x, y, z - 66 + deck(x, y)), (0, 8.0), above=58)
    body = k.cut(body, [k.box((-140, -140, 35.2), (140, 140, 35.8), line)])

    # The glossy band that carries the keys, in front of the lid.
    band = [(-101, -58), (-88, -92), (-60, -99), (0, -101), (60, -99), (88, -92), (101, -58),
            (76, -50), (-76, -50)]
    strip = k.prism(outline(band, [4, 14, 30, 60, 30, 14, 4, 6, 6]), 60, 66.4, gloss, (0.6, 0))
    bend(k, strip, lambda x, y, z: (x, y, z - 66 + deck(x, y)), (0, 5.0), above=50)

    # The lid, wide behind and narrow in front.
    shape = outline([(-60, -55), (60, -55), (77, -8), (85, 40), (83, 70), (-83, 70), (-85, 40),
                     (-77, -8)], [16, 16, 60, 40, 10, 10, 40, 60], 10)
    seam = [(x * 1.012, (y - 8) * 1.012 + 8) for x, y in shape]
    body = k.cut(body, k.prism(seam, 44, 90, dark))
    lid = k.prism(shape, 58, 68.5, gloss, (3.4, 0), steps=6)

    def swell(x, y, z):
        up = 2.6 * max(0.0, 1 - (x / 95.0) ** 2) * max(0.0, 1 - ((y - 10) / 78.0) ** 2)
        ridge = 1.7 * math.exp(-((y - 30.0) / 2.4) ** 2) if abs(x) < 72 else 0.0
        return (x, y, z + up - ridge)
    bend(k, lid, swell, (9.0, 3.0), above=67)
    under = k.prism([(x * 0.93, (y - 8) * 0.93 + 8) for x, y in shape], 53, 58.4, dark)
    clamp = k.lathe([(15, 51), (15, 54), (0.1, 54)], black, (*MIDDLE, 0), 64)
    top = 71.45
    tilt = (0, 0.012, 1)
    words = sega(k, (-31.5, -2, top - 0.2), 6.6, white, tilt)
    words.append(k.text('SATURN', 6.6, (17, -2, top - 0.2), white, tilt, 'framd.ttf', stretch=1.12,
                        spacing=1.0))
    globe = [(p[0], p[1]) for p in ellipse(6.6, 6.0, n=48)]
    words.append(k.decal(globe, (0, 46, top - 0.55), grey, tilt))
    ring = [ellipse(11.6, 4.0, n=64), ellipse(9.4, 2.7, n=64)]
    words.append(k.decal(ring, (0, 46, top - 0.35), white, tilt, turn=-14, deep=0.12))
    for i in range(3):
        words.append(k.decal([(-1.2, -2.2), (0.8, -2.2), (1.9, 2.2), (-0.1, 2.2)],
                             (-9 + i * 9, -40, 69.6), line, (0, -0.06, 1)))
    moving = k.group([lid, under, clamp, *words])

    # The well under the lid.
    k.prism([(x * 1.01, (y - 8) * 1.01 + 8) for x, y in shape], 42, 45, dark)
    k.lathe([(62.5, 44.5), (64, 44.5), (64, 47.4), (62.5, 47.4)], black, (*MIDDLE, 0), 120)
    k.lathe([(15, 44), (15, 47.4), (13.4, 48.6), (7.4, 48.6), (7.0, 51.2), (5.4, 52), (0.1, 52)],
            black, (*MIDDLE, 0), 72)
    k.box((-8, MIDDLE[1] - 58, 44.6), (8, MIDDLE[1] - 20, 46.2), black, r=2)
    k.lathe([(4.6, 45.5), (4.6, 47.6), (0.1, 48.2)], k.gloss('#27304c', 0.05),
            (0, MIDDLE[1] - 36, 0), 48)

    # The place for cartridges behind it.
    body = k.cut(body, k.prism(rrect(152, 21, 4, 0, 90), 62.5, 80, dark))
    k.prism(rrect(108, 12, 1.5, 0, 90), 60, 65.0, black, 0.8)
    for x in (-64, 64):
        k.prism(rrect(13, 15, 2, x, 90), 60, 65.2, gloss, 0.8)
    k.text('CARTRIDGE SLOT', 2.8, (0, 90, 65.05), line, font='sans')
    for s in (-1, 1):
        k.decal(stroke([(s * 129, 34), (s * 100, 34), (s * 88, 114)], 0.5), (0, 0, 66.03), line)

    # Its keys and what stands beside them.
    z1 = deck(0, -78) + 0.5
    lean = (0, -0.16, 1)
    for x, turn in ((-79, 6), (80, -6)):
        k.prism([(x + a, -79 + b) for a, b in outline([(-14, -5.6), (14, -5.6), (14, 5.6), (-14, 5.6)],
                                                      5.5)], 60, z1 + 1.6, black, (1.2, 0))
    k.prism(rrect(42, 9.5, 2, 0, -91), 55, deck(0, -91) + 1.5, black, (1.0, 0))
    k.decal([(-2.2, -0.2), (2.2, -0.2), (0, 2.0)], (0, -91, deck(0, -91) + 1.55), line, (0, -0.2, 1))
    k.text('POWER', 2.5, (-51, -79.5, z1 + 0.05), white, lean, 'italic', spacing=1.5)
    k.text('ACCESS', 2.5, (44, -79.5, z1 + 0.05), white, lean, 'italic', spacing=1.5)
    k.text('RESET', 1.9, (80, -79, z1 + 1.65), grey, lean, 'italic')
    lamp = {'off': [k.decal(rrect(5, 1.6, 0.7), (-29, -79.5, z1 + 0.05), k.ink('#20361f'), lean)],
            'on': [k.decal(rrect(5.4, 2.0, 0.8), (-29, -79.5, z1 + 0.1), k.light('#53ff57', 12.0),
                           lean, deep=0.3)]}
    sega(k, (-108, -101, deck(0, -101) + 0.3), 6.0, white, (0, -0.32, 1))

    # The front: a panel with two sockets, lines down to the corners.
    k.prism([(-52, 14), (52, 14), (56, 34.6), (-56, 34.6)], -113, -116.4, black, (0.8, 0), axis='y')
    for x in (-25, 25):
        k.prism(rrect(29, 9.6, 1.6, x, 24.5), -116.9, -114, gloss, axis='y')
        k.prism(rrect(24, 6.0, 1.0, x, 24.8), -117.1, -114, dark, axis='y')
        for i in range(8):
            k.box((x - 9.6 + i * 2.6, -117.4, 23.0), (x - 8.6 + i * 2.6, -115, 26.4),
                  k.metal('#8d9197'))
    for s in (-1, 1):
        k.decal(stroke([(s * 128, 34), (s * 112, 34), (s * 80, 20), (s * 56, 20)], 0.6),
                (0, -115.05, 0), line, 'front')
    slots = []
    for y0 in (22, 50, 78):
        for i in range(4):
            slots.append(k.box((127, y0 + i * 5.4, 43), (133, y0 + 3.0 + i * 5.4, 57), dark, r=0.5))
    k.cut(body, slots)

    def show(on):
        k.show(lamp['on'], on)
        k.show(lamp['off'], not on)

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        show(False)

    def move(t):
        k.pose(moving, k.hinge(HINGE, -66 * t))
        show(False)

    def lit():
        closed()
        show(True)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*MIDDLE, 49.4), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 0, -1)),
    }
