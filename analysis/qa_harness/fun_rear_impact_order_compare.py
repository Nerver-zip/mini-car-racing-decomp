#!/usr/bin/env python3
"""Check original rear/impact RNG order and replayed oil frames for r68."""
import argparse
from pathlib import Path
import struct

from fun_cosmetic_rng_trace import parse_rows

ROW_BYTES = 16 + 600 * 32


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    args = parser.parse_args()
    qa = args.run / 'qa-io'
    calls = parse_rows((qa / 'fun_cosmetic_rng_calls.bin').read_bytes())
    early = [r for r in calls if r[0] in (510, 534)]
    if [(r[0], r[1]) for r in early] != [
        (510, 0x40f839), (510, 0x412691), (534, 0x40f839), (534, 0x412691)
    ] or any(a[3] != b[2] for a, b in zip(early, early[1:])):
        raise ValueError('expected consecutive rear/impact draws at both ticks')
    raw = (qa / 'fun_rear_objects.bin').read_bytes()
    if not raw or len(raw) % ROW_BYTES:
        raise ValueError('empty or incomplete original rear-object trace')
    original = {}
    for offset in range(0, len(raw), ROW_BYTES):
        tick = struct.unpack_from('<I', raw, offset)[0]
        if not 510 <= tick <= 640:
            continue
        objects = []
        for slot in range(600):
            pos = offset + 16 + slot * 32
            kind = struct.unpack_from('<h', raw, pos + 12)[0]
            timer = struct.unpack_from('<i', raw, pos + 16)[0]
            if kind == 1 and timer >= 0:
                objects.append((slot, raw[pos + 23]))
        original[tick] = [frame for _, frame in objects]
    native = {}
    for line in (args.run / 'native_pair_replay.csv').read_text().splitlines():
        f = line.split(',')
        if f[0] == 'f' and int(f[3]) == 1 and 510 <= int(f[1]) <= 640:
            native.setdefault(int(f[1]), []).append((int(f[2]), int(f[4])))
    if sorted(original) != list(range(510, 641)) or sorted(native) != list(range(510, 641)):
        raise ValueError('missing original or native oil-frame ticks')
    for tick in range(510, 641):
        actual = [frame for _, frame in sorted(native[tick])]
        if actual != original[tick]:
            raise ValueError(f'frame mismatch at {tick}: original {original[tick]}, native {actual}')
    print('PASS: two same-tick rear-before-impact pairs and 131 oil-frame rows match')


if __name__ == '__main__':
    main()
