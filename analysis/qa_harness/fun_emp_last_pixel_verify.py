#!/usr/bin/env python3
"""Attribute the remaining EMP-frame pixel to the Original victim draw."""
import argparse
from pathlib import Path
import struct
import numpy as np
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('original', type=Path, help='r161 Original qa-io')
p.add_argument('mesh', type=Path, help='r181 Original qa-io')
p.add_argument('effects', type=Path, help='r162 Original qa-io')
p.add_argument('native', type=Path, help='pre-HUD native captures')
a = p.parse_args()
area = 640 * 220
pixel = 97 * 640 + 368

def rgb565(path):
    rgb = np.asarray(Image.open(path).convert('RGB')).astype(np.uint16)
    return ((rgb[:, :, 0] >> 3) << 11) | ((rgb[:, :, 1] >> 2) << 5) | (rgb[:, :, 2] >> 3)

original = rgb565(a.original / 'frames/frame_000545.ppm')
independent = rgb565(a.mesh / 'frames/frame_000545.ppm')
native = rgb565(a.native / 'deathmatch-track-0-tick-441.png')
if not np.array_equal(original[:220, 154:], independent[:220, 154:]):
    raise ValueError('independent Original overlap differs')
if (int(original[97, 368]), int(native[172, 214])) != (0x0800, 0x1000):
    raise ValueError('unexpected final pixel values')
mesh = (a.mesh / 'fun_car_mesh_pixels.bin').read_bytes()
stride = 20 + 0x2e8 + area * 4
if len(mesh) != 4 * stride or struct.unpack_from('<I', mesh, stride)[0] != 545:
    raise ValueError('unexpected mesh capture')
start = stride + 20 + 0x2e8
before = struct.unpack_from('<H', mesh, start + pixel * 2)[0]
after = struct.unpack_from('<H', mesh, start + area * 2 + pixel * 2)[0]
if (before, after) != (0x52cb, 0x0800):
    raise ValueError('target draw did not produce the expected pixel')
effects = (a.effects / 'fun_hit_effect_pixels.bin').read_bytes()
effect_stride = 144 + area * 4
if len(effects) % effect_stride:
    raise ValueError('unexpected effect capture')
unchanged = 0
for offset in range(0, len(effects), effect_stride):
    if struct.unpack_from('<I', effects, offset)[0] != 545:
        continue
    start = offset + 144
    b = struct.unpack_from('<H', effects, start + pixel * 2)[0]
    c = struct.unpack_from('<H', effects, start + area * 2 + pixel * 2)[0]
    if (b, c) == (0x0800, 0x0800):
        unchanged += 1
if unchanged != 3:
    raise ValueError('expected all three upper-viewport effect draws to preserve the pixel')
print('PASS: target mesh writes 0x0800 over 0x52cb; three effect draws preserve it; native final is 0x1000')
