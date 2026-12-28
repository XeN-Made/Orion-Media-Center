# ORION Media Center - The Wii U (WUP-101), a slot over a flap in its black front.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import oval, power_sign, rrect, stroke

VIEW = dict(yaw=37.0, pitch=28.0, far=1350.0, focal=5000.0, look=(0.0, 2.0, 18.0))
LIGHT = dict(size=290.0, rim=1.8, key=1.4, top=1.1, fill=1.5, front=1.0)


def build(k):
    black = k.gloss('#0c0c0e', rough=0.09, bevel=1.0)
    top_black = k.gloss('#111114', rough=0.16, bevel=0.5)
    hole = k.plastic('#030304', rough=0.7, grain=0.0)
    grey = k.ink('#8b8f96')
    dim = k.ink('#2f3136', rough=0.4)

    outline = rrect(172, 45, 15, 0, 23.5, 14)
    body = k.prism(outline, 134, -134, black, (2.6, 2.6), axis='y')
    body = k.cut(body, [k.box((-72.6, -140, 45.2), (-72.0, 140, 50), hole),
                        k.box((72.0, -140, 45.2), (72.6, 140, 50), hole),
                        k.box((-80, 127.4, 45.2), (80, 128, 50), hole),
                        k.box((-90, -121.2, -5), (90, -120.6, 50), hole),
                        k.box((-52, -140, 31.0), (71, -120, 34.6), hole, r=1.6, axis='y')])
    k.box((-71.9, -120.4, 45.4), (71.9, 127.2, 46.25), top_black, r=0.6)
    for x in (-60, 60):
        for y in (-110, 110):
            k.prism(rrect(16, 16, 6, x, y), 0, 2.5, hole)

    # The flap over its sockets, two keys and their lights.
    k.decal(stroke(rrect(112, 14.5, 1.4, 3, 18), 0.45, True), (0, -134.05, 0), dim, 'front')
    k.box((-51, -134.4, 11.8), (57, -133, 24.4), black, r=1.2, axis='y')
    for z in (33.4, 15.6):
        k.lathe([(4.7, -134.1), (4.7, -134.8), (4.1, -135.2), (0.1, -135.2)], top_black,
                (-69.5, 0, z), 48, 'y')
        k.lathe([(5.5, -134.15), (5.0, -134.15)], dim, (-69.5, 0, z), 48, 'y')
    k.decal([(-1.8, 0), (1.8, 0), (0, 2.0)], (-69.5, -135.25, 33.2), grey, 'front')
    k.decal(rrect(3.6, 0.7, 0, 0, -1.3), (-69.5, -135.25, 33.2), grey, 'front')
    power_sign(k, (-69.5, -135.25, 15.4), 1.6, grey, 'front')
    lamp = {'off': [k.decal(rrect(2.4, 2.4, 1.1), (-59.5, -134.1, 15.6), k.ink('#4a1218', 0.2),
                            'front')],
            'on': [k.decal(rrect(2.6, 2.6, 1.2), (-59.5, -134.1, 15.6), k.light('#3fb4ff', 14.0),
                           'front', deep=0.3)]}
    k.text('Wii', 6.0, (63.0, -134.05, 11.4), grey, 'front', 'GILB____.TTF')
    k.decal(rrect(6.6, 6.6, 1.4), (73.4, -134.05, 11.2), grey, 'front')
    k.text('U', 4.6, (73.4, -134.25, 11.2), hole, 'front', 'GILB____.TTF')

    # The slits on its top and in its rounded side.
    oval(k, 'Nintendo', (-52, 114, 46.27), 26, k.ink('#3a3c42', 0.3))
    for row in range(2):
        for col in range(6):
            x, y = 57 + row * 6.0, 2 + col * 11.4 + row * 1.5
            k.decal([(-2.1, -4.6), (2.1, -3.6), (2.1, 4.6), (-2.1, 3.6)], (x, y, 46.27), hole)
    vents = []
    for first, count in ((-62, 7), (28, 11)):
        for col in range(count):
            for row in range(5):
                y, z = first + col * 5.6, 13.0 + row * 4.4
                vents.append(k.box((83.5, y, z), (87.5, y + 3.9, z + 2.9)))
    k.cut(body, vents)
    k.box((82.6, -70, 10), (83.4, 96, 36), hole)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(9.5, -66, 32.8), face=(0, 0, 1), top=(0, 1, 0),
                     into=(0, 1, 0), edge=[(-52, -134.4, 34.6), (71, -134.4, 34.6)]),
    }
