# ORION Media Center - A personal computer of the early nineties with its screen.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, screen_states, stroke, superellipse

VIEW = dict(yaw=28.0, pitch=18.0, far=2600.0, focal=4300.0, look=(0.0, 0.0, 214.0))
LIGHT = dict(size=520.0, key=0.95, top=0.8, front=0.3)


def build(k):
    beige = k.plastic('#c6c0ae', rough=0.52, grain=0.4, bevel=1.4)
    pale = k.plastic('#d3cebf', rough=0.5, grain=0.2, bevel=1.0)
    shade = k.plastic('#a39d8c', rough=0.5, grain=0.0)
    deep = k.plastic('#0f0e0c', rough=0.7, grain=0.0)
    ink = k.ink('#3b382f', 0.45)
    y = -200.0

    # The case lies flat, the screen stands on it.
    k.box((-212, y, 6), (212, 200, 146), beige, r=5, axis='z', round=(4, 2))
    k.box((-214, y - 5, 4), (214, y + 4, 148), pale, r=6, axis='y', round=(0, 3))
    for x in (-180, 180):
        k.box((x - 20, -160, 0), (x + 20, -120, 7), deep, r=6)
    for i in range(12):
        k.box((-196 + i * 8, y - 5.6, 22), (-192 + i * 8, y - 4, 96), shade, r=1.4, axis='y')
    # The large drive above, the small one below it.
    k.box((38, y - 7.4, 88), (200, y - 3, 134), beige, r=2, axis='y', round=(0, 1.4))
    k.box((50, y - 8, 108), (188, y - 5, 112), deep, r=1, axis='y')
    k.box((108, y - 13, 104), (130, y - 5, 117), shade, r=1.4, axis='y')
    k.box((70, y - 7.4, 36), (176, y - 3, 66), beige, r=2, axis='y', round=(0, 1.4))
    k.box((76, y - 8.2, 51), (170, y - 5, 55.4), deep, r=0.8, axis='y')
    k.box((150, y - 9.6, 40), (166, y - 5, 46), shade, r=1, axis='y')
    k.text('PERSONAL COMPUTER', 6.4, (-48, y - 5.4, 126), ink, 'front', 'bold')
    k.text('486', 13, (-60, y - 5.4, 106), ink, 'front', 'black')
    k.lathe([(9, y - 4), (9, y - 9), (7.6, y - 10), (0.1, y - 9.4)], shade, (6, 0, 34), 48, 'y')
    lamp = {}
    for state, a, b in (('off', '#1b3a1c', '#4a1414'), ('on', None, None)):
        lamp[state] = [k.decal(rrect(9, 4, 1), (-18, y - 5.3, 40), k.ink(a) if a else k.light('#4dff66', 9.0), 'front', deep=0.4),
                       k.decal(rrect(9, 4, 1), (-18, y - 5.3, 28), k.ink(b) if b else k.light('#ffb428', 9.0), 'front', deep=0.4)]
    # The screen: a foot that turns, a deep case, bulging glass.
    k.lathe([(96, 146), (92, 156), (60, 166), (0.1, 168)], pale, (0, -20, 0), 80)
    z0 = 312.0
    k.loft([[(x, -186, z) for x, z in rrect(352, 288, 14, 0, z0)], [(x, -60, z) for x, z in rrect(344, 280, 18, 0, z0)],
            [(x, 90, z) for x, z in rrect(240, 200, 24, 0, z0 - 8)], [(x, 170, z) for x, z in rrect(200, 170, 24, 0, z0 - 12)]], beige)
    front = k.prism(rrect(364, 300, 16, 0, z0), -182, -204, pale, (6, 0), axis='y')
    front = k.cut(front, k.prism(superellipse(144, 109, 9, 0, z0 + 12, n=120), -230, -184, pale, axis='y'))
    k.loft([[(x, -199.6, z) for x, z in superellipse(144.4, 109.4, 9, 0, z0 + 12, n=120)],
            [(x, -188, z) for x, z in superellipse(136, 102, 8, 0, z0 + 12, n=120)]], shade, caps=False)

    def bulge(grow, at):
        return [(x, at, z) for x, z in superellipse(137 * grow, 103 * grow, 7, 0, z0 + 12, n=120)]
    glass = {}
    for state, m in (('off', k.gloss('#2b2f2f', 0.08, bevel=0.0)), ('on', k.light('#7fb4ff', 1.2))):
        glass[state] = [k.loft([bulge(1.0, -186), bulge(1.0, -188), bulge(0.8, -191.6), bulge(0.5, -194), bulge(0.1, -195)], m)]
    for i in range(5):
        k.box((104 + i * 13, -205.4, z0 - 141), (112 + i * 13, -202, z0 - 134), shade, r=1, axis='y')
    k.text('SUPER VGA', 6.0, (-140, -204.2, z0 - 137), ink, 'front', 'bold')
    states = screen_states(k, {'off': glass['off'] + lamp['off'], 'on': glass['on'] + lamp['on']})
    return {
        'states': states, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(123, y + 46, 53.2), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(70, y - 7.4, 55.4), (176, y - 7.4, 55.4)],
                     screen=[(-134, -192, z0 + 112), (134, -192, z0 + 112), (134, -192, z0 - 88), (-134, -192, z0 - 88)]),
    }
