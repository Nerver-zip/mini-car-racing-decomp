#!/usr/bin/env python3
"""Compare the accepted-hit Missile explosion (slot 13) in pre-HUD frames.

Original pairs come from a plain (no scene dump) Original run; native pairs come
from the prepared native fixture. Each pair is registered on the background
(target excluded), as in fun_emp_gameplay_frame_compare.py, and reports RGB565
mismatches over the struck-car crop, the explosion box and the overlapping
viewport. The pre-hit baseline pair (Original 530 / native 426) shows the
registration error with no explosion. This reports image differences and does
not assert scene parity.
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='Original frames directory (plain run)')
parser.add_argument('native', type=Path, help='native capture output directory')
parser.add_argument('--pairs', default='530:426,531:427,532:428,536:432,545:441',
                    help='comma-separated original:native tick pairs')
args = parser.parse_args()

mask = np.ones((180, 200), dtype=bool)
mask[40:125, 65:170] = False  # exclude the struck car from registration


def rgb565(rgb):
    value = rgb.astype(np.uint16)
    return ((value[:, :, 0] >> 3) << 11) | ((value[:, :, 1] >> 2) << 5) | (value[:, :, 2] >> 3)


totals = {'crop': 0, 'box': 0, 'overlap': 0}
for pair in args.pairs.split(','):
    original_tick, native_tick = (int(v) for v in pair.split(':'))
    original = np.asarray(Image.open(args.original / f'frame_{original_tick:06}.ppm').convert('RGB'))
    native = np.asarray(Image.open(args.native / f'deathmatch-track-0-tick-{native_tick}.png').convert('RGB'))
    if original.shape != (460, 640, 3) or native.shape != (480, 640, 3):
        raise ValueError('unexpected capture dimensions')
    original = rgb565(original)
    native = rgb565(native)
    background = original[20:200, 220:420]
    candidates = []
    for dy in range(70, 86):
        for dx in range(-160, -139):
            other = native[20 + dy:200 + dy, 220 + dx:420 + dx]
            candidates.append((int((background != other)[mask].sum()), dx, dy))
    background_diff, dx, dy = min(candidates)
    # Struck-car crop (as the EMP comparer) and the explosion box (28x34 at 319,76 in the upper view).
    crop = original[60:145, 285:390]
    native_crop = native[60 + dy:145 + dy, 285 + dx:390 + dx]
    crop_diff = int((crop != native_crop).sum())
    box = original[76:110, 319:347]
    native_box = native[76 + dy:110 + dy, 319 + dx:347 + dx]
    box_diff = int((box != native_box).sum())
    x0, x1 = max(0, -dx), min(640, 640 - dx)
    y0, y1 = max(0, -dy), min(220, 480 - dy)
    overlap = original[y0:y1, x0:x1] != native[y0 + dy:y1 + dy, x0 + dx:x1 + dx]
    overlap_diff = int(overlap.sum())
    totals['crop'] += crop_diff
    totals['box'] += box_diff
    totals['overlap'] += overlap_diff
    print(f'Original={original_tick} native={native_tick} offset={dx},{dy} '
          f'background_different={background_diff}/{int(mask.sum())} '
          f'crop_different={crop_diff}/{crop.size} box_different={box_diff}/{box.size} '
          f'overlap_different={overlap_diff}/{overlap.size}')
print('totals', totals)
