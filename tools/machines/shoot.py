# ORION Media Center - Photographs the machines for the launch scene, each moving part by itself.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   blender -b --factory-startup --python tools/machines/shoot.py -- <shots dir> [<machine>...]
#
# For each machine: base.png (without the part that moves), rest.png (with it,
# shut), open.png (with it open) and lit.png (its light on); for a lid or a
# flap move-01.png and on as it opens, and base-small.png, which those are
# compared with; and the outline of the moving part in each of these
# (mask-*.png). pack.py makes one file of them.

import importlib
import json
import os
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.dont_write_bytecode = True

import numpy as np  # noqa: E402

import kit as kit_module  # noqa: E402
import studio  # noqa: E402

SAMPLES = 48
FRAMES = 14  # of a lid as it opens, from shut to open
SMALLER = 0.6  # how large those are: nothing is looked at closely while it moves
WIDE, TALL = 1400.0, 1100.0  # the room a machine at rest has, in pixels
MARGIN = 0.15  # round it, for its shadow


def every_model():
    """All but the files that only have what others are built of."""
    names = sorted(f[:-3] for f in os.listdir(os.path.join(here, 'models')) if f.endswith('.py'))
    return [n for n in names if n not in ('clam', 'genesis2')]


def ease(t):
    return 4 * t ** 3 if t < 0.5 else 1 - (-2 * t + 2) ** 3 / 2


def extent(k, floor):
    """The box the machine fills in the whole frame: left, top, right, bottom."""
    k.scene.view_layers[0].update()
    camera = k.scene.camera
    into = np.array(camera.matrix_world.inverted())
    focal = camera.data.lens / camera.data.sensor_width * studio.WIDTH
    low, high = np.full(2, 1e9), np.full(2, -1e9)
    for obj in k.scene.objects:
        if obj.type != 'MESH' or obj is floor or obj.hide_render or not obj.data.vertices:
            continue
        points = np.empty(len(obj.data.vertices) * 3, dtype=np.float32)
        obj.data.vertices.foreach_get('co', points)
        points = np.c_[points.reshape(-1, 3), np.ones(len(points) // 3)]
        seen = points @ (into @ np.array(obj.matrix_world)).T
        x = studio.WIDTH / 2 + focal * seen[:, 0] / -seen[:, 2]
        y = studio.HEIGHT / 2 - focal * seen[:, 1] / -seen[:, 2]
        low = np.minimum(low, (x.min(), y.min()))
        high = np.maximum(high, (x.max(), y.max()))
    return (*low, *high)


def frame(k, seen, box, scale):
    """Turns the camera's frame into this box of it, scale times as large."""
    data = k.scene.camera.data
    left, top = np.floor(box[0] * scale), np.floor(box[1] * scale)
    wide, high = int(np.ceil(box[2] * scale) - left), int(np.ceil(box[3] * scale) - top)
    k.scene.render.resolution_x, k.scene.render.resolution_y = wide, high
    data.lens = data.sensor_width * seen['focal'] * scale / wide
    data.shift_x = float(left + wide / 2 - studio.WIDTH * scale / 2) / wide
    data.shift_y = -float(top + high / 2 - studio.HEIGHT * scale / 2) / wide
    return dict(seen, focal=seen['focal'] * scale, size=[wide, high],
                middle=[float(studio.WIDTH * scale / 2 - left), float(studio.HEIGHT * scale / 2 - top)])


def main():
    args = sys.argv[sys.argv.index('--') + 1:]
    out, names = args[0], args[1:] or every_model()
    for name in names:
        start = time.time()
        folder = os.path.join(out, name)
        os.makedirs(folder, exist_ok=True)
        k = kit_module.Kit()
        module = importlib.import_module(f'models.{name}')
        made = module.build(k)
        view = dict(yaw=35.0, pitch=30.0, far=1300.0, focal=2900.0, look=(0.0, 0.0, 25.0))
        view.update(getattr(module, 'VIEW', {}))
        lights = dict(size=300.0, yaw=view['yaw'])
        lights.update(getattr(module, 'LIGHT', {}))
        seen = studio.camera(k, **view)
        studio.light(k, **lights)
        floor = studio.floor(k)
        k.even_out()
        studio.render_settings(k, samples=SAMPLES)
        states = made.get('states', {'closed': lambda: None})
        port = made.get('port', {})
        moving = [part for part, _ in made['moving']] if made.get('moving') is not None else []

        # What it fills at rest gives the scale, what it fills as it opens the frame.
        states['closed']()
        rest = extent(k, floor)
        scale = min(WIDE / (rest[2] - rest[0]), TALL / (rest[3] - rest[1]))
        boxes = [rest]
        if moving:
            for t in (0.25, 0.5, 0.75, 1.0):
                made['move'](t)
                boxes.append(extent(k, floor))
            made['move'](0.0)
            states['closed']()
        room = MARGIN * max(rest[2] - rest[0], rest[3] - rest[1])
        box = (min(b[0] for b in boxes) - room, min(b[1] for b in boxes) - room,
               max(b[2] for b in boxes) + room, max(b[3] for b in boxes) + room)
        seen = frame(k, seen, box, scale)
        taken = []

        def picture(what, samples, share=1.0, denoise=True):
            k.scene.view_layers[0].update()
            k.scene.cycles.samples = samples
            k.scene.cycles.use_denoising = denoise
            k.scene.render.resolution_percentage = round(100 * share)
            studio.take(k, os.path.join(folder, what + '.png'))
            taken.append(what)

        def outline(what, share=1.0):
            others = [o for o in k.scene.objects if o.type == 'MESH' and o not in moving and o is not floor]
            floor.hide_render = True
            for o in others:
                o.is_holdout = True
            picture(what, 16, share, False)
            for o in others:
                o.is_holdout = False
            floor.hide_render = False

        if moving:
            shown = [(o, o.hide_render) for o in moving]
            for o, _ in shown:
                o.hide_render = True
            picture('base', SAMPLES)
            if port.get('kind') != 'tray':
                picture('base-small', 32, SMALLER)
            for o, was in shown:
                o.hide_render = was
            picture('rest', SAMPLES)
            outline('mask-rest')
            if port.get('kind') != 'tray':
                for i in range(1, FRAMES - 1):
                    made['move'](ease(i / (FRAMES - 1)))
                    picture(f'move-{i:02d}', 32, SMALLER)
                    outline(f'mask-{i:02d}', SMALLER)
            made['move'](1.0)
            picture('open', SAMPLES)
            outline('mask-open')
            made['move'](0.0)
            states['closed']()
        else:
            picture('base', SAMPLES)
        if 'lit' in states:
            states['lit']()
            picture('lit', SAMPLES)
        with open(os.path.join(folder, 'about.json'), 'w', encoding='utf-8') as f:
            json.dump({'view': seen, 'rest': [v * scale - o for v, o in zip(rest, (box[0] * scale, box[1] * scale) * 2)],
                       'port': port, 'taken': taken, 'frames': FRAMES, 'smaller': SMALLER}, f, indent=1)
        print(f'MADE {name}: {len(taken)} pictures of {seen["size"]} in {time.time() - start:.1f} s', flush=True)


main()
