#!/usr/bin/env python3
"""Attribute state-aligned Swarmer-region differences to the Original car draw."""
import argparse
from pathlib import Path
import struct
from PIL import Image


def rgb565(pixel):
    return ((pixel[0] >> 3) << 11) | ((pixel[1] >> 2) << 5) | (pixel[2] >> 3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='r146 fun_car_mesh_pixels.bin')
    parser.add_argument('comparison', type=Path, help='r145 cropped gameplay images')
    args = parser.parse_args()
    data = args.capture.read_bytes()
    area = 640 * 220
    stride = 20 + 0x2e8 + area * 4
    if len(data) != 4 * stride:
        raise ValueError('invalid car draw capture')
    expected = {(269, 99), (269, 100), (270, 98), (270, 99), (270, 100),
                (271, 97), (272, 96), (272, 97), (273, 96), (273, 97), (274, 96)}
    for tick, native_tick, record in ((504, 400, 0), (510, 406, 2)):
        if struct.unpack_from('<III', data, record * stride) != (tick, 640, 220):
            raise ValueError('unexpected car draw metadata')
        original = Image.open(args.comparison / f'original-{tick}.png').convert('RGB').load()
        native = Image.open(args.comparison / f'native-{native_tick}.png').convert('RGB').load()
        before = record * stride + 20 + 0x2e8
        after = before + area * 2
        affected = set()
        for y in range(65, 105):
            for x in range(245, 305):
                offset = (y * 640 + x) * 2
                a = struct.unpack_from('<H', data, before + offset)[0]
                b = struct.unpack_from('<H', data, after + offset)[0]
                if a != b and rgb565(original[x, y]) == b and rgb565(native[x, y]) != b:
                    affected.add((x, y))
        if affected != expected:
            raise ValueError(f'unexpected car-attributed differences: {affected}')
        print(f'original={tick} native={native_tick} car_draw_differences={len(affected)}')


if __name__ == '__main__':
    main()
