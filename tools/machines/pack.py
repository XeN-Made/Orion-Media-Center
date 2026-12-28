# ORION Media Center - Makes one file of each machine's photographs, and the table of them.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   python3 tools/machines/pack.py <shots dir> [<machine>...]
#
# writes assets/machines and src/orion/machine_table.cpp; given some machines,
# those alone, and leaves the others as they are. `make format` afterwards.
#
# Of the photographs of a machine (shoot.py) the first is kept whole. Every
# other one is kept as what it changes: a layer that is laid over the first
# (its light on), or over it with a game in between (a lid, a tray). All of
# a machine's layers are in one JPEG, their colours above and what they
# cover below, which is a tenth of the size of a PNG.

import json
import os
import re
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'assets', 'machines')
TABLE_FILE = os.path.join(ROOT, 'src', 'orion', 'machine_table.cpp')
QUALITY = 85
CELL = 16  # what JPEG works in: layers start on it, so none leaks into the next
LARGEST = 4096  # how wide and tall a sheet may be: twice that is what ORION reads (kMachineSize)
SMALL = 0.5  # how large the frames of a moving lid are kept
SEEN = 0.012  # what is less than this is not there


def read(path):
    """A photograph with its colours multiplied by what they cover."""
    a = np.asarray(Image.open(path).convert('RGBA')).astype(np.float32) / 255
    a[..., :3] *= a[..., 3:]
    return a


def outline(path):
    return np.asarray(Image.open(path).convert('RGBA')).astype(np.float32)[..., 3] / 255


def smooth(a, size):
    """Blurred with three boxes, which is as good as a bell."""
    size = max(1, int(size))
    for axis in (0, 1, 0, 1, 0, 1):
        pad = [(size, size) if i == axis else (0, 0) for i in range(a.ndim)]
        total = np.cumsum(np.pad(a, pad, mode='edge'), axis=axis, dtype=np.float64)
        total = np.concatenate([np.zeros_like(np.take(total, [0], axis=axis)), total], axis=axis)
        wide = 2 * size + 1
        n = a.shape[axis]
        hi = np.take(total, np.arange(wide, wide + n), axis=axis)
        lo = np.take(total, np.arange(0, n), axis=axis)
        a = ((hi - lo) / wide).astype(np.float32)
    return a


