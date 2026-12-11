#!/usr/bin/env python3
"""Compare a two-car purchase or standoff pilot with the native two-car replay (MCR-13).

Original rows (PE32 shim, read-only):
  qa-io/fun_duel_emp.bin   88-byte rows per tick and participant: 14 u32 (tick, who,
                           health, source, a0c, EMP mask, six EMP counters, glue, alive)
                           then 4 float64 (planar vx, vy, position x, y).
  qa-io/fun_duel_pose.bin  64-byte rows: tick, who, pos x/y/z, forward x/y (float64),
                           health, source, a0c, alive.
  qa-io/fun_proj_state.bin 472-byte rows (decoded by fun_proj_compare.parse_proj_state).
  qa-io/fun_refill.bin     60-byte rows; word 1 is P0 front slot 0 factor, word 3 its
                           remaining ammunition.

Native side: analysis/qa_harness/fun_pair_replay (CombatScenario, two real models).
The pose and fire parameters come from the run manifest and the pose trace: P0 is set
to the prepared pose, P1 to its tick-0 pose; the P1 yaw is inferred from its forward
vector (the pose trace has no yaw).

Usage:
  python3 -I analysis/qa_harness/fun_pair_compare.py RUN_DIR --native-bin /tmp/mcr13/fun_pair_replay \
      --model0 4 --weapon 6 --rounds 1 --model1 0 --fire-tick 504 --hold-until 506 \
      [--end-tick 900] [--dat extracted/asphalt-duell/datfile.dat] [--world 41]
      [--p1-weapon ID:ROUNDS] [--extra ID:LEVEL]

--p1-weapon makes participant 1 the shooter (FUN_PAIR_P1_WEAPON; its fire key is the 0x40 bit of
the manifest p1_keys). The projectile trace then follows P1's front pool and is compared with the
native P1 shots. --extra equips P0 with the garage extra (0 Jumpjets, 1 Nitro, charge = LEVEL) and
adds the charge and boost-timer comparison from fun_extra.bin (round 16).
"""

from __future__ import annotations

import argparse
import json
import math
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from fun_proj_compare import half_extent_bits, parse_proj_state  # noqa: E402

ROOT = HERE.parents[1]
EMP_ROW = struct.Struct("<14I4d")
POSE_ROW = struct.Struct("<II5diiiI")
REFILL_ROW = struct.Struct("<15I")
INT_FIELDS = ("health", "emp_mask", "emp0", "emp1", "emp2", "emp3", "emp4", "emp5", "glue")
DBL_FIELDS = ("vx", "vy", "x", "y")
# Native CSV columns for 'p' rows (kind, tick, id, active, health, protection, emp_mask,
# emp0..emp5, x, y, vx, vy, ammo) and 's' rows (kind, tick, id, slot, x, y, z, dx, dy,
# dz, speed, ground, weapon, layer, lifetime, hit_mask).
P_COLS = {"health": 4, "protection": 5, "emp_mask": 6, "emp0": 7, "emp1": 8, "emp2": 9,
          "emp3": 10, "emp4": 11, "emp5": 12, "x": 13, "y": 14, "vx": 15, "vy": 16, "ammo": 17,
          "glue": 18, "extra_remaining": 23, "booster_timer": 24}
# fun_duel_special.bin (shim FUN_DUEL_SPECIAL_TRACE): 9 u32 per row and participant.
SPECIAL_ROW = struct.Struct("<9I")
REAR_HEAD = struct.Struct("<4I")  # fun_rear_objects.bin row head (tick, rear ID, ammo, latch)
REAR_POOL_BYTES = 600 * 32
# Rear item kinds in the original pool and the native definition numbers (0 mine, 1 oil,
# 2 glue, 3 EMP mine, 4 cluster). Pool kinds 9, 10 and 12 are world pickups.
REAR_KINDS = range(5)
FRONT_PURCHASE_IDS = {1: 4, 2: 0, 3: 3, 4: 2, 5: 8, 6: 6, 7: 5, 8: 1, 9: 7}
S_COLS = {"x": 4, "y": 5, "z": 6, "dx": 7, "dy": 8, "dz": 9, "speed": 10, "ground": 11}


def verify_purchased_rear(path: Path, expected_id: int, sample_tick: int) -> dict:
    """Reject a requested rear purchase when its traced equipment ID is different."""
    data = path.read_bytes()
    row_size = REAR_HEAD.size + REAR_POOL_BYTES
    if not data or len(data) % row_size:
        raise ValueError("rear equipment trace is empty or truncated")
    rows = [REAR_HEAD.unpack_from(data, offset) for offset in range(0, len(data), row_size)]
    eligible = [row for row in rows if row[0] >= sample_tick]
    if not eligible:
        raise ValueError(f"rear equipment trace has no row at or after tick {sample_tick}")
    tick, actual_id, ammo, _ = min(eligible, key=lambda row: row[0])
    if actual_id != expected_id:
        raise ValueError(f"rear purchase mismatch at tick {tick}: expected ID {expected_id}, "
                         f"original has {actual_id}")
    return {"tick": tick, "id": actual_id, "ammo": ammo}


