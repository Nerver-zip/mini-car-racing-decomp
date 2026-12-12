#!/usr/bin/env python3
"""Verify the Original smoke-pool sort-position calculation against a capture."""
import argparse
import struct
from pathlib import Path


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pool', type=Path)
    data = parser.parse_args().pool.read_bytes()
    stride = 4 + 0x62d8
    if not data or len(data) % stride:
        raise ValueError('invalid smoke pool capture')
    rows = mismatches = 0
    for offset in range(0, len(data), stride):
        base = offset + 4
        count = 0
        for emitter in range(80):
            owner = base + emitter * 0x13c
            if not data[owner + 0x134]:
                continue
            sums = [0.0, 0.0, 0.0]
            local = 0
            for slot in range(12):
                puff = owner + slot * 24
                if struct.unpack_from('<h', data, puff + 12)[0] < 0:
                    continue
                xyz = struct.unpack_from('<fff', data, puff)
                sums = [f32(s + v) for s, v in zip(sums, xyz)]
                count += 1
                local += 1
            if not local:
                continue
            recorded = struct.unpack_from('<III', data, owner + 0x128)
            computed = struct.unpack('<III', struct.pack('<fff', *(f32(v / count) for v in sums)))
            mismatches += recorded != computed
            rows += 1
    print(f'active_emitters={rows} position_mismatches={mismatches}')
    if not rows or mismatches:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
