# ORION Media Center - The studio the machines are photographed in: camera, light, floor, output.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

import math
import re

import bpy
from mathutils import Vector

from kit import S, srgb

WIDTH, HEIGHT = 2300, 1840


def camera(kit, yaw=35.0, pitch=30.0, far=1300.0, focal=2900.0, look=(0.0, 0.0, 25.0)):
    """The eye: turned yaw degrees to the machine's right and pitch above it,
    far millimetres from the point it looks at; focal in picture pixels."""
    psi, theta = math.radians(yaw), math.radians(pitch)
    target = Vector(look)
    eye = target + far * Vector((math.sin(psi) * math.cos(theta), -math.cos(psi) * math.cos(theta),
                                 math.sin(theta)))
    data = bpy.data.cameras.new('eye')
    obj = bpy.data.objects.new('eye', data)
    kit.scene.collection.objects.link(obj)
    obj.location = eye * S
    obj.rotation_mode = 'QUATERNION'
    obj.rotation_quaternion = (target - eye).to_track_quat('-Z', 'Y')
    data.sensor_fit = 'HORIZONTAL'
    data.sensor_width = 36.0
    data.lens = 36.0 * focal / WIDTH
    data.clip_start = 0.1
    data.clip_end = 1000.0
    kit.scene.camera = obj
    return {'yaw': yaw, 'pitch': pitch, 'far': far, 'focal': focal, 'look': list(look)}


def _panel(kit, name, at, towards, size, power, colour='#ffffff', spread=1.0):
    data = bpy.data.lights.new(name, 'AREA')
    data.shape = 'RECTANGLE'
    data.size, data.size_y = size[0] * S, size[1] * S
    data.energy = power
    data.color = srgb(colour)[:3]
    data.spread = math.pi * spread
    obj = bpy.data.objects.new(name, data)
    kit.scene.collection.objects.link(obj)
    obj.location = Vector(at) * S
    obj.rotation_mode = 'QUATERNION'
    obj.rotation_quaternion = (Vector(towards) - Vector(at)).to_track_quat('-Z', 'Y')
    return obj


def light(kit, size=300.0, yaw=35.0, key=1.0, rim=1.0, fill=1.0, top=1.0, air=1.0, front=0.0):
    """Soft boxes round a machine of about this size, set by where the eye is:
    a large one over it, the key at the eye's left, two strips behind that
    draw its edges off the dark."""
    k = size / 300.0
    psi = math.radians(yaw)
    ahead = Vector((math.sin(psi), -math.cos(psi), 0.0))   # from the machine to the eye
    side = Vector((math.cos(psi), math.sin(psi), 0.0))     # to the eye's right
    up = Vector((0.0, 0.0, 1.0))
    middle = (0.0, 0.0, 30.0 * k)

    def at(right, front, high):
        return (side * right + ahead * front + up * high) * k

    area = k * k
    _panel(kit, 'top', at(-60, -120, 900), middle, (900 * k, 700 * k), 300 * area * top)
    _panel(kit, 'key', at(-800, 520, 620), middle, (520 * k, 520 * k), 520 * area * key, '#fff6ea')
    _panel(kit, 'fill', at(900, 700, 260), middle, (700 * k, 500 * k), 110 * area * fill, '#e8f0ff')
    _panel(kit, 'rim-l', at(-760, -620, 330), middle, (160 * k, 620 * k), 420 * area * rim, '#dfeaff')
    _panel(kit, 'rim-r', at(780, -560, 360), middle, (160 * k, 620 * k), 520 * area * rim, '#ffffff')
    if front > 0.0:
        _panel(kit, 'front', at(-330, 1100, 560), middle, (800 * k, 500 * k), 520 * area * front, '#fbf8f2')
    world = bpy.data.worlds.new('air')
    kit.scene.world = world
    world.use_nodes = True
    nodes, links = world.node_tree.nodes, world.node_tree.links
    back = nodes.get('Background')
    # Pale above, dark below: what a glossy machine has to mirror.
    coords = nodes.new('ShaderNodeTexCoord')
    split = nodes.new('ShaderNodeSeparateXYZ')
    ramp = nodes.new('ShaderNodeValToRGB')
    links.new(coords.outputs['Generated'], split.inputs[0])
    links.new(split.outputs['Z'], ramp.inputs[0])
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = (0.05, 0.055, 0.065, 1)
    ramp.color_ramp.elements[1].position = 0.75
    ramp.color_ramp.elements[1].color = (0.42, 0.45, 0.5, 1)
    links.new(ramp.outputs[0], back.inputs[0])
    back.inputs[1].default_value = 0.9 * air


def floor(kit, size=6000.0):
    """What only takes the machine's shadow."""
    mesh = bpy.data.meshes.new('floor')
    h = size * S / 2
    mesh.from_pydata([(-h, -h, 0), (h, -h, 0), (h, h, 0), (-h, h, 0)], [], [(0, 1, 2, 3)])
    obj = bpy.data.objects.new('floor', mesh)
    kit.scene.collection.objects.link(obj)
    obj.is_shadow_catcher = True
    mesh.materials.append(kit.material('#808080', rough=0.9, bevel=0.0))
    return obj


def graphics_card():
    """Has Cycles compute on this computer's graphics card; False where it has none."""
    prefs = bpy.context.preferences.addons['cycles'].preferences
    for kind in ('OPTIX', 'CUDA', 'HIP', 'ONEAPI', 'METAL'):
        try:
            prefs.compute_device_type = kind
        except TypeError:  # not in this Blender
            continue
        prefs.get_devices()
        cards = [d for d in prefs.devices if d.type == kind]
        # A card of its own rather than what is built into the processor.
        best = ([d for d in cards if re.search(r'\b(RTX|GTX|RX|Arc)\b', d.name)] or cards)[:1]
        if best:
            for d in prefs.devices:
                d.use = d in best
            return True
    return False


def render_settings(kit, samples=192, share=1.0):
    scene = kit.scene
    scene.render.engine = 'CYCLES'
    card = graphics_card()
    scene.cycles.device = 'GPU' if card else 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.use_denoising = True
    scene.cycles.denoiser = 'OPENIMAGEDENOISE'
    scene.cycles.denoising_input_passes = 'RGB_ALBEDO_NORMAL'
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 4
    scene.cycles.transmission_bounces = 6
    scene.cycles.denoising_use_gpu = card
    scene.render.use_persistent_data = True
    scene.cycles.caustics_reflective = False
    scene.cycles.caustics_refractive = False
    scene.cycles.sample_clamp_indirect = 6.0
    scene.render.film_transparent = True
    scene.render.resolution_x = WIDTH
    scene.render.resolution_y = HEIGHT
    scene.render.resolution_percentage = int(100 * share)
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.image_settings.color_depth = '8'
    scene.render.image_settings.compression = 10
    scene.view_settings.view_transform = 'Khronos PBR Neutral'
    scene.view_settings.look = 'None'
    scene.view_settings.exposure = 0.0


def take(kit, path):
    kit.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
