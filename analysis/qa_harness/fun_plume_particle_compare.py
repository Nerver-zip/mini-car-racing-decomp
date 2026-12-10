#!/usr/bin/env python3
"""Compare original captured plume slots with a native QA sidecar."""
import argparse
from pathlib import Path
import re
import struct

RECORD = 8 + 0xbb8
PARTICLE = re.compile(
    r'plume=(\d+) age=(\d+) frame=(\d+) layer=(\d+) '
    r'velocity=([^,]+),([^,]+),([^ ]+) position=([^,]+),([^,]+),([^ ]+).*')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path, help='original render-state binary')
    parser.add_argument('native', type=Path, help='native capture sidecar')
    parser.add_argument('--require-velocity-match', action='store_true',
                        help='require identical active-slot velocity values')
    args = parser.parse_args()
    data = args.original.read_bytes()
    if not data or len(data) % RECORD:
        raise ValueError('original render state is empty or truncated')
    states = [data[o + 8:o + RECORD] for o in range(0, len(data), RECORD)
              if struct.unpack_from('<I', data, o)[0] == 600]
    if len(states) != 1:
        raise ValueError('expected exactly one original tick-600 state')
    car = states[0]
    native = {}
    for line in args.native.read_text().splitlines():
        m = PARTICLE.fullmatch(line)
        if m:
            slot, age, frame, layer = (int(m[i]) for i in range(1, 5))
            if slot in native:
                raise ValueError('duplicate native slot')
            native[slot] = (age, frame, layer, tuple(float(m[i]) for i in range(5, 8)),
                            tuple(float(m[i]) for i in range(8, 11)))
    original = {}
    for slot in range(26):
        start = slot * 28
        if not car[start + 27]:
            continue
        age, = struct.unpack_from('<h', car, start + 24)
        original[slot] = (age, age // 4, car[start + 26],
                          struct.unpack_from('<3f', car, start + 12),
                          struct.unpack_from('<3f', car, 0x30c + slot * 12))
    if set(original) != set(native) or not native:
        raise ValueError(f'active slot sets differ: original={sorted(original)} native={sorted(native)}')
    ages = sum(original[i][:3] != native[i][:3] for i in original)
    ovalues = [v for i in sorted(original) for v in original[i][3][:2]]
    nvalues = [v for i in sorted(native) for v in native[i][3][:2]]
    matching_offsets = [delta for delta in range(-8, 9)
                        if (delta >= 0 and ovalues[:-delta or None] == nvalues[delta:])
                        or (delta < 0 and ovalues[-delta:] == nvalues[:delta])]
    max_position = max(abs(a - b) for i in original for a, b in zip(original[i][4], native[i][4]))
    print(f'particles={len(native)} age_frame_layer_mismatches={ages} '
          f'velocity_stream_offsets={matching_offsets} max_position_error={max_position:.9g}')
    if ages:
        raise ValueError('particle timing differs')
    if args.require_velocity_match and ovalues != nvalues:
        raise ValueError('particle velocity values differ')


if __name__ == '__main__':
    main()
