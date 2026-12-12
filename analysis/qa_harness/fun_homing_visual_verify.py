#!/usr/bin/env python3
"""Check the purchased Original Homing missile scene model against canonical DAT 357."""
import argparse
import hashlib
from pathlib import Path
import re
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('dat357', type=Path)
    args = parser.parse_args()
    data = args.dat357.read_bytes()
    if hashlib.sha256(data).hexdigest() != 'f13921ed754ef63c8d70a653c22ddca132750e3857b259a31349f0dd4168e929':
        raise ValueError('unexpected DAT resource')
    if struct.unpack_from('<hBBf', data, 0) != (0, 0, 0, struct.unpack('<f', struct.pack('<f', 1.4))[0]):
        raise ValueError('unexpected model entry')
    model = 8
    if struct.unpack_from('<I', data, model)[0] != 0 or struct.unpack_from('<I', data, model + 32)[0] != 33:
        raise ValueError('unexpected model header')
    vertices = model + 36
    face_count_at = vertices + 33 * 12
    if struct.unpack_from('<I', data, face_count_at)[0] != 46:
        raise ValueError('unexpected face count')
    source_faces = face_count_at + 4
    for tick in (504, 510, 516):
        scene = (args.capture / f'scene_sprites_{tick:06}.bin').read_bytes()
        captured_tick, sprite_count, projectile_base = struct.unpack_from('<III', scene)
        manager = 12 + sprite_count * 28
        if captured_tick != tick or len(scene) != manager + 0x60bc:
            raise ValueError('invalid scene capture')
        count = struct.unpack_from('<I', scene, manager + 0x60b8)[0]
        descriptor = struct.unpack_from('<H2xiiii', scene, manager + 0x230 + 1 * 20)
        weapon = struct.unpack_from('<b', scene, manager + 0x2f8 + 0x28)[0]
        if count != 1 or descriptor != (2, 0, 0, 0, 0) or weapon != 1:
            raise ValueError('capture is not the expected Homing missile')
        text = (args.capture / f'scene_objects_{tick:06}.txt').read_text()
        block = text.split('obj2 ptr=', 1)[1].split('obj3 ptr=', 1)[0]
        vertex_base_match = re.search(r'^0x00000040: (0x[0-9a-fA-F]+)', block, re.MULTILINE)
        if not vertex_base_match:
            raise ValueError('missing vertex pointer')
        vertex_base = int(vertex_base_match[1], 16)
        vbuf = (args.capture / f'scene_frame_{tick:06}_2_1.bin').read_bytes()
        fbuf = (args.capture / f'scene_frame_{tick:06}_2_0.bin').read_bytes()
        for i in range(33):
            if data[vertices+i*12:vertices+(i+1)*12] != vbuf[i*28:i*28+12]:
                raise ValueError(f'vertex mismatch at {tick}/{i}')
        for i in range(46):
            src, dst = source_faces+i*32, i*52
            corners = data[src+27]
            if corners not in (3, 4) or fbuf[dst+43] != corners or data[src+28] < 128:
                raise ValueError(f'face shape mismatch at {tick}/{i}')
            for j in range(corners):
                index = struct.unpack_from('<h', data, src+j*2)[0]
                pointer = struct.unpack_from('<I', fbuf, dst+j*4)[0]
                if index < 0 or index >= 33 or pointer != vertex_base + index*28:
                    raise ValueError(f'face vertex mismatch at {tick}/{i}/{j}')
            color = tuple(data[src+24+j] >> (2 if j == 1 else 3) for j in range(3))
            if color != tuple(fbuf[dst+40:dst+43]):
                raise ValueError(f'face color mismatch at {tick}/{i}')
        print(f'tick={tick} weapon=1 slot=2 entry=0 vertices=33 faces=46 mismatches=0')


if __name__ == '__main__':
    main()
