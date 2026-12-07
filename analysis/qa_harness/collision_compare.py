#!/usr/bin/env python3
"""Compare original car-to-car collisions (FUN_0040d9b0) with the native port (MCR-13).

Input: qa-io/fun_collision_calls.bin written by the shim with FUN_COLLISION_TRACE=1.
Row layout (little-endian): 16-byte header (tick, car i, car j, reserved), then car i
before, car j before, car i after, car j after. Each car block is 0x418 bytes starting
at car offset 0x6f8, so block offset = car offset - 0x6f8.

For every row the pre-call bodies are fed to collision_native_replay
(analysis/qa_harness/collision_native_replay.cpp, built against build/dev) and the
native post-call state and damage are compared with the original post-call bytes and
the health change. Health is read from +0x908 (shim OFF_CAR_HEALTH).

Usage:
  collision_compare.py RUN_DIR [--replay PATH] [--json OUT]
"""

from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
from pathlib import Path

ROW_HEADER = struct.Struct("<4I")
BLOCK_BASE = 0x6F8
BLOCK_LEN = 0x418
ROW_LEN = ROW_HEADER.size + 4 * BLOCK_LEN
ROOT = Path(__file__).resolve().parents[2]
DEFAULT_REPLAY = ROOT / "analysis/raw/qa-harness/bin/collision_native_replay"


def decode_block(block: bytes) -> dict:
    def at(car_offset: int, fmt: str):
        return struct.unpack_from("<" + fmt, block, car_offset - BLOCK_BASE)[0]

    return {
        "pos_x": at(0x6F8, "d"), "pos_y": at(0x700, "d"), "pos_z": at(0x708, "d"),
        "vel_x": at(0x738, "d"), "vel_y": at(0x740, "d"),
        "cos_yaw": at(0x750, "d"), "sin_yaw": at(0x758, "d"), "yaw": at(0x770, "d"),
        "extents": [at(0x800, "f"), at(0x804, "f"), at(0x808, "f"), at(0x80C, "f")],
        "nominal_mass": at(0xAA8, "f"),
        "participant": at(0xAA4, "i"),
        "alive": at(0x795, "B"),
        "grip": at(0x8B4, "B"),
        "geometry_dirty": at(0x840, "B"),
        "ram_booster": at(0xB08, "B"),
        "health": at(0x908, "i"),
    }


def read_rows(path: Path):
    data = path.read_bytes()
    if len(data) % ROW_LEN:
        raise ValueError(f"{path} has {len(data)} bytes, not a multiple of {ROW_LEN}")
    for offset in range(0, len(data), ROW_LEN):
        tick, index_i, index_j, _reserved = ROW_HEADER.unpack_from(data, offset)
        body = offset + ROW_HEADER.size
        blocks = [data[body + k * BLOCK_LEN: body + (k + 1) * BLOCK_LEN] for k in range(4)]
        yield {"tick": tick, "i": index_i, "j": index_j,
               "before": (blocks[0], blocks[1]), "after": (blocks[2], blocks[3])}


def native_input_line(a: dict, b: dict) -> str:
    fields = []
    for body in (a, b):
        fields += [repr(body["pos_x"]), repr(body["pos_y"]), repr(body["pos_z"]),
                   repr(body["vel_x"]), repr(body["vel_y"]), repr(body["yaw"]),
                   repr(body["cos_yaw"]), repr(body["sin_yaw"])]
        fields += [repr(float(v)) for v in body["extents"]]
        fields += [repr(float(body["nominal_mass"])), str(body["participant"]),
                   str(body["alive"]), str(body["grip"]), str(body["ram_booster"]),
                   str(body["geometry_dirty"])]
    return " ".join(fields)


