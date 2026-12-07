#!/usr/bin/env python3
"""Decode MCR-13 prepared-pose projectile traces and compare them with the native replay.

Original rows come from the PE32 shim (analysis/qa_harness/shim/dinput_qa_shim.c,
FUN_PROJ_STATE_TRACE). Each 472-byte little-endian row holds:
  u32 tick, u32 active count, u32 slots written, u32 reserved (zero);
  nine float64 car words: pos x, pos y, pos z, yaw, ground z, planar vx, planar vy,
  forward x, forward y (car offsets 0x6f8, 0x700, 0x708, 0x770, 0x7b0, 0x738,
  0x740, 0x750, 0x758);
  eight raw 48-byte manager slots (zero-filled beyond the count). Slot fields:
  float32 position XYZ (+0), direction XYZ (+12), speed (+24), ground height (+28),
  int8 weapon ID (+40), int8 layer (+43), int16 lifetime (+46).
Edge-call rows (fun_proj_edge_calls.bin, 32 bytes): tick, slot, candidate count,
lifetime before and after the original FUN_00412ad0 call, post-call XYZ (float32 bits).

The native side is analysis/qa_harness/fun_proj_native_replay.cpp, which prints the
same slot fields as CSV. Comparison is by tick label; the first divergent tick and
the per-field maximum absolute difference are reported.

Usage:
  python3 -I analysis/qa_harness/fun_proj_compare.py RUN_DIR --native-bin /tmp/fun_proj_native_replay \
      [--dat /mnt/asphalt/datfile.dat] [--tolerance 2e-5]
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import struct
import subprocess
import sys
from pathlib import Path

ROW = struct.Struct("<4I9d")  # header + car words, the slot block follows
SLOT = 48
MAX_SLOTS = 8
ROW_BYTES = ROW.size + MAX_SLOTS * SLOT  # 472
EDGE = struct.Struct("<8I")
EXPECTED_DAT_SIZE = 475009693
FIELDS = ("x", "y", "z", "dx", "dy", "dz", "speed", "ground")
HALF_EXTENT_OFFSET = 0x80C - 0x560  # fun_launch_car.bin starts at car offset 0x560


def parse_proj_state(data: bytes) -> dict[int, dict]:
    if len(data) % ROW_BYTES:
        raise ValueError("incomplete fun_proj_state row")
    rows: dict[int, dict] = {}
    for off in range(0, len(data), ROW_BYTES):
        head = ROW.unpack_from(data, off)
        tick, count, written = head[0], head[1], head[2]
        car = dict(zip(("pos_x", "pos_y", "pos_z", "yaw", "ground_z", "vx", "vy", "fwd_x", "fwd_y"),
                       head[4:]))
        slots = []
        for i in range(min(written, MAX_SLOTS)):
            base = off + ROW.size + i * SLOT
            raw = data[base:base + SLOT]
            fx = struct.unpack_from("<8f", raw, 0)
            slots.append({
                **dict(zip(FIELDS, fx)),
                "weapon_id": struct.unpack_from("<b", raw, 40)[0],
                "layer": struct.unpack_from("<b", raw, 43)[0],
                "lifetime": struct.unpack_from("<h", raw, 46)[0],
            })
        if tick in rows:
            raise ValueError(f"duplicate tick {tick}")
        rows[tick] = {"count": count, "car": car, "slots": slots}
    return rows


def parse_edge_calls(data: bytes) -> list[dict]:
    if len(data) % EDGE.size:
        raise ValueError("incomplete edge-call row")
    out = []
    for tick, slot, count, before, after, xb, yb, zb in EDGE.iter_unpack(data):
        out.append({
            "tick": tick, "slot": slot, "count": count,
            "lifetime_before": struct.unpack("<i", struct.pack("<I", before))[0],
            "lifetime_after": struct.unpack("<i", struct.pack("<I", after))[0],
            "x": struct.unpack("<f", struct.pack("<I", xb))[0],
            "y": struct.unpack("<f", struct.pack("<I", yb))[0],
            "z": struct.unpack("<f", struct.pack("<I", zb))[0],
        })
    return out


def parse_ground_calls(data: bytes) -> list[dict]:
    """Rows from the FUN_00412190 call-through (fun_proj_ground_calls.bin)."""
    if len(data) % EDGE.size:
        raise ValueError("incomplete ground-call row")
    f = lambda w: struct.unpack("<f", struct.pack("<I", w))[0]  # noqa: E731
    out = []
    for tick, slot, count, before, after, g_before, g_after, z_after in EDGE.iter_unpack(data):
        out.append({
            "tick": tick, "slot": slot, "count": count,
            "lifetime_before": struct.unpack("<i", struct.pack("<I", before))[0],
            "lifetime_after": struct.unpack("<i", struct.pack("<I", after))[0],
            "ground_before": f(g_before), "ground_after": f(g_after), "z_after": f(z_after),
        })
    return out


def half_extent_bits(launch_car: bytes) -> int:
    """Read the +0x80c float32 from the tick-504 launch-car snapshot (0x520 bytes)."""
    if len(launch_car) < HALF_EXTENT_OFFSET + 4:
        raise ValueError("fun_launch_car.bin too short")
    return struct.unpack_from("<I", launch_car, HALF_EXTENT_OFFSET)[0]


def parse_native_csv(text: str) -> dict[int, dict]:
    rows: dict[int, dict] = {}
    reader = csv.DictReader(io.StringIO(text))
    for r in reader:
        tick = int(r["tick"])
        entry = rows.setdefault(tick, {"count": int(r["count"]), "slots": []})
        if int(r["slot"]) < 0:
            continue
        entry["slots"].append({
            "x": float(r["x"]), "y": float(r["y"]), "z": float(r["z"]),
            "dx": float(r["dx"]), "dy": float(r["dy"]), "dz": float(r["dz"]),
            "speed": float(r["speed"]), "ground": float(r["ground"]),
            "weapon_id": int(r["id"]), "layer": int(r["layer"]), "lifetime": int(r["lifetime"]),
        })
    return rows


def compare(original: dict[int, dict], native: dict[int, dict], pose_tick: int, end_tick: int,
            tolerance: float) -> dict:
    max_diff = {f: 0.0 for f in FIELDS}
    max_diff["lifetime"] = 0
    first_count_mismatch = None
    first_field_mismatch = None
    compared = 0
    orig_first = min((t for t, r in original.items() if r["count"]), default=None)
    nat_first = min((t for t, r in native.items() if r["count"]), default=None)
    for tick in range(pose_tick, end_tick + 1):
        o = original.get(tick)
        n = native.get(tick)
        if o is None or n is None:
            continue
        compared += 1
        if o["count"] != n["count"]:
            if first_count_mismatch is None:
                first_count_mismatch = {"tick": tick, "original": o["count"], "native": n["count"]}
            continue
        for i, (os_, ns) in enumerate(zip(o["slots"], n["slots"])):
            for f in FIELDS:
                d = abs(os_[f] - ns[f])
                max_diff[f] = max(max_diff[f], d)
                if d > tolerance and first_field_mismatch is None:
                    first_field_mismatch = {"tick": tick, "slot": i, "field": f,
                                            "original": os_[f], "native": ns[f]}
            dl = abs(os_["lifetime"] - ns["lifetime"])
            max_diff["lifetime"] = max(max_diff["lifetime"], dl)
            if dl and first_field_mismatch is None:
                first_field_mismatch = {"tick": tick, "slot": i, "field": "lifetime",
                                        "original": os_["lifetime"], "native": ns["lifetime"]}
    return {
        "ticks_compared": compared,
        "first_live_tick": {"original": orig_first, "native": nat_first},
        "first_count_mismatch": first_count_mismatch,
        "first_field_mismatch": first_field_mismatch,
        "max_abs_diff": max_diff,
        "tolerance": tolerance,
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--native-bin", type=Path, required=True)
    ap.add_argument("--dat", type=Path, default=Path("/mnt/asphalt/datfile.dat"))
    ap.add_argument("--tolerance", type=float, default=2e-5)
    args = ap.parse_args()

    manifest = json.loads((args.run_dir / "manifest.json").read_text(encoding="utf-8"))
    qa_io = args.run_dir / "qa-io"
    original = parse_proj_state((qa_io / "fun_proj_state.bin").read_bytes())
    launch = qa_io / "fun_launch_car.bin"
    if not launch.is_file():
        raise SystemExit("fun_launch_car.bin missing: the run needs FUN_TRACE=1 and tick 504")
    half_bits = half_extent_bits(launch.read_bytes())
    # The original samples driver input on the 6-tick poll (FUN_00447f50, see
    # docs/QA-HARNESS.md), so a key from tick F first acts at the next multiple of 6.
    fire = -(-manifest["fire_tick"] // 6) * 6
    # The original yaw is quantised and the forward vector recomputed right after the
    # pose write (the commanded yaw is not kept), so the native car takes the recorded
    # pose words of the tick before the fire update, as exact double bit patterns.
    car = original[fire - 1]["car"]
    if car["vx"] != 0.0 or car["vy"] != 0.0:
        raise SystemExit("car has planar velocity before fire; native replay assumes rest")
    words = [car[k] for k in ("pos_x", "pos_y", "pos_z", "yaw", "fwd_x", "fwd_y", "ground_z")]
    hexes = ["0x%016x" % struct.unpack("<Q", struct.pack("<d", v))[0] for v in words]
    cmd = [str(args.native_bin), str(args.dat), str(manifest["world"]), str(manifest["weapon_id"]),
           *hexes[:6], str(manifest["pose_tick"]), str(fire),
           str(manifest["fire_hold_until"]),
           str(manifest["end_tick"]), str(half_bits), hexes[6]]

    native = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if native.returncode != 0:
        raise SystemExit(f"native replay failed: {native.stderr.strip()}")
    native_rows = parse_native_csv(native.stdout)
    (args.run_dir / "native_replay.csv").write_text(native.stdout, encoding="utf-8")
    summary = compare(original, native_rows, manifest["pose_tick"], manifest["end_tick"], args.tolerance)
    edge = qa_io / "fun_proj_edge_calls.bin"
    edge_rows = parse_edge_calls(edge.read_bytes()) if edge.is_file() else []
    ground = qa_io / "fun_proj_ground_calls.bin"
    ground_rows = parse_ground_calls(ground.read_bytes()) if ground.is_file() else []
    summary["edge_calls"] = len(edge_rows)
    summary["ground_calls"] = len(ground_rows)
    # Which routine turned a live slot's lifetime negative (attribution, not a cause).
    summary["expiry_by_routine"] = (
        [{"routine": "edge", "tick": r["tick"], "slot": r["slot"], "z": r["z"]}
         for r in edge_rows if r["lifetime_before"] >= 0 and r["lifetime_after"] < 0] +
        [{"routine": "ground", "tick": r["tick"], "slot": r["slot"], "z": r["z_after"],
          "ground_before": r["ground_before"], "ground_after": r["ground_after"]}
         for r in ground_rows if r["lifetime_before"] >= 0 and r["lifetime_after"] < 0])
    summary["native_car_source"] = f"recorded car words at tick {fire - 1}"
    summary["native_fire_tick"] = fire
    summary["half_extent_bits"] = half_bits
    (args.run_dir / "compare_summary.json").write_text(json.dumps(summary, indent=2) + "\n",
                                                       encoding="utf-8")
    print(json.dumps({k: summary[k] for k in ("ticks_compared", "first_live_tick",
                                               "first_count_mismatch", "first_field_mismatch",
                                               "max_abs_diff")}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
