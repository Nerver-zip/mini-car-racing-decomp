#!/usr/bin/env python3
"""Compare state-aligned original and native Disruptor gameplay screenshots."""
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
    order = (args.original / 'fun_scene_order.bin').read_bytes()
    if len(order) < 32:
        raise ValueError('missing original scene list')
    tick, scene, context, head, count, tail, car0, car1 = struct.unpack_from('<8I', order)
    if tick != 504 or count != 4 or tail or context != scene + 0x1a5c4 or len(order) < 32 + count * 32:
        raise ValueError('incomplete first-frame scene list')
    nodes = [struct.unpack_from('<8I', order, 32 + i * 32) for i in range(count)]
    if nodes[0][0] != head or any(node[5] != (nodes[i + 1][0] if i + 1 < count else 0)
                                  for i, node in enumerate(nodes)):
        raise ValueError('invalid first-frame scene links')
    if [((node[4] >> 8) & 0xff, struct.unpack('<i', struct.pack('<I', node[3]))[0])
            for node in nodes] != [(4, 119322), (0, 119329), (4, 120368), (0, 127939)]:
        raise ValueError('unexpected first-frame scene order')
    if nodes[1][6] != car0 or nodes[3][6] != car1:
        raise ValueError('unexpected car identities in scene order')
    print('original scene: Disruptor 119322, local car 119329, Disruptor 120368, opponent 127939')
    if len(states) % 472 or len(telemetry) % 256:
        raise ValueError('truncated telemetry')
    for ot, nt in ((504, 404), (508, 408), (510, 410), (514, 414), (516, 416)):
        row = next((i for i in range(0, len(states), 472) if struct.unpack_from('<I', states, i)[0] == ot), None)
        telem = next((i for i in range(0, len(telemetry), 256) if struct.unpack_from('<I', telemetry, i+0xe4)[0] == ot), None)
        if row is None or telem is None or struct.unpack_from('<I', states, row+8)[0] != 2:
            raise ValueError(f'missing original shots or camera at {ot}')
        lines = (args.native / f'capture-track-0-tick-{nt}.txt').read_text().splitlines()
        head = re.fullmatch(r'tick=(\d+) camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=2', lines[0])
        if not head or int(head[1]) != nt or len(lines) != 3:
            raise ValueError(f'invalid native trace at {nt}')
        ox, oy = struct.unpack_from('<ii', telemetry, telem + 0xdc)
        if (ox, oy-120) != (int(head[2]), int(head[3])):
            raise ValueError(f'camera differs at {ot}/{nt}')
        positions = []
        for index, line in enumerate(lines[1:]):
            match = re.fullmatch(r'weapon=8 lifetime=(-?\d+) layer=(-?\d+) position=([^ ]+) direction=([^ ]+) screen=(-?\d+),(-?\d+)', line)
            if not match:
                raise ValueError(f'invalid native shot at {nt}')
            base = row + 88 + 48 * index
            if struct.unpack_from('<b', states, base + 40)[0] != 8 or \
                    struct.unpack_from('<b', states, base + 43)[0] != int(match[2]):
                raise ValueError(f'shot {index} weapon or layer differs at {ot}/{nt}')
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
        native = Image.open(args.native / f'capture-track-0-tick-{nt}.png').crop((0,120,640,340)).convert('RGB')
        mismatches = sum(rgb565(original.getpixel((x,y))) != rgb565(native.getpixel((x,y)))
                         for y in range(box[1],box[3]) for x in range(box[0],box[2]))
        print(f'original={ot} native={nt} shots=2 box={box} rgb565_mismatches={mismatches}/2501')
        if mismatches:
            raise ValueError(f'Disruptor-region mismatch at {ot}/{nt}')
        if ot == 504:
            car_box = (280, 70, 410, 150)
            count = sum(rgb565(original.getpixel((x, y))) != rgb565(native.getpixel((x, y)))
                        for y in range(car_box[1], car_box[3])
                        for x in range(car_box[0], car_box[2]))
            print(f'first_frame_car_and_disruptor_rgb565_mismatches={count}/10400')
            if count:
                raise ValueError('first-frame car and Disruptor region differs')


if __name__ == '__main__':
    main()
