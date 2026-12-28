# ORION Media Center - A quick, small picture of a machine, to look at while its model is made.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   blender -b --factory-startup --python tools/machines/look.py -- <out dir> <machine>...

import importlib
import os
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.dont_write_bytecode = True

import kit as kit_module  # noqa: E402
import studio  # noqa: E402


def main():
    args = sys.argv[sys.argv.index('--') + 1:]
    out, names = args[0], args[1:]
    os.makedirs(out, exist_ok=True)
    for name in names:
        start = time.time()
        k = kit_module.Kit()
        module = importlib.import_module(f'models.{name}')
        made = module.build(k)
        view = dict(yaw=35.0, pitch=30.0, far=1300.0, focal=2900.0, look=(0.0, 0.0, 25.0))
        view.update(getattr(module, 'VIEW', {}))
        lights = dict(size=300.0, yaw=view['yaw'])
        lights.update(getattr(module, 'LIGHT', {}))
        studio.camera(k, **view)
        studio.light(k, **lights)
        studio.floor(k)
        k.even_out()
        built = time.time()
        studio.render_settings(k, samples=48, share=0.42)
        states = made.get('states', {'closed': lambda: None})
        for state in made.get('quick', ['closed']):
            states[state]()
            studio.take(k, os.path.join(out, f'{name}-{state}.png'))
        print(f'MADE {name}: built {built - start:.1f} s, taken {time.time() - built:.1f} s')


main()
