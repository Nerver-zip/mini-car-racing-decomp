#!/usr/bin/env python3
"""Compare captured rear-object animation bytes with the native replay."""
import argparse
import csv
from pathlib import Path
import struct
import subprocess

ROW_BYTES = 16 + 600 * 32


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path, help='original fun_rear_objects.bin')
    parser.add_argument('--native-bin', required=True, type=Path)
    args = parser.parse_args()
    raw = args.trace.read_bytes()
    if len(raw) % ROW_BYTES:
        raise ValueError('incomplete rear-object trace row')
    original = {}
    for offset in range(0, len(raw), ROW_BYTES):
        tick = struct.unpack_from('<I', raw, offset)[0]
        slot = offset + 16 + 25 * 32  # r58: older standard mine
        kind = struct.unpack_from('<h', raw, slot + 12)[0]
        lifetime = struct.unpack_from('<i', raw, slot + 16)[0]
        if kind == 0 and lifetime >= 0:
            original[tick] = (raw[slot + 23], raw[slot + 24])
    result = subprocess.run([str(args.native_bin)], text=True, capture_output=True, check=True)
    native = {int(t): (int(frame), int(counter))
              for t, frame, counter in csv.reader(result.stdout.splitlines())}
    ticks = sorted(native.keys() & original.keys())
    if ticks != list(range(504, 610)):
        raise ValueError('r58 standard-mine trace must contain all ticks 504–609')
    mismatches = [(t, original[t], native[t]) for t in ticks if original[t] != native[t]]
    if mismatches:
        raise RuntimeError(f'first animation mismatch: {mismatches[0]}')
    print(f'PASS: {len(ticks)} original/native frame and countdown samples match')


if __name__ == '__main__':
    main()
