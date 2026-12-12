#!/usr/bin/env python3
"""Verify the prepared Original EMP victim's body-draw evidence."""
import argparse
from pathlib import Path
import struct
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='r161 Original qa-io')
parser.add_argument('draw', type=Path, help='r177 Original qa-io')
parser.add_argument('native_before', type=Path, help='r176 native captures')
args = parser.parse_args()
area = 640 * 220
stride = 20 + 0x2e8 + 4 * area
data = (args.draw / 'fun_car_mesh_pixels.bin').read_bytes()
if len(data) != 4 * stride:
    raise ValueError('expected four target mesh draws')

def image565(path):
    rgb = np.asarray(Image.open(path).convert('RGB')).astype(np.uint16)
    return ((rgb[:, :, 0] >> 3) << 11) | ((rgb[:, :, 1] >> 2) << 5) | (rgb[:, :, 2] >> 3)

for tick, native_tick, dx, dy, rec, expected_overlap, expected_surviving in (
        (529, 425, -149, 77, 1, 0, 0),
        (538, 434, -153, 76, 3, 373, 229)):
    original = image565(args.original / 'frames' / f'frame_{tick:06}.ppm')
    independent = image565(args.draw / 'frames' / f'frame_{tick:06}.ppm')
    crop = np.s_[60:145, 285:390]
    if not np.array_equal(original[crop], independent[crop]):
        raise ValueError('independent Original crop differs')
    base = rec * stride
    if struct.unpack_from('<3I', data, base) != (tick, 640, 220):
        raise ValueError('unexpected draw header')
    start = base + 20 + 0x2e8
    before = np.frombuffer(data, dtype='<u2', count=area, offset=start).reshape(220, 640)
    after = np.frombuffer(data, dtype='<u2', count=area, offset=start + area * 2).reshape(220, 640)
    native = image565(args.native_before / f'deathmatch-track-0-tick-{native_tick}.png')
    diff = original[crop] != native[60+dy:145+dy, 285+dx:390+dx]
    changed = before[crop] != after[crop]
    overlap = int((changed & diff).sum())
    surviving = int((changed & diff & (after[crop] == original[crop])).sum())
    if (overlap, surviving) != (expected_overlap, expected_surviving):
        raise ValueError('unexpected body-draw attribution')
    scene = (args.draw / f'scene_records_{tick:06}.bin').read_bytes()
    angles = struct.unpack_from('<3h', scene, 44 + 24)
    if angles != ((0, 0, 0) if tick == 529 else (0, 0, -88)):
        raise ValueError(f'unexpected target scene angles {angles}')
    print(f'tick={tick} scene_angles={angles} residual={diff.sum()} '
          f'body_overlap={overlap} body_survives={surviving}')
print('PASS: bounded Original victim body-draw evidence')