def parse_native(line: str) -> dict:
    t = line.split()
    pos = 0

    def take(n: int = 1):
        nonlocal pos
        out = t[pos:pos + n]
        pos += n
        return out if n > 1 else out[0]

    result = {"contact": int(take()), "crossings": int(take()),
              "best_depth": float.fromhex(take()), "normal": [float.fromhex(take()), float.fromhex(take())],
              "displacement": [float.fromhex(take()), float.fromhex(take())],
              "max_impulse": float.fromhex(take())}
    count = int(take())
    result["damage"] = []
    for _ in range(count):
        victim, amount, cause = int(take()), int(take()), int(take())
        result["damage"].append({"victim": victim, "amount": amount, "cause": cause})
    if take() == "spark":
        present = int(take())
        if present:
            result["spark"] = {"x": float.fromhex(take()), "y": float.fromhex(take()),
                               "intensity": int(take())}
        else:
            result["spark"] = None
    bodies = []
    for _ in range(2):
        bodies.append({"pos_x": float.fromhex(take()), "pos_y": float.fromhex(take()),
                       "vel_x": float.fromhex(take()), "vel_y": float.fromhex(take()),
                       "yaw": float.fromhex(take()), "grip": int(take()),
                       "last_impulse": float.fromhex(take())})
    result["bodies"] = bodies
    return result


def compare(run_dir: Path, replay: Path) -> dict:
    qa_io = run_dir / "qa-io"
    rows = list(read_rows(qa_io / "fun_collision_calls.bin"))
    if not rows:
        return {"rows": 0}
    lines = []
    decoded = []
    for row in rows:
        before_i, before_j = (decode_block(b) for b in row["before"])
        after_i, after_j = (decode_block(b) for b in row["after"])
        decoded.append((row, before_i, before_j, after_i, after_j))
        lines.append(native_input_line(before_i, before_j))
    proc = subprocess.run([str(replay)], input="\n".join(lines) + "\n", text=True,
                          capture_output=True, check=True)
    natives = [parse_native(line) for line in proc.stdout.splitlines() if line.strip()]
    out_rows = []
    for (row, bi, bj, ai, aj), nat in zip(decoded, natives):
        victims = [(bi, ai), (bj, aj)]
        orig_health_delta = [ai["health"] - bi["health"], aj["health"] - bj["health"]]
        native_damage = {d["victim"]: d["amount"] for d in nat["damage"]}
        per_victim = []
        for k, (before, after) in enumerate(victims):
            nb = nat["bodies"][k]
            per_victim.append({
                "victim": k,
                "health_before": before["health"],
                "health_after": after["health"],
                "health_delta": after["health"] - before["health"],
                "native_damage": native_damage.get(k, 0),
                "pos_delta_native": [nb["pos_x"] - after["pos_x"], nb["pos_y"] - after["pos_y"]],
                "vel_native": [nb["vel_x"], nb["vel_y"]],
                "vel_original": [after["vel_x"], after["vel_y"]],
                "yaw_native": nb["yaw"], "yaw_original": after["yaw"],
                "grip_native": nb["grip"], "grip_original": after["grip"],
                "pos_original": [after["pos_x"], after["pos_y"]],
                "pos_native": [nb["pos_x"], nb["pos_y"]],
            })
        out_rows.append({
            "tick": row["tick"], "i": row["i"], "j": row["j"],
            "contact_native": nat["contact"], "crossings": nat["crossings"],
            "best_depth": nat["best_depth"], "max_impulse": nat["max_impulse"],
            "damage_native": nat["damage"], "spark_native": nat["spark"],
            "pre_distance": ((bi["pos_x"] - bj["pos_x"]) ** 2 + (bi["pos_y"] - bj["pos_y"]) ** 2) ** 0.5,
            "participants": [bi["participant"], bj["participant"]],
            "ram_booster_before": [bi["ram_booster"], bj["ram_booster"]],
            "victims": per_victim,
            "health_delta_original": list(orig_health_delta),
        })
    return {"rows": len(out_rows), "replay": str(replay), "details": out_rows}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--replay", type=Path, default=DEFAULT_REPLAY)
    ap.add_argument("--json", type=Path)
    args = ap.parse_args()
    if not args.replay.is_file():
        raise SystemExit(f"missing native replay tool {args.replay}; see the header of "
                         "analysis/qa_harness/collision_native_replay.cpp")
    result = compare(args.run_dir, args.replay)
    if args.json:
        args.json.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"rows": result["rows"]}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
