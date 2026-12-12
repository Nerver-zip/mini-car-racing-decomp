#!/usr/bin/env python3
"""Compare state-aligned original and native Laser gameplay screenshots."""
import argparse
from pathlib import Path
import re
import struct
from PIL import Image


def rgb565(pixel):
    return (pixel[0] >> 3) << 11 | (pixel[1] >> 2) << 5 | pixel[2] >> 3


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original', type=Path, help='original qa-io directory')
    ap.add_argument('native', type=Path, help='native capture directory')
    args = ap.parse_args()
    states = (args.original / 'fun_proj_state.bin').read_bytes()
    telemetry = (args.original / 'telemetry.bin').read_bytes()
    draws = (args.original / 'fun_weapon_visual_pixels.bin').read_bytes()
    if len(states) % 472 or len(telemetry) % 256:
        raise ValueError('truncated telemetry')
    for ot, nt in ((504, 404), (508, 408), (510, 410), (514, 414), (516, 416)):
        row = next((i for i in range(0, len(states), 472) if struct.unpack_from('<I', states, i)[0] == ot), None)
        telem = next((i for i in range(0, len(telemetry), 256) if struct.unpack_from('<I', telemetry, i+0xe4)[0] == ot), None)
        if row is None or telem is None or struct.unpack_from('<I', states, row+8)[0] != 2:
            raise ValueError(f'missing original shots or camera at {ot}')
        lines = (args.native / f'deathmatch-track-0-tick-{nt}.txt').read_text().splitlines()
        head = re.fullmatch(r'tick=(\d+) camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=2', lines[0])
        if not head or int(head[1]) != nt or len(lines) != 3:
            raise ValueError(f'invalid native trace at {nt}')
        ox, oy = struct.unpack_from('<ii', telemetry, telem + 0xdc)
        if (ox, oy-120) != (int(head[2]), int(head[3])):
            raise ValueError(f'camera differs at {ot}/{nt}')
        positions = []
        for index, line in enumerate(lines[1:]):
            match = re.fullmatch(r'weapon=4 lifetime=(-?\d+) layer=(-?\d+) position=([^ ]+) direction=([^ ]+) screen=(-?\d+),(-?\d+)', line)
            if not match:
                raise ValueError(f'invalid native shot at {nt}')
            base = row + 88 + 48 * index
            original_vectors = struct.unpack_from('<6f', states, base)
            native_vectors = tuple(float(x) for x in (match[3] + ',' + match[4]).split(','))
            if len(native_vectors) != 6 or any(struct.pack('<f', a) != struct.pack('<f', b) for a,b in zip(original_vectors,native_vectors)):
                raise ValueError(f'shot {index} position or direction differs at {ot}/{nt}')
            if struct.unpack_from('<h', states, base+46)[0] != int(match[1]):
                raise ValueError(f'shot {index} lifetime differs at {ot}/{nt}')
            positions.append((int(match[5]), int(match[6])-120))
        cx = (positions[0][0] + positions[1][0]) // 2
        cy = (positions[0][1] + positions[1][1]) // 2
        box = (cx-30, cy-20, cx+31, cy+21)
        if box[0] < 0 or box[1] < 0 or box[2] > 640 or box[3] > 220:
            raise ValueError('comparison box outside viewport')
        original = Image.open(args.original / 'frames_full' / f'frame_full_{ot:06}.ppm').crop((0,20,640,240)).convert('RGB')
        native = Image.open(args.native / f'deathmatch-track-0-tick-{nt}.png').crop((0,120,640,340)).convert('RGB')
        mismatches = sum(rgb565(original.getpixel((x,y))) != rgb565(native.getpixel((x,y)))
                         for y in range(box[1],box[3]) for x in range(box[0],box[2]))
        print(f'original={ot} native={nt} shots=2 box={box} rgb565_mismatches={mismatches}/2501')
        if ot == 504:
            car_box = (280, 70, 400, 150)
            car_mismatches = sum(rgb565(original.getpixel((x, y))) != rgb565(native.getpixel((x, y)))
                for y in range(car_box[1], car_box[3]) for x in range(car_box[0], car_box[2]))
            print(f'first_frame_car_and_lasers_rgb565_mismatches={car_mismatches}/9600')
            if car_mismatches:
                raise ValueError('first-frame car and Laser region differs')
            # Record 1 is the second top-view Laser blit; compare original's
            # before/after buffers against the final native frame.
            area = 640*220
            stride = 16 + 4*area
            if len(draws) < 2*stride or struct.unpack_from('<III', draws, stride) != (504,640,220):
                raise ValueError('missing original second-shot draw capture')
            offset = stride + 16
            before = struct.unpack_from(f'<{area}H', draws, offset)
            after = struct.unpack_from(f'<{area}H', draws, offset+area*2)
            covered = sum(before[y*640+x] != after[y*640+x] and
                          rgb565(native.getpixel((x,y))) == before[y*640+x]
                          for y in range(box[1],box[3]) for x in range(box[0],box[2]))
            print(f'first_frame_original_second_draw_reverted_in_native={covered}')
            if covered:
                raise ValueError('first-frame Laser pixels remain hidden')
        if mismatches:
            raise ValueError(f'Laser-region mismatch at {ot}/{nt}')


if __name__ == '__main__':
    main()
