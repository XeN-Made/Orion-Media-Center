# The machines in the launch scene

When a game starts, its disc or cartridge goes into the console, handheld or
computer it was made for. Those are pictures of models: a Python file each in
`models/`, built and photographed in [Blender](https://www.blender.org) (5.2),
then packed into `assets/machines` with a table of what is where
(`src/orion/machine_table.cpp`).

```bash
# A small picture to look at while the model is made: build/machines-look/ps1-*.png
blender -b --factory-startup --python-exit-code 1 --python tools/machines/look.py -- build/machines-look ps1

# The photographs, each moving part by itself (up to a minute and a half a machine)
blender -b --factory-startup --python-exit-code 1 --python tools/machines/shoot.py -- build/machines ps1

# Into the app: assets/machines/ps1.jpg, ps1-lid.jpg and the machine's row in the table
python3 tools/machines/pack.py build/machines ps1
make format
```

Without a name, `shoot.py` and `pack.py` take every machine. `pack.py` needs
Pillow and NumPy. The lettering on the models uses the fonts of Windows; where
one is missing, Blender's own takes its place. Then look at the launch itself:

```bash
HUI_LAUNCH_SYSTEM="Sony - PlayStation" HUI_LAUNCH_SCENE=build/launch tools/host-snapshots.sh build/scratch
```

| File | What it has |
| --- | --- |
| `kit.py` | Solids, cuts, lettering, plastics and lights; measures are millimetres |
| `studio.py` | The camera, the light, the floor |
| `models/*.py` | The machines. `clam.py` and `genesis2.py` are only parts others are built of |
| `look.py`, `shoot.py` | The quick picture, and the photographs |
| `pack.py` | One JPEG of a machine's layers: colours above, how solid they are below |

## A model

`build(k)` makes the machine at its real size, standing on z = 0 about the
origin, x to the right of somebody before it, y away from them, z up. It
returns:

| Key | What it is |
| --- | --- |
| `states` | `closed` and, where a light comes on, `lit`: functions that put the model into that state |
| `quick` | The states `look.py` takes |
| `moving`, `move` | The parts that move (`[(part, how), ...]`), and the function that opens them, from 0 to 1 |
| `port` | How a game goes in, below |

`VIEW` turns the camera, `LIGHT` sets the light's size and strength for it.

`port` is in the model's own millimetres and what ORION reads
(`MachinePicture` in `src/orion/machine_pictures.hpp`):

| Key | What it is |
| --- | --- |
| `kind` | `slot`, `tray`, `lid`, `flap`, `top`, `side` or `behind` |
| `seat`, `face`, `top`, `into` | The middle of the game once it is in, where its label looks, where the label's top points, and which way it goes in |
| `edge` | The two ends of the near edge of the way in: what is past it is hidden |
| `floor` | For one that opens upward, the lowest that is seen of a game in it |
| `out` | How far a tray comes out |
| `screen`, `second` | A handheld's screens by their corners, clockwise from the top left |

A new machine also needs its line in `machine_of()`
(`src/orion/machine_pictures.cpp`); `tests/unit/orion_machine_pictures_test.cpp`
then holds it to what every machine must fit: a sheet ORION can read whole, a
game that fits its slot and ends up in it.
