#!/usr/bin/env python3
"""Check the stationary Laser's candidate yaw matrix against original capture.

This is a bounded approximate check, not an x87 bit-exact reconstruction.
"""
import argparse
import math
import struct
from pathlib import Path
from fun_proj_compare import parse_proj_state


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('projectiles', type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    size = 0x656
    if not data or len(data) % size:
        raise ValueError('empty or truncated visual capture')
    states = parse_proj_state(args.projectiles.read_bytes())
    errors, yaw_words = [], set()
    for off in range(0, len(data), size):
        tick = struct.unpack_from('<I', data, off)[0]
        ctx = memoryview(data)[off + 16:off + size]
        slots = states[tick]['slots']
        directions = {(slot['dx'], slot['dy'], slot['dz']) for slot in slots}
        if len(directions) != 1:
            raise ValueError('scenario must have one shared projectile direction')
        dx, dy, dz = directions.pop()
        if dz != 0.0:
            raise ValueError('this probe only covers horizontal shots')
        yaw = int(math.atan2(dy, dx) * 10430.3623046875)
        yaw_words.add(yaw)
        angle = f32(yaw * 9.587379463482648e-05)
        cs, sn = math.cos(angle), math.sin(angle)
        base = struct.unpack_from('<16f', ctx, 0xc4)
        final = struct.unpack_from('<16f', ctx, 0x15c)
        for row in range(3):
            i = row * 4
            candidate = (base[i] * cs + base[i + 1] * sn,
                         -base[i] * sn + base[i + 1] * cs,
                         base[i + 2])
            errors.extend(abs(candidate[j] - final[i + j]) for j in range(3))
    maximum = max(errors)
    print(f'records={len(data) // size} yaw_words={sorted(yaw_words)} max_matrix_error={maximum:.9g}')
    return maximum > 1e-4


if __name__ == '__main__':
    raise SystemExit(main())
