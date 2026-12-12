#!/usr/bin/env python3
"""Compare the prepared world-43 Original/native Missile smoke history."""
import argparse
from pathlib import Path
import re
import struct

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('original', type=Path, help='Original fun_swarmer_smoke_pool.bin')
p.add_argument('native', type=Path, help='native capture directory')
a = p.parse_args()
data = a.original.read_bytes()
stride = 4 + 0x62d8
if not data or len(data) % stride:
    raise ValueError('invalid Original smoke capture')
for original_tick, native_tick in ((504, 400), (544, 440)):
    matches = [offset for offset in range(0, len(data), stride)
               if struct.unpack_from('<I', data, offset)[0] == original_tick]
    if len(matches) != 1:
        raise ValueError('missing or repeated Original tick')
    pool = matches[0] + 4
    gate, = struct.unpack_from('<I', data, pool + 0x62d4)
    emitter = pool + 4 * 0x13c
    cursor, = struct.unpack_from('<I', data, emitter + 0x120)
    if cursor >= 12 or data[emitter + 0x134] != 1:
        raise ValueError('Original projectile emitter is inactive')
    expected = {}
    for i in range(12):
        offset = emitter + ((cursor - i) % 12) * 24
        x, y, z, life, seq, layer, dx, dy = struct.unpack_from('<fffhhBbb', data, offset)
        if life < 0:
            break
        expected[seq] = (x, y, z, life, layer, dx, dy, data[offset + 22])
    lines = (a.native / f'capture-track-0-tick-{native_tick}-smoke.txt').read_text().splitlines()
    if not lines or lines[0] != f'gate={gate}':
        raise ValueError(f'gate mismatch: Original={gate}, native={lines[:1]}')
    actual = {}
    for line in lines[1:]:
        m = re.fullmatch(r'emitter=(\d+) seq=(\d+) life=(-?\d+) kind=(\d+) layer=(\d+) position=([^ ]+) direction=([^ ]+)', line)
        if not m:
            raise ValueError('malformed native smoke record')
        if int(m[1]) != 4:
            continue
        xyz = tuple(map(float, m[6].split(',')))
        direction = tuple(map(float, m[7].split(',')))
        actual[int(m[2])] = (*xyz, int(m[3]), int(m[5]),
                            int(direction[0] * 127), int(direction[1] * 127), int(m[4]))
    if len(expected) != (1 if original_tick == 504 else 9):
        raise ValueError('unexpected Original puff count')
    if expected.keys() != actual.keys():
        raise ValueError(f'Original puff sequences {sorted(expected)} != native {sorted(actual)}')
    max_error = 0.0
    for seq, exp in expected.items():
        got = actual[seq]
        max_error = max(max_error, *(abs(x-y) for x, y in zip(exp[:3], got[:3])))
        if exp[3:] != got[3:]:
            raise ValueError(f'puff {seq}: properties differ')
    print(f'Original={original_tick} native={native_tick} gate={gate} puffs={len(expected)} max_position_error={max_error:.9g}')
    if max_error > 2e-7:
        raise ValueError('puff positions differ')
print('PASS: bounded projectile smoke-pool samples')
