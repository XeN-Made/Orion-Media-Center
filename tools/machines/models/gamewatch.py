# ORION Media Center - A Game & Watch with two screens.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import S, circle, rrect, screen_states, stroke
from machines import clam

VIEW, LIGHT = dict(clam.VIEW, focal=7200.0, look=(0.0, 20.0, 30.0)), clam.LIGHT


def build(k):
    orange = k.plastic('#c9622b', rough=0.36, grain=0.0, bevel=0.8)
    steel = k.metal('#c9ccd0', rough=0.36)
    keys = k.plastic('#b5b7ba', rough=0.4, grain=0.0)
    z, states, port = clam.make(
        k, 112.0, 66.0, 8.0, 7.0, orange, steel, steel, dict(x=-43.0, y=-10.0, bx=43.0, by=-12.0), 'dark',
        ((-29.0, 29.0, 14.0, 52.0), (-29.0, 29.0, -24.0, 14.0)), '', keys, off='#a9b19c', on='#d9e6cd', small=True)
    ink = k.ink('#8a2f1f')
    k.text('GAME & WATCH', 3.4, (0, 18.8, z + 0.05), ink, font='bold')
    k.text('MULTI SCREEN', 2.4, (0, -28.6, z + 0.05), ink, font='bahn')
    return {'states': states, 'quick': ['closed'], 'port': port}
