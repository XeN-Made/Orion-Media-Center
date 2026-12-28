# ORION Media Center - The Virtual Boy (VUE-001) on its stand.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import along, bend, circle, oval, rrect, superellipse

VIEW = dict(yaw=27.0, pitch=19.0, far=1600.0, focal=5000.0, look=(0.0, 0.0, 112.0))
LIGHT = dict(size=330.0, key=0.9, top=0.8, rim=1.2, front=0.35)
BASE = 118.0


def dip(x):
    """How far its lower edge is raised there: over the nose, and at the sides."""
    a = abs(x)
    nose = 15.0 * max(0.0, 1 - (a / 34.0)) ** 1.3
    return nose + max(0.0, a - 70) * 0.30


def build(k):
    red = k.plastic('#c4161d', rough=0.24, coat=0.35, grain=0.0, bevel=1.0)
    black = k.plastic('#17171a', rough=0.42, grain=0.3, bevel=0.9)
    grey = k.plastic('#55575c', rough=0.42, grain=0.2)

    def ring(rx, front, back, z, power=3.4, follow=0.0):
        """One level of the visor, seen from above."""
        cy, ry = (front + back) / 2, (back - front) / 2
        return [(x, y, z + follow * dip(x)) for x, y in superellipse(rx, ry, power, 0, cy, n=144)]
    k.loft([ring(110, -70, 62, BASE, follow=1.0), ring(112, -73, 62, BASE + 10, follow=0.9),
            ring(112, -73, 62, BASE + 26, follow=0.35), ring(110.5, -71, 62, BASE + 38),
            ring(107, -67, 61, BASE + 52), ring(103, -62, 60, BASE + 61), ring(97, -55, 57, BASE + 67),
            ring(88, -46, 52, BASE + 70), ring(70, -32, 40, BASE + 71.5)], red)
    # A black edge under the red, then the dark body with its rubber behind.
    k.loft([ring(106, -66, 62, BASE - 10, follow=1.0), ring(110.4, -71, 63, BASE - 7, follow=1.0),
            ring(110.8, -71.4, 63, BASE + 0.4, follow=1.0)], black)
    k.loft([ring(88, -44, 70, BASE - 20), ring(96, -50, 72, BASE + 4)], black)
    k.loft([[(x, 50, z) for x, z in rrect(204, 72, 24, 0, BASE + 28)],
            [(x, 78, z) for x, z in rrect(206, 74, 26, 0, BASE + 30)],
            [(x, 90, z) for x, z in rrect(190, 62, 26, 0, BASE + 31)]], black)
    words = k.text('VIRTUAL BOY', 13.0, (-46, 0, BASE + 34), k.ink('#1a0506', 0.3), 'front',
                   'impact.ttf', stretch=0.68, deep=0.1)

    def onto(x, y, z):
        at = z - BASE
        rx = along([(10, 112), (26, 112), (38, 110.5), (52, 107)], at)
        front = along([(10, -73), (26, -73), (38, -71), (52, -67)], at)
        cy, ry = (front + 62) / 2, (62 - front) / 2
        return x, cy - ry * (1 - (abs(x) / rx) ** 3.4) ** (1 / 3.4) - 0.25 + y, z
    bend(k, words, onto, (4, 0))
    # The wheel and the slider on its top.
    k.box((-36, -34, BASE + 69), (36, 10, BASE + 77), red, r=9, round=(4, 0))
    k.box((-26, -31, BASE + 73), (26, 7, BASE + 82), grey, r=7, round=(4, 0))
    k.box((-13, -34, BASE + 79), (13, 10, BASE + 88), k.plastic('#3f4146', 0.42), r=5, round=(3.6, 0))
    for i in range(5):
        k.box((-23 + i * 11.0 - 1, -29, BASE + 81.4), (-23 + i * 11.0 + 1, 5, BASE + 82.8), black, r=0.6)
    oval(k, 'Nintendo', (0, 30, BASE + 71.6), 34, k.ink('#7f0e13', 0.3))
    # Its stand: a hinge, a post, two legs.
    k.box((-34, -26, BASE - 34), (34, 30, BASE - 16), black, r=5, round=(2, 2))
    k.prism(circle(12, 2, BASE - 42, 40), -26, 26, black, (2, 2), axis='x')
    k.lathe([(12, BASE - 40), (9, 74), (13, 70), (13, 56), (0.1, 54)], black, (0, 2, 0), 40)
    for s in (-1, 1):
        k.tube([(s * 3, 0, 64), (s * 44, -34, 40), (s * 106, -80, 5)], 5.6, black)
        k.tube([(s * 3, 6, 64), (s * 34, 40, 40), (s * 88, 84, 5)], 4.8, black)
        k.box((s * 106 - 15, -90, 0), (s * 106 + 15, -70, 9), black, r=6, round=(3, 0))
        k.box((s * 88 - 12, 76, 0), (s * 88 + 12, 92, 8), black, r=6, round=(3, 0))
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 20, BASE + 40), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1)),
    }
