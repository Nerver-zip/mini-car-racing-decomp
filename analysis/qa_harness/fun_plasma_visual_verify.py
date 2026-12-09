#!/usr/bin/env python3
"""Verify the captured Plasma descriptor and effect lookup from a local QA run."""
import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qa_io', type=Path)
    args = parser.parse_args()
    manager = (args.qa_io / 'fun_projectile_510.bin').read_bytes()
    scene = (args.qa_io / 'scene_effects_000510.bin').read_bytes()
    if len(manager) != 0x60bc or len(scene) != 0x16d8:
        raise ValueError('incomplete captured manager or scene lookup')
    slot, subtype, frames, divisor, _ = struct.unpack_from('<H2xiiii', manager, 0x230 + 2 * 20)
    count = struct.unpack_from('<I', manager, 0x60b8)[0]
    weapon = struct.unpack_from('<b', manager, 0x2f8 + 0x28)[0]
    lifetime = struct.unpack_from('<h', manager, 0x2f8 + 0x2e)[0]
    effect_slot = struct.unpack_from('<H', scene, 0x13d8 + 21 * 2)[0]
    effect_type = scene[0x13d8 + 0x200 + 21]
    if (slot, subtype, frames, divisor, count, weapon, effect_slot, effect_type) != (1, 1, 1, 4, 1, 2, 1, 1) or lifetime < 0:
        raise ValueError('capture does not contain the expected live Plasma scene mapping')
    print(f'weapon={weapon} lifetime={lifetime} subtype={subtype} effect=21 slot={slot} frame={(lifetime // divisor) % frames}')


if __name__ == '__main__':
    main()
