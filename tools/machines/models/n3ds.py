# ORION Media Center - The Nintendo 3DS (CTR-001), in aqua blue.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, rrect
from machines import clam

VIEW, LIGHT = clam.VIEW, clam.LIGHT


def build(k):
    aqua = k.plastic('#137f98', rough=0.3, coat=0.4, grain=0.2, bevel=0.8)
    face = k.plastic('#156f86', rough=0.42, grain=0.5, metal=0.15, bevel=0.5)
    black = k.gloss('#0b0b0d', rough=0.12, bevel=0.4)
    keys = k.plastic('#1b6679', rough=0.35, grain=0.0)
    z, states, port = clam.make(
        k, 134.0, 74.0, 12.0, 9.0, aqua, face, black, dict(x=-49.0, y=-10.0, bx=50.0, by=9.0), 'light',
        ((-38.4, 38.4, 12.5, 58.6), (-30.7, 30.7, -23.5, 22.5)), '3DS', keys)
    ink = k.ink('#c9dfe5')
    # The round pad over the cross.
    k.prism(circle(9.4, -49.0, 12.5, 64), z - 0.4, z + 0.25, k.plastic('#0f5668', 0.5), (0.2, 0))
    k.lathe([(6.8, z), (7.0, z + 1.6), (6.4, z + 2.3), (4.6, z + 2.0), (0.1, z + 1.7)],
            k.plastic('#8d929b', 0.4), (-49.0, 12.5, 0), 64)
    for x, name in ((-17, 'SELECT'), (0, 'HOME'), (17, 'START')):
        k.prism(rrect(15, 4.6, 0.8, x, -29.6), z - 0.4, z + 0.5, keys, (0.3, 0))
        k.text(name, 1.7, (x, -29.6, z + 0.55), ink, font='bahn')
    k.prism(rrect(6.5, 5.4, 1.0, 45.5, -24.0), z - 0.4, z + 0.8, keys, (0.3, 0))
    k.text('POWER', 1.6, (55.0, -24.0, z + 0.05), ink, font='bahn')
    return {'states': states, 'quick': ['closed'], 'port': port}
