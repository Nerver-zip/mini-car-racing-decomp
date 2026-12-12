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

Car pose: the per-tick telemetry (qa-io/telemetry.bin, qa_telemetry.h v2, 512-byte records)
carries the full car state the projectile routines read: position, planar velocity, forward
vector including z, yaw, pitch (+0x780), roll (+0x788) and ground z. The default comparison
replays that per-tick pose (car_source "telemetry"), so a moving car (slope slide, bank sink,
pitch) is replayed as the Original had it. The fun_proj_state car words equal the telemetry
words on every shared tick. A run without telemetry.bin falls back to the static pose of the
tick before the fire update (pitch and roll zero; refused when the car has planar velocity).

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
import os
import re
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
# Collision ellipse words of the original car (FUN_00408110): radius +0x7e0, stretch
# +0x7e4, wheel radius +0x7e8. They identify the vehicle model of the run.
ELLIPSE_OFFSET = 0x7E0 - 0x560
ELLIPSE_LINE = re.compile(r"ELLIPSE model=(\d+) radius=(\S+) aspect=(\S+) wheel=(\S+)")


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
                "owner": raw[0x29],
                "layer": struct.unpack_from("<b", raw, 43)[0],
                "lifetime": struct.unpack_from("<h", raw, 46)[0],
                # Owner immunity byte (slot +0x2a; D-32 and FUN_004117c0 0x411901).
                "immunity": raw[0x2A],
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


FACE = struct.Struct("<8I")
REAR_OBJECT_COUNT = 600
REAR_ROW = 16 + REAR_OBJECT_COUNT * 32  # 19216, the shim's fun_rear_objects.bin row
CLUSTERMINE_KIND = 4


def f32(word: int) -> float:
    return struct.unpack("<f", struct.pack("<I", word))[0]


def parse_face_calls(data: bytes) -> list[dict]:
    """Rows from the containing-face height call-through (fun_proj_face_calls.bin)."""
    if len(data) % FACE.size:
        raise ValueError("incomplete face-call row")
    out = []
    for tick, slot, face, table_before, height, ground_before, table_after, _ in FACE.iter_unpack(data):
        out.append({"tick": tick, "slot": slot, "face": face, "table_before": f32(table_before),
                    "height": f32(height), "ground_before": f32(ground_before),
                    "table_after": f32(table_after)})
    return out


def parse_rear_objects(data: bytes) -> list[dict]:
    """Per-tick rear pool rows: header (tick, rear ID, ammunition, latch) then 600 x 32 bytes.

    Object fields used here, read from the MCR-13 shim notes: float X/Y/Z at +0/+4/+8,
    int16 kind at +0x0c, int32 lifetime at +0x10 (-1 = free or consumed)."""
    if len(data) % REAR_ROW:
        raise ValueError("incomplete fun_rear_objects row")
    rows = []
    for off in range(0, len(data), REAR_ROW):
        tick, rear_id, ammo, latch = struct.unpack_from("<4I", data, off)
        objs = []
        for i in range(REAR_OBJECT_COUNT):
            base = off + 16 + i * 32
            kind = struct.unpack_from("<h", data, base + 0x0C)[0]
            life = struct.unpack_from("<i", data, base + 0x10)[0]
            objs.append({"kind": kind, "life": life, "x": struct.unpack_from("<f", data, base)[0],
                         "y": struct.unpack_from("<f", data, base + 4)[0],
                         "z": struct.unpack_from("<f", data, base + 8)[0]})
        rows.append({"tick": tick, "rear_id": rear_id, "ammo": ammo, "latch": latch, "objs": objs})
    return rows


