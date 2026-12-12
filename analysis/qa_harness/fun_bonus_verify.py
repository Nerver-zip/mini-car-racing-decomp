#!/usr/bin/env python3
"""Verify the prepared r97 original Deathmatch bonus event timing."""
import argparse
import struct
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    raw = parser.parse_args().capture.read_bytes()
    record = struct.Struct('<19i')
    if not raw or len(raw) % record.size:
        raise ValueError('empty or truncated bonus capture')
    rows = {}
    for row in record.iter_unpack(raw):
        if row[0] in rows:
            raise ValueError('duplicate tick')
        rows[row[0]] = row
    expected = {518: (0, 0, -521, 0), 595: (0, 0, -598, 0),
                596: (0, 1, 180, 1), 597: (0, 1, 179, 1),
                600: (0, 1, 176, 1), 775: (0, 1, 1, 1),
                776: (0, 1, 0, 1), 777: (0, 1, -1, 1)}
    for tick, values in expected.items():
        row = rows[tick]
        actual = (row[13], row[14], row[15], row[6])
        if actual != values:
            raise ValueError(f'tick {tick}: expected {values}, got {actual}')
    print(f'rows={len(rows)} samples={len(expected)} mismatches=0')


if __name__ == '__main__':
    main()
