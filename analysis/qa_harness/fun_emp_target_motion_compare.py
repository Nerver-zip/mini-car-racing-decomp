#!/usr/bin/env python3
"""Compare prepared Original EMP victim poses with the native physical fixture."""
import argparse
from pathlib import Path
import re
import struct

from fun_duel_pose import parse_fun_duel_poses

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('original', type=Path, help='Original qa-io directory')
parser.add_argument('native', type=Path, help='native capture output directory')
args = parser.parse_args()
original = {r.tick: r for r in parse_fun_duel_poses((args.original / 'fun_duel_pose.bin').read_bytes()) if r.participant == 1}
max_error = 0.0
for tick in (424, 425, 426, 430, 434, 441, 456, 475):
    actual = (args.native / f'deathmatch-track-0-tick-{tick}.txt').read_text()
    match = re.search(r'^target=([^,]+),([^,]+),([^ ]+) forward=([^,]+),([^ ]+) health=(-?\d+) active=(\d+)', actual, re.M)
    if not match:
        raise ValueError(f'missing native target state at tick {tick}')
    expected = original[tick + 104]
    state = [expected.x, expected.y, expected.z, expected.forward_x, expected.forward_y]
    error = max(abs(a - float(b)) for a, b in zip(state, match.groups()[:5]))
    max_error = max(max_error, error)
    if error > 1e-6 or (int(match[6]), int(match[7])) != (expected.health, expected.active):
        raise ValueError(f'tick {tick}: target state differs, max error {error}')
    if tick != 424:
        effects = (args.original / f'scene_effects_{tick + 104:06}.bin').read_bytes()
        count, = struct.unpack_from('<I', effects, 0x13b0)
        observed = re.findall(r'^emp_effect=(\d+) frame=(\d+) layer=(\d+) position=([^,]+),([^,]+),([^\n]+)', actual, re.M)
        if len(observed) != count:
            raise ValueError(f'tick {tick}: effect count {len(observed)} != {count}')
        sources = (args.original / f'scene_sprite_sources_{tick + 104:06}.bin').read_bytes()
        source_count, = struct.unpack_from('<I', sources, 4)
        ordered = []
        for i, item in enumerate(observed):
            offset = i * 36
            effect_id, _, frame, layer, deleted, attachment, _ = struct.unpack_from('<HhBBBbB', effects, offset + 24)
            position = struct.unpack_from('<fff', effects, offset + (12 if attachment != -1 else 0))
            if deleted or tuple(map(int, item[:3])) != (effect_id, frame, layer) or tuple(map(float, item[3:])) != position:
                raise ValueError(f'tick {tick}: effect {i} differs from the Original')
            depths = []
            for j in range(source_count):
                source_offset = 8 + j * 44
                xyz = struct.unpack_from('<fff', sources, source_offset + 32)
                if xyz == position and sources[source_offset + 24] == frame:
                    depths.append(struct.unpack_from('<i', sources, source_offset + 8)[0])
            if len(depths) != 1:
                raise ValueError(f'tick {tick}: effect {i} has {len(depths)} scene sources')
            ordered.append((depths[0], effect_id))
        draws = [(int(depth), int(effect_id), int(phase)) for effect_id, depth, phase in
                 re.findall(r'^emp_draw=(\d+) depth=(-?\d+) vehicle_phase=(\d+)', actual, re.M)]
        if draws != [(depth, effect_id, 1) for depth, effect_id in sorted(ordered)]:
            raise ValueError(f'tick {tick}: native effect depth/order differs: {draws}')
    print(f'Original={tick + 104} native={tick} target_max_error={error:.9g} health={expected.health}')
print(f'PASS: 8 target poses and 21 effect records and depth keys; max pose error={max_error:.9g}')