def clustermine_expiry(rows: list[dict]) -> dict:
    """First tick a clustermine record's lifetime becomes -1 after being live (object index kept)."""
    last_live: dict[int, dict] = {}
    for r in rows:
        for i, o in enumerate(r["objs"]):
            if o["kind"] != CLUSTERMINE_KIND:
                continue
            if o["life"] >= 0:
                last_live[i] = {"tick": r["tick"], "x": o["x"], "y": o["y"], "z": o["z"],
                                "life": o["life"]}
            elif i in last_live:
                return {"expiry_tick": r["tick"], "index": i, "position": [last_live[i]["x"],
                        last_live[i]["y"], last_live[i]["z"]], "life_before": last_live[i]["life"],
                        "position_tick": last_live[i]["tick"]}
    raise SystemExit("no clustermine expiry found in fun_rear_objects.bin")


def face_expiry_check(face_rows: list[dict], ground_rows: list[dict]) -> dict:
    """Test the original D2 rule (expire when the face float is below the stored ground) per call."""
    ground_by_key = {(r["tick"], r["slot"]): r for r in ground_rows}
    agree = disagree = missing = 0
    samples = []
    for f in face_rows:
        g = ground_by_key.get((f["tick"], f["slot"]))
        if g is None:
            missing += 1
            continue
        predicted = f["table_before"] < g["ground_after"]
        observed = g["lifetime_before"] >= 0 and g["lifetime_after"] < 0
        if predicted == observed:
            agree += 1
        else:
            disagree += 1
        if len(samples) < 40:
            samples.append({"tick": f["tick"], "slot": f["slot"], "face": f["face"],
                            "face_float": f["table_before"], "ground_after": g["ground_after"],
                            "height_returned": f["height"], "ground_before": g["ground_before"],
                            "predicted_expiry": predicted, "observed_expiry": observed})
    return {"calls": len(face_rows), "agree": agree, "disagree": disagree,
            "missing_ground_row": missing, "samples": samples}


def snapshot_ellipse(launch_car: bytes) -> tuple[float, float, float]:
    """Radius, stretch and wheel radius of the original car at the launch tick."""
    if len(launch_car) < ELLIPSE_OFFSET + 12:
        raise ValueError("fun_launch_car.bin too short for the ellipse words")
    return struct.unpack_from("<3f", launch_car, ELLIPSE_OFFSET)


def select_vehicle_model(native_bin: Path, cmd: list[str], env: dict, snapshot: tuple) -> int:
    """Return the one vehicle model whose model-derived ellipse equals the snapshot.

    Runs the replay once per model with FUN_PROJ_PRINT_ELLIPSE=1 (it exits after the
    ellipse line). The match is exact to float32 precision; zero or several matches
    stop the comparison."""
    matches = []
    for model in range(8):
        probe_env = dict(env, FUN_PROJ_VEHICLE_MODEL=str(model), FUN_PROJ_PRINT_ELLIPSE="1")
        probe = subprocess.run([str(native_bin), *cmd[1:]], capture_output=True, text=True,
                               check=False, env=probe_env)
        if probe.returncode != 0:
            raise SystemExit(f"ellipse probe failed for model {model}: {probe.stderr.strip()}")
        found = ELLIPSE_LINE.search(probe.stdout)
        if not found:
            raise SystemExit(f"no ELLIPSE line for model {model}")
        values = tuple(float(found.group(i)) for i in (2, 3, 4))
        if all(abs(v - s) <= 2e-7 * max(1.0, abs(s)) for v, s in zip(values, snapshot)):
            matches.append(model)
    if len(matches) != 1:
        raise SystemExit(f"snapshot ellipse {snapshot} matches models {matches}; expected one")
    return matches[0]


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
            "immunity": int(r["immunity"]) if r.get("immunity") else None,
        })
    return rows