def verify_purchased_armor(path: Path, participant: int) -> dict:
    """Verify the original's persistent Active Armor installation byte (+0xb09)."""
    data = path.read_bytes()
    if not data or len(data) % SPECIAL_ROW.size:
        raise ValueError("special equipment trace is empty or truncated")
    rows = [row for row in SPECIAL_ROW.iter_unpack(data) if row[1] == participant]
    if not rows:
        raise ValueError(f"special equipment trace has no participant {participant}")
    row = min(rows, key=lambda item: item[0])
    if row[6] != 1:
        raise ValueError(f"Active Armor purchase mismatch for participant {participant} "
                         f"at tick {row[0]}: installation byte is {row[6]}")
    return {"tick": row[0], "installed": row[6], "protection": row[7]}


def verify_purchased_front(path: Path, expected_id: int) -> dict:
    """Verify slot 0 ID in the original's tick-504 launch-car snapshot."""
    data = path.read_bytes()
    offset = 0x910 - 0x560
    if len(data) < offset + 16:
        raise ValueError("front equipment snapshot is truncated")
    actual_id, factor, multiplier, ammo = struct.unpack_from("<iIII", data, offset)
    if actual_id != expected_id:
        raise ValueError(f"front purchase mismatch at tick 504: expected ID {expected_id}, "
                         f"original has {actual_id}")
    return {"tick": 504, "id": actual_id, "factor": factor, "multiplier": multiplier, "ammo": ammo}


def read_emp(path: Path) -> dict[tuple[int, int], dict]:
    data = path.read_bytes()
    out = {}
    for off in range(0, len(data) - EMP_ROW.size + 1, EMP_ROW.size):
        v = EMP_ROW.unpack_from(data, off)
        rec = dict(zip(("tick", "who", "health", "source", "a0c", "emp_mask", "emp0", "emp1",
                        "emp2", "emp3", "emp4", "emp5", "glue", "alive"), v[:14]))
        rec.update(dict(zip(DBL_FIELDS, v[14:])))
        # The shim stores health as an unsigned word; a destroyed car reads as negative.
        rec["health"] = rec["health"] - (1 << 32) if rec["health"] >= (1 << 31) else rec["health"]
        out[(rec["tick"], rec["who"])] = rec
    return out


def read_pose(path: Path) -> dict[tuple[int, int], tuple]:
    data = path.read_bytes()
    return {(POSE_ROW.unpack_from(data, o)[0], POSE_ROW.unpack_from(data, o)[1]):
            POSE_ROW.unpack_from(data, o) for o in range(0, len(data), POSE_ROW.size)}


def read_native(text: str) -> tuple[dict, dict]:
    players: dict[tuple[int, int], dict] = {}
    shots: dict[tuple[int, int, int], dict] = {}
    for line in text.splitlines():
        f = line.split(",")
        if f[0] == "p":
            tick, who = int(f[1]), int(f[2])
            players[(tick, who)] = {k: float(f[i]) for k, i in P_COLS.items()}
        elif f[0] == "s":
            tick, who, slot = int(f[1]), int(f[2]), int(f[3])
            shots[(tick, who, slot)] = {k: float(f[i]) for k, i in S_COLS.items()}
    return players, shots


def first_diff(rows: list[tuple[int, float, float]], tol: float):
    for tick, a, b in rows:
        if abs(a - b) > tol:
            return tick
    return None


def compare_players(emp: dict, native: dict, ticks: range, who_list=(0, 1)) -> dict:
    report = {}
    for who in who_list:
        per_field: dict[str, dict] = {}
        for field in INT_FIELDS + DBL_FIELDS:
            rows = []
            for t in ticks:
                o = emp.get((t, who))
                n = native.get((t, who))
                if o is None or n is None:
                    continue
                rows.append((t, float(o[field]), n[field]))
            if not rows:
                continue
            tol = 0.0 if field in INT_FIELDS else 1e-6
            worst = max(rows, key=lambda r: abs(r[1] - r[2]))
            per_field[field] = {"rows": len(rows), "first_diff_tick": first_diff(rows, tol),
                                "max_abs_diff": abs(worst[1] - worst[2])}
        report[f"p{who}"] = per_field
    return report


def require_player_rows(comparison: dict, ticks: range) -> None:
    """Reject a comparison that did not actually compare every requested participant."""
    missing = [name for name, fields in comparison.items() if not fields]
    if missing:
        raise ValueError("no overlapping Original/native player rows in comparison window "
                         f"{ticks.start}..{ticks.stop - 1}: {', '.join(missing)}")


