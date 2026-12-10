#!/usr/bin/env python3
"""Verify original Swarmer projectile scene routing and local model vertices."""
import argparse
import hashlib
from pathlib import Path
import re
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='r134 original qa-io directory')
    parser.add_argument('dat357', type=Path, help='locally extracted canonical DAT resource 357')
    args = parser.parse_args()
    resource = args.dat357.read_bytes()
    if hashlib.sha256(resource).hexdigest() != 'f13921ed754ef63c8d70a653c22ddca132750e3857b259a31349f0dd4168e929':
        raise ValueError('unexpected local DAT-357 resource')
    if struct.unpack_from('<hBBf', resource, 6938) != (3, 0, 0, struct.unpack('<f', struct.pack('<f', .9))[0]) or struct.unpack_from('<I', resource, 6982)[0] != 33 or struct.unpack_from('<I', resource, 7382)[0] != 46:
        raise ValueError('unexpected source model vertex/face counts')
    records = 0
    for tick in (504, 510, 516, 522, 528):
        root = args.capture
        scene = (root / f'scene_sprites_{tick:06}.bin').read_bytes()
        captured_tick, sprite_count, projectile_base = struct.unpack_from('<III', scene)
        manager = 12 + sprite_count * 28
        if captured_tick != tick or len(scene) != manager + 0x60bc:
            raise ValueError('invalid scene snapshot')
        count, = struct.unpack_from('<I', scene, manager + 0x60b8)
        descriptor = struct.unpack_from('<H2xiiii', scene, manager + 0x230 + 5 * 20)
        if count != 6 or descriptor != (5, 0, 0, 0, 0):
            raise ValueError('unexpected Swarmer projectile descriptor')
        text = (root / f'scene_objects_{tick:06}.txt').read_text()
        obj = re.search(r'^obj5 ptr=(0x[0-9a-fA-F]+)$', text, re.MULTILINE)
        header = re.search(r'^tick=\d+ scene=0x[0-9a-fA-F]+ objects=\d+ records=(\d+)', text)
        if not obj or not header or int(header[1]) < 6:
            raise ValueError('missing original object or scene count')
        model = int(obj[1], 16)
        vertex_data = (root / f'scene_frame_{tick:06}_5_1.bin').read_bytes()
        if len(vertex_data) < 33 * 28:
            raise ValueError('incomplete model vertex capture')
        for i in range(33):
            if vertex_data[i * 28:i * 28 + 12] != resource[6986 + i * 12:6998 + i * 12]:
                raise ValueError(f'{tick}: model vertex {i} differs')
        section = text.split('obj5 ptr=', 1)[1].split('obj6 ptr=', 1)[0]
        vertex_line = re.search(r'^0x00000040: (0x[0-9a-fA-F]+)', section, re.MULTILINE)
        if not vertex_line:
            raise ValueError('missing model vertex pointer')
        vertex_base = int(vertex_line[1], 16)
        face_data = (root / f'scene_frame_{tick:06}_5_0.bin').read_bytes()
        if len(face_data) < 46 * 52:
            raise ValueError('incomplete model face capture')
        for i in range(46):
            src = 7386 + i * 32
            dst = i * 52
            corners = resource[src + 27]
            if corners not in (3, 4) or face_data[dst + 43] != corners:
                raise ValueError(f'{tick}: face {i} corner count differs')
            for j in range(corners):
                index, = struct.unpack_from('<h', resource, src + j * 2)
                pointer, = struct.unpack_from('<I', face_data, dst + j * 4)
                if index < 0 or index >= 33 or pointer != vertex_base + index * 28:
                    raise ValueError(f'{tick}: face {i} vertex {j} differs')
            rgb = tuple(resource[src + 24 + j] >> (3 if j != 1 else 2) for j in range(3))
            if tuple(face_data[dst + 40:dst + 43]) != rgb:
                raise ValueError(f'{tick}: face {i} RGB differs')
        data = (root / f'scene_records_{tick:06}.bin').read_bytes()
        slots = {}
        for i in range(int(header[1])):
            off = i * 44
            source, = struct.unpack_from('<I', data, off)
            if projectile_base <= source < projectile_base + 6 * 48 and (source - projectile_base) % 48 == 0:
                slot = (source - projectile_base) // 48
                if slot in slots or data[off + 14] != 1 or struct.unpack_from('<I', data, off + 20)[0] != model:
                    raise ValueError('unexpected projectile scene record')
                slots[slot] = struct.unpack_from('<hhh', data, off + 24)
        if sorted(slots) != list(range(6)):
            raise ValueError(f'{tick}: missing projectile model records')
        if tick == 504 and [slots[i][0] for i in range(6)] != [-31728, -32142, -32559, 32559, 32142, 31728]:
            raise ValueError('unexpected original fan orientations')
        records += len(slots)
        print(f'tick={tick} shots=6 subtype=0 scene_model_slot=5 source_vertices_match=33 source_faces_match=46')
    print(f'scene_records={records} model_vertices=33 source_faces=46')


if __name__ == '__main__':
    main()
