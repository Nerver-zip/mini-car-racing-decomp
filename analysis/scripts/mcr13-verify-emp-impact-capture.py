#!/usr/bin/env python3
"""Check recorded Original EMP impact manager slots (local capture required)."""
import argparse
from pathlib import Path
import struct

EXPECTED = {
    529: [(15, 7, 0, 0, 0, 1, 1), (18, 1, 0, 0, 0, 1, 3), (15, 7, 0, 0, 0, -1, 1)],
    530: [(15, 6, 0, 0, 0, 1, 1), (18, 2, 1, 0, 0, 1, 3), (15, 6, 0, 0, 0, -1, 1)],
    534: [(15, 2, 0, 0, 0, 1, 1), (18, 2, 3, 0, 0, 1, 3), (15, 2, 0, 0, 0, -1, 1)],
    538: [(15, 6, 1, 0, 0, 1, 1), (18, 2, 5, 0, 0, 1, 3), (15, 6, 1, 0, 0, -1, 1)],
    545: [(15, 7, 2, 0, 0, 1, 1), (18, 1, 8, 0, 0, 1, 3), (15, 7, 2, 0, 0, -1, 1)],
    560: [(15, 8, 4, 0, 0, 1, 1), (18, 2, 16, 0, 0, 1, 3), (15, 8, 4, 0, 0, -1, 1)],
    600: [(18, 2, 6, 0, 0, 1, 3)],
    619: [(18, 1, 15, 0, 0, 1, 3)],
}

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('directory', type=Path, help='Original run qa-io directory')
args = parser.parse_args()
for tick, expected in EXPECTED.items():
    data = (args.directory / f'scene_effects_{tick:06}.bin').read_bytes()
    count, = struct.unpack_from('<I', data, 0x13b0)
    assert count <= 140
    actual = [struct.unpack_from('<HhBBBbB', data, 36 * i + 24) for i in range(count)]
    if actual != expected:
        raise SystemExit(f'tick {tick}: expected {expected}, got {actual}')
print(f'PASS: {len(EXPECTED)} Original EMP effect-manager snapshots')