def ramp(a, low, high):
    t = np.clip((a - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def resized(a, size):
    """Premultiplied, so that no colour comes in from where nothing is."""
    planes = [np.asarray(Image.fromarray(a[..., i]).resize(size, Image.Resampling.BILINEAR))
              for i in range(a.shape[2])]
    return np.clip(np.dstack(planes), 0, 1)


def change(under, over, mask, on_floor):
    """The layer that makes `over` of `under`: premultiplied, 0 where nothing changes."""
    d = np.abs(over - under).max(axis=2)
    # What the denoiser made of the same surface twice is no change: there
    # has to be some in most of a pixel's surroundings.
    near = smooth((d > 0.014).astype(np.float32), 5)
    much = ramp(smooth(d, 2), 0.012, 0.03) * ramp(near, 0.2, 0.5)
    if not on_floor:
        # A lid leaves the shadow on the floor as it is: it is hardly seen,
        # and as large as the machine.
        much *= ramp(smooth(under[..., 3], 2), 0.93, 0.995)
    close = np.clip(smooth(mask, 2) * 3, 0, 1)
    much = np.maximum(much, close)
    target = under + (over - under) * much[..., None]
    # The least that has to be covered for the colours to come out right.
    pb, pt = under[..., :3], target[..., :3]
    ab, at = under[..., 3], target[..., 3]
    need = np.where(ab < 0.998, (at - ab) / np.maximum(1 - ab, 1e-3), 0)
    darker = (1 - pt / np.maximum(pb, 1e-3)).max(axis=2) * (pb.max(axis=2) > 0.004)
    lighter = ((pt - pb) / np.maximum(1 - pb, 1e-3)).max(axis=2)
    cover = np.clip(np.maximum(np.maximum(need, np.maximum(darker, lighter)), mask), 0, 1)
    cover[much <= 0] = 0
    colour = np.clip(pt - pb * (1 - cover[..., None]), 0, cover[..., None])
    layer = np.dstack([colour, cover])
    layer[cover < SEEN] = 0
    return layer


def lid_over(under, over, mask, size):
    """A lid over what is under it: itself, and its shadow. That is kept as evenly as a shadow
    falls: drawn over a disc it must not bring what the empty machine has there with it."""
    clear = (1 - np.clip(smooth(mask, 2) * 4, 0, 1)) * (under[..., 3] > 0.995)
    light = lambda a: smooth(a[..., :3].mean(axis=2) * clear, size)
    shadow = np.clip(1 - light(over) / np.maximum(light(under), 1e-3), 0, 1)
    # A black well shines less with the lid over it, which is no shadow: so a
    # light one counts for less than it looks.
    shadow = shadow ** 1.6 * ramp(shadow, 0.015, 0.05) * ramp(smooth(clear, size), 0.01, 0.05)
    shadow *= ramp(smooth(under[..., 3], 2), 0.93, 0.995)
    cover = mask + (1 - mask) * shadow
    colour = np.clip(over[..., :3] - under[..., :3] * (1 - mask[..., None]), 0, mask[..., None])
    layer = np.dstack([colour, cover])
    layer[cover < SEEN] = 0
    return layer


def points_of(view, places):
    """Where these places in the machine's space are in the photograph."""
    yaw, pitch = np.radians(view['yaw']), np.radians(view['pitch'])
    out = np.array([np.sin(yaw) * np.cos(pitch), -np.cos(yaw) * np.cos(pitch), np.sin(pitch)])
    right = np.array([np.cos(yaw), np.sin(yaw), 0])
    up = np.cross(right, -out)
    v = np.asarray(places) - (np.array(view['look']) + out * view['far'])
    per = view['focal'] / (v @ -out)
    return view['middle'][0] + (v @ right) * per, view['middle'][1] - (v @ up) * per


def shade_of(about, lid, mask):
    """How dark the shadow of an open lid is on what lies under it, from 0 to 1."""
    port = about['port']
    face, top = np.array(port['face'], float), np.array(port['top'], float)
    side = np.cross(top, face)
    across, along = np.meshgrid(np.linspace(-45, 45, 60), np.linspace(-45, 45, 60))
    inside = across ** 2 + along ** 2 <= 45 ** 2
    places = np.array(port['seat']) + across[inside][:, None] * side + along[inside][:, None] * top
    x, y = (np.rint(v).astype(int) for v in points_of(about['view'], places))
    clear = mask[y, x] < 0.02
    return float(lid[y, x, 3][clear].mean()) if clear.any() else 0.0


def bounds(layer, step=1):
    """The box of what a layer covers, a pixel more on every side."""
    seen = layer[..., 3] >= SEEN
    rows, columns = np.flatnonzero(seen.any(axis=1)), np.flatnonzero(seen.any(axis=0))
    if not len(rows):
        return None
    high, wide = seen.shape
    left, top = max(0, columns[0] - 2), max(0, rows[0] - 2)
    return left, top, min(wide, columns[-1] + 3) - left, min(high, rows[-1] + 3) - top


def larger(a, high, wide):
    """Twice as large, blended."""
    a = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
    a = np.repeat(np.repeat(a, 2, axis=0), 2, axis=1)
    a = (a[1:-2] + a[2:-1]) / 2
    a = (a[:, 1:-2] + a[:, 2:-1]) / 2
    return a[:high, :wide] if a.shape[0] >= high and a.shape[1] >= wide else np.pad(
        a, ((0, max(0, high - a.shape[0])), (0, max(0, wide - a.shape[1])), (0, 0)), mode='edge')[:high, :wide]


def spread(layer):
    """Its colours alone, carried on beyond its edges."""
    levels = [layer]
    while max(levels[-1].shape[:2]) > 1:
        a = levels[-1]
        a = np.pad(a, ((0, a.shape[0] % 2), (0, a.shape[1] % 2), (0, 0)), mode='edge')
        levels.append((a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) / 4)
    full = levels[-1][..., :3] / np.maximum(levels[-1][..., 3:], 1e-6)
    for a in reversed(levels[:-1]):
        # Where little is covered its colour is a guess: as much of what is
        # round it as is missing.
        sure = np.clip((a[..., 3:] - 0.02) * 6, 0, 1)
        own = a[..., :3] / np.maximum(a[..., 3:], 1e-6)
        full = own * sure + larger(full, *a.shape[:2]) * (1 - sure)
    return np.clip(full, 0, 1)


def on_stage(a, rest):
    """The photograph with a shadow on the floor that has no grain and ends before the picture does:
    it fades from the machine (rest, its box) to the picture's edges."""
    floor = (a[..., 3] < 0.985) & (a[..., :3].max(axis=2) < 0.02)
    share = floor.astype(np.float32)
    even = smooth(a[..., 3] * share, 5) / np.maximum(smooth(share, 5), 1e-4)
    high, wide = a.shape[:2]
    x, y = np.arange(wide, dtype=np.float32), np.arange(high, dtype=np.float32)
    across = ramp(np.minimum(x / max(rest[0], 1), (wide - 1 - x) / max(wide - rest[2], 1)), 0.04, 0.95)
    down = ramp(np.minimum(y / max(rest[1], 1), (high - 1 - y) / max(high - rest[3], 1)), 0.04, 0.95)
    a = a.copy()
    a[..., 3] = np.where(floor, even * across[None, :] * down[:, None], a[..., 3])
    a[..., :3][floor] = 0
    return a


def cell(size):
    """The room a layer takes in the sheet: two pixels more on every side, and whole cells."""
    return tuple(-(-(v + 4) // CELL) for v in size)


def place(sizes):
    """Where each layer goes in the sheet, and how large that is: the width that wastes the least."""
    cells = [cell(size) for size in sizes]
    order = sorted(range(len(cells)), key=lambda i: (-cells[i][1], -cells[i][0]))
    widest = max(w for w, _ in cells)
    best = None
    for wide in range(widest, min(LARGEST // CELL, 4 * widest + 40) + 1):
        # The outline of what is placed so far, a height for each column; each
        # layer goes where it ends highest up.
        tops, at = [0] * wide, [None] * len(cells)
        for i in order:
            w, h = cells[i]
            y, x = min((max(tops[x:x + w]), x) for x in range(wide - w + 1))
            at[i] = (x, y)
            tops[x:x + w] = [y + h] * w
        if max(tops) * CELL <= LARGEST and (best is None or wide * max(tops) < best[0]):
            best = (wide * max(tops), at, (wide * CELL, max(tops) * CELL))
    return [(x * CELL, y * CELL) for x, y in best[1]], best[2]


def laid(under, layer):
    return layer + under * (1 - layer[..., 3:])


def pack(folder):
    """The machine's layers: name, premultiplied pixels, where and how large in the photograph."""
    with open(os.path.join(folder, 'about.json'), encoding='utf-8') as f:
        about = json.load(f)
    shot = lambda name: os.path.join(folder, name + '.png')
    kind = about['port'].get('kind')
    rest = about['rest']
    base = on_stage(read(shot('base')), rest)
    wide, high = base.shape[1], base.shape[0]
    layers = [('base', base, 1.0)]
    whole = base
    if 'rest' in about['taken']:
        shut = change(base, on_stage(read(shot('rest')), rest), outline(shot('mask-rest')), kind == 'tray')
        layers.append(('shut', shut, 1.0))
        whole = laid(base, shut)
        if kind != 'tray':
            small = read(shot('base-small'))
            near = [v * small.shape[1] / wide for v in rest]
            small = on_stage(small, near)
            for i in range(1, about['frames'] - 1):
                layer = lid_over(small, on_stage(read(shot(f'move-{i:02d}')), near), outline(shot(f'mask-{i:02d}')), 8)
                size = (round(wide * SMALL), round(high * SMALL))
                layers.append((f'move-{i:02d}', resized(layer, size), SMALL))
        opened = on_stage(read(shot('open')), rest)
        mask = outline(shot('mask-open'))
        opened = change(base, opened, mask, True) if kind == 'tray' else lid_over(base, opened, mask, 14)
        if kind == 'lid':
            about['shade'] = shade_of(about, opened, mask)
        layers.append(('open', opened, 1.0))
    if 'lit' in about['taken']:
        lit = change(whole, on_stage(read(shot('lit')), rest), np.zeros((high, wide), np.float32), False)
        layers.append(('lit', lit, 1.0))
    out = []
    for name, pixels, share in layers:
        box = bounds(pixels)
        if box is None:
            continue
        x, y, w, h = box
        out.append(dict(name=name, pixels=pixels[y:y + h, x:x + w], box=[v / share for v in box], share=share))
    return about, out, (wide, high)


def sheet_of(layers):
    """One picture of these layers, what they cover under their colours; each learns its place."""
    at, (wide, high) = place([l['pixels'].shape[1::-1] for l in layers])
    all_ = np.zeros((high, wide, 4), np.float32)
    for (x, y), l in zip(at, layers):
        h, w = l['pixels'].shape[:2]
        l['at'] = [x + 2, y + 2, w, h]
        room_w, room_h = (v * CELL for v in cell((w, h)))
        room = np.zeros((room_h, room_w, 4), np.float32)
        room[2:2 + h, 2:2 + w] = l['pixels']
        part = all_[y:y + room_h, x:x + room_w]
        part[..., :3] = spread(room)
        part[..., 3] = room[..., 3]
    colours = (all_[..., :3] * 255 + 0.5).astype(np.uint8)
    cover = np.repeat((all_[..., 3:] * 255 + 0.5).astype(np.uint8), 3, axis=2)
    return Image.fromarray(np.concatenate([colours, cover]))


def number(v, places=2):
    text = '%.*f' % (places, v)
    text = text.rstrip('0').rstrip('.') if '.' in text else text
    return ('0' if text in ('', '-0') else text) + ('.0f' if '.' not in text else 'f')


def numbers(values, places=2):
    return '{' + ', '.join(number(v, places) for v in values) + '}'


def row(name, about, layers, sheets):
    """The machine's entry in the table (src/orion/machine_table.cpp)."""
    view, port = about['view'], about['port']
    by_name = {l['name']: l for l in layers}

    def one(layer):
        return '{%s, %s}' % (numbers(by_name[layer]['at']), numbers(by_name[layer]['box'])) if layer in by_name else '{}'

    moves = [l['name'] for l in layers if l['name'].startswith('move')]
    array = 'k%sMoves' % ''.join(part.capitalize() for part in name.split('_'))
    lines = []
    if moves:
        lines = ['constexpr MachineLayer %s[] = {' % array, *('    %s,' % one(m) for m in moves), '};']
    rest = about['rest']
    screens = [port[n] for n in ('screen', 'second') if n in port]
    edge = port.get('edge')
    fields = [
        ('key', '"%s"' % name),
        ('sheet', '{%d, %d}' % sheets[0]),
        ('lid_sheet', '{%d, %d}' % (sheets[1] if len(sheets) > 1 else (0, 0))),
        ('rest', numbers([rest[0], rest[1], rest[2] - rest[0], rest[3] - rest[1]])),
        ('base', one('base')),
        ('shut', one('shut')),
        ('open', one('open')),
        ('lit', one('lit')),
        ('moves', array if moves else '{}'),
        ('view', '{%s, %s, %s, %s, %s, %s}' % (number(view['yaw']), number(view['pitch']), number(view['far']),
                                               number(view['focal']), numbers(view['look']), numbers(view['middle']))),
        ('port', 'MachinePort::%s' % port['kind']),
        ('seat', numbers(port['seat'])),
        ('face', numbers(port['face'], 4)),
        ('top', numbers(port['top'], 4)),
        ('into', numbers(port['into'], 4)),
        ('out', number(port.get('out') or 0)),
        ('shade', number(about.get('shade', 0))),
        ('floor', number(port['floor']) if port.get('floor') is not None else 'MachinePicture::kNoFloor'),
        ('has_edge', 'true' if edge else 'false'),
        ('edge', '{%s, %s}' % (numbers(edge[0]), numbers(edge[-1])) if edge else '{}'),
        ('screens', str(len(screens))),
        ('screen', '{%s}' % ', '.join('{%s}' % ', '.join(numbers(p) for p in s) for s in screens) if screens else '{}'),
    ]
    return '\n'.join(lines), '    {%s},' % ', '.join('.%s = %s' % field for field in fields)


def rows_of(text):
    """What a table (as it was written, or formatted since) has of each machine, by its name."""
    moves = {}
    for found in re.finditer(r'^constexpr MachineLayer k\w+Moves\[\] = \{\n.*?^\};$', text, re.M | re.S):
        moves[found.group(0).split('[]')[0].split()[-1]] = found.group(0)
    body = text[text.index('kMachines[] = {\n') + len('kMachines[] = {\n'):]
    body = body[:body.index('\n};')]
    rows = {}
    for one in re.split(r'\n(?=    \{\.key = )', body):
        array = re.search(r'\.moves = (k\w+Moves)', one)
        rows[re.search(r'\.key = "(\w+)"', one).group(1)] = (moves[array.group(1)] if array else '', one)
    return rows


TABLE = '''// ORION Media Center - Where each machine's picture has its parts, and where a game goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

// Written by tools/machines/pack.py together with assets/machines; not by hand.

#include "orion/machine_pictures.hpp"

namespace hui::orion
{

namespace
{

%s
constexpr MachinePicture kMachines[] = {
%s
};

} // namespace

std::span<const MachinePicture> machine_pictures()
{
    return kMachines;
}

} // namespace hui::orion
'''


def one_machine(job):
    shots, name = job
    about, layers, size = pack(os.path.join(shots, name))
    sheets, said = [], []
    for suffix, some in (('', [l for l in layers if not l['name'].startswith('move')]),
                         ('-lid', [l for l in layers if l['name'].startswith('move')])):
        if not some:
            continue
        sheet = sheet_of(some)
        path = os.path.join(OUT, name + suffix + '.jpg')
        sheet.save(path, quality=QUALITY, optimize=True)
        sheets.append((sheet.width, sheet.height // 2))
        used = sum(l['at'][2] * l['at'][3] for l in some) / (sheet.width * sheet.height / 2)
        said.append('%s %dx%d, %d%% used, %d KB' % (os.path.basename(path), *sheets[-1], 100 * used, os.path.getsize(path) // 1024))
    print('; '.join(said), flush=True)
    return row(name, about, layers, sheets)


if __name__ == '__main__':
    from multiprocessing import Pool

    shots, names = sys.argv[1], sys.argv[2:]
    kept = {}
    if names:
        with open(TABLE_FILE, encoding='utf-8') as f:
            kept = rows_of(f.read())
    names = names or sorted(n for n in os.listdir(shots) if os.path.exists(os.path.join(shots, n, 'about.json')))
    os.makedirs(OUT, exist_ok=True)
    with Pool(4) as pool:
        kept.update(zip(names, pool.map(one_machine, [(shots, name) for name in names], chunksize=1)))
    rows = [kept[name] for name in sorted(kept)]
    with open(TABLE_FILE, 'w', encoding='utf-8', newline='\n') as f:
        f.write(TABLE % ('\n'.join(moves for moves, _ in rows if moves), '\n'.join(line for _, line in rows)))
