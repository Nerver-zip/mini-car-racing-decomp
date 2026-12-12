#!/usr/bin/env python3
"""Check captured original weapon screen vertices against its captured matrix.

This verifies recorded intermediates, not native production of the matrix.
The input is the ignored FUN_WEAPON_VISUAL_TRACE capture.
"""
import argparse
import struct
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    data = parser.parse_args().capture.read_bytes()
    record_size = 0x656
    if not data or len(data) % record_size:
        raise ValueError('empty or truncated capture')
    mismatches = 0
    coefficient_mismatches = 0
    for offset in range(0, len(data), record_size):
        ctx = memoryview(data)[offset + 16:offset + record_size]
        def i32(pos):
            return struct.unpack_from('<i', ctx, pos)[0]
        matrix = [i32(0x19c + j * 4) for j in range(12)]
        for j, fixed in enumerate(matrix):
            value = struct.unpack_from('<f', ctx, 0x15c + j * 4)[0]
            coefficient_mismatches += int(value * 256 + 0.5) != fixed
        for vertex in range(4):
            pos = 0x3c + vertex * 0x1c
            xyz = [i32(pos + j * 4) for j in range(3)]
            x = sum(matrix[j] * xyz[j] for j in range(3)) + (matrix[3] << 8) + (i32(0x0c) << 16)
            y = ((i32(0x10) << 16) - sum(matrix[4 + j] * xyz[j] for j in range(3)) - (matrix[7] << 8)) >> 16
            captured_y = struct.unpack_from('<h', ctx, pos + 0x18)[0]
            mismatches += x != i32(pos + 0x0c) or y != captured_y
    print(f'records={len(data) // record_size} coefficients={len(data) // record_size * 12} '
          f'coefficient_mismatches={coefficient_mismatches} '
          f'vertices={len(data) // record_size * 4} mismatches={mismatches}')
    return bool(mismatches or coefficient_mismatches)


if __name__ == '__main__':
    raise SystemExit(main())
