#!/usr/bin/env python3
"""Summarize and compare MCR-10 original-runtime vehicle telemetry captures."""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
from typing import Any


def observed_input_timing(samples: list[dict[str, Any]]) -> dict[str, Any]:
    """Report sampled input changes without interpolating their application tick."""
    tick_gaps = [
        int(current["tick"]) - int(previous["tick"])
        for previous, current in zip(samples, samples[1:])
    ]
    ordered_gaps = sorted(tick_gaps)
    transitions: list[dict[str, Any]] = []
    for index, (previous, current) in enumerate(zip(samples, samples[1:])):
        old_controls = (
            previous.get("throttle_control"),
            previous.get("steering_control", 0.0),
        )
        new_controls = (
            current.get("throttle_control"),
            current.get("steering_control", 0.0),
        )
        if old_controls == new_controls:
            continue
        previous_time = previous.get("t_epoch_ns")
        current_time = current.get("t_epoch_ns")
        observation_gap_ms = None
        if previous_time is not None and current_time is not None:
            observation_gap_ms = (int(current_time) - int(previous_time)) / 1_000_000.0
        transitions.append({
            "previous_sample_index": index,
            "first_new_sample_index": index + 1,
            "previous_tick": int(previous["tick"]),
            "first_new_tick": int(current["tick"]),
            "tick_delta": int(current["tick"]) - int(previous["tick"]),
            "previous_controls": list(old_controls),
            "new_controls": list(new_controls),
            "observation_gap_ms": observation_gap_ms,
        })

    return {
        "sample_pair_count": len(tick_gaps),
        "median_tick_gap": (
            ordered_gaps[len(ordered_gaps) // 2] if ordered_gaps else None
        ),
        "maximum_tick_gap": max(tick_gaps) if tick_gaps else None,
        "same_tick_pair_count": sum(gap == 0 for gap in tick_gaps),
        "tick_gap_at_least_2_count": sum(gap >= 2 for gap in tick_gaps),
        "tick_gap_at_least_2_fraction": (
            sum(gap >= 2 for gap in tick_gaps) / len(tick_gaps)
            if tick_gaps else None
        ),
        "sampled_control_transition_count": len(transitions),
        "sampled_control_transitions": transitions,
    }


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
        "input_timing": observed_input_timing(samples),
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
