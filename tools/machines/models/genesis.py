# ORION Media Center - The first Genesis (MK-1601): a round deck with the cartridge slot.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, outline, rrect, sega, spline

VIEW = dict(yaw=33.0, pitch=33.0, far=1300.0, focal=5000.0, look=(2.0, -2.0, 24.0))
LIGHT = dict(size=310.0, rim=2.3, key=2.0, top=1.6, fill=2.0, front=0.4)


def nine_pins(k, x, z, y, black):
    """The place for a controller: a shield with nine pins."""
    shape = outline([(x - 11.4, z + 4.4), (x - 9.6, z - 4.4), (x + 9.6, z - 4.4), (x + 11.4, z + 4.4)],
                    1.4, 4)
    k.prism(shape, y + 4, y - 0.8, black, axis='y')
    k.prism([(x + (a - x) * 0.86, z + (b - z) * 0.74) for a, b in shape], y - 0.6, y - 1.0,
            k.plastic('#050506', 0.6, grain=0.0), axis='y')
    pin = k.metal('#b8bbc0')
    for row, count in ((1.5, 5), (-1.5, 4)):
        for i in range(count):
            k.lathe([(0.75, y - 1.3), (0.75, y), (0.1, y)], pin,
                    (x + (i - (count - 1) / 2) * 3.1, 0, z + row), 12, 'y')


