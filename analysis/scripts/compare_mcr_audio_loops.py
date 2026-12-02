#!/usr/bin/env python3
"""Compare opt-in original queue snapshots with native loop-control CSV.

The original may produce repeated tick-zero rows while the harness freezes
input before green. Keep the last snapshot for each (tick, resource). These
are queue parameters, not a comparison of audible DirectSound output.
"""
import argparse
import csv
import json
from pathlib import Path


def compare(original: Path, native: Path) -> dict:
    reference = {}
    for line in original.read_text(encoding="utf-8").splitlines():
        row = dict(field.split("=", 1) for field in line.split())
        key = (int(row["tick"]), int(row["id"]))
        if key[1] in (365, 370):
            reference[key] = {"active": not (int(row["flags"], 16) & 1),
                              "hz": int(row["hz"]), "volume": int(row["gain"])}
    stats = {"engine": {"resource": 370}, "skid": {"resource": 365}}
    with native.open(newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    for label, stat in stats.items():
        compared = active_mismatches = parameter_samples = 0
        max_volume_error = max_hz_error = 0
        first = None
        for row in rows:
            tick = int(row["tick"])
            ref = reference.get((tick, stat["resource"]))
            if ref is None:
                continue
            active = bool(int(row[f"{label}_active"]))
            mismatch = active != ref["active"]
            compared += 1
            active_mismatches += int(mismatch)
            if mismatch and first is None:
                first = tick
            if active and ref["active"]:
                parameter_samples += 1
                max_volume_error = max(max_volume_error,
                                       abs(int(row[f"{label}_volume"]) - ref["volume"]))
                if label == "engine":
                    max_hz_error = max(max_hz_error, abs(int(row["engine_hz"]) - ref["hz"]))
                else:
                    max_hz_error = max(max_hz_error, abs(22050 - ref["hz"]))
        stat.update(native_rows=len(rows), compared=compared, missing_reference=len(rows) - compared,
                    active_mismatches=active_mismatches,
                    first_active_mismatch=first, active_parameter_samples=parameter_samples,
                    max_volume_error=max_volume_error if parameter_samples else None,
                    max_frequency_error=max_hz_error if parameter_samples else None)
    return stats


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    result = compare(args.original, args.native)
    report = json.dumps(result, indent=2) + "\n"
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(report, encoding="utf-8")
    print(report, end="")


if __name__ == "__main__":
    main()
