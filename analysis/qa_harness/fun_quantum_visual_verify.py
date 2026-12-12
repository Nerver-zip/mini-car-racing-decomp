#!/usr/bin/env python3
"""Verify original Quantumtorpedo scene-frame selections from local QA captures."""
import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qa_io', type=Path)
    args = parser.parse_args()
    paths = sorted(args.qa_io.glob('scene_sprites_*.bin'))
    rows = []
    for path in paths:
        data = path.read_bytes()
        if len(data) < 12:
            raise ValueError(f'truncated header: {path}')
        tick, count, first = struct.unpack_from('<III', data)
        manager = 12 + count * 28
        if count > 1000 or len(data) != manager + 0x60bc:
            raise ValueError(f'invalid record count or length: {path}')
        total = struct.unpack_from('<I', data, manager + 0x60b8)[0]
        if total > 500:
            raise ValueError('invalid projectile count')
        desc = struct.unpack_from('<H2xiiii', data, manager + 0x230 + 7 * 20)
        if desc != (3, 1, 6, 6, 0):
            raise ValueError(f'unexpected descriptor: {desc}')
        for i in range(count):
            off = 12 + 28 * i
            pointer = struct.unpack_from('<I', data, off)[0]
            delta = pointer - first
            if delta < 0 or delta % 48 or delta // 48 >= total:
                continue
            shot = manager + 0x2f8 + delta
            weapon = struct.unpack_from('<b', data, shot + 0x28)[0]
            if weapon != 7:
                continue
            life = struct.unpack_from('<h', data, shot + 0x2e)[0]
            frame = data[off + 0x18]
            if life < 0 or frame != (life // 6) % 6:
                raise ValueError(f'frame mismatch: tick={tick} lifetime={life} frame={frame}')
            rows.append((tick, life, frame))
    if len(rows) < 6 or {row[2] for row in rows} != set(range(6)):
        raise ValueError(f'insufficient animation coverage: {rows}')
    scene = (args.qa_io / 'scene_effects_000510.bin').read_bytes()
    if len(scene) != 0x16d8 or struct.unpack_from('<H', scene, 0x13d8 + 23 * 2)[0] != 3 or scene[0x13d8 + 0x200 + 23] != 1:
        raise ValueError('effect 23 does not map to sprite slot 3')
    print('effect=23 slot=3 rows=' + str(len(rows)))
    for tick, life, frame in rows:
        print(f'tick={tick} lifetime={life} frame={frame}')


if __name__ == '__main__':
    main()
