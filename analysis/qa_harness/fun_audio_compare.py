#!/usr/bin/env python3
"""Compare ordered original audio enqueues with fun_pair_replay q rows.

The original trace logs float32 XY words. Selected call/key pairs are compared in
order by tick, key and position; sound playback and volume are not compared.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import re
import struct
from pathlib import Path

LINE = re.compile(r"tick=(\d+) call=(0x[0-9a-fA-F]+) id=(-?\d+).*? x=(0x[0-9a-fA-F]+) y=(0x[0-9a-fA-F]+)")


def original_events(text: str, key: int, call: int) -> list[tuple[int, float, float]]:
    out = []
    for line in text.splitlines():
        match = LINE.search(line)
        if not match or int(match[2], 16) != call or int(match[3]) != key:
            continue
        decode = lambda word: struct.unpack("<f", struct.pack("<I", int(word, 16)))[0]
        out.append((int(match[1]), decode(match[4]), decode(match[5])))
    return out


def native_events(text: str, key: int, participant: int) -> list[tuple[int, float, float]]:
    out = []
    for row in csv.reader(text.splitlines()):
        if row and row[0] == "q" and int(row[2]) == participant and int(row[3]) == key:
            out.append((int(row[1]), float(row[4]), float(row[5])))
    return out


def mixed_original_events(text: str, selected: set[tuple[int, int]]) -> list[tuple[int, int, float, float]]:
    out = []
    for line in text.splitlines():
        match = LINE.search(line)
        if not match or (int(match[2], 16), int(match[3])) not in selected:
            continue
        decode = lambda word: struct.unpack("<f", struct.pack("<I", int(word, 16)))[0]
        out.append((int(match[1]), int(match[3]), decode(match[4]), decode(match[5])))
    return out


def mixed_native_events(text: str, keys: set[int], participant: int) -> list[tuple[int, int, float, float]]:
    out = []
    for row in csv.reader(text.splitlines()):
        if row and row[0] == "q" and int(row[2]) == participant and int(row[3]) in keys:
            out.append((int(row[1]), int(row[3]), float(row[4]), float(row[5])))
    return out


def compare_mixed(original: list[tuple[int, int, float, float]],
                  native: list[tuple[int, int, float, float]], tolerance: float) -> dict:
    if len(original) != len(native):
        raise ValueError(f"event count differs: original {len(original)}, native {len(native)}")
    for index, (a, b) in enumerate(zip(original, native)):
        if a[1] != b[1]:
            raise ValueError(f"event {index} key differs: original {a[1]}, native {b[1]}")
    return compare([(t, x, y) for t, _, x, y in original],
                   [(t, x, y) for t, _, x, y in native], tolerance)


def compare(original: list[tuple[int, float, float]], native: list[tuple[int, float, float]],
            tolerance: float) -> dict:
    if not original or not native:
        raise ValueError("both sides must contain at least one matching event")
    if len(original) != len(native):
        raise ValueError(f"event count differs: original {len(original)}, native {len(native)}")
    if not math.isfinite(tolerance) or tolerance < 0:
        raise ValueError("tolerance must be finite and nonnegative")
    for index, (a, b) in enumerate(zip(original, native)):
        if a[0] != b[0] or any(not math.isfinite(x) or not math.isfinite(y) or abs(x - y) > tolerance
                                  for x, y in zip(a[1:], b[1:])):
            raise ValueError(f"event {index} differs: original {a}, native {b}")
    return {"events": len(original), "tolerance": tolerance,
            "max_abs_position_diff": max(abs(x - y) for a, b in zip(original, native)
                                         for x, y in zip(a[1:], b[1:]))}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--key", type=int)
    parser.add_argument("--call", type=lambda v: int(v, 0))
    parser.add_argument("--event", action="append", default=[], metavar="CALL:KEY",
                        help="select a call and key; repeat to compare interleaved keys")
    parser.add_argument("--participant", type=int, default=0)
    parser.add_argument("--through-tick", type=int, help="compare selected events through this tick, inclusive")
    parser.add_argument("--tolerance", type=float, default=2e-5)
    args = parser.parse_args()
    original_text = (args.run / "qa-io/audio_events.txt").read_text()
    native_text = (args.run / "native_pair_replay.csv").read_text()
    if args.event:
        if args.key is not None or args.call is not None:
            parser.error("use either --event or --key with --call")
        try:
            selected = {(int(call, 0), int(key, 0)) for call, key in
                        (item.split(":", 1) for item in args.event)}
        except ValueError:
            parser.error("--event needs CALL:KEY")
        original = mixed_original_events(original_text, selected)
        native = mixed_native_events(native_text, {key for _, key in selected}, args.participant)
        compare_fn = compare_mixed
        description = {"events_selected": [f"{hex(call)}:{key}" for call, key in sorted(selected)]}
    else:
        if args.key is None or args.call is None:
            parser.error("provide --key with --call, or use --event")
        original = original_events(original_text, args.key, args.call)
        native = native_events(native_text, args.key, args.participant)
        compare_fn = compare
        description = {"key": args.key, "call": hex(args.call)}
    if args.through_tick is not None:
        if args.through_tick < 0:
            parser.error("--through-tick must be nonnegative")
        original = [event for event in original if event[0] <= args.through_tick]
        native = [event for event in native if event[0] <= args.through_tick]
        description["through_tick"] = args.through_tick
    try:
        report = compare_fn(original, native, args.tolerance)
    except ValueError as exc:
        parser.exit(1, f"comparison failed: {exc}\n")
    report.update(description, participant=args.participant)
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
