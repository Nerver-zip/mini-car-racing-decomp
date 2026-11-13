#!/usr/bin/env python3
"""Summarize and compare MCR-10 original-runtime vehicle telemetry captures."""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
from typing import Any


def summarize_telemetry(path: Path) -> dict[str, Any]:
    data = json.loads(path.read_text(encoding="utf-8"))
    samples = data.get("samples", [])
    if not samples:
        raise ValueError(f"no samples in {path}")

    divisors = sorted({s["integration_divisor"] for s in samples})
    max_speed = max(s["speed"] for s in samples)
    min_speed = min(s["speed"] for s in samples)

    # First moving sample (speed > 1e-4)
    first_move = next((s for s in samples if abs(s["speed"]) > 1e-4), None)
    # Launch acceleration (dv/dtick * 120) during initial straight-line throttle
    launch_accels: list[float] = []
    for prev, cur in zip(samples, samples[1:]):
        dt = cur["tick"] - prev["tick"]
        if (
            dt > 0
            and prev["throttle_control"] > 0.5
            and cur["throttle_control"] > 0.5
            and abs(prev.get("steering_control", 0.0)) < 0.01
            and abs(cur.get("steering_control", 0.0)) < 0.01
            and 0.0 < prev["speed"] < 0.5
            and cur["speed"] > prev["speed"]
        ):
            launch_accels.append((cur["speed"] - prev["speed"]) / dt * 120.0)

    return {
        "label": data.get("label", path.stem),
        "model_row": data.get("model_row"),
        "sample_count": len(samples),
        "tick_span": [samples[0]["tick"], samples[-1]["tick"]],
        "integration_divisors": divisors,
        "initial_moving_pos": (
            [first_move["pos_x"], first_move["pos_y"], first_move["pos_z"]]
            if first_move
            else None
        ),
        "initial_moving_heading_rad": first_move["heading_rad"] if first_move else None,
        "max_speed": max_speed,
        "min_speed": min_speed,
        "median_launch_accel_u_per_s2": (
            sorted(launch_accels)[len(launch_accels) // 2] if launch_accels else None
        ),
        "final_pos": [samples[-1]["pos_x"], samples[-1]["pos_y"], samples[-1]["pos_z"]],
        "final_heading_rad": samples[-1]["heading_rad"],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="+", type=Path, help="Telemetry JSON files")
    args = parser.parse_args()

    summaries = [summarize_telemetry(p) for p in args.inputs]
    print(json.dumps(summaries, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
