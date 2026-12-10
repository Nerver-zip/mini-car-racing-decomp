#!/usr/bin/env python3
"""Verify bounded Original Swarmer mesh-draw and projected-geometry captures."""
import argparse
from collections import defaultdict
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='r135 Original qa-io directory')
    args = parser.parse_args()
    data = (args.capture / 'fun_swarmer_mesh_pixels.bin').read_bytes()
    area = 640 * 220
    stride = 20 + 0x2e8 + area * 4
    if len(data) != 24 * stride:
        raise ValueError('unexpected draw record count or size')
    per_tick = defaultdict(list)
    for offset in range(0, len(data), stride):
        tick, pitch, height, layer, _flags = struct.unpack_from('<5I', data, offset)
        if tick not in (504, 510) or (pitch, height, layer) != (640, 220, 0):
            raise ValueError('unexpected draw metadata')
        before = memoryview(data)[offset + 764:offset + 764 + area * 2]
        after = memoryview(data)[offset + 764 + area * 2:offset + 764 + area * 4]
        changed = sum(before[i:i + 2] != after[i:i + 2] for i in range(0, area * 2, 2))
        per_tick[tick].append(changed)
    for tick, expected in ((504, 102), (510, 134)):
        if len(per_tick[tick]) != 12 or sum(per_tick[tick]) != expected or not all(per_tick[tick]):
            raise ValueError('unexpected Original mesh-draw changes')
        for ordinal in range(12):
            path = args.capture / f'destruction_geometry_{tick:06}_5_{ordinal}.bin'
            geometry = path.read_bytes()
            if len(geometry) != 36 + 33 * 28 + 46 * 52 + 46:
                raise ValueError('unexpected geometry size')
            magic, label, model, index, faces, vertices, visible, face_stride, vertex_stride = struct.unpack_from('<9I', geometry)
            if (magic, label, model, index, faces, vertices, face_stride, vertex_stride) != (
                    0x3147444d, tick, 5, ordinal, 46, 33, 52, 28) or not 0 < visible <= faces:
                raise ValueError('unexpected prepared geometry')
        print(f'tick={tick} draws=12 changed_pixel_instances={expected} prepared_geometry=12')


if __name__ == '__main__':
    main()