def compare(original: dict[int, dict], native: dict[int, dict], pose_tick: int, end_tick: int,
            tolerance: float) -> dict:
    max_diff = {f: 0.0 for f in FIELDS}
    max_diff["lifetime"] = 0
    first_count_mismatch = None
    first_field_mismatch = None
    first_immunity_mismatch = None
    immunity_compared = 0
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
            if ns.get("immunity") is not None:
                immunity_compared += 1
                if os_["immunity"] != ns["immunity"] and first_immunity_mismatch is None:
                    first_immunity_mismatch = {"tick": tick, "slot": i,
                                               "original": os_["immunity"], "native": ns["immunity"]}
    return {
        "immunity_compared": immunity_compared,
        "first_immunity_mismatch": first_immunity_mismatch,
        "ticks_compared": compared,
        "first_live_tick": {"original": orig_first, "native": nat_first},
        "first_count_mismatch": first_count_mismatch,
        "first_field_mismatch": first_field_mismatch,
        "max_abs_diff": max_diff,
        "tolerance": tolerance,
    }


def parse_scene_effects(data: bytes) -> list[dict]:
    """Records of one scene_effects_<tick>.bin snapshot (36-byte pool records, count at 0x13b0)."""
    count, = struct.unpack_from("<I", data, 0x13B0)
    out = []
    for i in range(min(count, 140)):
        x, y, z = struct.unpack_from("<3f", data, 36 * i)
        slot, countdown, frame, layer, _zero, victim, flag = struct.unpack_from(
            "<HhBBBbB", data, 36 * i + 24)
        out.append({"x": x, "y": y, "z": z, "slot": slot, "countdown": countdown,
                    "frame": frame, "layer": layer, "victim": victim, "flag": flag})
    return out


def parse_native_impacts(text: str) -> dict[int, list[dict]]:
    """IMPACT,tick,index,slot,frame,countdown,x,y,z,layer,victim,attached lines (native replay stderr)."""
    out: dict[int, list[dict]] = {}
    for line in text.splitlines():
        if not line.startswith("IMPACT,"):
            continue
        _, tick, _index, slot, frame, countdown, x, y, z, layer, victim, attached = line.split(",")
        out.setdefault(int(tick), []).append({
            "slot": int(slot), "frame": int(frame), "countdown": int(countdown),
            "x": float(x), "y": float(y), "z": float(z), "layer": int(layer) & 0xFF,
            "victim": int(victim) & 0xFF, "attached": bool(int(attached))})
    return out


# Sprite slots of the accepted-hit, terrain and EMP/Laser impact effects (fun_impact_slot_definitions),
# plus the destroyed-driver explosions 14 (odd coordinator ticks) and 24 (even ticks), MCR-13 round 22.
IMPACT_SLOTS = frozenset({11, 12, 13, 14, 15, 16, 18, 19, 20, 24})


