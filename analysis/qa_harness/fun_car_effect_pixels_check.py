#!/usr/bin/env python3
"""Summarize bounded original car-effect draw buffers; no proprietary output."""
import argparse
from pathlib import Path
import struct

AREA = 640 * 220
RECORD = 16 + 128 + AREA * 4


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    if not data or len(data) % RECORD:
        raise ValueError('empty or truncated capture')
    groups = [[], []]
    for offset in range(0, len(data), RECORD):
        tick, pitch, height, layer = struct.unpack_from('<4I', data, offset)
        obj = offset + 16
        frame = data[obj + 0x68]
        left, top = struct.unpack_from('<ii', data, obj + 0x50)
        if (tick, pitch, height) != (600, 640, 220):
            raise ValueError('unexpected capture header')
        view = 0 if left > 400 else 1
        before = data[offset + 144:offset + 144 + AREA * 2]
        after = data[offset + 144 + AREA * 2:offset + RECORD]
        changed = {i // 2 for i in range(0, AREA * 2, 2)
                   if before[i:i + 2] != after[i:i + 2]}
        groups[view].append((frame, left, top, layer, changed))
    for index, rows in enumerate(groups):
        if len(rows) != 12 or {r[0] for r in rows} != set(range(1, 13)):
            raise ValueError(f'view {index} does not contain the expected 12 frames')
        union = set().union(*(r[4] for r in rows))
        print(f'view={index} draws={len(rows)} frames=1..12 '
              f'changed_pixel_union={len(union)} '
              f'per_draw_changed={sum(len(r[4]) for r in rows)}')


if __name__ == '__main__':
    main()
