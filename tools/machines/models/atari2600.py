# ORION Media Center - The Atari 2600 with a wooden front and four switches.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import bpy

from kit import S, outline, rrect, srgb, stroke

VIEW = dict(yaw=33.0, pitch=31.0, far=1500.0, focal=4900.0, look=(0.0, -4.0, 34.0))
LIGHT = dict(size=350.0, rim=2.0, key=1.7, top=1.4, fill=1.9)


def wood(k, light='#8a5a30', dark='#4a2a13'):
    """Veneer: long veins along x."""
    m = bpy.data.materials.new('wood')
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    shader = nodes.get('Principled BSDF')
    shader.inputs['Roughness'].default_value = 0.42
    coords = nodes.new('ShaderNodeTexCoord')
    scale = nodes.new('ShaderNodeMapping')
    scale.inputs['Scale'].default_value = (0.35, 9.0, 9.0)
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 3.0
    noise.inputs['Detail'].default_value = 8.0
    noise.inputs['Roughness'].default_value = 0.62
    ramp = nodes.new('ShaderNodeValToRGB')
    links.new(coords.outputs['Object'], scale.inputs['Vector'])
    links.new(scale.outputs['Vector'], noise.inputs['Vector'])
    links.new(noise.outputs['Fac'], ramp.inputs[0])
    links.new(ramp.outputs[0], shader.inputs['Base Color'])
    ramp.color_ramp.elements[0].position = 0.38
    ramp.color_ramp.elements[0].color = srgb(dark)
    ramp.color_ramp.elements[1].position = 0.62
    ramp.color_ramp.elements[1].color = srgb(light)
    return m


def atari(k, at, size, ink, face='top'):
    """The three lines that lean together."""
    s = size / 10.0
    parts = [k.decal(stroke([(0, -5 * s), (0, 5 * s)], 1.7 * s), at, ink, face)]
    for q in (-1, 1):
        path = [(q * 2.1 * s, 5 * s), (q * 2.4 * s, 1 * s), (q * 3.8 * s, -2.4 * s), (q * 6.4 * s, -5 * s)]
        parts.append(k.decal(stroke(path, 1.7 * s), at, ink, face))
    return parts


def build(k):
    black = k.plastic('#1b1b1d', rough=0.44, grain=0.4, bevel=0.8)
    deep = k.plastic('#060607', rough=0.7, grain=0.0)
    chrome = k.metal('#cfd2d6', rough=0.22)
    orange = k.ink('#d8742f', 0.35)
    white = k.ink('#e2e2df', 0.35)

    def high(y):
        """The ribbed deck rises gently, the panel behind it steeply."""
        return 44.0 + (y + 104) * 0.13 if y < 42 else 63.0 + (y - 42) * 0.40
    k.box((-150, -88, 0), (150, 106, 14), black, r=6)
    side = [(-116, 16), (-96, 10), (114, 10), (118, 80), (108, high(108)), (46, high(46)), (38, high(38)), (-108, high(-108) - 1), (-118, 38)]
    body = k.prism(outline(side, [2, 2, 2, 4, 5, 4, 4, 4, 3], 5), -172, 172, black, (2.4, 2.4), axis='x')
    ribs = []
    for i in range(16):
        y = -96 + i * 8.3
        ribs.append(k.prism([(y, high(y) - 2.4), (y + 3.6, high(y + 3.6) - 2.4), (y + 3.6, high(y) + 8), (y, high(y) + 8)],
                            -165, 165, deep, axis='x'))
    body = k.cut(body, ribs)
    # The front: veneer, the maker's sign at its right.
    front = k.prism([(-117.6, 17), (-116.0, 17), (-116.0, 37), (-117.6, 37)], -168, 168, wood(k), axis='x')
    atari(k, (143, -117.75, 28.4), 9.0, white, 'front')
    k.text('ATARI', 3.6, (143, -117.75, 21.2), white, 'front', 'narrowbold')
    # The panel: an orange line round it, four switches, the slot in its middle.
    slope = (0, -0.40, 1)
    y0 = 78.0

    def on(y):
        return high(y) + 0.1
    k.prism([(48, on(48) - 1), (104, on(104) - 1), (104, on(104) + 0.5), (48, on(48) + 0.5)], -164, 164, k.gloss('#101012', 0.24), axis='x')
    k.decal(stroke(rrect(320, 52, 3), 0.9, True), (0, 76, on(76) + 0.55), orange, slope)
    frame = k.prism([(60, on(60)), (93, on(93)), (93, on(93) + 3.4), (60, on(60) + 3.4)], -54, 54, black, (1, 1), axis='x')
    k.cut(frame, k.box((-46, 64, 40), (46, 88, 130), deep, r=1.4))
    k.box((-45, 65, 50), (45, 87, on(76) - 3), deep)
    k.text('VIDEO COMPUTER SYSTEM', 3.6, (0, 96.4, on(96.4) + 0.7), white, slope, 'bold')
    for x, words in ((-138, 'POWER'), (-104, 'TV TYPE'), (104, 'GAME SELECT'), (138, 'GAME RESET')):
        k.decal(stroke(rrect(6, 24, 2.6), 0.6, True), (x, 72, on(72) + 0.6), orange, slope)
        k.lathe([(4.2, 0), (4.2, 1.8), (2.4, 2.4), (0.1, 2.4)], chrome, (x, 72, on(72)), 32)
        k.tube([(x, 72, on(72)), (x, 70, on(72) + 14)], 1.9, chrome)
        k.text(words, 2.6, (x, 91, on(91) + 0.6), orange, slope, 'bold')
    return {
        'states': {'closed': lambda: None}, 'quick': ['closed'],
        'port': dict(kind='top', seat=(0, 76, 92), face=(0, -1, 0), top=(0, 0, 1), into=(0, 0, -1),
                     edge=[(-54, 64, on(64) + 3.4), (54, 64, on(64) + 3.4)], floor=60),
    }
