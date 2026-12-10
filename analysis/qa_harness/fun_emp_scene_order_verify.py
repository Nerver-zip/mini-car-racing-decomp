#!/usr/bin/env python3
"""Verify the bounded Original EMP-hit queue order from captured scene records."""
import argparse
import re
import struct
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('capture', type=Path)
args = parser.parse_args()
for tick in (529, 530, 534, 538, 545, 560):
    root = args.capture
    effects = (root / f'scene_effects_{tick:06}.bin').read_bytes()
    sources = (root / f'scene_sprite_sources_{tick:06}.bin').read_bytes()
    cars = (root / f'scene_records_{tick:06}.bin').read_bytes()
    nodes = (root / f'scene_nodes_{tick:06}.txt').read_text()
    count = struct.unpack_from('<I', sources, 4)[0]
    matched = []
    for slot in range(3):
        off = slot * 36
        effect_id, _, frame, _, deleted, attachment, _ = struct.unpack_from('<HhBBBbB', effects, off + 24)
        assert effect_id in (15, 18) and not deleted
        xyz = struct.unpack_from('<fff', effects, off + (12 if attachment != -1 else 0))
        candidates = []
        for index in range(count):
            pos = 8 + 44 * index
            source_xyz = struct.unpack_from('<fff', sources, pos + 32)
            if sources[pos + 24] == frame and all(abs(a - b) < 1e-7 for a, b in zip(xyz, source_xyz)):
                _, _, depth = struct.unpack_from('<IIi', sources, pos)
                obj = struct.unpack_from('<I', sources, pos + 20)[0]
                candidates.append((index, depth, obj))
        if len(candidates) != 1:
            raise ValueError(f'tick {tick}, effect {slot}: {len(candidates)} matching source records')
        matched.append(candidates[0])
    node_lines = [line for line in nodes.splitlines() if line.startswith('list=0 ')]
    parsed = []
    for line in node_lines:
        fields = dict(re.findall(r'(node|type|object|object_index)=(0x[0-9a-f]+|\d+)', line))
        parsed.append({key: int(value, 0) for key, value in fields.items()})
    active = matched[1]
    active_node, = [x['node'] for x in parsed if x['type'] == 1 and x['object'] == active[2]]
    base = active_node - active[0] * 28
    ids = [base + item[0] * 28 for item in matched]
    positions = [next(i for i, node in enumerate(parsed) if node['node'] == address) for address in ids]
    victim, = [i for i, node in enumerate(parsed) if node['type'] == 0 and node['object_index'] == 1]
    owner, = [i for i, node in enumerate(parsed) if node['type'] == 0 and node['object_index'] == 0]
    assert victim < positions[1] < positions[2] < positions[0] < owner
    depths = [struct.unpack_from('<i', cars, 44 + 8)[0],
              matched[1][1], matched[2][1], matched[0][1],
              struct.unpack_from('<i', cars, 8)[0]]
    assert all(a < b for a, b in zip(depths, depths[1:])), depths
    print(f'tick={tick} order=target,active,world,contact,owner depth={depths}')
print('PASS: six Original EMP-hit queue snapshots')
