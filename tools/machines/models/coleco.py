# ORION Media Center - The ColecoVision: two number pads in their holders, a slot under a flap.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, fade_ink, outline, rrect, stroke

VIEW = dict(yaw=33.0, pitch=33.0, far=1600.0, focal=4900.0, look=(0.0, 0.0, 30.0))
LIGHT = dict(size=370.0, rim=2.0, key=1.7, top=1.4, fill=1.9)


def build(k):
    black = k.plastic('#1d1d1f', rough=0.44, grain=0.4, bevel=0.8)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    silver = k.plastic('#c9cbce', rough=0.32, metal=0.35, grain=0.0, bevel=0.3)
    key = k.plastic('#d5d6d8', rough=0.4, grain=0.0)
    white = k.ink('#dfe0e2', 0.35)
    ink = k.ink('#17181a')
    top = 56.0

    body = k.box((-178, -102, 1), (178, 102, top), black, r=5, round=(3.4, 2.6))
    cuts = []
    # The two bays of the controllers at the left, the ribs at the back right.
    for y0 in (8, 58):
        cuts.append(k.box((-170, y0 - 2, top - 7), (-26, y0 + 40, top + 6), black, r=2))
    for i in range(20):
        cuts.append(k.box((-14 + i * 9.4, 76, top - 3), (-9 + i * 9.4, 96, top + 3), deep, r=0.8))
    for i in range(13):
        cuts.append(k.box((-168 + i * 8.0, -44, top - 3), (-163.6 + i * 8.0, -8, top + 3), deep, r=0.8))
    body = k.cut(body, cuts)
    for y0 in (8, 58):
        k.box((-168, y0, top - 6), (-28, y0 + 38, top + 2.4), black, r=4, round=(1.6, 0))
        k.lathe([(15.6, top + 2), (15.0, top + 3.4), (12.4, top + 3.0)], deep, (-146, y0 + 19, 0), 56)
        k.lathe([(5, top), (5, top + 9), (12.4, top + 10), (13, top + 13), (11.4, top + 15), (0.1, top + 14.4)],
                k.plastic('#b9bbbf', 0.36, metal=0.2, grain=0.0), (-146, y0 + 19, 0), 56)
        k.box((-88, y0 + 2, top + 2), (-32, y0 + 36, top + 3.2), deep, r=1.5)
        names = ['1', '4', '7', '*', '2', '5', '8', '0', '3', '6', '9', '#']
        for i in range(12):
            x, y = -80 + (i % 4) * 13.4, y0 + 30 - (i // 4) * 11
            k.box((x - 5, y - 3.8, top + 3), (x + 5, y + 3.8, top + 5.6), key, r=1, round=(0.6, 0))
            k.text(names[i], 3.8, (x, y, top + 5.65), ink, turn=90)
    # The flap over the slot, and the plate with its name.
    k.box((-10, -36, top - 2), (166, 70, top + 1.0), black, r=2, round=(0.6, 0))
    slot = k.box((24, -26, top - 3), (124, 8, top + 5), black, r=3, round=(1.8, 0))
    k.cut(slot, k.box((33, -14, 30), (115, 1, top + 9), deep, r=1))
    k.box((34, -13, top - 6), (114, 0, top + 0.6), key, r=1)
    k.box((24, -34, top + 0.8), (124, -27, top + 1.5), key)
    k.text('CARTRIDGE', 3.0, (74, -30.4, top + 1.6), ink, font='bahn', spacing=1.2)
    for x, name in ((-24, 'OFF ON'), (146, 'RESET')):
        k.box((x - 9, -42, top - 1), (x + 9, -24, top + 1.6), deep, r=1.4)
        k.box((x - 6, -39, top), (x + 6, -28, top + 4.6), black, r=1, round=(0.8, 0))
    # Its front: a band of silver with a name in many colours.
    k.box((-172, -103.4, 24), (172, -100, 44), silver, r=1, axis='y')
    k.box((-168, -103.8, 27.6), (-62, -101, 40.6), k.gloss('#0d0d0f', 0.2), r=1, axis='y')
    rainbow = fade_ink(k, ('#d2342f', '#e08a2c', '#e0c22e', '#3aa35a', '#2f79c4'), 'x', -164, -66)
    k.text('COLECOVISION', 9.0, (-115, -103.9, 34.0), rainbow, 'front', 'bold', stretch=1.12, spacing=1.0)
    k.text('VIDEO GAME SYSTEM', 4.4, (-16, -103.5, 34), ink, 'front', 'bold')
    k.text('EXPANSION MODULE INTERFACE', 3.2, (92, -103.5, 40), ink, 'front', 'bahn')
    k.box((38, -106, 10), (124, -100, 36), black, r=2, axis='y', round=(0, 1))
    k.box((44, -106.6, 14), (118, -103, 31), deep, r=1, axis='y')
    k.text('COLECO', 4.0, (150, -103.5, 29), ink, 'front', 'bold')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(74, -6, top + 34), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(24, -14, top + 5), (124, -14, top + 5)], floor=top - 8),
    }