def compare_special(path: Path, native: dict, ticks: range, who_list=(0, 1)) -> dict:
    """Owner-hit state: health and protection (+0xb8c) per tick and participant.

    Only ticks where both sides have a row are compared. `protection` is the Active armor
    charge the native CombatScenario reports (equipment special_remaining).
    """
    data = path.read_bytes()
    orig: dict[tuple[int, int], tuple] = {}
    for off in range(0, len(data) - SPECIAL_ROW.size + 1, SPECIAL_ROW.size):
        v = SPECIAL_ROW.unpack_from(data, off)
        orig[(v[0], v[1])] = v
    report: dict = {}
    for who in who_list:
        rows = {"health": [], "protection": []}
        for t in ticks:
            o, n = orig.get((t, who)), native.get((t, who))
            if o is None or n is None:
                continue
            rows["health"].append((t, float(o[2] - (1 << 32) if o[2] >= (1 << 31) else o[2]),
                                   n["health"]))
            rows["protection"].append((t, float(o[7]), n["protection"]))
        per = {}
        for field, vals in rows.items():
            if not vals:
                continue
            worst = max(vals, key=lambda r: abs(r[1] - r[2]))
            per[field] = {"rows": len(vals), "first_diff_tick": first_diff(vals, 0.0),
                          "max_abs_diff": abs(worst[1] - worst[2])}
            # Changes in the original, for the record (tick, from, to).
            changes = [(vals[i][0], vals[i - 1][1], vals[i][1]) for i in range(1, len(vals))
                       if vals[i][1] != vals[i - 1][1]]
            per[field]["original_changes"] = changes[:8]
        report[f"p{who}"] = per
    return report


def compare_shots(orig: dict, native: dict, ticks: range, tol: float, shooter: int = 0) -> dict:
    worst = 0.0
    first = None
    count_mismatch = None
    for t in ticks:
        slots = orig.get(t, {}).get("slots", [])
        mine = sorted((k[2], v) for k, v in native.items() if k[0] == t and k[1] == shooter)
        if len(slots) != len(mine):
            if count_mismatch is None:
                count_mismatch = (t, len(slots), len(mine))
            continue
        for s, (_, n) in zip(slots, mine):
            for field in S_COLS:
                d = abs(s[field] - n[field])
                worst = max(worst, d)
                if d > tol and first is None:
                    first = (t, field)
    return {"max_abs_diff": worst, "first_field_mismatch": first,
            "first_count_mismatch": count_mismatch, "tolerance": tol}


def read_native_rear(text: str) -> dict[int, list[tuple]]:
    out: dict[int, list[tuple]] = {}
    for line in text.splitlines():
        f = line.split(",")
        if f[0] == "r":
            out.setdefault(int(f[1]), []).append(
                (int(f[3]), int(f[4]), float(f[5]), float(f[6]), float(f[7]), int(f[8])))
    return out


def read_orig_rear(path: Path) -> dict[int, list[tuple]]:
    """Live rear items per tick: (kind, deployer, x, y, z, lifetime) for kinds 0..4."""
    data = path.read_bytes()
    row = REAR_HEAD.size + REAR_POOL_BYTES
    if not data or len(data) % row:
        raise ValueError("original rear-object trace is empty or truncated")
    out: dict[int, list[tuple]] = {}
    for off in range(0, len(data), row):
        tick = REAR_HEAD.unpack_from(data, off)[0]
        if tick in out:
            raise ValueError(f"duplicate original rear-object tick {tick}")
        pool = data[off + REAR_HEAD.size: off + row]
        items = []
        for slot in range(600):
            rec = pool[slot * 32:(slot + 1) * 32]
            life = struct.unpack_from("<i", rec, 0x10)[0]
            kind = struct.unpack_from("<h", rec, 0x0C)[0]
            if life < 0 or kind not in REAR_KINDS:
                continue
            items.append((kind, rec[0x14], struct.unpack_from("<f", rec, 0)[0],
                          struct.unpack_from("<f", rec, 4)[0],
                          struct.unpack_from("<f", rec, 8)[0], life))
        out[tick] = items
    return out


def compare_rear(orig: dict[int, list[tuple]], native: dict[int, list[tuple]],
                 ticks: range, tol: float) -> dict:
    """Compare recorded ticks; report missing original rows rather than treating them as empty."""
    count_mismatch = None
    worst = 0.0
    first_pos = None
    sampled = [t for t in ticks if t in orig]
    missing = [t for t in ticks if t not in orig]
    if not sampled:
        raise ValueError("no original rear-object rows in the requested window")
    for t in sampled:
        o = sorted(orig[t], key=lambda r: (r[0], r[1], r[2], r[3]))
        n = sorted(native.get(t, []), key=lambda r: (r[0], r[1], r[2], r[3]))
        o_key = [(r[0], r[1]) for r in o]
        n_key = [(r[0], r[1]) for r in n]
        if o_key != n_key:
            if count_mismatch is None:
                count_mismatch = {"tick": t, "original": o_key, "native": n_key}
            continue
        for a, b in zip(o, n):
            for ia, ib in ((2, 2), (3, 3), (4, 4)):
                d = abs(a[ia] - b[ib])
                worst = max(worst, d)
                if d > tol and first_pos is None:
                    first_pos = (t, a[0], a[1])
    return {"max_abs_position_diff": worst, "first_position_mismatch": first_pos,
            "first_set_mismatch": count_mismatch, "tolerance": tol,
            "original_ticks_compared": len(sampled), "original_ticks_missing": len(missing),
            "first_missing_original_tick": missing[0] if missing else None,
            "original_coverage_complete": not missing}


