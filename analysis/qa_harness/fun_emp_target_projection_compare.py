#!/usr/bin/env python3
"""Compare captured Original and native projected EMP target vertices."""
import argparse
from pathlib import Path
import re
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='r184 Original qa-io')
parser.add_argument('native', type=Path, help='native captures with projection diagnostics')
parser.add_argument('--expected-mismatches', type=int, nargs=2, default=(0, 0))
args = parser.parse_args()
for case, (original_tick, native_tick) in enumerate(((545, 441), (560, 456))):
    data = (args.original / f'destruction_geometry_{original_tick:06}_1_1.bin').read_bytes()
    magic, tick, slot, view, faces, count, _, face_stride, vertex_stride = struct.unpack_from('<9I', data)
    if (magic, tick, slot, view, faces, count, face_stride, vertex_stride) != (
            0x3147444d, original_tick, 1, 1, 184, 132, 52, 28):
        raise ValueError('unexpected Original geometry header')
    text = (args.native / f'deathmatch-track-0-tick-{native_tick}.txt').read_text()
    vertices = [tuple(map(int, item)) for item in
                re.findall(r'^target_vertex=(\d+),(-?\d+),(-?\d+),(-?\d+)$', text, re.M)]
    if len(vertices) != count or [item[0] for item in vertices] != list(range(count)):
        raise ValueError('missing native projected vertices')
    mismatches = []
    for index, x, y, z in vertices:
        offset = 36 + index * vertex_stride
        expected_x, _, expected_z = struct.unpack_from('<3i', data, offset + 12)
        expected_y, = struct.unpack_from('<h', data, offset + 24)
        if (x, y, z) != (expected_x, expected_y, expected_z):
            mismatches.append(index)
    print(f'Original={original_tick} native={native_tick} vertices={count} '
          f'mismatches={len(mismatches)} indices={mismatches}')
    if len(mismatches) != args.expected_mismatches[case]:
        raise ValueError('unexpected projected-vertex mismatch count')
print('PASS: captured target projected vertices')