def _f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def compare_impact_effects(qa_io: Path, native_stderr: str, end_tick: int,
                           position_tolerance: float = 1e-6) -> dict:
    """Compare every captured Original effect-pool snapshot with the native effect list.

    Per captured tick (up to the replay end tick) the records are sorted and compared on
    slot, frame, countdown, layer and victim (-1 for world effects), exactly. Positions are
    compared as float32 and reported as exact bits or the largest absolute difference; a
    difference above position_tolerance fails. `all_match` uses the unshifted ticks.
    `best_offset` is the native-minus-Original tick shift in [-12, 12] that matches the most
    snapshots (reported only; a nonzero shift is a timing divergence to explain, not a pass).
    The native list is the impact spawns of this replay (terrain expiries; vehicle hits when
    the pair replay supplies the targets).
    """
    native = parse_native_impacts(native_stderr)
    originals: dict[int, list[dict]] = {}
    beyond = 0
    other_slot_records = 0
    for path in sorted(qa_io.glob("scene_effects_*.bin")):
        tick = int(path.stem.split("_")[-1])
        if tick > end_tick:
            beyond += 1
            continue
        records = parse_scene_effects(path.read_bytes())
        # Slots outside the impact table are not modelled here.
        other_slot_records += sum(1 for r in records if r["slot"] not in IMPACT_SLOTS)
        originals[tick] = [r for r in records if r["slot"] in IMPACT_SLOTS]

    def ordered(records: list[dict]) -> list[dict]:
        return sorted(records, key=lambda r: (r["slot"], r["frame"], r["countdown"], r["x"], r["y"], r["z"]))

    def discrete(o: list[dict], n: list[dict]) -> bool:
        return len(o) == len(n) and all(
            (a["slot"], a["frame"], a["countdown"], a["layer"], a["victim"] & 0xFF) ==
            (b["slot"], b["frame"], b["countdown"], b["layer"], b["victim"] & 0xFF)
            for a, b in zip(ordered(o), ordered(n)))

    def max_position(o: list[dict], n: list[dict]) -> float:
        return max((abs(a[k] - _f32(b[k])) for a, b in zip(ordered(o), ordered(n)) for k in ("x", "y", "z")),
                   default=0.0)

    report: dict = {"snapshots": len(originals), "beyond_replay_end": beyond,
                    "other_slot_records_excluded": other_slot_records,
                    "original_records": sum(len(v) for v in originals.values()),
                    "native_records": sum(len(native.get(t, [])) for t in originals),
                    "discrete_mismatch_ticks": [], "exact_position_records": 0,
                    "max_position_abs_diff": 0.0, "position_tolerance": position_tolerance}
    for tick, original in originals.items():
        mine = native.get(tick, [])
        if not discrete(original, mine):
            report["discrete_mismatch_ticks"].append({"tick": tick, "original": len(original),
                                                      "native": len(mine)})
            continue
        for a, b in zip(ordered(original), ordered(mine)):
            if all(_f32(b[k]) == a[k] for k in ("x", "y", "z")):
                report["exact_position_records"] += 1
        report["max_position_abs_diff"] = max(report["max_position_abs_diff"], max_position(original, mine))
    report["discrete_mismatch_ticks"] = report["discrete_mismatch_ticks"][:20]
    report["all_match"] = (report["snapshots"] > 0 and not report["discrete_mismatch_ticks"] and
                           report["max_position_abs_diff"] <= position_tolerance)
    best = (-1, 0)
    for offset in range(-12, 13):
        matched = sum(1 for tick, original in originals.items()
                      if discrete(original, native.get(tick + offset, [])))
        if matched > best[0] or (matched == best[0] and abs(offset) < abs(best[1])):
            best = (matched, offset)
    report["best_offset"] = best[1]
    report["best_offset_matched_snapshots"] = best[0]
    shifted = {"exact_position_records": 0, "max_position_abs_diff": 0.0}
    for tick, original in originals.items():
        mine = native.get(tick + best[1], [])
        if not discrete(original, mine):
            continue
        for a, b in zip(ordered(original), ordered(mine)):
            shifted["exact_position_records"] += all(_f32(b[k]) == a[k] for k in ("x", "y", "z"))
        shifted["max_position_abs_diff"] = max(shifted["max_position_abs_diff"], max_position(original, mine))
    report["at_best_offset"] = shifted
    return report


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--native-bin", type=Path, required=True)
    ap.add_argument("--dat", type=Path, default=Path("/mnt/asphalt/datfile.dat"))
    ap.add_argument("--tolerance", type=float, default=2e-5)
    ap.add_argument("--car-source", choices=("auto", "telemetry", "static"), default="auto",
                    help="car pose per tick: telemetry (default when telemetry.bin exists) or the static pose")
    ap.add_argument("--car-lag", type=int, default=0,
                    help="the car pose of tick t comes from telemetry record t minus LAG (0 = the post-step pose)")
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
    telemetry_path = qa_io / "telemetry.bin"
    source = args.car_source
    if source == "auto":
        source = "telemetry" if telemetry_path.is_file() else "static"
    if source == "static" and (car["vx"] != 0.0 or car["vy"] != 0.0):
        raise SystemExit("car has planar velocity before fire; static replay assumes rest "
                         "(use --car-source telemetry)")
    words = [car[k] for k in ("pos_x", "pos_y", "pos_z", "yaw", "fwd_x", "fwd_y", "ground_z")]
    hexes = ["0x%016x" % struct.unpack("<Q", struct.pack("<d", v))[0] for v in words]
    rear_mine = bool(manifest.get("rear_mine"))
    env = dict(os.environ)
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    weapon_arg = "-1" if rear_mine else str(manifest["weapon_id"])
    if manifest.get("homing_probe"):
        env["FUN_PROJ_HOMING_FIXTURES"] = "1"
        xy = manifest.get("homing_xy_um") or ""
        if xy:
            env["FUN_PROJ_HOMING_XY"] = ",".join(repr(int(v) / 1e6) for v in xy.split(","))
    expiry = None
    rear_path = qa_io / "fun_rear_objects.bin"
    if rear_mine:
        if not rear_path.is_file():
            raise SystemExit("fun_rear_objects.bin missing for a rear-mine run")
        expiry = clustermine_expiry(parse_rear_objects(rear_path.read_bytes()))
        env["FUN_PROJ_CLUSTER_TICK"] = str(expiry["expiry_tick"])
        env["FUN_PROJ_CLUSTER_POS"] = ",".join(repr(v) for v in expiry["position"])
    if source == "telemetry":
        if not telemetry_path.is_file():
            raise SystemExit("telemetry.bin missing: the per-tick car pose needs FUN_TRACE telemetry")
        env["FUN_PROJ_CAR_TELEMETRY"] = str(telemetry_path)
        env["FUN_PROJ_CAR_LAG"] = str(args.car_lag)
    cmd = [str(args.native_bin), str(args.dat), str(manifest["world"]), weapon_arg,
           *hexes[:6], str(manifest["pose_tick"]), str(fire),
           str(manifest["fire_hold_until"]),
           str(manifest["end_tick"]), str(half_bits), hexes[6]]

    snapshot = snapshot_ellipse(launch.read_bytes())
    vehicle_model = select_vehicle_model(args.native_bin, cmd, env, snapshot)
    env["FUN_PROJ_VEHICLE_MODEL"] = str(vehicle_model)
    native = subprocess.run(cmd, capture_output=True, text=True, check=False, env=env)
    if native.returncode != 0:
        raise SystemExit(f"native replay failed: {native.stderr.strip()}")
    native_rows = parse_native_csv(native.stdout)
    (args.run_dir / "native_replay.csv").write_text(native.stdout, encoding="utf-8")
    (args.run_dir / "native_replay.stderr").write_text(native.stderr, encoding="utf-8")
    summary = compare(original, native_rows, manifest["pose_tick"], manifest["end_tick"], args.tolerance)
    summary["impact_effects"] = compare_impact_effects(qa_io, native.stderr, int(manifest["end_tick"]))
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
    summary["native_car_source"] = (f"telemetry per tick, lag {args.car_lag}" if source == "telemetry"
                                    else f"static: recorded car words at tick {fire - 1}")
    summary["clustermine_expiry"] = expiry
    face_path = qa_io / "fun_proj_face_calls.bin"
    if face_path.is_file():
        summary["face_expiry_check"] = face_expiry_check(parse_face_calls(face_path.read_bytes()),
                                                         ground_rows)
    summary["native_fire_tick"] = fire
    summary["vehicle_model"] = vehicle_model
    summary["snapshot_ellipse"] = list(snapshot)
    summary["half_extent_bits"] = half_bits
    (args.run_dir / "compare_summary.json").write_text(json.dumps(summary, indent=2) + "\n",
                                                       encoding="utf-8")
    print(json.dumps({k: summary[k] for k in ("ticks_compared", "first_live_tick",
                                               "first_count_mismatch", "first_field_mismatch",
                                               "max_abs_diff", "immunity_compared",
                                               "first_immunity_mismatch")}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
