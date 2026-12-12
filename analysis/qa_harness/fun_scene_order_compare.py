#!/usr/bin/env python3
"""Validate the captured first-frame scene order for the prepared Laser shot."""
import argparse
import struct
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='fun_scene_order.bin from the r106 fixture')
    args = parser.parse_args()
    data = args.capture.read_bytes()
    offset = 0
    records = 0
    while offset < len(data):
        if offset + 32 > len(data):
            raise ValueError('truncated scene header')
        tick, scene, context, head, count, tail, car0, car1 = struct.unpack_from('<8I', data, offset)
        offset += 32
        if count > 256 or offset + count * 32 > len(data) or tail:
            raise ValueError('incomplete scene list')
        nodes = []
        for _ in range(count):
            address, source, xy, depth, flags, next_node, obj, extra = struct.unpack_from('<8I', data, offset)
            offset += 32
            nodes.append((address, source, struct.unpack('<i', struct.pack('<I', depth))[0],
                          (flags >> 8) & 0xff, next_node, obj))
        if tick != 504 or context != scene + 0x1a5c4 or count != 4 or nodes[0][0] != head:
            raise ValueError('unexpected fixture or scene')
        if any(node[4] != (nodes[i + 1][0] if i + 1 < count else 0)
               for i, node in enumerate(nodes)):
            raise ValueError('invalid linked list')
        if [n[3] for n in nodes] != [4, 0, 4, 0] or [n[2] for n in nodes] != [119004, 119261, 120050, 127939]:
            raise ValueError('unexpected scene order/depths')
        if nodes[1][5] != car0 or nodes[3][5] != car1:
            raise ValueError('vehicle identity mismatch')
        records += 1
    if not records:
        raise ValueError('no scene records')
    print(f'validated {records} scene lists: Laser(119004), player(119261), Laser(120050), opponent(127939)')


if __name__ == '__main__':
    main()
