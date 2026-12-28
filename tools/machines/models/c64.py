# ORION Media Center - The Commodore 64 with its disk drive beside it.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from kit import Keys, circle, outline, rrect, stroke

VIEW = dict(yaw=30.0, pitch=33.0, far=2100.0, focal=4600.0, look=(24.0, 10.0, 34.0))
LIGHT = dict(size=470.0, key=0.95, top=0.9)


def build(k):
    beige = k.plastic('#b8ab92', rough=0.5, grain=0.4, bevel=1.0)
    brown = k.plastic('#3a2e27', rough=0.44, grain=0.0)
    grey = k.plastic('#8b8174', rough=0.44, grain=0.0)
    dark = k.plastic('#2a211c', rough=0.5, grain=0.0)
    deep = k.plastic('#0a0808', rough=0.7, grain=0.0)
    white = k.ink('#e6e1d6', 0.4)
    ox = -74.0

    # The computer: a round bread-shaped wedge.
    side = [(-108, 6), (-100, 1), (100, 1), (104, 8), (104, 58), (92, 67), (56, 66), (-96, 33), (-106, 26)]
    body = k.prism(outline(side, [5, 2, 2, 4, 10, 14, 20, 10, 5], 7), ox - 202, ox + 202, beige, (3, 3), axis='x')
    slope = (66.0 - 33.0) / 152.0
    bay = k.prism([(-84, 28), (24, 28 + 108 * slope), (24, 90), (-84, 90)], ox - 176, ox + 172, dark, axis='x')
    body = k.cut(body, bay)
    k.prism([(-84, 24), (24, 24 + 108 * slope), (24, 29.6 + 108 * slope), (-84, 29.6)], ox - 175.4, ox + 171.4, beige, axis='x')
    keys = Keys(k, (ox - 160, -78, 30.0), 19.0, slope, 11.0, brown, white, 5.6)
    keys.row(4, 0.0, '←1234567890+-£')
    keys.key(14.0, 4, 1.0, 'HOM')
    keys.key(15.0, 4, 1.0, 'DEL')
    keys.key(0, 3, 1.5, 'CTRL')
    keys.row(3, 1.5, 'QWERTYUIOP@*↑')
    keys.key(14.5, 3, 1.5, 'REST')
    keys.key(-0.25, 2, 1.0, 'STOP')
    keys.key(0.75, 2, 1.0, 'LOCK')
    keys.row(2, 1.75, 'ASDFGHJKL:;=')
    keys.key(13.75, 2, 2.0, 'RETURN')
    keys.key(-0.25, 1, 1.0, 'C=')
    keys.key(0.75, 1, 1.5, 'SHIFT')
    keys.row(1, 2.25, 'ZXCVBNM,./')
    keys.key(12.25, 1, 1.5, 'SHIFT')
    keys.key(13.75, 1, 1.0, 'CRS')
    keys.key(14.75, 1, 1.0, 'CRS')
    keys.key(3.0, 0, 9.0)
    for i in range(4):
        keys.key(17.0, 4 - i, 1.5, f'f{1 + i * 2}', grey, k.ink('#2a211c'))

    def high(y):
        return 33.0 + (y + 96) * slope
    back = (0, -0.03, 1)
    k.decal(rrect(120, 8.4, 1), (ox - 118, 79, 66.9), k.plastic('#5a4a3c', 0.4, grain=0.0), back, deep=0.5)
    k.text('commodore', 6.6, (ox - 134, 79, 67.6), white, back, 'bold')
    k.text('64', 7.4, (ox - 78, 79, 67.6), white, back, 'bold')
    for i, colour in enumerate(('#c0392b', '#d9822b', '#d9b62b', '#4b9a45', '#2f6fb0')):
        k.decal(rrect(9, 1.5), (ox - 94, 82.2 - i * 1.6, 67.7), k.ink(colour), back)
    k.text('POWER', 3, (ox + 140, 79, 67.2), dark, back, 'bold')
    lamp = {}
    for state, m in (('off', k.ink('#4a1414')), ('on', k.light('#ff3a28', 12.0))):
        lamp[state] = [k.decal(circle(2.4, n=24), (ox + 162, 79, 67.4), m, back, deep=0.4)]

    # The drive: a long box, its brown front with a rainbow and a latch.
    x0, x1 = 162.0, 362.0
    mid = (x0 + x1) / 2
    drive = k.box((x0, -118, 3), (x1, 244, 97), beige, r=5, round=(3.4, 2))
    drive = k.cut(drive, [k.box((x0 + 14, 150 + i * 7.6, 94.4), (x1 - 14, 153.4 + i * 7.6, 100), deep, r=1) for i in range(11)])
    k.box((x0 + 6, -120, 16), (x1 - 6, -110, 82), brown, r=3, axis='y', round=(0, 1))
    k.box((x0 + 10, -120.6, 66), (x1 - 10, -116, 78), k.plastic('#5a4a3c', 0.4, grain=0.0), r=1, axis='y')
    k.text('commodore', 7.6, (mid - 44, -120.8, 72), white, 'front', 'bold')
    k.text('1541', 7.0, (mid + 72, -120.8, 72), white, 'front', 'bold')
    for i, colour in enumerate(('#c0392b', '#d9822b', '#d9b62b', '#4b9a45', '#2f6fb0')):
        k.decal(rrect(34, 1.9), (mid + 26, -120.8, 75.8 - i * 1.95), k.ink(colour), 'front')
    k.box((x0 + 22, -121, 40), (x1 - 22, -112, 46), deep, r=1, axis='y')
    k.box((mid - 24, -124, 44), (mid + 24, -114, 58), dark, r=2, axis='y', round=(0, 1))
    k.box((mid - 8, -131, 30), (mid + 8, -114, 50), dark, r=2, axis='y', round=(0, 1.6))
    for state, a, b in (('off', '#1b3a1c', '#4a1414'), ('on', None, None)):
        first = k.ink(a) if a else k.light('#4dff66', 10.0)
        second = k.ink(b) if b else k.light('#ff3a28', 12.0)
        lamp[state] += [k.decal(rrect(7, 3.4, 1), (x0 + 26, -120.7, 24), first, 'front', deep=0.3),
                        k.decal(rrect(7, 3.4, 1), (x0 + 26, -120.7, 31), second, 'front', deep=0.3)]

    def closed():
        k.show(lamp['on'], False)
        k.show(lamp['off'], True)

    def lit():
        k.show(lamp['on'], True)
        k.show(lamp['off'], False)
    return {
        'states': {'closed': closed, 'lit': lit}, 'quick': ['closed'],
        'port': dict(kind='slot', seat=(mid, -52, 43), face=(0, 0, 1), top=(0, -1, 0), into=(0, 1, 0),
                     edge=[(x0 + 6, -120, 46), (x1 - 6, -120, 46)]),
    }
