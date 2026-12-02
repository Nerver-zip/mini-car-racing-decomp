#!/usr/bin/env python3
"""Compare original enqueue requests with native sound-event logs.

This compares queue requests, not audible output. For scenarios that freeze
the simulation during countdown, pass --min-tick 1 to exclude those events.
"""
import argparse
import csv
import json
from pathlib import Path


def compare(original: Path, native: Path, min_tick: int = 0) -> dict:
    expected = []
    for line in original.read_text(encoding="utf-8").splitlines():
        row = dict(field.split("=", 1) for field in line.split())
        tick, sound = int(row["tick"]), int(row["id"])
        if tick >= min_tick:
            expected.append([tick, sound, sound])
    with native.open(newline="", encoding="utf-8") as source:
        actual = [[int(row["tick"]), int(row["id"]), int(row["resource"])]
                  for row in csv.DictReader(source) if int(row["tick"]) >= min_tick]
    return {"min_tick": min_tick, "original": expected, "native": actual,
            "match": bool(expected) and expected == actual}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--min-tick", type=int, default=0)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    result = compare(args.original, args.native, args.min_tick)
    report = json.dumps(result, indent=2) + "\n"
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(report, encoding="utf-8")
    print(report, end="")
    return 0 if result["match"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
