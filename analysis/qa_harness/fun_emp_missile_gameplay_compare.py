#!/usr/bin/env python3
"""Compare state-aligned in-game EMP missile frames from Original and native."""
import argparse
from pathlib import Path
import re
import struct
from PIL import Image, ImageDraw


def rgb565(pixel):
    return ((pixel[0] >> 3) << 11) | ((pixel[1] >> 2) << 5) | (pixel[2] >> 3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path, help='r156 Original qa-io directory')
    parser.add_argument('native', type=Path, help='r156 native fixture capture directory')
    parser.add_argument('--output', type=Path, required=True, help='ignored output directory for gameplay crops')
    args = parser.parse_args()
    states = (args.original / 'fun_proj_state.bin').read_bytes()
    telemetry = (args.original / 'telemetry.bin').read_bytes()
    draws = (args.original / 'fun_emp_missile_mesh_pixels.bin').read_bytes()
    area, stride = 640 * 220, 20 + 0x2e8 + 640 * 220 * 4
    if len(states) % 472 or len(telemetry) % 256 or len(draws) != 4 * stride:
        raise ValueError('invalid input capture')
    args.output.mkdir(parents=True, exist_ok=True)
    full = Image.new('RGB', (1280, 480), (20, 20, 20))
    detail = Image.new('RGB', (640, 480), (20, 20, 20))
    full_labels, detail_labels = ImageDraw.Draw(full), ImageDraw.Draw(detail)
    for pair, (ot, nt, draw_start) in enumerate(((504, 400, 0), (510, 406, 2))):
        row = next((i for i in range(0, len(states), 472)
                    if struct.unpack_from('<I', states, i)[0] == ot), None)
        telem = next((i for i in range(0, len(telemetry), 256)
                      if struct.unpack_from('<I', telemetry, i + 0xe4)[0] == ot), None)
        if row is None or telem is None or struct.unpack_from('<I', states, row + 8)[0] != 1:
            raise ValueError(f'missing Original single-shot state at {ot}')
        lines = (args.native / f'capture-track-0-tick-{nt}.txt').read_text().splitlines()
        head = re.fullmatch(r'tick=(\d+) camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=1', lines[0])
        if not head or int(head[1]) != nt or len(lines) != 2:
            raise ValueError(f'invalid native state at {nt}')
        ox, oy = struct.unpack_from('<ii', telemetry, telem + 0xdc)
        if (ox, oy - 120) != (int(head[2]), int(head[3])):
            raise ValueError('camera mismatch')
        max_error = 0.0
        for index, line in enumerate(lines[1:]):
            shot = re.fullmatch(r'weapon=6 lifetime=(-?\d+) layer=(-?\d+) position=([^ ]+) direction=([^ ]+) screen=(-?\d+),(-?\d+)', line)
            if not shot:
                raise ValueError('invalid native shot')
            offset = row + 88 + 48 * index
            original = struct.unpack_from('<6f', states, offset)
            native = tuple(float(v) for v in (shot[3] + ',' + shot[4]).split(','))
            max_error = max(max_error, *(abs(a - b) for a, b in zip(original, native)))
            if int(shot[1]) != struct.unpack_from('<h', states, offset + 46)[0]:
                raise ValueError('lifetime mismatch')
        if max_error > 2e-6:
            raise ValueError(f'projectile state differs by {max_error}')
        original = Image.open(args.original / 'frames_full' / f'frame_full_{ot:06}.ppm').convert('RGB').crop((0, 20, 640, 240))
        native = Image.open(args.native / f'capture-track-0-tick-{nt}.png').convert('RGB').crop((0, 120, 640, 340))
        original.save(args.output / f'original-{ot}.png')
        native.save(args.output / f'native-{nt}.png')
        mask = set()
        for j in range(draw_start, draw_start + 1):
            if struct.unpack_from('<I', draws, j * stride)[0] != ot:
                raise ValueError('wrong Original draw tick')
            off = j * stride + 20 + 0x2e8
            for i in range(area):
                if draws[off + 2*i:off + 2*i+2] != draws[off + area*2 + 2*i:off + area*2 + 2*i+2]:
                    mask.add(i)
        op, np = original.load(), native.load()
        mesh_diff = sum(rgb565(op[i % 640, i // 640]) != rgb565(np[i % 640, i // 640]) for i in mask)
        box = (245, 65, 305, 105)
        region_diff = sum(rgb565(op[x,y]) != rgb565(np[x,y]) for y in range(box[1], box[3]) for x in range(box[0], box[2]))
        frame_diff = sum(rgb565(op[x,y]) != rgb565(np[x,y]) for y in range(220) for x in range(640))
        print(f'original={ot} native={nt} max_state_error={max_error:.9g} '
              f'original_mesh_pixels={len(mask)} mesh_pixel_mismatches={mesh_diff} '
              f'region_mismatches={region_diff}/2400 viewport_mismatches={frame_diff}/140800')
        for column, (label, image) in enumerate(((f'Original tick {ot}', original), (f'Native tick {nt}', native))):
            full.paste(image, (column*640, pair*240+20))
            full_labels.text((column*640+4, pair*240+3), label, fill='white')
            enlarged = image.crop((235, 60, 315, 110)).resize((320, 200), Image.Resampling.NEAREST)
            detail.paste(enlarged, (column*320, pair*240+20))
            detail_labels.text((column*320+4, pair*240+3), label, fill='white')
    full.save(args.output / 'emp_missile-gameplay-views.png')
    detail.save(args.output / 'emp_missile-gameplay-detail.png')


if __name__ == '__main__':
    main()
