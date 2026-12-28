# ORION Media Center - The first PlayStation 2 (SCPH-30001), its disc on a tray.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, fade_ink, mark, rrect, stroke

VIEW = dict(yaw=34.0, pitch=31.0, far=1400.0, focal=5000.0, look=(0.0, -10.0, 32.0))
LIGHT = dict(size=310.0, rim=2.4, key=2.3, top=2.0, fill=2.2, front=0.6)

PITCH = 8.05
FIRST = 31.0
OUT = 138.0


def fin(i):
    return FIRST + PITCH * i, FIRST + PITCH * i + (5.4 if i < 5 else 6.6)


def build(k):
    black = k.plastic('#1f2023', rough=0.5, grain=0.5, bevel=0.5)
    low = k.plastic('#18191b', rough=0.55, grain=0.3)
    hole = k.plastic('#050506', rough=0.8, grain=0.0)
    grey = k.ink('#8d9095')
    pins = k.metal('#8f949b')

    # The foot, set in from the body, its vents and its blue corner.
    foot = k.box((-139, -83, 0.8), (128.5, 85, 33), low, r=1.5)
    vents = []
    for row in range(5):
        for col in range(11):
            x = -84 + col * 17.0
            z = 9.0 + row * 3.6
            vents.append(k.box((x, -86, z), (x + 14.6, -76, z + 2.1)))
    foot = k.cut(foot, vents)
    k.box((-84, -78, 8), (102, -76.5, 28), hole)
    blue = k.box((-134.5, -83.6, 5), (-99, -80, 30), k.plastic('#1b4fb0', rough=0.4, grain=0.0),
                 axis='z')
    ports = [k.box((-131, -85, 19.0), (-116.5, -81, 25.6), hole),
             k.box((-131, -85, 9.0), (-116.5, -81, 15.6), hole),
             k.box((-111.0, -85, 18.4), (-104.0, -81, 23.6), hole)]
    k.cut(blue, ports)
    for z in (22.6, 12.6):
        k.box((-130, -83.2, z), (-117.5, -80, z + 1.6), pins)
    k.box((-109.6, -83.2, 20.2), (-105.4, -80, 21.6), pins)

    # The body: a core, and the plates it looks to be stacked of.
    core = k.box((-146.5, -87, 29.5), (146.5, 87, 74), low)
    plates = []
    for i in range(6):
        lo, hi = fin(i)
        plates.append(k.box((-150.5, -91, lo), (150.5, 91, hi), black, r=0.8))
    door = k.box((-7.4, -95, 46.6), (127.9, 62, 62.4), hole)
    door_core = k.copy(door)
    plates[2] = k.cut(plates[2], k.copy(door))
    plates[3] = k.cut(plates[3], door)
    core = k.cut(core, door_core)
    # The grooves that part its keys from the rest.
    for i in range(1, 5):
        plates[i] = k.cut(plates[i], [k.box((128.4, -95, 30), (129.2, -80, 70)),
                                      k.box((140.6, -95, 30), (141.4, -80, 70)),
                                      k.box((-8.6, -95, 30), (-7.6, -80, 70))])

    # The tray: two of the plates on its front, a bed with room for a disc.
    tray = [k.box((-6.9, -91, fin(2)[0]), (127.4, -84.5, fin(2)[1]), black, r=0.6),
            k.box((-6.9, -91, fin(3)[0]), (127.4, -84.5, fin(3)[1]), black, r=0.6),
            k.box((-6.0, -88, 47.4), (126.4, -84, 61.4), low)]
    bed = k.box((-4.6, -86, 48.2), (125.0, 58, 53.4), k.plastic('#2a2b2e', rough=0.42), r=2)
    middle = (60.2, -21.5)
    bed = k.cut(bed, [k.prism(circle(61.0, *middle, n=160), 51.6, 60, k.plastic('#26272a', 0.4)),
                      k.prism(circle(41.5, *middle, n=120), 50.2, 60, k.plastic('#222326', 0.4)),
                      k.box((middle[0] - 16, middle[1] - 18, 40), (middle[0] + 16, 70, 60), hole)])
    tray.append(bed)
    tray += mark(k, (64, -91.05, 54.0), 0.66, 'front')
    moving = k.group(tray)

    # The two places for memory cards and the controllers under them.
    for x, number in ((-108.5, '1'), (-57.0, '2')):
        k.box((x - 21, -91.6, 55.2), (x + 21, -86, 68.6), black, r=0.6, axis='y')
        k.box((x - 19.6, -92.0, 56.6), (x + 19.6, -89, 61.8), k.plastic('#26272a', 0.4), r=0.6,
              axis='y')
        k.text('MEMORY CARD', 1.9, (x, -92.1, 59.2), grey, 'front', 'sans', stretch=1.4)
        k.text(number, 2.4, (x + 1, -91.7, 65.2), grey, 'front', 'sans')
        plug = k.box((x - 22, -92.2, 33.5), (x + 22, -86, 45.5), k.plastic('#232427', 0.45), r=2.6,
                     axis='y')
        for i in (-1, 0, 1):
            k.prism(rrect(12.6, 6.8, 2.4, x + i * 14.0, 39.6), -93.2, -90, hole, axis='y')
            for j in (-1, 0, 1):
                k.lathe([(1.05, -93.5), (1.05, -90), (0.1, -90)], pins,
                        (x + i * 14.0 + j * 3.2, 0, 39.6), 18, 'y')
    k.text('MagicGate', 1.8, (-82.8, -91.1, 66.4), grey, 'front', 'bold')

    # Its two keys, and the name at its corner.
    for z, name in ((60.4, 'on'), (39.6, 'out')):
        k.box((129.6, -92.4, z - 5.2), (140.2, -88, z + 5.2), k.plastic('#141517', 0.35, grain=0.0),
              r=0.8, axis='y')
    ring = [(2.1 * x, 2.1 * y) for x, y in
            [(0.5, 0.87), (0.87, 0.5), (1, 0), (0.87, -0.5), (0.5, -0.87), (0, -1), (-0.5, -0.87),
             (-0.87, -0.5), (-1, 0), (-0.87, 0.5), (-0.5, 0.87)]]
    off, on = k.ink('#2f8f86'), k.light('#46ff9e', 5.0)
    signs = {}
    for name, ink in (('off', off), ('on', on)):
        signs[name] = [k.decal(stroke(ring, 0.6), (134.9, -92.5, 61.8), ink, 'front'),
                       k.decal(rrect(0.6, 2.4, 0, 0, 1.7), (134.9, -92.5, 61.8), ink, 'front'),
                       k.text('RESET', 1.5, (134.9, -92.5, 57.0), ink, 'front', 'bold')]
    k.decal([(-1.9, -0.2), (1.9, -0.2), (0, 2.0)], (134.9, -92.5, 40.2), k.ink('#4c79d8'), 'front')
    k.decal(rrect(3.8, 0.7, 0, 0, -1.4), (134.9, -92.5, 40.2), k.ink('#4c79d8'), 'front')
    k.text('SONY', 3.9, (146.0, -91.1, 54.0), k.ink('#c9ccd1'), 'front', 'ROCKB.TTF', turn=-90,
           stretch=1.25)

    # The letters on its top: lines from pale blue to violet, read with the
    # machine stood on its side.
    top = fin(5)[1]
    ink = fade_ink(k, ['#5fd0e6', '#4f8fe0', '#6a62d6'], 'x', 22, 62, glow=0.12)
    place = (42.0, 4.0, top)
    letters = [
        [(-30, -16), (-30, 16), (-13, 16), (-13, -2), (-26, -2)],
        [(-7, -16), (9, -16), (9, 0), (-5, 0), (-5, 16), (8, 16)],
        [(30, -16), (14, -16), (14, 2), (29, 2), (29, 16), (13, 16)],
    ]
    for line in letters:
        k.decal(stroke(line, 2.2), place, ink, 'top', -90)
    k.text('PlayStation 2', 5.2, (15.5, 4, top), k.ink('#050506', rough=0.25), 'top',
           'bahnschrift.ttf', turn=-90, stretch=1.05)

    def closed():
        k.pose(moving, k.shift((0, 0, 0)))
        k.show(signs['on'], False)
        k.show(signs['off'], True)

    def move(t):
        closed()
        k.pose(moving, k.shift((0, -OUT * t, 0)))

    def lit():
        closed()
        k.show(signs['on'], True)
        k.show(signs['off'], False)

    return {
        'states': {'closed': closed, 'open': lambda: move(1.0), 'lit': lit},
        'quick': ['closed', 'open'],
        'move': move, 'moving': moving,
        'port': dict(kind='tray', seat=(60.2, -21.5, 52), face=(0, 0, 1), top=(0, 1, 0), into=(0, 1, 0),
                     out=OUT, edge=[(-7.4, -91, 63.2), (127.9, -91, 63.2)]),
    }
