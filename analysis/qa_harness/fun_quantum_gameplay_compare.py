#!/usr/bin/env python3
"""Compare the prepared r102 original and r104 native Quantumtorpedo crops."""
import argparse
from pathlib import Path
import re
import struct
from PIL import Image


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original', type=Path, help='original qa-io directory')
    ap.add_argument('native', type=Path, help='native capture directory')
    args = ap.parse_args()
    shots = (args.original / 'fun_proj_state.bin').read_bytes()
    telemetry = (args.original / 'telemetry.bin').read_bytes()
    if len(shots) % 472 or len(telemetry) % 256:
        raise ValueError('truncated original telemetry')
    for ot, nt in ((518, 418), (522, 422), (526, 426)):
        row = next((i for i in range(0, len(shots), 472) if struct.unpack_from('<I', shots, i)[0] == ot), None)
        telem = next((i for i in range(0, len(telemetry), 256) if struct.unpack_from('<I', telemetry, i + 0xe4)[0] == ot), None)
        if row is None or telem is None or struct.unpack_from('<I', shots, row + 8)[0] != 1:
            raise ValueError(f'missing original shot or camera for tick {ot}')
        lines = (args.native / f'capture-track-0-tick-{nt}.txt').read_text().splitlines()
        head = re.fullmatch(r'tick=(\d+) camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=1', lines[0])
        shot = re.fullmatch(r'weapon=7 lifetime=(-?\d+) layer=(-?\d+) position=([^ ]+)(?: direction=[^ ]+)? screen=(-?\d+),(-?\d+)', lines[1])
        if not head or not shot or int(head[1]) != nt:
            raise ValueError(f'invalid native trace tick {nt}')
        original_life = struct.unpack_from('<h', shots, row + 88 + 46)[0]
        original_position = struct.unpack_from('<3f', shots, row + 88)
        native_position = tuple(float(x) for x in shot[3].split(','))
        if original_life != int(shot[1]) or any(struct.pack('<f', a) != struct.pack('<f', b) for a, b in zip(original_position, native_position)):
            raise ValueError(f'projectile state differs at original={ot}, native={nt}')
        ox, oy = struct.unpack_from('<ii', telemetry, telem + 0xdc)
        if (ox, oy - 120) != (int(head[2]), int(head[3])):
            raise ValueError(f'camera differs at original={ot}, native={nt}')
        sx, sy = int(shot[4]), int(shot[5]) - 120
        box = (sx - 15, sy - 15, sx + 15, sy + 15)
        original_image = Image.open(args.original / 'frames_full' / f'frame_full_{ot:06d}.ppm').crop((0, 20, 640, 240)).convert('RGB')
        native_image = Image.open(args.native / f'capture-track-0-tick-{nt}.png').crop((0, 120, 640, 340)).convert('RGB')
        if box[0] < 0 or box[1] < 0 or box[2] > 640 or box[3] > 220:
            raise ValueError('projectile comparison is outside viewport')
        diff565 = 0
        max8 = 0
        def rgb565(rgb):
            return (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3
        for y in range(box[1], box[3]):
            for x in range(box[0], box[2]):
                a, b = original_image.getpixel((x, y)), native_image.getpixel((x, y))
                diff565 += rgb565(a) != rgb565(b)
                max8 = max(max8, *(abs(a[i] - b[i]) for i in range(3)))
        print(f'original={ot} native={nt} lifetime={original_life} screen={sx},{sy} pixels565_mismatched={diff565}/900 max_rgb8_delta={max8}')
        if diff565:
            raise ValueError('projectile-region RGB565 mismatch')


if __name__ == '__main__':
    main()
