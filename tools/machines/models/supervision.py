# ORION Media Center - The Supervision: a grey handheld with green keys.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, key, outline, pane, rrect, screen_states, spline, stroke

VIEW = dict(yaw=22.0, pitch=12.0, far=1300.0, focal=6200.0, look=(0.0, 0.0, 86.0))
LIGHT = dict(size=210.0, key=1.05, fill=1.5, rim=1.3, front=0.4)


def build(k):
    grey = k.plastic('#85878a', rough=0.46, grain=0.3, bevel=1.0)
    black = k.plastic('#141416', rough=0.4, grain=0.0)
    lens = k.gloss('#0c0d0f', rough=0.12, bevel=0.4)
    teal = k.plastic('#14a592', rough=0.32, grain=0.0)
    cyan = k.ink('#1fb0a2', 0.3)
    ink = k.ink('#17181a', 0.4)
    y = -15.0

    foot = spline([(-46, 72), (-47, 50), (-46, 26), (-36, 9), (-16, 1.4), (0, 0.4), (16, 1.4), (36, 9), (46, 26), (47, 50), (46, 72)], 6)
    k.prism(foot, 0.3, y, grey, (4, 0), axis='y', steps=6)
    k.prism(foot, 15, 0.9, grey, (0, 5), axis='y', steps=6)
    k.box((-34, -8, 68), (34, 10, 80), black, r=3)
    top = rrect(106, 96, 9, 0, 125, 10)
    k.prism(top, 0.3, y - 1, grey, (4, 0), axis='y', steps=6)
    k.prism(top, 14, 0.9, grey, (0, 5), axis='y', steps=6)
    k.prism(rrect(93, 83, 5, 0, 125, 8), y + 1, y - 1.6, lens, (0.4, 0), axis='y')
    screen = pane(k, -26, 92, 26, 154, y - 1.65, off='#7d8a22', on='#b3c72c', strength=1.1, rough=0.3)
    k.text('HIGH QUALITY STEREO SOUND', 2.4, (0, y - 1.66, 160.4), cyan, 'front', 'bahn', stretch=1.1)
    for a, b in ((-41, -24), (24, 41)):
        k.decal(rrect(b - a, 0.8, 0, (a + b) / 2, 160.4), (0, y - 1.66, 0), cyan, 'front')
    k.text('WATARA', 5.6, (-28, y - 1.66, 88), cyan, 'front', 'ROCKB.TTF')
    # The pad, two green keys, two flat ones, the name.
    form = outline([(-26, 34), (-11, 49), (-26, 64), (-41, 49)], 3, 5)
    k.prism(form, y + 1, y - 2.4, black, (1, 0), axis='y')
    for a, b in (((-26, 38), (-26, 60)), ((-37, 49), (-15, 49))):
        k.decal(stroke([a, b], 1.2), (0, y - 2.45, 0), k.ink('#3a3b3f'), 'front')
    for x, z, name in ((14, 47, 'B'), (31, 55, 'A')):
        key(k, x, z, 7.4, y, 3.0, teal, dish=0.4)
        k.text(name, 3.0, (x + 6, y - 0.03, z - 10.4), ink, 'front', 'bold')
    for x, name in ((-2, 'SELECT'), (16, 'START')):
        k.prism(rrect(10, 3.4, 1.6, x, 66), y + 1, y - 1.4, black, (0.6, 0), axis='y')
        k.text(name, 2.0, (x, y - 0.03, 61.4), ink, 'front', 'bold')
    k.text('SUPERVISION', 6.4, (0, y - 0.03, 27), ink, 'front', 'GILB____.TTF', stretch=1.0)
    for i in range(3):
        k.decal(rrect(18, 1.0, 0.5, 24, 34 - i * 2.6 + 4), (0, y - 0.05, 0), k.ink('#5b5d60'), 'front')
    return {
        'states': screen_states(k, screen), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 7, 126), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     screen=screen['corners']),
    }
