#!/usr/bin/env python3
"""Check the prepared original's first local-car solid-shadow draw."""
import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='fun_shadow_pixels.bin from the r109 capture')
    args = parser.parse_args()
    data = args.capture.read_bytes()
    area = 640 * 220
    stride = 16 + 0x2b0 + area * 4
    if len(data) < stride or len(data) % stride:
        raise ValueError('missing or truncated shadow draw')
    tick, width, height, _flag = struct.unpack_from('<4I', data)
    mode, = struct.unpack_from('<I', data, 16 + 0x100)
    color, = struct.unpack_from('<I', data, 16 + 0x120)
    before = struct.unpack_from(f'<{area}H', data, 16 + 0x2b0)
    after = struct.unpack_from(f'<{area}H', data, 16 + 0x2b0 + area * 2)
    changed = [i for i in range(area) if before[i] != after[i]]
    if (tick, width, height, mode, color) != (504, 640, 220, 1, 0x787671):
        raise ValueError('unexpected prepared scene or shadow settings')
    if len(changed) != 423 or any(after[i] != 0x2924 for i in changed):
        raise ValueError('original solid shadow draw changed unexpectedly')
    print('tick=504 mode=1 course_color=0x787671 changed_pixels=423 rgb565=0x2924')


if __name__ == '__main__':
    main()
