# ORION Media Center - The Master System (MK-3000): black with a red panel.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import outline, rrect, sega, stroke
from models.genesis import nine_pins

VIEW = dict(yaw=32.0, pitch=32.0, far=1500.0, focal=4900.0, look=(0.0, -2.0, 26.0))
LIGHT = dict(size=360.0, rim=2.2, key=1.0, top=1.7, fill=1.5)


def build(k):
    black = k.plastic('#1c1c1f', rough=0.44, grain=0.4, bevel=0.8)
    shade = k.plastic('#2c2d31', rough=0.44, grain=0.4, bevel=0.8)
    shine = k.gloss('#0d0d0f', rough=0.2, bevel=0.5)
    deep = k.plastic('#070709', rough=0.7, grain=0.0)
    red = k.plastic('#b3231f', rough=0.34, grain=0.0, bevel=0.3)
    white = k.ink('#dcdde0', 0.35)
    ink = k.ink('#121214')
    top = 62.0

    k.box((-180, -82, 1), (180, 84, 21), black, r=4, round=(0, 3))
    k.box((-177, -79, 20), (177, 81, 22.5), deep, r=3)
    # The upper half falls away to both ends and to the front.
    k.loft([[(-182, -83, 22), (182, -83, 22), (182, 85, 22), (-182, 85, 22)],
            [(-182, -83, 33), (182, -83, 33), (182, 85, 33), (-182, 85, 33)],
            [(-112, -60, top), (112, -60, top), (112, 82, top), (-112, 82, top)]], black)
    for s in (-1, 1):  # the paler facets at its ends
        k.loft([[(s * 181, -76, 34.2), (s * 181, 80, 34.2), (s * 114.5, 78, top + 0.15),
                 (s * 114.5, -56, top + 0.15)],
                [(s * 181, -76, 33.6), (s * 181, 80, 33.6), (s * 114.5, 78, top - 0.6),
                 (s * 114.5, -56, top - 0.6)]], shade)

    # The red panel, its signs, and the slot behind it.
    x0, x1 = -14.0, 106.0
    k.box((x0, -50, top - 2), (x1, 33, top + 1.0), red, r=1.5, round=(0.4, 0))
    on = top + 1.05
    k.decal([(8, -27), (8, -5), (36, -16)], (0, 0, on), ink)
    k.decal(stroke([(8, -27), (8, -5), (36, -16)], 0.7, True), (0, 0, on + 0.1), white)
    for x, y, w, h in ((18, 2, 20, 7), (50, 2, 20, 7), (18, -38, 20, 7), (50, -38, 20, 7)):
        k.decal(rrect(w, h, 0.8, x, y), (0, 0, on), k.ink('#d9b9a4'))
        k.decal(stroke(rrect(w, h, 0.8, x, y), 0.7, True), (0, 0, on + 0.1), ink)
    k.decal(rrect(24, 11, 1, 86, -17), (0, 0, on), ink)
    for line in ([(36, -16), (74, -16)], [(28, 2), (40, 2)], [(28, -38), (40, -38)],
                 [(86, -11), (86, 2), (60, 2)]):
        k.decal(stroke(line, 0.7), (0, 0, on), ink)
    k.decal(rrect(112, 9, 0.8, 46, 25.5), (0, 0, on), ink)
    k.text('CARTRIDGE', 3.0, (46, 25.5, on + 0.12), white, font='bahn', spacing=1.3)
    k.decal(rrect(112, 13, 0.8, 46, 13), (0, 0, on), ink)
    for x, name in ((14, 'RESET'), (76, 'PAUSE')):
        k.box((x - 20, 9, top), (x + 20, 17, top + 2.6), black, r=1, round=(0.6, 0))
        k.text(name, 2.3, (x, 13, top + 2.66), white, font='bahn')
    slot_y = 58.0
    raised = k.box((x0 - 4, 40, top - 6), (x1 + 4, 76, top + 5.6), black, r=2, round=(1.4, 0))
    k.cut(raised, k.box((x0 + 6, slot_y - 6, 30), (x1 - 6, slot_y + 6.5, top + 9), deep, r=1))
    for a, b in ((x0 + 6.4, 45.6), (46.4, x1 - 6.4)):
        k.box((a, slot_y - 5.6, top), (b, slot_y + 6.1, top + 3.4), k.plastic('#2a2b2f', 0.4), r=0.8)

    # Its names, on the wide black left of the panel.
    sega(k, (-92, 62, top + 0.05), 7.4, white)
    k.text('MASTER SYSTEM', 5.4, (-73, 62, top + 0.05), white, font='bahn', align='LEFT', stretch=0.86)
    k.text('Power Base', 3.6, (-60, 53.6, top + 0.05), white, font='sans', align='LEFT')
    # The front: a red light, two sockets, and the slit for a card.
    lean = (0, -1.0, 0.0)
    k.decal(rrect(24, 5.4, 0.8), (-146, -83.05, 27.6), red, 'front')
    k.text('POWER', 2.6, (-146, -83.2, 27.6), white, 'front', 'bahn')
    lamp = {}
    for state, m in (('off', k.ink('#521312')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [k.decal(rrect(7, 3, 0.6), (-126, -83.1, 27.6), m, 'front', deep=0.2)]
    k.box((-34, -84, 9), (36, -78, 31), shine, r=2, axis='y')
    for x in (-16, 18):
        nine_pins(k, x, 20, -84, black)
    k.box((66, -83.6, 14), (122, -76, 33.6), deep, r=1, axis='y')
    k.box((63, -83.6, 9), (125, -78, 14.6), shine, r=1, axis='y')
    k.text('SEGA CARD', 2.8, (148, -83.1, 27.6), white, 'front', 'bahn')

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(46, slot_y, top + 22), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(x0, slot_y - 6, top + 5.6), (x1, slot_y - 6, top + 5.6)],
                     floor=top - 10),
    }
