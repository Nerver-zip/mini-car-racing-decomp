#!/usr/bin/env python3
"""Compare the driven motion of one purchased-upgrade Original run with the native replay (MCR-13 round 12).

Reads qa-io/telemetry.bin of a fun_upgrade_runtime.py run (its manifest gives the P0 keys and
the requested upgrade levels), starts fun_pair_replay (native, production physics) from the
run's tick-0 pose of P0 (exact double bits), applies the same P0 key spans and the same
engine, tire and armor levels, and parks participant 1 far from the course. Per tick it compares
P0 position (x, y) and planar velocity (vx, vy) of the Original telemetry against the native rows.

Usage:
  fun_drive_compare.py RUN_DIR --native-bin BIN [--levels E,T,A] [--world 41] [--end-tick N]
                       [--tolerance 2e-5]

Labels: the Original side is observed (telemetry); the native side is the replay of the
production library. Output is JSON on stdout.
"""

from __future__ import annotations

import argparse
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from telemetry import filter_sim_records, load_telemetry_bin  # noqa: E402

ROOT = HERE.parents[1]
DAT = ROOT / "extracted/asphalt-duell/datfile.dat"


def dbits(value: float) -> str:
    return "0x" + struct.unpack("<Q", struct.pack("<d", float(value)))[0].__format__("016x")


def fbits(value: float) -> int:
    return struct.unpack("<I", struct.pack("<f", float(value)))[0]


def parse_p0_keys(manifest: dict) -> str:
    spans = []
    for spec in manifest.get("p0_keys", []):
        start, end, mask = spec.split(":")
        spans.append(f"{int(start, 0)}:{int(end, 0)}:{int(mask, 0)}")
    return ",".join(spans)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--native-bin", required=True)
    ap.add_argument("--levels", default="0,0,0")
    ap.add_argument("--world", type=int, default=41)
    ap.add_argument("--end-tick", type=int, default=None)
    ap.add_argument("--tolerance", type=float, default=2e-5)
    args = ap.parse_args()

    run = Path(args.run_dir)
    manifest = json.loads((run / "manifest.json").read_text())
    sim = filter_sim_records(load_telemetry_bin(run / "qa-io" / "telemetry.bin"))
    by_tick = {rec.game_tick: rec for rec in sim}
    end_tick = args.end_tick or max(by_tick)
    first = by_tick[0]

    pose0 = [first.pos_x, first.pos_y, first.pos_z, first.yaw, first.fwd_x, first.fwd_y]
    pose0_args = [dbits(v) for v in pose0]
    # Participant 1 parked far off the course, out of P0's reach (the Original run has no P1).
    pose1_args = [dbits(v) for v in (60.0, 60.0, 0.0, 0.0, 0.0, 1.0)]
    keys = parse_p0_keys(manifest)
    if not keys:
        raise SystemExit("manifest has no p0_keys: nothing to replay")
    key_start = min(int(s.split(":")[0]) for s in keys.split(","))

    env = dict(os.environ)
    env["FUN_PAIR_P0_KEYS"] = keys
    env["FUN_PAIR_LEVELS"] = args.levels
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    cmd = [args.native_bin, str(DAT), str(args.world), "0", "-1", "0", *pose0_args,
           "0", *pose1_args, str(key_start), str(key_start), str(end_tick),
           str(fbits(first.half_extent))]
    out = subprocess.run(cmd, env=env, capture_output=True, text=True, check=True).stdout

    native: dict[int, tuple[float, float, float, float]] = {}
    for line in out.splitlines():
        fields = line.split(",")
        if fields[0] == "p" and fields[2] == "0":
            native[int(fields[1])] = (float(fields[13]), float(fields[14]),
                                      float(fields[15]), float(fields[16]), int(fields[4]))

    fields = {"x": [], "y": [], "vx": [], "vy": [], "health": []}
    first_diff: dict[str, int | None] = {k: None for k in fields}
    max_abs = {k: 0.0 for k in fields}
    compared = 0
    speed_trace = []
    for tick in range(0, end_tick + 1):
        if tick not in by_tick or tick not in native:
            continue
        rec = by_tick[tick]
        nx, ny, nvx, nvy, nhealth = native[tick]
        pairs = {"x": (rec.pos_x, nx), "y": (rec.pos_y, ny),
                 "vx": (rec.planar_vx, nvx), "vy": (rec.planar_vy, nvy),
                 "health": (float(rec.current_health), float(nhealth))}
        compared += 1
        for name, (orig, nat) in pairs.items():
            diff = abs(orig - nat)
            max_abs[name] = max(max_abs[name], diff)
            if diff > args.tolerance and first_diff[name] is None:
                first_diff[name] = tick
        if tick % 50 == 0:
            speed_trace.append({"tick": tick,
                                "original_speed": round((rec.planar_vx ** 2 + rec.planar_vy ** 2) ** 0.5, 6),
                                "native_speed": round((nvx ** 2 + nvy ** 2) ** 0.5, 6),
                                "original_xy": [round(rec.pos_x, 6), round(rec.pos_y, 6)]})
    result = {
        "run": run.name,
        "levels": args.levels,
        "p0_keys": keys,
        "ticks_compared": compared,
        "tolerance": args.tolerance,
        "max_abs_diff": max_abs,
        "health_changes_original": [[t, by_tick[t].current_health] for t in sorted(by_tick)
                                    if t > 0 and by_tick[t].current_health != by_tick[t - 1].current_health],
        "first_diff_tick": first_diff,
        "speed_trace": speed_trace,
    }
    print(json.dumps(result, indent=1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
