# ORION Media Center - The Game Boy Advance (AGB-001), in indigo.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import circle, dpad, key, outline, oval, pane, rrect, screen_states, spline

VIEW = dict(yaw=22.0, pitch=13.0, far=1100.0, focal=6600.0, look=(0.0, 0.0, 41.0))
LIGHT = dict(size=190.0, key=1.15, fill=1.6, rim=1.4, front=0.7)


def build(k):
    shell = k.plastic('#51459a', rough=0.32, grain=0.2, bevel=1.0)
    deep = k.ink('#3a3074')
    pale = k.plastic('#c3c4ca', rough=0.35, grain=0.0)
    lens = k.gloss('#0c0c0f', rough=0.1, bevel=0.4)
    hole = k.plastic('#120f22', rough=0.7, grain=0.0)
    y = -11.0

    half = spline([(0, 0.8), (26, 1.6), (47, 6.4), (62, 13), (70.4, 27), (72.2, 45), (70.6, 60),
                   (63.6, 71), (50, 77.4), (30, 80.4), (0, 81.4)], 7)
    shape = half + [(-x, z) for x, z in half[::-1]][1:-1]
    body = k.prism(shape, 0.2, y, shell, (4.0, 0), axis='y', steps=7)
    k.prism(shape, 11.5, 0.8, shell, (0, 4.5), axis='y', steps=6)
    for s in (-1, 1):  # the shoulder keys
        edge = [(s * 71.6, 52), (s * 70.8, 61), (s * 63.8, 71.8), (s * 50, 78.6), (s * 40, 80.4),
                (s * 40, 78.0), (s * 50, 75.4), (s * 61, 69), (s * 67.5, 60), (s * 68.6, 52)]
        k.prism(edge[::s], 7.0, -4.0, pale, (1.2, 1.2), axis='y')

    glass = outline([(-37, 16.4), (-20, 13.4), (20, 13.4), (37, 16.4), (41, 34), (41, 66),
                     (37.4, 71.6), (-37.4, 71.6), (-41, 66), (-41, 34)], 3, 6)
    k.prism(glass, y + 1, y - 0.45, lens, (0.35, 0), axis='y')
    screen = pane(k, -30.6, 24.6, 30.6, 65.4, y - 0.5, off='#4b5157', on='#d9e6f4', strength=1.5,
                  rough=0.22)
    k.text('GAME BOY', 3.6, (-1.5, y - 0.5, 19.2), k.ink('#c6c8ce', 0.3), 'front', 'GILB____.TTF',
           align='RIGHT', stretch=0.95, spacing=0.94)
    k.text('ADVANCE', 3.6, (0.5, y - 0.5, 19.2), k.ink('#c6c8ce', 0.3), 'front', 'GILBI___.TTF',
           align='LEFT', stretch=0.98, spacing=0.94)
    oval(k, 'Nintendo', (0, y - 0.05, 75.6), 17, deep, 'front')

    dpad(k, -56, 50.5, 9.0, 6.2, y, 2.6, pale, hub=2.2)
    for x, z, name in ((52.4, 45.0, 'B'), (62.8, 49.6, 'A')):
        key(k, x, z, 4.9, y, 2.4, pale)
    k.text('B', 2.0, (48.6, y - 0.02, 38.0), deep, 'front', 'bold')
    k.text('A', 2.0, (62.6, y - 0.02, 42.2), deep, 'front', 'bold')
    for z, name in ((32.0, 'START'), (25.6, 'SELECT')):
        key(k, -50.0, z, 1.9, y, 1.2, pale, dish=0.1, round=0.4)
        k.text(name, 1.5, (-56.4, y - 0.02, z), deep, 'front', 'bahn')
    slits = [k.prism(rrect(12.5, 1.3, 0.6, 54.5, 18.4 + i * 3.1), y - 1, y + 2, hole, axis='y')
             for i in range(5)]
    k.cut(body, slits)
    lamp = {'off': [k.decal(circle(1.1, n=20), (58, y - 0.05, 64.0), k.ink('#23401f'), 'front')],
            'on': [k.decal(circle(1.2, n=20), (58, y - 0.1, 64.0), k.light('#6dff4c', 12.0), 'front',
                           deep=0.2)]}
    return {
        'states': screen_states(k, screen, lamp), 'quick': ['closed'],
        'port': dict(kind='behind', seat=(0, 4, 62), face=(0, -1, 0), top=(0, 0, 1),
                     into=(0, 0, -1), screen=screen['corners']),
    }
