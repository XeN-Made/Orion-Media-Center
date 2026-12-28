# ORION Media Center - An upright arcade cabinet; the board goes in behind its coin door.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, fade_ink, outline, rrect, screen_states, spline, stroke, superellipse

VIEW = dict(yaw=30.0, pitch=13.0, far=5200.0, focal=4600.0, look=(0.0, 0.0, 880.0))
LIGHT = dict(size=1500.0, key=1.1, top=0.9, rim=0.55, fill=0.8, front=0.9)


def build(k):
    black = k.plastic('#17181b', rough=0.44, grain=0.3, bevel=3.0)
    panel = k.plastic('#1f2024', rough=0.4, grain=0.2, bevel=3.0)
    trim = k.plastic('#c8a52f', rough=0.35, grain=0.0, bevel=2.0)
    metal = k.metal('#9a9da3', rough=0.32)
    deep = k.plastic('#070708', rough=0.7, grain=0.0)
    art = fade_ink(k, ('#1b2a6b', '#5a2a8f', '#c23a6b', '#e2823a'), 'z', 100, 1700, rough=0.34)
    white = k.ink('#f2f2f2', 0.35)
    wide = 300.0

    # Its two sides, with the outline everybody knows.
    side = [(-330, 0), (330, 0), (330, 1700), (-250, 1760), (-300, 1740), (-318, 1560), (-150, 1500), (-120, 1440),
            (-190, 1010), (-230, 985), (-440, 930), (-450, 890), (-330, 850)]
    form = outline(side, [6, 6, 60, 40, 30, 20, 40, 60, 40, 30, 24, 20, 40], 8)
    for s in (-1, 1):
        k.prism(form, min(s * wide, s * (wide + 20)), max(s * wide, s * (wide + 20)), art, axis='x')
        k.tube([(s * (wide + 10), y, z) for y, z in form], 9.0, trim, closed=True)
    # What is between them: front, coin door, panel of the controls, screen, sign.
    k.box((-wide, -322, 0), (wide, 320, 850), black)
    k.box((-wide, -100, 850), (wide, 320, 1690), black)
    k.box((-wide, -200, 985), (wide, -80, 1012), black)
    door = k.box((-150, -330, 330), (150, -318, 640), metal, r=8, axis='y', round=(0, 3))
    for x in (-64, 64):
        k.box((x - 42, -336, 420), (x + 42, -328, 600), panel, r=6, axis='y', round=(0, 2))
        k.box((x - 5, -339, 540), (x + 5, -334, 576), deep, r=2, axis='y')
        k.box((x - 24, -339, 440), (x + 24, -334, 490), deep, r=4, axis='y')
    k.loft([[(-wide, -440, 895), (wide, -440, 895), (wide, -200, 985), (-wide, -200, 985)],
            [(-wide, -446, 930), (wide, -446, 930), (wide, -200, 1008), (-wide, -200, 1008)]], panel)
    tilt = (0, -0.317, 1)
    zp = lambda y: 930 + (y + 446) * 0.317  # noqa: E731
    for px, colour in ((-190, '#d2342f'), (78, '#2f79c4')):
        k.lathe([(26, 0), (24, 5), (10, 8), (0.1, 8)], black, (px, -330, zp(-330)), 48)
        k.tube([(px, -330, zp(-330)), (px, -334, zp(-330) + 62)], 6, metal)
        k.lathe([(0.1, 18), (9, 15.6), (15.6, 9), (18, 0), (15.6, -9), (9, -15.6), (0.1, -18)], k.gloss(colour, 0.12),
                (px, -335, zp(-330) + 74), 40)
        for i in range(6):
            x, y = px + 58 + (i % 3) * 38, -352 + (i // 3) * 44 + (i % 3) * 7
            k.lathe([(15.6, 0), (15.6, 6), (12, 7.4), (11.6, 11), (0.1, 11)], k.gloss(colour, 0.2), (x, y, zp(y) - 1), 40)
    # The screen leans back between dark walls.
    a, b = (-206, 1015), (-128, 1440)
    k.loft([[(-wide, a[0], a[1]), (wide, a[0], a[1]), (wide, b[0], b[1]), (-wide, b[0], b[1])],
            [(-wide, a[0] + 40, a[1]), (wide, a[0] + 40, a[1]), (wide, b[0] + 40, b[1]), (-wide, b[0] + 40, b[1])]], deep)

    def on(u, v, lift=0.0):
        """A place on the screen's plane: u across, v up it from its middle."""
        import math
        length = math.hypot(b[0] - a[0], b[1] - a[1])
        ny, nz = -(b[1] - a[1]) / length, (b[0] - a[0]) / length
        s = 0.5 + v / length
        return (u, a[0] + (b[0] - a[0]) * s + ny * lift, a[1] + (b[1] - a[1]) * s + nz * lift)
    glass = {}
    for state, m in (('off', k.gloss('#1b1e22', 0.08, bevel=0.0)), ('on', k.light('#8fc0ff', 1.3))):
        glass[state] = [k.loft([[on(u, v, 1) for u, v in superellipse(236, 178, 9, n=120)],
                                [on(u * 0.85, v * 0.85, 10) for u, v in superellipse(236, 178, 9, n=120)],
                                [on(u * 0.3, v * 0.3, 15) for u, v in superellipse(236, 178, 9, n=120)]], m)]
    # The sign over it, lit from behind.
    sign = {}
    for state, m in (('off', fade_ink(k, ('#3a1b58', '#7a2550', '#8f4a22'), 'x', -290, 290)),
                     ('on', fade_ink(k, ('#6a35c8', '#e0407a', '#ff9a3a'), 'x', -290, 290, glow=1.6))):
        sign[state] = [k.loft([[(-292, -300, 1590), (292, -300, 1590), (292, -262, 1735), (-292, -262, 1735)],
                               [(-292, -280, 1590), (292, -280, 1590), (292, -242, 1735), (-292, -242, 1735)]], m)]
    k.text('ARCADE', 78, (0, -283.4, 1663), white, (0, -1, 0.262), 'black', stretch=1.2, slant=0.16, deep=1.6)
    for i in range(3):
        k.box((-240, -240 + i * 26, 1486), (240, -228 + i * 26, 1492), deep)
    k.box((-wide, -300, 1496), (wide, -90, 1586), black)
    states = screen_states(k, {'off': glass['off'] + sign['off'], 'on': glass['on'] + sign['on']})
    return {
        'states': states, 'quick': ['closed', 'lit'],
        'port': dict(kind='behind', seat=(0, 60, 480), face=(0, -1, 0), top=(0, 0, 1), into=(1, 0, 0), out=960,
                     screen=[on(-228, 170, 8), on(228, 170, 8), on(228, -170, 8), on(-228, -170, 8)]),
    }
