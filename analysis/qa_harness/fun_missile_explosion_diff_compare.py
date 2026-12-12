#!/usr/bin/env python3
"""Compare the Missile explosion as a frame difference (after registration).

Original explosion = control frame minus the protected frame at the same tick
(the absorbed hit draws nothing and P1 has not moved yet). Native explosion =
native frame minus the native pre-hit frame. Each side's changed pixels are
compared in the registered upper viewport. Car paint is common to both sides
and cancels, so only the explosion remains. This is a bounded image comparison.
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('control', type=Path, help='Original control frames directory (plain run)')
parser.add_argument('protected', type=Path, help='Original protected frames directory (plain run)')
parser.add_argument('native', type=Path, help='native capture output directory')
parser.add_argument('--offset', default='-144,77', help='registration dx,dy from fun_missile_impact_frame_compare.py')
parser.add_argument('--pairs', default='531:426:427', help='original_tick:native_pre_tick:native_tick triples')
args = parser.parse_args()
dx, dy = (int(v) for v in args.offset.split(','))


def rgb565(rgb):
    value = rgb.astype(np.uint16)
    return ((value[:, :, 0] >> 3) << 11) | ((value[:, :, 1] >> 2) << 5) | (value[:, :, 2] >> 3)


def load_original(directory, tick):
    return rgb565(np.asarray(Image.open(directory / f'frame_{tick:06}.ppm').convert('RGB')))


def load_native(tick):
    return rgb565(np.asarray(Image.open(args.native / f'deathmatch-track-0-tick-{tick}.png').convert('RGB')))


for triple in args.pairs.split(','):
    original_tick, pre_tick, native_tick = (int(v) for v in triple.split(':'))
    control = load_original(args.control, original_tick)
    protected = load_original(args.protected, original_tick)
    native_pre = load_native(pre_tick)
    native = load_native(native_tick)
    # Upper viewport only (0..219), registered with the native frame.
    orig_region = (slice(0, 220), slice(0, 640))
    orig_change = control[orig_region] != protected[orig_region]
    y0, y1 = max(0, -dy), min(220, 480 - dy)
    x0, x1 = max(0, -dx), min(640, 640 - dx)
    rows = slice(y0, y1)
    cols = slice(x0, x1)
    o_rows = slice(y0, y1)
    o_cols = slice(x0, x1)
    n_rows = slice(y0 + dy, y1 + dy)
    n_cols = slice(x0 + dx, x1 + dx)
    orig_mask = orig_change[o_rows, o_cols]
    nat_mask = native[n_rows, n_cols] != native_pre[n_rows, n_cols]
    value_mismatch = orig_mask & nat_mask & (control[o_rows, o_cols] != native[n_rows, n_cols])
    print(f'Original={original_tick} native={pre_tick}->{native_tick} offset={dx},{dy} '
          f'original_changed={int(orig_mask.sum())} native_changed={int(nat_mask.sum())} '
          f'changed_in_one_only={int((orig_mask ^ nat_mask).sum())} '
          f'value_mismatch_on_both={int(value_mismatch.sum())}')
    # Explosion box (28x34 at 319,76 in Original upper coordinates) only.
    box_o = (slice(76, 110), slice(319, 347))
    box_n = (slice(76 + dy, 110 + dy), slice(319 + dx, 347 + dx))
    box_orig = control[box_o] != protected[box_o]
    box_nat = native[box_n] != native_pre[box_n]
    box_value = box_orig & box_nat & (control[box_o] != native[box_n])
    outside_nat = nat_mask.sum() - box_nat.sum()
    print(f'  explosion box: original_changed={int(box_orig.sum())} native_changed={int(box_nat.sum())} '
          f'changed_in_one_only={int((box_orig ^ box_nat).sum())} '
          f'value_mismatch_on_both={int(box_value.sum())} '
          f'native_changed_outside_box={int(outside_nat)}')
