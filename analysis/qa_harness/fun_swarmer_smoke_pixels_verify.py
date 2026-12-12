#!/usr/bin/env python3
"""Check the Original smoke-pass pixels responsible for the Swarmer bright mark."""
import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='r140 fun_swarmer_smoke_pixels.bin')
    args = parser.parse_args()
    data = args.capture.read_bytes()
    area = 80 * 50
    stride = 16 + 0x50 + area * 4
    if len(data) != 24 * stride:
        raise ValueError('unexpected captured smoke draws')
    pixel = (82 - 60) * 80 + 272 - 235
    changes = []
    for index in range(12):
        offset = index * stride
        if struct.unpack_from('<4I', data, offset) != (510, 640, 640, 220):
            raise ValueError('unexpected smoke draw metadata')
        before = struct.unpack_from('<H', data, offset + 96 + pixel * 2)[0]
        after = struct.unpack_from('<H', data, offset + 96 + area * 2 + pixel * 2)[0]
        if before != after:
            changes.append((before, after))
    expected = [(0x52ab, 0x634d), (0x634d, 0x8c92), (0x8c92, 0xad75),
                (0xad75, 0xbdf7), (0xbdf7, 0xc658)]
    if changes != expected:
        raise ValueError(f'unexpected smoke blends: {changes}')
    print('tick=510 top_view_calls=12 target_pixel=272,82 changing_calls=5 final_rgb565=0xc658')


if __name__ == '__main__':
    main()
