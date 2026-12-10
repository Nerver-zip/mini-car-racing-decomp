#!/usr/bin/env python3
"""Attribute two prepared EMP-frame residuals to captured target shadow draws."""
import argparse
from pathlib import Path
import struct
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('baseline', type=Path, help='r161 Original frames directory')
parser.add_argument('capture', type=Path, help='r170 Original qa-io directory')
parser.add_argument('before', type=Path, help='r168 native capture directory')
parser.add_argument('after', type=Path, help='r172 native capture directory')
args = parser.parse_args()
area = 640 * 220
stride = 16 + 0x2b0 + area * 4
data = (args.capture / 'fun_swarmer_shadow_pixels.bin').read_bytes()
if len(data) != 4 * stride:
    raise ValueError('expected four bounded shadow draw captures')

def image565(path):
    rgb = np.asarray(Image.open(path).convert('RGB')).astype(np.uint16)
    return ((rgb[:, :, 0] >> 3) << 11) | ((rgb[:, :, 1] >> 2) << 5) | (rgb[:, :, 2] >> 3)

for original_tick, native_tick, dx, dy, record, expected_before, expected_after, expected_attribution in (
        (529, 425, -149, 77, 1, 121, 26, 81),
        (538, 434, -153, 76, 3, 473, 378, 61)):
    original = image565(args.baseline / f'frame_{original_tick:06}.ppm')
    independent = image565(args.capture / 'frames' / f'frame_{original_tick:06}.ppm')
    crop = np.s_[60:145, 285:390]
    if not np.array_equal(original[crop], independent[crop]):
        raise ValueError(f'tick {original_tick}: independent Original target crop differs')
    offset = record * stride
    tick, width, height, _ = struct.unpack_from('<4I', data, offset)
    if (tick, width, height) != (original_tick, 640, 220):
        raise ValueError('unexpected capture record')
    start = offset + 16 + 0x2b0
    source = np.frombuffer(data, dtype='<u2', count=area, offset=start).reshape(220, 640)
    drawn = np.frombuffer(data, dtype='<u2', count=area, offset=start + area * 2).reshape(220, 640)
    changed = source != drawn
    if changed.sum() != 791 or not np.all(drawn[changed] == 0x2924):
        raise ValueError('unexpected Original target shadow draw')
    old = image565(args.before / f'deathmatch-track-0-tick-{native_tick}.png')[60+dy:145+dy, 285+dx:390+dx]
    new = image565(args.after / f'deathmatch-track-0-tick-{native_tick}.png')[60+dy:145+dy, 285+dx:390+dx]
    old_diff = original[crop] != old
    new_diff = original[crop] != new
    surviving = changed[crop] & (original[crop] == drawn[crop])
    attributed = int((surviving & old_diff).sum())
    if (int(old_diff.sum()), int(new_diff.sum()), attributed) != (expected_before, expected_after, expected_attribution):
        raise ValueError(f'tick {original_tick}: unexpected residuals')
    print(f'Original={original_tick} native={native_tick} shadow_writes=791 '
          f'old_shadow_mismatches={attributed} target_different={old_diff.sum()}->{new_diff.sum()}/8925')
print('PASS: two independently captured target-shadow comparisons')
