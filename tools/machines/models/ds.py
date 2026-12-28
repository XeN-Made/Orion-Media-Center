# ORION Media Center - The DS Lite (USG-001), in white.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import rrect
from machines import clam

VIEW, LIGHT = clam.VIEW, clam.LIGHT


def build(k):
    white = k.plastic('#dfe0e4', rough=0.22, coat=0.5, grain=0.0, bevel=0.8)
    matte = k.plastic('#d2d3d8', rough=0.5, grain=0.3, bevel=0.5)
    keys = k.plastic('#e4e5e8', rough=0.35, grain=0.0)
    z, states, port = clam.make(
        k, 133.0, 73.9, 11.0, 9.0, white, matte, matte, dict(x=-49.5, y=11.0, bx=49.5, by=8.0), 'dark',
        ((-30.5, 30.5, 12.0, 57.8), (-30.5, 30.5, -24.0, 21.8)), 'DS', keys)
    ink = k.ink('#8c8f95')
    for y, name in ((-13.5, 'START'), (-20.5, 'SELECT')):
        k.button(42.5, y, z - 0.4, 1.9, 1.3, keys, round=0.3, dish=0.05)
        k.text(name, 1.7, (51.5, y, z + 0.05), ink, font='bahn')
    k.prism(rrect(1.2, 1.2, 0.5, 0, 26.6), z - 0.5, z + 0.1, k.ink('#17181a'))
    return {'states': states, 'quick': ['closed', 'lit'], 'port': port}
