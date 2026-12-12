#!/usr/bin/env python3
"""Compare prepared world-47 banked Plasma gameplay in the Original and native port."""
import argparse
from pathlib import Path
import re

import numpy as np
from PIL import Image, ImageDraw
from fun_proj_compare import parse_proj_state

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='Original qa-io directory')
parser.add_argument('native', type=Path, help='native capture directory')
parser.add_argument('output', type=Path, help='ignored image output directory')
parser.add_argument('--expect-matched-regions', action='store_true')
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
records = parse_proj_state((args.original / 'fun_proj_state.bin').read_bytes())


def rgb565(image):
    rgb = np.asarray(image.convert('RGB')).astype(np.uint16)
    return (rgb[:, :, 0] >> 3) << 11 | (rgb[:, :, 1] >> 2) << 5 | (rgb[:, :, 2] >> 3)


canvas = Image.new('RGB', (1280, 960), '#151a22')
detail = Image.new('RGB', (800, 600), '#151a22')
labels = ImageDraw.Draw(canvas)
detail_labels = ImageDraw.Draw(detail)
for index, (original_tick, native_tick) in enumerate(((506, 402), (508, 404))):
    row = records[original_tick]
    trace = (args.native / f'capture-track-0-tick-{native_tick}.txt').read_text()
    matches = re.findall(r'^weapon=2 lifetime=(-?\d+) layer=(\d+) position=([^ ]+) direction=([^ ]+) screen=(-?\d+),(-?\d+)$', trace, re.M)
    if row['count'] != 1 or len(matches) != 1:
        raise ValueError(f'unexpected projectile count at {original_tick}/{native_tick}')
    lifetime, layer, xyz, direction, sx, sy = matches[0]
    shot = row['slots'][0]
    actual = tuple(map(float, (xyz + ',' + direction).split(',')))
    expected = tuple(shot[k] for k in ('x', 'y', 'z', 'dx', 'dy', 'dz'))
    error = max(abs(x - y) for x, y in zip(actual, expected))
    if error > 3e-5 or int(lifetime) != shot['lifetime'] or int(layer) != shot['layer']:
        raise ValueError(f'projectile state differs at {original_tick}/{native_tick}: {error}')
    sx, sy = int(sx), int(sy)
    original = Image.open(args.original / 'frames' / f'frame_{original_tick:06}.ppm').convert('RGB')
    native = Image.open(args.native / f'capture-track-0-tick-{native_tick}.png').convert('RGB').crop((0, 0, 640, 460))
    if original.size != (640, 460) or not (50 <= sx < 590 and 35 <= sy < 425):
        raise ValueError('unexpected viewport or off-screen projectile')
    differences = rgb565(original) != rgb565(native)
    region = differences[sy-20:sy+20, sx-30:sx+30]
    expected_sign = 1 if index == 0 else -1
    if expected_sign * actual[4] <= 0 or expected_sign * expected[4] <= 0:
        raise ValueError("expected direction change is missing")
    if args.expect_matched_regions and region.any():
        raise ValueError(f'projectile region differs at {original_tick}/{native_tick}: {region.sum()} pixels')
    print(f'Original={original_tick} native={native_tick} max_state_error={error:.9g} '
          f'full_view_different={differences.sum()}/{differences.size} '
          f'projectile_region_different={region.sum()}/{region.size}')
    for x, source, name, tick in ((0, original, 'Original', original_tick), (640, native, 'Native', native_tick)):
        labels.text((x + 5, index * 480 + 3), f'{name} tick {tick}', fill='white')
        canvas.paste(source, (x, index * 480 + 20))
    box = (sx - 50, sy - 35, sx + 50, sy + 35)
    for x, source, name, tick in ((0, original, 'Original', original_tick), (400, native, 'Native', native_tick)):
        detail_labels.text((x + 5, index * 300 + 3), f'{name} tick {tick}', fill='white')
        detail.paste(source.crop(box).resize((400, 280), Image.Resampling.NEAREST), (x, index * 300 + 20))
canvas.save(args.output / 'world47-bank-plasma-gameplay.png')
detail.save(args.output / 'world47-bank-plasma-detail.png')
print('PASS: two state-aligned gameplay frame pairs')
