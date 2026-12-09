#!/usr/bin/env python3
"""Decode the optional original rear-dispatch order probe (MCR-13)."""
from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

ROW = struct.Struct('<4I3fi')  # tick, slot, victim, kind, xyz, lifetime before dispatch
META = struct.Struct('<2f')  # original manager half extent and broadphase expansion


def decode_rows(data: bytes) -> list[dict]:
    if len(data) % ROW.size:
        raise ValueError('incomplete rear-dispatch row')
    names = ('tick', 'slot', 'victim', 'kind', 'x', 'y', 'z', 'lifetime')
    return [dict(zip(names, row)) for row in ROW.iter_unpack(data)]


def decode_meta(data: bytes) -> dict:
    if len(data) != META.size:
        raise ValueError('invalid rear-order metadata size')
    extent, expansion = META.unpack(data)
    return {'bucket_half_extent': extent, 'broadphase_expansion': expansion}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qa_io', type=Path)
    args = parser.parse_args()
    result = {'dispatches': decode_rows((args.qa_io / 'fun_rear_dispatch.bin').read_bytes())}
    meta = args.qa_io / 'fun_rear_order_meta.bin'
    if meta.is_file():
        result['metadata'] = decode_meta(meta.read_bytes())
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