COLL_ROW = 16 + 4 * 0x418  # fun_collision_calls.bin row: 16-byte header, then 4 car blocks
COLL_BASE = 0x6F8


def collision_env(qa: Path, tick: int | None = None) -> dict[str, str]:
    """Probe inputs of the car-to-car step, from original pre-call bodies at tick.

    Each block holds one car (car offset - 0x6f8). The participant id is +0xaa4 and the
    Ram-Booster source flag +0xb08. Box offsets are
    +0x800..+0x80c, the nominal mass +0xaa8.
    """
    data = (qa / "fun_collision_calls.bin").read_bytes()
    if len(data) < COLL_ROW:
        raise SystemExit("fun_collision_calls.bin has no rows (use the collision-trace pilot)")
    offset = 0
    if tick is not None:
        offset = next((o for o in range(0, len(data) - COLL_ROW + 1, COLL_ROW)
                       if struct.unpack_from("<I", data, o)[0] == tick), -1)
        if offset < 0:
            raise SystemExit(f"fun_collision_calls.bin has no pre-call row at tick {tick}")
    env: dict[str, str] = {}
    for block in (data[offset + 16:offset + 16 + 0x418],
                  data[offset + 16 + 0x418:offset + 16 + 2 * 0x418]):
        part = struct.unpack_from("<i", block, 0xAA4 - COLL_BASE)[0]
        ext = [struct.unpack_from("<f", block, 0x800 + 4 * k - COLL_BASE)[0] for k in range(4)]
        mass = struct.unpack_from("<f", block, 0xAA8 - COLL_BASE)[0]
        ram = block[0xB08 - COLL_BASE]
        values = [repr(v) for v in ext] + [repr(mass)]
        values.append(str(ram))
        env[f"FUN_PAIR_COLLISION_P{part}"] = ",".join(values)
    return env


def precall_start(qa: Path, tick: int, who: int) -> tuple[float, float, float, float]:
    """Pre-call pose (x, y, z, yaw) of participant `who` at `tick`, from the first original
    car-to-car row that holds it.

    fun_pose rows are written after the tick's car-to-car call, so at the prepared tick the
    pose file holds the post-contact position. The collision rows keep the pre-call bodies.
    """
    data = (qa / "fun_collision_calls.bin").read_bytes()
    for off in range(0, len(data) - COLL_ROW + 1, COLL_ROW):
        row_tick = struct.unpack_from("<I", data, off)[0]
        if row_tick != tick:
            continue
        for block in (data[off + 16:off + 16 + 0x418], data[off + 16 + 0x418:off + 16 + 2 * 0x418]):
            if struct.unpack_from("<i", block, 0xAA4 - COLL_BASE)[0] != who:
                continue

            def at(off_car: int, fmt: str):
                return struct.unpack_from("<" + fmt, block, off_car - COLL_BASE)[0]
            return at(0x6F8, "d"), at(0x700, "d"), at(0x708, "d"), at(0x770, "d")
    raise SystemExit(f"fun_collision_calls.bin has no pre-call row of P{who} at tick {tick}")


# fun_extra.bin (shim FUN_EXTRA_TRACE): 29 u32 per tick, layout as in fun_drive_compare.py:
# tick, +0x970 id, +0x974 raw level, +0x978 live charge, +0x874 boost timer, ...
EXTRA_ROW = struct.Struct("<29I")


def read_extra_charge(path: Path) -> dict[int, int]:
    """fun_extra.bin: tick -> live charge +0x978. The shim stops this trace at tick 850 (353 rows)."""
    data = path.read_bytes()
    return {EXTRA_ROW.unpack_from(data, off)[0]: EXTRA_ROW.unpack_from(data, off)[3]
            for off in range(0, len(data) - EXTRA_ROW.size + 1, EXTRA_ROW.size)}


def read_boost_timer(path: Path) -> dict[int, int]:
    """telemetry.bin (P0 car record, +0x874 booster_timer): tick -> timer, every simulated tick."""
    from telemetry import filter_sim_records, load_telemetry_bin  # noqa: PLC0415
    return {r.game_tick: r.booster_timer for r in filter_sim_records(load_telemetry_bin(path))}