def build(k):
    black = k.plastic('#1d1d20', rough=0.46, grain=0.5, bevel=0.8)
    shine = k.gloss('#0e0e10', rough=0.14, bevel=0.6)
    deep = k.plastic('#08080a', rough=0.7, grain=0.0)
    white = k.ink('#dfe0e2', 0.35)
    line = k.ink('#0a0a0b')
    top = 47.0

    shell = [(-140, -100), (122, -100), (140, -82), (140, 90), (124, 106), (-128, 106), (-140, 94)]
    side = outline(shell, [7, 7, 7, 7, 7, 7, 7], 5)
    lower = k.prism(side, 1.5, 20, black, (0, 3))
    k.prism([(x * 0.985, y * 0.985) for x, y in side], 19, 21.5, deep)
    upper = k.prism(side, 21, top, black, (3.4, 0))
    # The front falls away, and the parts of it that carry the sockets.
    fall = spline([(-101, 27), (-97, 36), (-86, 43), (-70, 46.4), (-52, top + 0.6)], 6)
    wedge = k.prism(fall + [(-52, 70), (-120, 70), (-120, 27)], -150, 150, black, axis='x')
    upper = k.cut(upper, wedge)
    # The deck: a round plate raised in two steps, and what lies on it.
    cx, cy = 21.0, 15.0
    k.prism(circle(91, cx, cy, 160), top - 24, top + 3.2, black, (2.6, 0))
    k.prism(circle(84, cx, cy, 160), top + 1, top + 9.0, black, (3.8, 0))
    deck = top + 9.0
    ring = k.lathe([(79.0, deck + 0.0), (78.4, deck + 0.45), (77.8, deck + 0.0)], shine,
                   (cx, cy, 0), 160)
    plate = k.prism(circle(72, cx, cy, 160), deck - 2, deck + 0.3, shine)
    mouth = k.box((cx - 63, cy + 27, 20), (cx + 63, cy + 44, deck + 5), deep, r=2)
    raised = k.box((cx - 66, cy + 23, deck - 4), (cx + 66, cy + 48, deck + 3.4), black, r=5,
                   round=(1.6, 0))
    raised = k.cut(raised, mouth)
    for a, b in ((-62.5, -0.5), (0.5, 62.5)):  # the two flaps in the slot
        flap = k.box((cx + a, cy + 27.4, deck - 1.4), (cx + b, cy + 43.6, deck + 0.7),
                     k.plastic('#26262a', 0.4, grain=0.0), r=0.8)
    # GENESIS on its white plate.
    name = outline([(cx - 51, cy + 4), (cx + 47, cy + 4), (cx + 53, cy + 19), (cx - 45, cy + 19)], 4.5, 6)
    k.decal([(x, y) for x, y in name], (0, 0, deck + 0.45), white, 'top')
    k.text('GENESIS', 10.6, (cx + 1, cy + 11.6, deck + 0.6), k.ink('#111113'), font='impact.ttf',
           stretch=1.42, slant=0.14, spacing=1.02)
    sega(k, (cx + 1, cy + 24.0 - 1.6, deck + 0.5), 0.1, white)
    k.text('16-BIT', 11.0, (cx, cy - 17.5, deck + 0.45), white, font='bahn', stretch=1.35)
    red = k.ink('#a3201f', 0.3)
    k.decal(outline([(cx - 29, cy - 61), (cx + 29, cy - 61), (cx + 37, cy - 44), (cx - 37, cy - 44)], 2, 4),
            (0, 0, deck + 0.42), red)
    k.text('HIGH DEFINITION GRAPHICS', 2.4, (cx, cy - 39.6, deck + 0.45), white, font='bahn')
    k.text('POWER', 2.6, (cx - 14, cy - 48.2, deck + 0.5), k.ink('#e9d9d9'), font='bahn')
    lamp = {}
    for state, m in (('off', k.ink('#5e1210')), ('on', k.light('#ff3a28', 14.0))):
        lamp[state] = [k.decal(rrect(7, 2.6, 0.8, cx, cy - 55), (0, 0, deck + 0.5), m, deep=0.15)]
    # Ribs at the back left, the slider, the switches and the socket for the ears.
    ribs = [k.box((-129, y, top - 1.6), (-84, y + 3.2, top + 2), deep, r=0.4) for y in
            [28 + i * 6.6 for i in range(11)]]
    upper = k.cut(upper, ribs)
    well = k.box((-127, -55, top - 5), (-110, 12, top + 3), deep, r=1)
    upper = k.cut(upper, well)
    k.box((-119.4, -52, top - 5), (-117.6, 9, top - 3.6), k.plastic('#36363a', 0.4))
    grip = k.box((-125, -32, top - 4), (-112, -18, top + 5.4), black, r=1.2, round=(1.4, 0))
    for i in range(4):
        k.box((-124.4, -30.6 + i * 3.2, top + 5.0), (-112.6, -29.4 + i * 3.2, top + 5.9), deep)
    k.box((-103, -6, top - 1), (-72, 9, top + 1.4), shine, r=1.5, round=(0.6, 0))
    k.box((-99, -3.6, top), (-88, 6.6, top + 5.4), black, r=1, round=(1, 0))
    k.box((-103, -38, top - 1), (-78, -26, top + 1.2), k.plastic('#d8d8d6', 0.4), r=1.5, round=(0.6, 0))
    for words, x, y in (('VOLUME', -118.5, -60.0), ('ON', -80, 12.6), ('OFF', -95, 12.6),
                        ('RESET', -90.5, -42.4)):
        k.text(words, 2.6, (x, y, top + 0.05), white, font='bahn')
    k.lathe([(5.2, -101.2), (5.2, -96), (0.1, -96)], shine, (-109, 0, 32), 40, 'y')
    k.lathe([(3.2, -101.6), (3.2, -96), (0.1, -96)], k.metal('#c79a45'), (-109, 0, 32), 32, 'y')
    k.lathe([(1.9, -101.8), (1.9, -96), (0.1, -96)], deep, (-109, 0, 32), 32, 'y')
    # The two sockets in their shining frame.
    k.box((27, -101.4, 23), (103, -96, 41), shine, r=3, axis='y')
    for x in (45.5, 84.5):
        nine_pins(k, x, 32, -101.4, black)
    for x, number in ((45.5, '1'), (84.5, '2')):
        k.text(f'CONTROL {number}', 2.0, (x, -101.45, 38.9), white, 'front', 'bahn')

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(cx, cy + 35.5, deck + 24), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), edge=[(cx - 66, cy + 27, deck + 3.4), (cx + 66, cy + 27, deck + 3.4)],
                     floor=deck - 14),
    }
