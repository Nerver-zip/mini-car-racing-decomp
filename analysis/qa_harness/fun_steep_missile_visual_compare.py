#!/usr/bin/env python3
"""Compare actual Original and native world-43 Missile gameplay captures."""
import argparse
from pathlib import Path
import re
import numpy as np
from PIL import Image, ImageDraw
from fun_proj_compare import parse_proj_state

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('original', type=Path, help='Original qa-io')
p.add_argument('native', type=Path, help='native capture directory')
p.add_argument('output', type=Path, help='ignored directory for image comparisons')
p.add_argument('--expect-matched-regions', action='store_true',
               help='require exact RGB565 equality in the two missile regions')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
records = parse_proj_state((a.original / 'fun_proj_state.bin').read_bytes())
shots = []
for ot, nt in ((504, 400), (544, 440), (564, 460), (584, 480), (604, 500)):
    row = records[ot]
    trace = (a.native / f'capture-track-0-tick-{nt}.txt').read_text()
    matches = re.findall(r'^weapon=3 lifetime=(-?\d+) layer=(\d+) position=([^ ]+) direction=([^ ]+) screen=(-?\d+),(-?\d+)$', trace, re.M)
    if row['count'] != 1 or len(matches) != 1:
        raise ValueError(f'unexpected projectile count at {ot}/{nt}')
    life, layer, xyz, direction, sx, sy = matches[0]
    slot = row['slots'][0]
    actual = tuple(map(float, (xyz + ',' + direction).split(',')))
    expected = tuple(slot[k] for k in ('x', 'y', 'z', 'dx', 'dy', 'dz'))
    error = max(abs(x - y) for x, y in zip(actual, expected))
    if error > 2e-7 or int(life) != slot['lifetime'] or int(layer) != slot['layer']:
        raise ValueError(f'projectile state differs at {ot}/{nt}')
    shots.append((ot, nt, int(sx), int(sy), error))
    print(f'Original={ot} native={nt} max_state_error={error:.9g} screen={sx},{sy}')

canvas = Image.new('RGB', (1280, 960), '#151a22')
labels = ImageDraw.Draw(canvas)
detail = Image.new('RGB', (800, 600), '#151a22')
detail_labels = ImageDraw.Draw(detail)
def rgb565(rgb):
    x = np.asarray(rgb).astype(np.uint16)
    return ((x[:, :, 0] >> 3) << 11) | ((x[:, :, 1] >> 2) << 5) | (x[:, :, 2] >> 3)
for index, (ot, nt, sx, sy, _) in enumerate(shots[:2]):
    orig = Image.open(a.original / 'frames' / f'frame_{ot:06}.ppm').convert('RGB')
    native = Image.open(a.native / f'capture-track-0-tick-{nt}.png').convert('RGB').crop((0, 0, 640, 460))
    if orig.size != (640, 460) or not (30 <= sx < 610 and 20 <= sy < 440):
        raise ValueError('unexpected viewport or off-screen selected projectile')
    differences = rgb565(orig) != rgb565(native)
    region = differences[sy-20:sy+20, sx-30:sx+30]
    if a.expect_matched_regions and region.any():
        raise ValueError(f'missile region differs at {ot}/{nt}: {region.sum()} pixels')
    print(f'Original={ot} native={nt} full_view_different={differences.sum()}/{differences.size} '
          f'projectile_region_different={region.sum()}/{region.size}')
    y = index * 480
    labels.text((5, y + 3), f'Original tick {ot}', fill='white')
    labels.text((645, y + 3), f'Native tick {nt}', fill='white')
    canvas.paste(orig, (0, y + 20))
    canvas.paste(native, (640, y + 20))
    top = index * 300
    detail_labels.text((5, top + 3), f'Original tick {ot}', fill='white')
    detail_labels.text((405, top + 3), f'Native tick {nt}', fill='white')
    box = (sx - 50, sy - 35, sx + 50, sy + 35)
    for x, source in ((0, orig), (400, native)):
        detail.paste(source.crop(box).resize((400, 280), Image.Resampling.NEAREST), (x, top + 20))
canvas.save(a.output / 'world43-missile-gameplay.png')
detail.save(a.output / 'world43-missile-detail.png')
print('PASS: five state-aligned samples; two visible gameplay frame pairs')
