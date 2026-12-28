# ORION Media Center - The first PlayStation (SCPH-5501), its lid hinged at the back.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, mark, rrect

VIEW = dict(yaw=34.0, pitch=33.0, far=1250.0, focal=5000.0, look=(4.0, -4.0, 18.0))
LIGHT = dict(size=290.0)

LID = (0.0, 14.0)  # the middle of its lid
HINGE = (0.0, 84.0, 47.0)


def build(k):
    grey = k.plastic('#b3b1ac', rough=0.5)
    key = k.plastic('#a3a29e', rough=0.42)
    dark = k.plastic('#3a3a3c', rough=0.6)
    deep = k.plastic('#1b1b1d', rough=0.55)
    port_grey = k.plastic('#7f7e7b', rough=0.5)
    black = k.ink('#2c2c2e')

    # The two halves of the shell: a foot, and the body on it.
    foot = k.box((-131, -90, 1.5), (131, 90, 16), grey, r=5, round=(0, 2))
    body = k.box((-133, -92, 14.5), (133, 92, 52), grey, r=6, round=(3.2, 0))
    # Its middle lies lower than its two sides, and the gaps between them.
    cuts = [k.box((-61, -100, 48.6), (61, 100, 60))]
    for x in (-61.0, 61.0):
        cuts.append(k.box((x - 0.8, -100, 20), (x + 0.8, 100, 60)))
    cuts.append(k.prism(circle(72.5, *LID, n=160), 39, 60))
    body = k.cut(body, cuts)
    # Ribs along its sides, for the air.
    for side in (-1, 1):
        ribs = []
        for i in range(25):
            y = -70 + i * 6.3
            ribs.append(k.box((side * 133 - 3.6, y, 8), (side * 133 + 3.6, y + 3.1, 44), r=0.6))
        body = k.cut(body, ribs)
        slots = []
        for i in range(25):
            y = -70 + i * 6.3
            slots.append(k.box((side * 131 - 2.4, y, 5), (side * 131 + 2.4, y + 3.1, 15)))
        foot = k.cut(foot, slots)

    # The well under the lid.
    well = k.lathe([(70.4, 38), (72.2, 38), (72.2, 49.2), (70.4, 49.2)], grey, (*LID, 0), 160)
    ground = k.prism(circle(72.2, *LID, n=160), 36.0, 38.6, dark)
    dish = k.lathe([(63.5, 38.5), (64.6, 38.5), (64.6, 40.2), (63.5, 40.2)], dark, (*LID, 0), 160)
    hub = k.lathe([(15, 38), (15, 41.5), (13.6, 42.6), (7.6, 42.6), (7.2, 45.4), (5.6, 46.2),
                   (0.1, 46.2)], deep, (*LID, 0), 72)
    rail = k.box((-9, LID[1] - 58, 38.5), (9, LID[1] - 20, 39.4), deep, r=2)
    lens = k.button(0, LID[1] - 34, 38.6, 5.2, 2.0, k.gloss('#29304a', rough=0.05))

    # The lid itself.
    lid = k.prism(circle(70.6, *LID, n=192), 49.0, 57.2, grey, (3.4, 0.8), steps=8)
    under = k.prism(circle(66.5, *LID, n=160), 45.5, 49.4, dark)
    clamp = k.lathe([(17, 41.8), (17, 46), (0.1, 46)], deep, (*LID, 0), 72)
    tab = k.box((-7, LID[1] + 66, 47.5), (7, 84, 52), grey, r=1)
    words = [k.text('SONY', 7.0, (0, LID[1] + 38, 57.2), black, font='serif', stretch=1.34),
             k.text('PlayStation', 4.4, (0, LID[1] - 47, 57.2), black, font='centurybold',
                    spacing=0.94)]
    words += mark(k, (0, LID[1] - 34.5, 57.2), 1.0)
    moving = k.group([lid, under, clamp, tab, *words])

    # Its keys.
    for x, y, r, name, ink in ((-97.5, -58, 15.2, 'POWER', '#4fae9d'),
                               (-97.5, -24, 6.9, 'RESET', '#6d6c69'),
                               (97.5, -58, 15.2, 'OPEN', '#5f8fc4')):
        body = k.cut(body, k.prism(circle(r + 0.9, x, y, n=72), 48, 60, dark))
        k.button(x, y, 50.4, r, 2.2 if r > 10 else 2.0, key, round=0.9, dish=0.9 if r > 10 else 0.3)
        k.text(name, 2.3 if r > 10 else 1.7, (x, y, 52.0 if r > 10 else 52.2), k.ink(ink),
               font='sans', stretch=1.45)
    # The light before the power key, in a notch over the front edge.
    body = k.cut(body, k.box((-99.4, -95, 47.2), (-95.6, -79, 56), deep))
    lamp_off = k.box((-98.8, -91.9, 45.8), (-96.2, -80, 51.2), k.gloss('#1f3a22', rough=0.2), r=0.5)
    lamp_on = k.box((-98.8, -91.9, 45.8), (-96.2, -80, 51.2), k.light('#58ff5a', 9.0), r=0.5)

    # The two places for a controller and a memory card.
    for x, number in ((-33.5, '1'), (33.5, '2')):
        body = k.cut(body, k.prism(rrect(47, 23.5, 1.6, x, 29.2), -96, -86.5, port_grey, axis='y'))
        flap = k.box((x - 21.5, -89.4, 32.6), (x + 21.5, -86, 39.2), grey, r=0.5, axis='y')
        k.box((x - 19.8, -90.2, 33.2), (x + 19.8, -89, 34.4), port_grey, axis='y')
        k.text('MEMORY CARD', 2.2, (x, -89.5, 36.7), black, 'front', 'sans', stretch=1.35)
        plug = k.prism(rrect(43, 11.5, 2.2, x, 24.2), -90.4, -86, port_grey, (0.8, 0), axis='y')
        for i in (-1, 0, 1):
            nest = k.prism(rrect(12.2, 6.8, 2.0, x + i * 13.7, 24.2), -91.6, -89, deep, axis='y')
            for j in (-1, 0, 1):
                k.lathe([(1.15, -92.0), (1.15, -89), (0.1, -89)], k.metal('#b9bcc0'),
                        (x + i * 13.7 + j * 3.2, 0, 24.2), 20, 'y')
        k.text(number, 5.0, (x, -92.05, 45.2), black, 'front', 'sans')

    def closed():
        k.pose(moving, k.hinge(HINGE, 0))
        k.show([lamp_on], False)
        k.show([lamp_off], True)

    def move(t):
        closed()
        k.pose(moving, k.hinge(HINGE, -72 * t))

    def lit():
        closed()
        k.show([lamp_on], True)
        k.show([lamp_off], False)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'], 'move': move, 'moving': moving,
        'port': dict(kind='lid', seat=(*LID, 43.5), face=(0, 0, 1), top=(0, 1, 0), into=(0, 0, -1)),
    }
