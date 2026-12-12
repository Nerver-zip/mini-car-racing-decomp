#!/usr/bin/env python3
"""Verify a captured course's pre-race cosmetic draws and allocator state."""
import argparse
from collections import Counter
from pathlib import Path
import struct

ROW = struct.Struct('<5I')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('calls', type=Path)
    parser.add_argument('pool', type=Path)
    parser.add_argument('definitions', type=Path)
    args = parser.parse_args()
    data = args.calls.read_bytes()
    if not data or len(data) % ROW.size:
        raise ValueError('empty or truncated RNG trace')
    rows = list(ROW.iter_unpack(data))
    for i, (tick, site, before, after, value) in enumerate(rows):
        if after != (before * 214013 + 2531011) & 0xffffffff or value != (after >> 16) & 0x7fff:
            raise ValueError(f'invalid RNG transition {i}')
        if i and before != rows[i - 1][3]:
            raise ValueError(f'unobserved RNG transition before row {i}')
    if [(t, s, a) for t, s, _, a, _ in rows[:3]] != [
            (0xffffffff, 0x40f839, 0x00269ec3),
            (0xffffffff, 0x40f839, 0x1e278e7a),
            (0xffffffff, 0x40f839, 0xd2f65b55)]:
        raise ValueError('pre-race draws differ')
    if rows[3][:3] != (518, 0x412691, 0xd2f65b55):
        raise ValueError('first vehicle-impact draw differs')
    pool = args.pool.read_bytes()
    defs = args.definitions.read_bytes()
    if len(pool) != 600 * 32 or len(defs) != 13 * 28:
        raise ValueError('unexpected pool or definition snapshot size')
    kinds = Counter(struct.unpack_from('<H', pool, i * 32 + 12)[0]
                    for i in range(600) if struct.unpack_from('<i', pool, i * 32 + 16)[0] >= 0)
    if kinds != {9: 11, 10: 11, 12: 3} or defs[12 * 28 + 8] != 0:
        raise ValueError(f'unexpected initial objects or kind-12 animation flag: {kinds}')
    print(f'continuous_calls={len(rows)} pre_race_allocator_draws=3 '
          f'pre_impact_state=0x{rows[3][2]:08x} initial_kinds={dict(sorted(kinds.items()))}')


if __name__ == '__main__':
    main()
