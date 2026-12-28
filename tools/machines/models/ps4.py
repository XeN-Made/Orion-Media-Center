# ORION Media Center - The first PlayStation 4 (CUH-1000), a slot between its two halves.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import mark, rrect, stroke

VIEW = dict(yaw=36.0, pitch=30.0, far=1450.0, focal=5000.0, look=(4.0, -6.0, 20.0))
LIGHT = dict(size=320.0, rim=2.0, key=1.7, top=1.3, fill=1.4, front=0.5)

LEAN = 0.32  # how far its front leans back for each millimetre up


def slab(k, x0, x1, z0, z1, material, y0=-152.5, y1=143.0, r=0.7):
    """A piece of it: front and back lean the same way."""
    side = [(y0 + LEAN * z0, z0), (y1 + LEAN * z0, z0), (y1 + LEAN * z1, z1), (y0 + LEAN * z1, z1)]
    return k.prism(side, x0, x1, material, (r, r), axis='x', steps=3)


def build(k):
    matte = k.plastic('#26272a', rough=0.62, grain=0.9, bevel=0.6)
    gloss = k.gloss('#0b0c0e', rough=0.07, bevel=0.6)
    hole = k.plastic('#040405', rough=0.7, grain=0.0)
    split = -47.0

    # The lower half, parted where the upper one is.
    slab(k, -137.5, split - 0.9, 0.8, 24.6, matte)
    slab(k, split + 0.9, 137.5, 0.8, 24.6, matte)
    slab(k, split - 2, split + 2, 2, 23.5, hole, y0=-148)
    # What shows between the halves.
    waist = slab(k, -132, 132, 22, 32, hole, y0=-139, y1=136)
    slab(k, -134, 134, 26.0, 30.0, k.gloss('#0d0e10', rough=0.2), y0=-146.5, y1=139)
    # The upper half: a glossy part and a matte one.
    slab(k, -137.5, split - 0.9, 29.4, 53, gloss, y0=-151.5, y1=142.5)
    slab(k, split + 0.9, 137.5, 29.4, 53, matte)
    slab(k, split - 2, split + 2, 30, 51.6, hole, y0=-148, y1=139)

    # The disc goes in under its glossy part; two sockets beside it.
    front = -146.5 + LEAN * 28
    k.box((-127, front - 0.6, 27.0), (-3, front + 2, 29.2), k.ink('#000000', rough=0.9), axis='z')
    metal = k.metal('#b7bbc2', rough=0.25)
    for x in (14.0, 37.0):
        k.box((x, front - 1.4, 24.9), (x + 13.6, front + 4, 29.2), metal, r=0.4, axis='y')
        k.box((x + 0.8, front - 1.7, 25.5), (x + 12.8, front + 3, 28.6), hole, axis='y')
        k.box((x + 1.4, front - 1.8, 26.2), (x + 12.2, front + 3, 27.2),
              k.plastic('#3a3b3f', 0.4, grain=0.0), axis='y')

    # The line of light on its top, where the two parts meet.
    top = 53.0
    dim = k.gloss('#1c2026', rough=0.2)
    glow = k.light('#4f8dff', 7.0)
    lamp = {}
    for name, material in (('off', dim), ('on', glow)):
        lamp[name] = [slab(k, split - 0.85, split + 0.85, 48.0, 52.7, material, y0=-150, y1=60)]

    # Its names.
    y_front = lambda z: -152.5 + LEAN * z  # noqa: E731
    lean = (0, -1.0, LEAN)
    k.text('SONY', 5.0, (-117, y_front(42) + 0.9, 42.4), k.ink('#c6c9cf', rough=0.3), lean,
           'ROCKB.TTF', stretch=1.35)
    dark = k.ink('#0a0a0b', rough=0.35)
    at = (103.5, y_front(39) - 0.05, 39.6)
    for line in ([(-14.5, -5), (-14.5, 5), (-5.5, 5), (-5.5, 0.4), (-12.4, 0.4)],
                 [(-3.8, -5), (2.0, -5), (2.0, 5), (7.0, 5)],
                 [(17.4, -1.8), (8.2, -1.8), (14.8, 5), (14.8, -5)]):
        k.decal(stroke(line, 1.25), at, dark, lean, deep=0.12)
    mark(k, (-78, 128, top + 0.02), 1.25, 'top', material=k.ink('#d9dce2', rough=0.3))
    # The vents along its side, in the gap.
    for i in range(46):
        k.box((131.6, -120 + i * 5.2, 25.2), (135.2, -117.4 + i * 5.2, 28.8), hole)

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)

    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed', 'lit'],
        'port': dict(kind='slot', seat=(-65, -68, 28.1), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0),
                     edge=[(-137.5, -142.1, 29.4), (split - 0.9, -142.1, 29.4), (split + 0.9, -142.1, 29.4),
                           (137.5, -142.1, 29.4)]),
    }