def compare_extra(charge: dict[int, int], boost: dict[int, int], native: dict, ticks: range,
                  emp: dict) -> dict:
    """Charge and boost timer per tick, plus the EMP-window and boost-start ticks of both sides.

    The timing block is the EMP deferral check: a press latched during EMP starts the boost on the
    first tick after the clear, so `boost_start` should follow `emp_clear` by one tick.
    """
    rows = {"charge": [], "booster_timer": []}
    for t in ticks:
        n = native.get((t, 0))
        if n is None:
            continue
        if t in charge:
            rows["charge"].append((t, float(charge[t]), n["extra_remaining"]))
        if t in boost:
            rows["booster_timer"].append((t, float(boost[t]), n["booster_timer"]))
    per = {}
    for field, vals in rows.items():
        if not vals:
            continue
        worst = max(vals, key=lambda r: abs(r[1] - r[2]))
        per[field] = {"rows": len(vals), "first_diff_tick": first_diff(vals, 0.0),
                      "max_abs_diff": abs(worst[1] - worst[2])}
    emp_ticks = sorted(t for (t, who), r in emp.items() if who == 0 and r["emp_mask"] != 0)
    native_emp = sorted(t for t, n in ((t, native.get((t, 0))) for t in ticks)
                        if n is not None and n["emp_mask"] != 0)
    native_boost = [t for t in ticks if native.get((t, 0), {}).get("booster_timer", 0) > 0]
    orig_boost = [t for t in ticks if boost.get(t, 0) > 0]

    def window(ts: list[int]) -> dict:
        if not ts:
            return {"first": None, "last": None}
        return {"first": ts[0], "last": ts[-1]}

    per["timing"] = {
        "emp_p0_original": window(emp_ticks), "emp_p0_native": window(native_emp),
        "boost_original": window(orig_boost), "boost_native": window(native_boost),
    }
    return per


