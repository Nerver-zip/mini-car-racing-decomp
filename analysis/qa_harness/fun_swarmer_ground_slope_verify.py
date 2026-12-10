#!/usr/bin/env python3
"""Compare native Swarmer scene-tilt inputs against Original projectile slots."""
import argparse
import csv
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path, help='Original fun_proj_state.bin')
    parser.add_argument('native', type=Path, help='native CSV produced by fun_proj_native_replay')
    args = parser.parse_args()
    data = args.original.read_bytes()
    if not data or len(data) % 472:
        raise ValueError('invalid original projectile trace')
    rows = {}
    with args.native.open(newline='') as file:
        for row in csv.DictReader(file):
            if int(row['slot']) >= 0:
                key = int(row['tick']), int(row['slot'])
                if key in rows:
                    raise ValueError('duplicate native row')
                rows[key] = float(row['visual_ground_correction'])
    total = 0
    maximum = 0.0
    for offset in range(0, len(data), 472):
        tick, count, stored, _ = struct.unpack_from('<4I', data, offset)
        if not 504 <= tick <= 528:
            continue
        if count != 6 or stored != 6:
            raise ValueError('unexpected original shot count')
        for slot in range(stored):
            key = tick, slot
            if key not in rows:
                raise ValueError(f'missing native row {key}')
            original, = struct.unpack_from('<f', data, offset + 88 + slot * 48 + 32)
            maximum = max(maximum, abs(original - rows[key]))
            total += 1
    print(f'slots={total} max_abs_ground_correction_error={maximum:.9g}')
    if total != 150 or maximum > 1e-7:
        raise ValueError('ground-following scene tilt differs')


if __name__ == '__main__':
    main()
