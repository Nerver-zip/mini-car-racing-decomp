#!/usr/bin/env python3
"""Parse Original effect-manager snapshots and impact-definition dumps (local captures only).

Reads scene_effects_<tick>.bin (count at 0x13b0; 36-byte records: position floats at +0,
sprite slot u16 at +0x18, countdown i16 at +0x1a, frame u8 at +0x1c, layer u8 at +0x1d,
victim i8 at +0x1f, flag u8 at +0x20), fun_impact_ptr_<tick>.bin (0x1a0 bytes of the
definition block at the pointer stored in front+0x60d0, then that pointer) and
fun_sprite_objects_<tick>.bin (26 slots: object pointer, then 0x80 bytes of the object).
"""
import argparse
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('qa_io', type=Path, help='Original run qa-io directory')
args = parser.parse_args()

BANKS = [9944, 52048, 55067, 55695, 73313, 79005, 84697, 85703, 94356, 103390, 113592, 130138,
         142829, 178661, 222645, 459151, 474534, 489458, 501246, 565031, 575374, 650329, 703254,
         704428, 705602, 1124481]

for path in sorted(args.qa_io.glob('scene_effects_*.bin')):
    data = path.read_bytes()
    count, = struct.unpack_from('<I', data, 0x13b0)
    print(f'{path.name} count={count}')
    for i in range(min(count, 140)):
        x, y, z = struct.unpack_from('<3f', data, 36 * i)
        slot, countdown, frame, layer, zero, victim, flag = struct.unpack_from('<HhBBBbB', data, 36 * i + 24)
        print(f'  pos=({x!r},{y!r},{z!r}) slot={slot} countdown={countdown} frame={frame} '
              f'layer={layer} victim={victim} flag={flag}')

for path in sorted(args.qa_io.glob('fun_impact_ptr_*.bin')):
    data = path.read_bytes()
    pointer, = struct.unpack_from('<I', data, 0x1a0)
    values = {0x1ada0 + off: struct.unpack_from('<h', data, off)[0] for off in range(0, 0x1a0, 2)}
    used = {hex(k): v for k, v in values.items() if v not in (0, -1)}
    print(f'{path.name} definition pointer={pointer:#x} non-sentinel values by offset={used}')

for path in sorted(args.qa_io.glob('fun_sprite_objects_*.bin')):
    data = path.read_bytes()
    for k in range(26):
        base = k * 132
        obj = data[base + 4: base + 4 + 0x80]
        frames, = struct.unpack_from('<H', obj, 0x6a)
        countdown, = struct.unpack_from('<h', obj, 0x74)
        print(f'slot {k:2d} bank {BANKS[k]:8d} frames={frames:3d} countdown={countdown:3d} flags={obj[0x70]:#04x}')
