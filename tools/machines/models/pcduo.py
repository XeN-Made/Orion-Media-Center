# ORION Media Center - The TurboDuo: discs under its lid at the left, cards at the front.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math

from kit import circle, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1300.0, focal=5000.0, look=(0.0, 0.0, 26.0))
LIGHT = dict(size=310.0, rim=2.2, key=1.9, top=1.5, fill=2.0, front=0.9)
CD = (-56.0, 22.0)
HINGE = (0.0, 100.0, 49.0)


def build(k):
    black = k.plastic('#242529', rough=0.46, grain=0.5, bevel=0.8)
    deep = k.plastic('#08080a', rough=0.7, grain=0.0)
    shade = k.plastic('#17181b', rough=0.5, grain=0.2)
    pale = k.ink('#b9bcc2', 0.35)
    top = 48.0

    body = k.box((-130, -112, 1), (130, 104, top), black, r=5, round=(3.4, 2.4))
    # Teeth along both sides, and the step of its front.
    teeth = []
    for s in (-1, 1):
        for i in range(21):
            teeth.append(k.box((s * 130 - 3, -104 + i * 9.6, 5), (s * 130 + 3, -99.6 + i * 9.6, top - 5), deep, r=1))
    body = k.cut(body, teeth)
    body = k.cut(body, k.box((-140, -120, top - 7), (140, -56, top + 4), black))
    well = k.prism(circle(66, *CD, 144), top - 15, top + 6, deep)
    body = k.cut(body, well)
    k.prism(circle(63, *CD, 144), top - 15.4, top - 13.4, shade)
    k.lathe([(15, top - 14), (15, top - 10.6), (7.4, top - 10), (7, top - 6.4), (5.4, top - 5.6),
             (0.1, top - 5.6)], deep, (*CD, 0), 64)
    # The lid over the disc, and the plate beside it.
    lid = k.box((-126, -53, top - 2), (14, 100, top + 4.6), black, r=3, round=(2.0, 0))
    lid = k.cut(lid, k.prism(circle(62, *CD, 144), top - 6, top + 1.4, deep))
    clamp = k.lathe([(16, top - 6.4), (16, top + 1.8), (0.1, top + 1.8)], deep, (*CD, 0), 64)
    words = [k.text('TURBO', 6.2, (-94, 90, top + 4.65), pale, font='AGENCYB.TTF', stretch=1.4),
             k.text('DUO', 7.0, (-58, 90, top + 4.65), pale, font='AGENCYB.TTF', stretch=1.7, slant=0.2)]
    moving = k.group([lid, clamp, *words])
    k.box((16, -53, top - 2), (126, 100, top + 4.6), black, r=3, round=(2.0, 0))
    k.decal(stroke([(22, -38), (120, -38)], 0.8), (0, 0, top + 4.65), deep)
    # Its front ledge: the switch, the mouth for a card, the socket and a round key.
    step = top - 7
    for i in range(3):
        k.decal(stroke([(-74 + i * 16, -78), (-68 + i * 16, -72), (-62 + i * 16, -78)], 0.8), (0, 0, step + 0.05), deep)
    k.box((-124, -114.4, 22), (-104, -106, 33), deep, r=1, axis='y')
    k.box((-122, -116.4, 23.6), (-113, -108, 31.4), black, r=1, axis='y')
    k.box((-92, -113, 26), (-34, -104, 33), deep, r=1.2, axis='y')
    k.lathe([(10.4, -112.6), (10.0, -113.8), (7.8, -114), (7.6, -111)], shade, (-8, 0, 25), 56, 'y')
    k.lathe([(7.7, -112.8), (7.7, -106), (0.1, -106)], deep, (-8, 0, 25), 48, 'y')
    pin = k.metal('#b8bbc0')
    for i in range(8):
        a = math.radians(-90 + i * 300 / 7 - 60)
        k.lathe([(0.6, -113.6), (0.6, -106), (0.1, -106)], pin,
                (-8 + 4.9 * math.cos(a), 0, 25 + 4.9 * math.sin(a)), 10, 'y')
    k.button(104, -84, step - 0.4, 10.4, 3.0, black, round=1.0, dish=0.5)
    k.prism(rrect(16, 7, 1.4, 62, -84), step - 1, step + 2.0, black, (0.8, 0))
    lamp = {}
    for state, m in (('off', k.ink('#143a18')), ('on', k.light('#4dff66', 14.0))):
        lamp[state] = [k.decal(rrect(7, 2.4, 0.8, 30, -84), (0, 0, step + 0.1), m, deep=0.2)]

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.hinge(HINGE, -66 * t))

    def lit():
        closed()
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit}, 'quick': ['closed', 'open'],
        'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*CD, top - 8.6), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
