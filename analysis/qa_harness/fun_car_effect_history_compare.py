#!/usr/bin/env python3
"""Compare post-step inputs with the captured original plume history head."""
import argparse
from pathlib import Path
import struct

RECORD = 4 + 0xbb8


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    if not data or len(data) % RECORD:
        raise ValueError('empty or truncated capture')
    errors = []
    for offset in range(0, len(data), RECORD):
        car = data[offset + 4:offset + RECORD]
        if not car[0x795]:
            continue
        matrix = struct.unpack_from('<12f', car, 0x56c)
        source = struct.unpack_from('<3f', car, 0x5ec)
        position = struct.unpack_from('<3d', car, 0x6f8)
        actual = struct.unpack_from('<3f', car, 0x448)
        for axis in range(3):
            row = matrix[axis * 4:axis * 4 + 4]
            # The calculation uses double intermediates; comparisons tolerate
            # 1e-7 because the original x87 uses extended precision.
            projected = f32(f32(position[axis]) +
                            (row[1] * source[1] + row[2] * source[2]) +
                            row[0] * source[0] + row[3])
            errors.append(abs(projected - actual[axis]))
    if not errors:
        raise ValueError('no alive snapshots')
    print(f'alive_rows={len(errors) // 3} coordinates={len(errors)} '
          f'errors_over_1e-7={sum(error > 1e-7 for error in errors)} '
          f'max_abs={max(errors):.12g}')


if __name__ == '__main__':
    main()
