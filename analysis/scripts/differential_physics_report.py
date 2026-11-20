#!/usr/bin/env python3
"""Compare captured Asphalt Duell telemetry against native original_physics simulation."""

from __future__ import annotations

import csv
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path


def wrap_angle_diff(a: float, b: float) -> float:
    d = (a - b + math.pi) % (2.0 * math.pi) - math.pi
    return d


def analyze_trace(
    bin_path: Path,
    dat_path: Path,
    json_path: Path,
    model_idx: int,
    max_rel_ticks: int = 800,
) -> dict[str, object]:
    data = json.loads(json_path.read_text(encoding="utf-8"))
    samples = data["samples"]

    # Find first sample where speed > 0.01 after sitting at the grid.
    first_moving_idx = next(
        i for i, s in enumerate(samples) if abs(s["pos_y"]) > 0.1 and s["speed"] > 0.01
    )
    # Walk back to the stationary pose right before motion.
    init_idx = first_moving_idx
    while init_idx > 0 and samples[init_idx - 1]["speed"] > 0.0:
        init_idx -= 1
    if init_idx > 0:
        init_idx -= 1
    init_sample = samples[init_idx]
    # Because process_vm_readv polls asynchronously (~60-100Hz vs 120Hz sim),
    # estimate exact launch tick from first non-zero speed / initial accel (~4 ticks before first_moving).
    first_mov = samples[first_moving_idx]
    # At 120Hz, first tick speed ~ 0.018..0.042; back up ~3 ticks if gap > 2 ticks.
    gap = int(first_mov["tick"]) - int(init_sample["tick"])
    start_tick = int(first_mov["tick"]) - min(3, max(0, gap - 1))

    # Deduplicate/index observed samples by tick from start_tick onward.
    by_tick: dict[int, dict] = {}
    for s in samples[init_idx:]:
        t = int(s["tick"])
        if t < start_tick or t >= start_tick + max_rel_ticks:
            continue
        by_tick[t] = s

    end_tick = min(start_tick + max_rel_ticks - 1, max(by_tick.keys()))
    n_ticks = end_tick - start_tick + 1

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        in_csv = tmp / "inputs.csv"
        out_csv = tmp / "sim.csv"

        # Fill missing ticks (polling misses) by holding last observed input,
        # seeded with the first moving sample's throttle at start_tick.
        last_steer = float(first_mov["steering_control"])
        last_throt = float(first_mov["throttle_control"])
        with in_csv.open("w", encoding="utf-8") as f:
            for t in range(start_tick, end_tick + 1):
                if t in by_tick:
                    last_steer = float(by_tick[t]["steering_control"])
                    last_throt = float(by_tick[t]["throttle_control"])
                f.write(f"{t},{last_steer},{last_throt}\n")

        subprocess.run(
            [
                str(bin_path),
                "--dump-sim-csv",
                str(dat_path),
                str(model_idx),
                repr(init_sample["pos_x"]),
                repr(init_sample["pos_y"]),
                repr(init_sample["pos_z"]),
                repr(init_sample["heading_rad"]),
                str(in_csv),
                str(out_csv),
            ],
            check=True,
        )

        sim_by_tick: dict[int, dict[str, float]] = {}
        with out_csv.open("r", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                sim_by_tick[int(row["tick"])] = {
                    k: float(v) for k, v in row.items() if k != "tick"
                }

    # Compare on every observed tick in by_tick (accounting for 0..1 tick polling lag).
    matched_ticks = sorted(t for t in by_tick if t in sim_by_tick)
    sq_err = {k: 0.0 for k in ("pos_x", "pos_y", "pos_z", "speed", "heading_rad")}
    max_err = {k: 0.0 for k in ("pos_x", "pos_y", "pos_z", "speed", "heading_rad")}
    grip_matches = 0
    orig_slide_ticks = 0
    sim_slide_ticks = 0

    for t in matched_ticks:
        obs = by_tick[t]
        sim = sim_by_tick[t]
        for k in ("pos_x", "pos_y", "pos_z", "speed"):
            err = abs(sim[k] - float(obs[k]))
            sq_err[k] += err * err
            max_err[k] = max(max_err[k], err)
        herr = abs(wrap_angle_diff(sim["heading_rad"], float(obs["heading_rad"])))
        sq_err["heading_rad"] += herr * herr
        max_err["heading_rad"] = max(max_err["heading_rad"], herr)
        if int(sim["grip"]) == int(obs["grip"]):
            grip_matches += 1
        if int(obs["grip"]) == 0:
            orig_slide_ticks += 1
        if int(sim["grip"]) == 0:
            sim_slide_ticks += 1

    count = len(matched_ticks)
    rmse = {k: math.sqrt(sq_err[k] / count) for k in sq_err}
    return {
        "trace": json_path.name,
        "model_idx": model_idx,
        "start_tick": start_tick,
        "end_tick": end_tick,
        "simulated_ticks": n_ticks,
        "observed_matched_ticks": count,
        "rmse": rmse,
        "max_err": max_err,
        "grip_agreement": grip_matches / count,
        "orig_slide_samples": orig_slide_ticks,
        "sim_slide_samples": sim_slide_ticks,
    }


def main() -> int:
    root = Path(__file__).resolve().parents[2]
    bin_path = root / "build/dev/mcr_original_differential_tests"
    dat_path = root / "extracted/asphalt-duell/datfile.dat"
    if not bin_path.exists() or not dat_path.exists():
        print("Missing build/dev/mcr_original_differential_tests or datfile.dat", file=sys.stderr)
        return 1

    traces = [
        (root / "analysis/raw/mcr10_telemetry_flash2_row2_drift_collision.json", 2, 500),
        (root / "analysis/raw/mcr10_telemetry_flash2_row0_micro.json", 0, 500),
    ]
    for path, model_idx, horizon in traces:
        if not path.exists():
            print(f"Skipping missing telemetry: {path}")
            continue
        res_launch = analyze_trace(bin_path, dat_path, path, model_idx, 200)
        res_full = analyze_trace(bin_path, dat_path, path, model_idx, horizon)
        print(json.dumps({"phase": "launch_200", **res_launch}, indent=2))
        print(json.dumps({"phase": f"full_{horizon}", **res_full}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
