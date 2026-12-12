#!/usr/bin/env python3
"""Compare two captured rear-frame RNG draws and objects to a native replay."""
import argparse
import csv
from pathlib import Path
import struct
import subprocess

from fun_cosmetic_rng_trace import parse_rows

ROW_BYTES = 16 + 600 * 32


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qa_io', type=Path)
    parser.add_argument('--native-bin', type=Path, required=True)
    parser.add_argument('--kind', type=int, choices=(1, 2), required=True)
    args = parser.parse_args()
    calls = [r for r in parse_rows((args.qa_io / 'fun_cosmetic_rng_calls.bin').read_bytes())
             if r[1] == 0x40f839]
    if len(calls) != 2 or [r[0] for r in calls] != [504, 516] or calls[0][3] != calls[1][2]:
        raise ValueError('expected two consecutive rear RNG calls at ticks 504 and 516')
    raw = (args.qa_io / 'fun_rear_objects.bin').read_bytes()
    if len(raw) % ROW_BYTES:
        raise ValueError('incomplete rear-object trace row')
    rows = {}
    for offset in range(0, len(raw), ROW_BYTES):
        tick = struct.unpack_from('<I', raw, offset)[0]
        if tick not in (504, 516):
            continue
        objects = []
        for i in range(600):
            slot = offset + 16 + i * 32
            kind = struct.unpack_from('<h', raw, slot + 12)[0]
            timer = struct.unpack_from('<i', raw, slot + 16)[0]
            if kind == args.kind and timer >= 0:
                objects.append((i, raw[slot + 23]))
        rows[tick] = objects
    if set(rows) != {504, 516} or len(rows[504]) != 1 or len(rows[516]) != 2:
        raise ValueError('expected one then two live rear objects')
    first = rows[504][0]
    later = [row for row in rows[516] if row[0] != first[0]]
    if len(later) != 1 or first not in rows[516]:
        raise ValueError('first object changed or second object not found')
    observed = [(504, first[1], calls[0][3]), (516, later[0][1], calls[1][3])]
    command = [str(args.native_bin), str(args.kind), str(calls[0][2])]
    output = subprocess.run(command, text=True, capture_output=True, check=True).stdout
    native = [tuple(map(int, row)) for row in csv.reader(output.splitlines())]
    if observed != native:
        raise RuntimeError(f'original {observed} differs from native {native}')
    print(f'PASS kind={args.kind}: frame and RNG state match at both placements: {observed}')


if __name__ == '__main__':
    main()
