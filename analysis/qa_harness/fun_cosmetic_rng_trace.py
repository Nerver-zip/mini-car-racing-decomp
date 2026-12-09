#!/usr/bin/env python3
"""Validate and summarize bounded cosmetic RNG call-site traces from the QA shim."""
from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

ROW = struct.Struct('<5I')  # tick, call site, state before, state after, returned draw
SITES = {0x40B770: 'low_health', 0x40F839: 'rear_frame',
         0x412691: 'vehicle_impact', 0x412915: 'terrain_impact'}


def parse_rows(data: bytes) -> list[tuple[int, int, int, int, int]]:
    if not data or len(data) % ROW.size:
        raise ValueError('cosmetic RNG trace is empty or truncated')
    rows = list(ROW.iter_unpack(data))
    for tick, site, before, after, value in rows:
        expected = (before * 214013 + 2531011) & 0xffffffff
        if site not in SITES or after != expected or value != ((after >> 16) & 0x7fff):
            raise ValueError(f'invalid cosmetic RNG row at tick {tick}, site {site:#x}')
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    args = parser.parse_args()
    try:
        rows = parse_rows(args.trace.read_bytes())
    except ValueError as exc:
        parser.exit(1, f'invalid trace: {exc}\n')
    grouped: dict[str, list[int]] = {name: [] for name in SITES.values()}
    for tick, site, _, _, _ in rows:
        grouped[SITES[site]].append(tick)
    print(json.dumps({'rows': len(rows), 'ticks_by_site': grouped}, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
