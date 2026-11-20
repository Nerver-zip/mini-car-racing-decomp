#!/usr/bin/env python3
"""Compare short constant-input windows seeded from retained runtime telemetry.

The samples are asynchronous process_vm_readv observations. This report limits
each replay to a sampled constant-control interval and reports polling gaps; it
does not establish the exact input edge or a complete original vehicle state.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import subprocess
import tempfile
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[2]
CASES = (
    ("baseline_row2", "mcr10_telemetry_baseline_row2.json", 2, 2121, 48),
    ("flash2_row0", "mcr10_telemetry_flash2_row0_micro.json", 0, 2411, 45),
    ("flash2_row2", "mcr10_telemetry_flash2_row2_drift_collision.json", 2, 2561, 45),
    ("flash2_row0_left_turn", "mcr10_telemetry_flash2_row0_micro.json", 0, 2650, 40),
)
COMPARE_FIELDS = ("pos_x", "pos_y", "pos_z", "speed", "heading_rad")


def _angle_error(a: float, b: float) -> float:
    return abs((a - b + math.pi) % (2.0 * math.pi) - math.pi)


def _last_sample_for_tick(samples: list[dict[str, Any]], tick: int) -> dict[str, Any]:
    candidates = [sample for sample in samples if int(sample["tick"]) == tick]
    if not candidates:
        raise ValueError(f"no telemetry sample at seed tick {tick}")
    return candidates[-1]


def compare_case(
    binary: Path,
    dat_path: Path,
    telemetry_path: Path,
    model_idx: int,
    seed_tick: int,
    horizon: int,
) -> dict[str, Any]:
    data = json.loads(telemetry_path.read_text(encoding="utf-8"))
    samples = data["samples"]
    seed = _last_sample_for_tick(samples, seed_tick)
    seed_controls = (
        float(seed["throttle_control"]),
        float(seed.get("steering_control", 0.0)),
    )
    window_samples = [
        sample for sample in samples
        if seed_tick <= int(sample["tick"]) <= seed_tick + horizon
    ]
    if not window_samples:
        raise ValueError("empty telemetry comparison window")
    changed = [
        sample for sample in window_samples
        if (float(sample["throttle_control"]),
            float(sample.get("steering_control", 0.0))) != seed_controls
    ]
    if changed:
        raise ValueError(
            f"sampled controls change at tick {changed[0]['tick']} in replay window"
        )

    by_tick: dict[int, dict[str, Any]] = {}
    for sample in window_samples:
        tick = int(sample["tick"])
        if tick > seed_tick:
            by_tick[tick] = sample
    if not by_tick:
        raise ValueError("no post-seed telemetry samples in comparison window")

    observed_ticks = sorted(by_tick)
    poll_gaps = [b - a for a, b in zip(observed_ticks, observed_ticks[1:])]
    forward_z = float(seed.get("forward_z", 0.0))
    grip = int(seed.get("grip", 1))
    airborne = int(seed.get("airborne", 0))

    with tempfile.TemporaryDirectory(prefix="mcr10-seeded-") as temp_dir:
        temp = Path(temp_dir)
        seed_csv = temp / "seed.csv"
        inputs_csv = temp / "inputs.csv"
        output_csv = temp / "simulation.csv"
        seed_csv.write_text(
            ",".join(str(value) for value in (
                seed_tick,
                seed["pos_x"], seed["pos_y"], seed["pos_z"],
                seed["vel_x"], seed["vel_y"], seed["vel_z"],
                seed["heading_rad"], seed["forward_x"], seed["forward_y"],
                forward_z, grip, airborne,
                seed_controls[1], seed_controls[0],
            )) + "\n",
            encoding="ascii",
        )
        with inputs_csv.open("w", encoding="ascii") as stream:
            for tick in range(seed_tick + 1, seed_tick + horizon + 1):
                stream.write(f"{tick},{seed_controls[1]},{seed_controls[0]}\n")

        subprocess.run(
            [
                str(binary), "--dump-seeded-sim-csv", str(dat_path),
                str(model_idx), str(seed_csv), str(inputs_csv), str(output_csv),
            ],
            check=True,
        )
        simulated: dict[int, dict[str, float]] = {}
        with output_csv.open(encoding="ascii", newline="") as stream:
            for row in csv.DictReader(stream):
                simulated[int(row["tick"])] = {
                    key: float(value) for key, value in row.items()
                    if key != "tick"
                }

    matched = sorted(tick for tick in observed_ticks if tick in simulated)
    if not matched:
        raise ValueError("no telemetry ticks matched the replay")
    squared_error = {field: 0.0 for field in COMPARE_FIELDS}
    max_error = {field: 0.0 for field in COMPARE_FIELDS}
    grip_matches = 0
    grip_compared = 0
    for tick in matched:
        observed = by_tick[tick]
        predicted = simulated[tick]
        if "grip" in observed:
            grip_compared += 1
            grip_matches += int(int(observed["grip"]) == int(predicted["grip"]))
        for field in COMPARE_FIELDS:
            if field == "heading_rad":
                error = _angle_error(
                    predicted[field], float(observed[field]))
            else:
                error = abs(predicted[field] - float(observed[field]))
            squared_error[field] += error * error
            max_error[field] = max(max_error[field], error)

    return {
        "trace": telemetry_path.name,
        "model_idx": model_idx,
        "seed_tick": seed_tick,
        "seed_controls_throttle_steer": list(seed_controls),
        "replay_horizon_ticks": horizon,
        "matched_observed_ticks": len(matched),
        "unique_observed_ticks": len(observed_ticks),
        "maximum_observed_poll_gap_ticks": max(poll_gaps, default=0),
        "observed_grip": grip if "grip" in seed else None,
        "observed_airborne": airborne if "airborne" in seed else None,
        "grip_compared_ticks": grip_compared,
        "grip_agreement": (
            grip_matches / grip_compared if grip_compared else None
        ),
        "original_slide_samples": sum(
            int(by_tick[tick].get("grip", 1)) == 0 for tick in matched
        ) if grip_compared else None,
        "native_slide_samples": sum(
            int(simulated[tick]["grip"]) == 0 for tick in matched
        ) if grip_compared else None,
        "rmse": {
            field: math.sqrt(squared_error[field] / len(matched))
            for field in COMPARE_FIELDS
        },
        "max_abs_error": max_error,
        "assumptions": [
            "the sampled control fields stayed unchanged between polls",
            "unrecorded pitch, roll, recovery timer, and face flags use native defaults",
            "the sample is the post-state at its recorded tick",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--binary", type=Path,
        default=ROOT / "build/dev/mcr_original_differential_tests",
    )
    parser.add_argument(
        "--dat", type=Path,
        default=ROOT / "extracted/asphalt-duell/datfile.dat",
    )
    args = parser.parse_args()
    if not args.binary.exists() or not args.dat.exists():
        parser.error("build/dev test binary and local datfile.dat are required")

    for label, filename, model_idx, seed_tick, horizon in CASES:
        telemetry_path = ROOT / "analysis/raw" / filename
        if not telemetry_path.exists():
            print(json.dumps({"case": label, "skipped": "missing telemetry"}))
            continue
        report = compare_case(
            args.binary, args.dat, telemetry_path, model_idx, seed_tick, horizon)
        print(json.dumps({"case": label, **report}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
