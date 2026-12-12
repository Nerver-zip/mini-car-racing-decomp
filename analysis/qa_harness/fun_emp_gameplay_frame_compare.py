#!/usr/bin/env python3
"""Compare bounded EMP gameplay crops after registering their backgrounds.

The Original upper split-screen viewport tracks P1; Native tracks P0. This
reports image differences and deliberately does not assert scene parity.
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='Original frames directory')
parser.add_argument('native', type=Path, help='native capture output directory')
parser.add_argument('--max-target-differences', type=int, nargs=7, help='per-frame regression limits')
parser.add_argument('--max-overlap-differences', type=int, nargs=7,
                    help='per-frame limits over the complete overlapping pre-HUD viewport')
args = parser.parse_args()
mask = np.ones((180, 200), dtype=bool)
mask[40:125, 65:170] = False  # exclude the impact target from registration
def rgb565(rgb):
    value = rgb.astype(np.uint16)
    return ((value[:, :, 0] >> 3) << 11) | ((value[:, :, 1] >> 2) << 5) | (value[:, :, 2] >> 3)

for index, (original_tick, native_tick) in enumerate(((529, 425), (530, 426), (534, 430), (538, 434),
                                   (545, 441), (560, 456), (579, 475))):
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
            differences = background != other
            candidates.append((int(differences[mask].sum()), dx, dy))
    background_diff, dx, dy = min(candidates)
    target = original[60:145, 285:390]
    native_target = native[60 + dy:145 + dy, 285 + dx:390 + dx]
    differences = target != native_target
    x0, x1 = max(0, -dx), min(640, 640 - dx)
    y0, y1 = max(0, -dy), min(220, 480 - dy)
    overlap = original[y0:y1, x0:x1] != native[y0+dy:y1+dy, x0+dx:x1+dx]
    print(f'Original={original_tick} native={native_tick} offset={dx},{dy} '
          f'background_different={background_diff}/{int(mask.sum())} '
          f'target_different={int(differences.sum())}/{differences.size} '
          f'overlap_different={int(overlap.sum())}/{overlap.size}')

    if args.max_target_differences is not None and int(differences.sum()) > args.max_target_differences[index]:
        raise SystemExit(f'frame {original_tick}: target difference exceeds regression limit')
    if args.max_overlap_differences is not None and int(overlap.sum()) > args.max_overlap_differences[index]:
        raise SystemExit(f'frame {original_tick}: overlapping viewport difference exceeds regression limit')
