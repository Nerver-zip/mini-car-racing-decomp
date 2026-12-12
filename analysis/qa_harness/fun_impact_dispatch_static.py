#!/usr/bin/env python3
"""Print the impact dispatch jump tables of the pinned executable (static, read-only).

Usage: fun_impact_dispatch_static.py /path/to/AsphaltDuell.exe
FUN_00412650 (vehicle hit, 9 IDs) at VA 0x4128c4; FUN_004128f0 (terrain, 10 IDs) at VA 0x412aa4.
Case bodies were read from the disassembly; see MCR-13-PROJECTILE-IMPACT-SLOTS.md.
"""
import argparse
import hashlib
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('exe', type=Path)
args = parser.parse_args()
data = args.exe.read_bytes()
print('sha256', hashlib.sha256(data).hexdigest())
e_lfanew = struct.unpack_from('<I', data, 0x3c)[0]
nsec = struct.unpack_from('<H', data, e_lfanew + 6)[0]
opt = struct.unpack_from('<H', data, e_lfanew + 20)[0]
imagebase = struct.unpack_from('<I', data, e_lfanew + 24 + 28)[0]
sections = []
for i in range(nsec):
    name, vsize, va, rawsize, rawptr = struct.unpack_from('<8sIIII', data, e_lfanew + 24 + opt + i * 40)
    sections.append((vsize, va, rawsize, rawptr))


def read_va(va, count):
    rva = va - imagebase
    for vsize, sva, rawsize, rawptr in sections:
        if sva <= rva < sva + max(vsize, rawsize):
            off = rawptr + rva - sva
            return data[off:off + 4 * count]
    raise ValueError(hex(va))


for name, base, count in (('FUN_00412650 vehicle-hit', 0x4128c4, 9), ('FUN_004128f0 terrain', 0x412aa4, 10)):
    targets = struct.unpack('<%dI' % count, read_va(base, count))
    print(name, ' '.join(f'{i}->{t:#x}' for i, t in enumerate(targets)))