def compare_ammo(refill_path: Path, native: dict, ticks: range) -> dict:
    data = refill_path.read_bytes()
    orig = {}
    for off in range(0, len(data) - REFILL_ROW.size + 1, REFILL_ROW.size):
        v = REFILL_ROW.unpack_from(data, off)
        orig[v[0]] = v[3]
    rows = [(t, float(orig[t]), native[(t, 0)]["ammo"]) for t in ticks
            if t in orig and (t, 0) in native]
    return {"rows": len(rows), "first_diff_tick": first_diff(rows, 0.0)}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--native-bin", type=Path, required=True)
    ap.add_argument("--model0", type=int, required=True)
    ap.add_argument("--weapon", type=int, required=True)
    ap.add_argument("--rounds", type=int, default=1)
    ap.add_argument("--model1", type=int, default=0)
    ap.add_argument("--fire-tick", type=int, required=True,
                    help="first poll-aligned fire tick (the 6-tick poll: ceil(key/6)*6)")
    ap.add_argument("--hold-until", type=int, required=True)
    ap.add_argument("--end-tick", type=int, default=900)
    ap.add_argument("--world", type=int, default=41)
    ap.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    ap.add_argument("--tolerance", type=float, default=2e-5)
    ap.add_argument("--rear-id", type=int, default=None,
                    help="rear item of P0 for the native replay: 0 mine, 1 oil, 2 glue, "
                         "3 EMP mine, 4 cluster (FUN_PAIR_REAR_ID); needs the manifest P0 keys")
    ap.add_argument("--pose-at", action="store_true",
                    help="MCR-13 round 18: start P0 at its grid pose and pose it at the prepared tick via FUN_PAIR_POSE_AT")
    ap.add_argument("--collision", action="store_true",
                    help="enable the native car-to-car step (FUN_PAIR_VEHICLE_COLLISIONS) with the "
                         "original's extents, mass and P0 Ram-Booster flag from fun_collision_calls.bin")
    ap.add_argument("--extra-models", default="",
                    help="comma list of vehicle model indices for participants 2, 3, ... (parked, "
                         "each at its FUN_PREPARE_POSE_CAR<N> pose, else its traced tick-0 pose; "
                         "manifest p2_keys script participant 2); empty = two-car run")
    ap.add_argument("--levels", default="0,0,0",
                    help="engine,tire,armor upgrade levels of both cars (default 0,0,0: the "
                         "purchase profiles have no upgrades bought)")
    ap.add_argument("--p1-weapon", default=None,
                    help="ID:ROUNDS front weapon of participant 1, which then shoots with its manifest "
                         "p1_keys 0x40 span (FUN_PAIR_P1_WEAPON, MCR-13 round 16)")
    ap.add_argument("--extra", default=None,
                    help="ID:LEVEL garage extra of participant 0 (0 Jumpjets, 1 Nitro; FUN_PAIR_EXTRA); "
                         "the manifest p0_keys 0x100 span presses it")
    args = ap.parse_args()

    qa = args.run_dir / "qa-io"
    manifest = json.loads((args.run_dir / "manifest.json").read_text(encoding="utf-8"))
    prepared = manifest.get("prepared_pose")
    if prepared is None and "p0_pose_um_x_y_z_yaw_fx_fy" in manifest and manifest.get("pose_tick") is not None:
        # Standoff runs (fun_standoff_run.py) record the same prepared P0 pose at top level.
        prepared = {"tick": manifest["pose_tick"],
                    "p0_pose_um_x_y_z_yaw_fx_fy": manifest["p0_pose_um_x_y_z_yaw_fx_fy"]}
    # Without a prepared P0 pose (round 10: unprepared grid runs, e.g. the three-driver steering
    # pilot) every car starts at its traced tick-0 pose and the compare window starts at tick 0.
    pose_tick = prepared["tick"] if prepared else 0
    pose = read_pose(qa / "fun_duel_pose.bin")
    p0_row = pose[(pose_tick, 0)]  # tick, who, x, y, z, fx, fy (float64 words), ...
    p1_row = pose[(0, 1)]
    # The P0 yaw is the prepared micro-unit value the shim writes. The P1 yaw is not traced:
    # it is atan2 of the traced forward vector, passed as an exact double. A micro-unit
    # rounding here (up to 5e-7 rad) changes the heading that Branch A rebuilds every tick
    # and gave a P1 vx drift of about 4e-6 at speed.
    yaw0_um = prepared["p0_pose_um_x_y_z_yaw_fx_fy"][3] if prepared else None
    half_bits = half_extent_bits((qa / "fun_launch_car.bin").read_bytes())

    def dbl_hex(v: float) -> str:
        return "0x%016x" % struct.unpack("<Q", struct.pack("<d", v))[0]

    # Three-car and larger runs (MCR-13): a car with its own prepared pose in the shim config
    # (FUN_PREPARE_POSE_CAR<N>, micro-units, exact on both sides) starts from that pose at
    # tick 0. Without one, its start is the traced tick-0 pose, as P1 is in the two-car form.
    shim_extra = dict(item.split("=", 1) for item in manifest.get("shim_config_extra") or [])

    def start_words(who: int) -> list[str]:
        """Six replay words for participant `who`: x, y, z, yaw, fx, fy."""
        key = f"FUN_PREPARE_POSE_CAR{who}"
        if key in shim_extra:
            return [str(int(v)) for v in shim_extra[key].split(",")]
        row = pose[(0, who)]
        yaw = math.atan2(row[6], row[5])
        return [dbl_hex(row[2]), dbl_hex(row[3]), dbl_hex(row[4]), dbl_hex(yaw),
                dbl_hex(row[5]), dbl_hex(row[6])]

    p1_words = start_words(1)
    # A P1 that is scripted before the pose tick (manifest p1_leads_pose) has already moved at
    # the overlap, so the native P1 starts at its tick-0 pose and is driven from its own spans.
    p1_leads = any(s < pose_tick for s, _, _ in (manifest.get("p1_keys") or []))
    if args.collision:
        # The native run starts at tick 0 and enables the car-to-car step only from pose_tick,
        # so both cars must start at their pre-call poses (the pose file is post-contact at
        # pose_tick). The pre-call yaw is the exact double the car held.
        p0_start = [dbl_hex(v) for v in precall_start(qa, pose_tick, 0)]
        if not p1_leads:
            p1_words = [dbl_hex(v) for v in precall_start(qa, pose_tick, 1)] + p1_words[4:]
    else:
        yaw0 = str(yaw0_um) if prepared else dbl_hex(math.atan2(p0_row[6], p0_row[5]))
        p0_start = [dbl_hex(p0_row[2]), dbl_hex(p0_row[3]), dbl_hex(p0_row[4]), yaw0]
    p0_fx, p0_fy = dbl_hex(p0_row[5]), dbl_hex(p0_row[6])
    if args.pose_at:
        # MCR-13 round 18: P0 starts at its traced tick-0 (grid) pose and is posed at the prepared
        # tick by FUN_PAIR_POSE_AT (micro-units; heading in radians), as the Original does.
        if not prepared:
            raise SystemExit("--pose-at needs a manifest prepared_pose")
        grid = pose[(0, 0)]
        p0_start = [dbl_hex(grid[2]), dbl_hex(grid[3]), dbl_hex(grid[4]),
                    dbl_hex(math.atan2(grid[6], grid[5]))]
        p0_fx, p0_fy = dbl_hex(grid[5]), dbl_hex(grid[6])
    cmd = [str(args.native_bin), str(args.dat), str(args.world), str(args.model0),
           str(args.weapon), str(args.rounds),
           *p0_start, p0_fx, p0_fy,
           str(args.model1),
           *p1_words[:4], p1_words[4], p1_words[5],
           str(args.fire_tick), str(args.hold_until), str(args.end_tick), str(half_bits)]
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env["FUN_PAIR_LEVELS"] = args.levels
    if args.p1_weapon is not None:
        env["FUN_PAIR_P1_WEAPON"] = args.p1_weapon
    if args.extra is not None:
        env["FUN_PAIR_EXTRA"] = args.extra
    # Participants 2 and up (parked): FUN_PAIR_EXTRA_CARS entries "model,x,y,z,yaw,fx,fy".
    if args.extra_models:
        env["FUN_PAIR_EXTRA_CARS"] = ";".join(
            ",".join([str(model), *start_words(who)])
            for who, model in enumerate(args.extra_models, start=2))
    participants = 2 + len(args.extra_models)
    # Driver 2 scripted spans (manifest p2_keys, shim P2KEY, round 10): replayed on participant 2,
    # the first extra car. Front and rear bits are not used by the driver-2 pilots.
    p2_keys = manifest.get("p2_keys") or []
    if p2_keys:
        if not args.extra_models:
            raise SystemExit("manifest has p2_keys: pass --extra-models 0 (driver 2 is participant 2)")
        env["FUN_PAIR_EXTRA_KEYS"] = "2=" + ",".join(f"{s}:{e}:{m}" for s, e, m in p2_keys)
    # Scripted spans of the pilot (manifest [start, end, mask], half-open like the shim's
    # KEY / P1KEY lookup). P0 steering, throttle and rear spans are replayed. The front bit
    # (0x40) is dropped: the front trigger is the --fire-tick window, which the replay sets
    # per tick, and a span that started earlier would fire from its own start.
    p0_keys = [(s, e, m & ~0x40) for s, e, m in (manifest.get("p0_keys") or []) if m & ~0x40]
    if p0_keys:
        env["FUN_PAIR_P0_KEYS"] = ",".join(f"{s}:{e}:{m}" for s, e, m in p0_keys)
    # Prepared states from the shim extras (purchase runner --shim): Active armor on a car
    # (FUN_PREPARE_ACTIVE_ARMOR=N) and a second front round (FUN_PREPARE_FRONT_TICK/CAR/ID).
    extras = dict(item.split("=", 1) for item in manifest.get("shim_config_extra") or [])
    if extras.get("FUN_PREPARE_ACTIVE_ARMOR") is not None:
        env[f"FUN_PAIR_P{int(extras['FUN_PREPARE_ACTIVE_ARMOR'])}_PROTECTION"] = "1"
    # A garage Active armor for participant 1 (--buy1 special:2) starts with the same state.
    armor_purchase_check = None
    if str(manifest.get("buy1") or "") == "special:2":
        special_path = qa / "fun_duel_special.bin"
        if special_path.is_file():
            try:
                armor_purchase_check = verify_purchased_armor(special_path, 1)
            except ValueError as exc:
                raise SystemExit(str(exc)) from exc
        env["FUN_PAIR_P1_PROTECTION"] = "1"
    if extras.get("FUN_PREPARE_FRONT_TICK"):
        if int(extras.get("FUN_PREPARE_FRONT_CAR", "0")) != 0:
            raise SystemExit("the native second-round replay supports P0 only")
        env["FUN_PAIR_RELOAD"] = "{}:0:{}".format(int(extras["FUN_PREPARE_FRONT_TICK"]), 1)
    # Front holds of P0 (the 0x40 bit of each span, from the first 6-tick poll at or after its
    # start to its end): one window per press. Passed to the replay as FUN_PAIR_FIRE_SPANS, so
    # a two-press pilot replays both windows; a single press matches --fire-tick..--hold-until.
    fire_spans = []
    for s_, e_, m_ in (manifest.get("p0_keys") or []):
        if m_ & 0x40:
            first_poll = -(-s_ // 6) * 6
            if first_poll <= e_:
                fire_spans.append(f"{first_poll}:{e_}")
    if fire_spans:
        env["FUN_PAIR_FIRE_SPANS"] = ",".join(fire_spans)
    p1_keys = manifest.get("p1_keys") or []
    if p1_keys:
        env["FUN_PAIR_P1_KEYS"] = ",".join(f"{s}:{e}:{m}" for s, e, m in p1_keys)
    # The rear item: --rear-id if given, else a garage defense purchase defense:N (list cell
    # 1..5) gives one charge of definition N-1 (0 mine, 1 oil, 2 glue, 3 EMP mine, 4 cluster).
    purchase = str(manifest.get("purchase") or "")
    front_purchase_check = None
    if purchase.startswith("weapon:"):
        cell = int(purchase.split(":", 1)[1])
        if cell not in FRONT_PURCHASE_IDS:
            raise SystemExit(f"unknown front purchase cell {cell}")
        expected_front = FRONT_PURCHASE_IDS[cell]
        if args.weapon != expected_front:
            raise SystemExit("native front ID disagrees with the requested purchase")
        front_path = qa / "fun_launch_car.bin"
        if front_path.is_file():
            try:
                front_purchase_check = verify_purchased_front(front_path, expected_front)
            except ValueError as exc:
                raise SystemExit(str(exc)) from exc
    rear_purchase_check = None
    if purchase.startswith("defense:"):
        expected_rear = int(purchase.split(":", 1)[1]) - 1
        if args.rear_id is not None and args.rear_id != expected_rear:
            raise SystemExit("native rear ID disagrees with the requested purchase")
        rear_path = qa / "fun_rear_objects.bin"
        if rear_path.is_file():
            rear_spans = [s for s, _, mask in (manifest.get("p0_keys") or []) if mask & 0x80]
            try:
                rear_purchase_check = verify_purchased_rear(
                    rear_path, expected_rear, min(rear_spans) if rear_spans else 498)
            except ValueError as exc:
                raise SystemExit(str(exc)) from exc
    if args.rear_id is not None:
        env["FUN_PAIR_REAR_ID"] = str(args.rear_id)
    if args.rear_id is None and purchase.startswith("defense:"):
        # Independent of --collision: the purchased charge must reach the native run in both modes.
        env["FUN_PAIR_REAR_ID"] = str(int(purchase.split(":", 1)[1]) - 1)
        env["FUN_PAIR_REAR_CHARGES"] = "1"
    if args.pose_at:
        pu = prepared["p0_pose_um_x_y_z_yaw_fx_fy"]
        env["FUN_PAIR_POSE_AT"] = f"{pose_tick}:0:{pu[0]},{pu[1]},{pu[2]},{pu[3]},0,0"
    if args.collision:
        env["FUN_PAIR_VEHICLE_COLLISIONS"] = "1"
        env["FUN_PAIR_COLLISION_FIRST_TICK"] = str(pose_tick)
        env.update(collision_env(qa, pose_tick))
    env["FUN_PAIR_PRINT_IMPACTS"] = "1"  # IMPACT lines on stderr (terrain and vehicle-hit effects)
    native = subprocess.run(cmd, capture_output=True, text=True, check=False, env=env)
    if native.returncode != 0:
        raise SystemExit(f"native replay failed: {native.stderr.strip()}")
    (args.run_dir / "native_pair_replay.csv").write_text(native.stdout, encoding="utf-8")
    (args.run_dir / "native_pair_replay.stderr").write_text(native.stderr, encoding="utf-8")
    nat_players, nat_shots = read_native(native.stdout)
    nat_rear = read_native_rear(native.stdout)

    emp = read_emp(qa / "fun_duel_emp.bin")
    # The native run starts every car at the prepared pose at tick 0 (the original places it
    # at pose_tick), so ticks before pose_tick are not comparable.
    ticks = range(max(pose_tick, args.fire_tick - 6), args.end_tick + 1)
    player_comparison = compare_players(emp, nat_players, ticks, who_list=range(participants))
    try:
        require_player_rows(player_comparison, ticks)
    except ValueError as exc:
        raise SystemExit(str(exc)) from exc
    summary = {
        "run": manifest.get("run"),
        "native_command": cmd,
        "native_levels": args.levels,
        "players": player_comparison,
        "p0_ammo": compare_ammo(qa / "fun_refill.bin", nat_players, ticks),
        "rear_purchase_check": rear_purchase_check,
        "front_purchase_check": front_purchase_check,
        "armor_purchase_check": armor_purchase_check,
    }
    rear_path = qa / "fun_rear_objects.bin"
    if rear_path.is_file():
        try:
            summary["rear_items"] = compare_rear(read_orig_rear(rear_path), nat_rear, ticks,
                                                 args.tolerance)
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc
    special_path = qa / "fun_duel_special.bin"
    if special_path.is_file():
        summary["special"] = compare_special(special_path, nat_players, ticks,
                                             who_list=range(participants))
    if args.extra is not None:
        summary["extra"] = compare_extra(read_extra_charge(qa / "fun_extra.bin"),
                                         read_boost_timer(qa / "telemetry.bin"), nat_players,
                                         ticks, emp)
    proj_path = qa / "fun_proj_state.bin"
    if proj_path.is_file():
        orig_proj = parse_proj_state(proj_path.read_bytes())
        # fun_proj_state follows the front pool of the shooter (P0 in the two-car runs, P1 when
        # --p1-weapon is set; the round-15 EMP trace starts at P1's muzzle).
        shooter = 1 if args.p1_weapon is not None else 0
        summary["projectiles"] = compare_shots(orig_proj, nat_shots, ticks, args.tolerance, shooter)
    from fun_proj_compare import compare_impact_effects  # noqa: E402
    summary["impact_effects"] = compare_impact_effects(qa, native.stderr, args.end_tick)
    (args.run_dir / "pair_compare.json").write_text(json.dumps(summary, indent=2) + "\n",
                                                    encoding="utf-8")
    print(json.dumps(summary, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
