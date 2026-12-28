# ORION Media Center - The second Genesis (MK-1631), alone and with the 32X in its slot.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import ellipse, outline, rrect, sega, spline
from models.genesis import nine_pins

VIEW = dict(yaw=33.0, pitch=34.0, far=1200.0, focal=5000.0, look=(0.0, -4.0, 22.0))
LIGHT = dict(size=280.0, rim=2.3, key=2.0, top=1.6, fill=2.0, front=0.5)
SLOT_Y = 34.0


def body(k, at=(0.0, 0.0, 0.0), slot=True):
    """The machine; its parts, and the height of its deck."""
    before = set(k.scene.collection.objects)
    black = k.plastic('#1b1b1e', rough=0.42, grain=0.4, bevel=0.8)
    shine = k.gloss('#0d0d0f', rough=0.16, bevel=0.6)
    deep = k.plastic('#070709', rough=0.7, grain=0.0)
    white = k.ink('#d9dadd', 0.35)
    top = 40.0

    shell = outline([(-110, -92), (-96, -106), (96, -106), (110, -92), (110, 96), (100, 106), (-100, 106),
                     (-110, 96)], [6] * 8, 5)
    k.prism([(x * 0.985, y * 0.985) for x, y in shell], 1.0, 12, black, (0, 2))
    upper = k.prism(shell, 11.5, top, black, (5.0, 0), steps=6)
    fall = spline([(-107.5, 14), (-103, 23), (-88, 30.6), (-66, 37), (-44, top + 0.4)], 7)
    upper = k.cut(upper, k.prism(fall + [(-44, 60), (-130, 60), (-130, 14)], -120, 120, black,
                                 axis='x'))
    ribs = [k.box((-92 + i * 7.4, 91, top - 5), (-88.4 + i * 7.4, 110, top + 3), deep) for i in range(26)]
    upper = k.cut(upper, ribs)
    # The great oval with the slot across it.
    k.prism(ellipse(97, 58, 0, 28, 120), top - 6, top + 2.2, shine, (1.6, 0))
    k.prism(ellipse(92, 53, 0, 28, 120), top - 4, top + 8.0, black, (5.2, 0), steps=6)
    deck = top + 8.0
    if slot:
        bar = k.prism(rrect(140, 25, 11, 0, SLOT_Y), deck - 5, deck + 4.0, black, (2.0, 0))
        mouth = k.box((-61, SLOT_Y - 8, 20), (61, SLOT_Y + 8.5, deck + 8), deep, r=2)
        k.cut(bar, mouth)
        for a, b in ((-60.5, -0.4), (0.4, 60.5)):
            k.box((a, SLOT_Y - 7.6, deck - 2), (b, SLOT_Y + 8.1, deck + 1.0),
                  k.plastic('#232327', 0.4, grain=0.0), r=0.8)
        plate = rrect(60, 9.4, 4.4, 0, 63.5)
        k.decal(plate, (0, 0, deck + 0.12), k.plastic('#8e9095', 0.35), deep=0.2)
        k.text('GENESIS', 6.4, (0, 63.5, deck + 0.4), k.ink('#121214'), font='impact.ttf', stretch=1.4,
               slant=0.12)
    # Its name on a plate, and the two long keys in their bed.
    k.decal(outline([(-21, -44), (21, -44), (23, -31), (-23, -31)], 1.5, 4), (0, 0, top - 0.1), shine,
            deep=0.5)
    sega(k, (0, -37.4, top + 0.5), 6.2, white)
    slope = (0, -0.30, 1)
    for x in (-42, 42):
        k.decal(rrect(38, 10.5, 5.0), (x, -63.5, top - 2.6), black, slope, deep=1.6)
    k.text('POWER', 2.6, (-42, -63.5, top - 0.75), white, slope, 'bahn')
    k.text('RESET', 2.6, (42, -63.5, top - 0.75), white, slope, 'bahn')
    lamp = {}
    for state, m in (('off', k.ink('#4a1010')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [k.decal(rrect(1.1, 7.0, 0.4, x), (0, -63.5, top - 2.1), m, slope, deep=0.25)
                       for x in (-3, 0, 3)]
    k.box((-37, -107.4, 14), (37, -98, 28.6), shine, r=3, axis='y')
    for x in (-18, 18):
        nine_pins(k, x, 21.4, -107.4, black)
    parts = [o for o in k.scene.collection.objects if o not in before]
    for part in parts:
        k.move(part, at)
    return parts, deck + at[2], lamp


def build(k):
    parts, deck, lamp = body(k)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, SLOT_Y, deck + 24), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(-70, SLOT_Y - 8, deck + 4), (70, SLOT_Y - 8, deck + 4)],
                     floor=deck - 14),
    }
