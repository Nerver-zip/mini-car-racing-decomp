#!/usr/bin/env python3
"""Compare captured Original and native Swarmer smoke emitter histories."""
import argparse
from pathlib import Path
import re
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path, help='r141 fun_swarmer_smoke_pool.bin')
    parser.add_argument('native', type=Path, help='r144 native capture directory')
    args = parser.parse_args()
    data = args.original.read_bytes()
    stride = 4 + 0x62d8
    if not data or len(data) % stride:
        raise ValueError('invalid Original smoke pool records')
    total = 0
    max_position_error = 0.0
    for ot, nt in ((504, 400), (510, 406)):
        row = next((i for i in range(0, len(data), stride)
                    if struct.unpack_from('<I', data, i)[0] == ot), None)
        if row is None:
            raise ValueError('missing Original tick')
        pool = row + 4
        gate = struct.unpack_from('<I', data, pool + 0x62d4)[0]
        lines = (args.native / f'capture-track-0-tick-{nt}-smoke.txt').read_text().splitlines()
        if not lines or lines[0] != f'gate={gate}':
            raise ValueError('smoke gate mismatch')
        expected = {}
        for emitter in range(6):
            origin = pool + (8 + emitter) * 0x13c
            cursor, = struct.unpack_from('<I', data, origin + 0x120)
            if cursor >= 12 or data[origin + 0x134] != 1:
                raise ValueError('inactive Original emitter')
            for step in range(12):
                offset = origin + ((cursor - step) % 12) * 24
                x, y, z, life, seq, layer, dx, dy = struct.unpack_from('<fffhhBbb', data, offset)
                if life < 0:
                    break
                expected[(4 + emitter, seq)] = (x, y, z, life, layer, dx, dy, data[offset + 22])
        actual = {}
        for line in lines[1:]:
            m = re.fullmatch(r'emitter=(\d+) seq=(\d+) life=(-?\d+) kind=(\d+) layer=(\d+) position=([^ ]+) direction=([^ ]+)', line)
            if not m:
                raise ValueError('invalid native smoke trace')
            pos = tuple(float(x) for x in m[6].split(','))
            direction = tuple(float(x) for x in m[7].split(','))
            key = int(m[1]), int(m[2])
            if key in actual or len(pos) != 3 or len(direction) != 2:
                raise ValueError('duplicate or malformed puff')
            actual[key] = (*pos, int(m[3]), int(m[5]),
                           int(direction[0] * 127), int(direction[1] * 127), int(m[4]))
        if expected.keys() != actual.keys():
            raise ValueError('puff sequence or count mismatch')
        for key, exp in expected.items():
            got = actual[key]
            max_position_error = max(max_position_error, *(abs(a - b) for a, b in zip(exp[:3], got[:3])))
            if exp[3:] != got[3:]:
                raise ValueError(f'puff properties mismatch at {ot} {key}: {exp[3:]} != {got[3:]}')
            total += 1
    print(f'puffs={total} max_position_error={max_position_error:.9g} property_mismatches=0')
    if total != 24 or max_position_error > 2e-7:
        raise ValueError('puff position mismatch')


if __name__ == '__main__':
    main()
