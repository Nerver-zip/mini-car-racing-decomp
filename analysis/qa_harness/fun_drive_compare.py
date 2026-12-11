#!/usr/bin/env python3
"""Compare the driven motion of one purchased-upgrade Original run with the native replay (MCR-13 round 12).

Reads qa-io/telemetry.bin of a fun_upgrade_runtime.py run (its manifest gives the P0 keys and
the requested upgrade levels), starts fun_pair_replay (native, production physics) from the
run's tick-0 pose of P0 (exact double bits), applies the same P0 key spans and the same
engine, tire and armor levels, and parks participant 1 far from the course. Per tick it compares
P0 position (x, y) and planar velocity (vx, vy) of the Original telemetry against the native rows.

Round 14: a run with a garage special cell 3 (Jumpjets) or 4 (Nitro) installs the extra action
(native id 0 or 1, charge 1). The P0 key spans may carry the extra bit 0x100 (shim QA_KEY_EXTRA).
The native side then gets FUN_PAIR_EXTRA=ID:1, and the comparison adds height z, vertical speed
vz (telemetry pos_z, vel_z; native columns 21 and 22) and the extra charge (fun_extra.bin,
row word 3 = +0x978, the live charge; native column 23 = extra_remaining).

Round 15: the charge column was read from word 2 (+0x974, the raw garage level, constant 1) in
rounds 12 to 14. No round-14 run fired, so the error was not visible; word 3 is the charge the
original spends (MCR-13-SPECIAL-ACTIVATION.md section 4.1). The row layout is the shim's
fun_extra.bin writer: 0 tick, 1 +0x970, 2 +0x974, 3 +0x978, 4 +0x874, 5 +0x870, 6 +0x89c
(latched mask), 7 +0x8a0 (previous), 8 +0xa1c (EMP), 9 health.

Usage:
  fun_drive_compare.py RUN_DIR --native-bin BIN [--levels E,T,A] [--world 41] [--end-tick N]
                       [--tolerance 2e-5] [--extra-id -1|0|1]

Round 17: a run with a prepared P0 pose (manifest prepared_pose, or --pose-um) starts the native car at
that pose and compares from its tick. The output has a jump_term block: at the charge-spend tick, the
observed vel_z minus 0.88 against dot(forward, planar velocity) * sin(pitch) from the telemetry pitch.

Labels: the Original side is observed (telemetry); the native side is the replay of the
production library. Output is JSON on stdout.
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
from telemetry import filter_sim_records, load_telemetry_bin  # noqa: E402

ROOT = HERE.parents[1]
DAT = ROOT / "extracted/asphalt-duell/datfile.dat"


def dbits(value: float) -> str:
    return "0x" + struct.unpack("<Q", struct.pack("<d", float(value)))[0].__format__("016x")


def fbits(value: float) -> int:
    return struct.unpack("<I", struct.pack("<f", float(value)))[0]


EXTRA_CELL_TO_ID = {3: 0, 4: 1}  # garage special cell (Jumpjets, Nitro) -> native extra id


def read_extra_charge(path: Path) -> dict[int, tuple[int, int]]:
    """fun_extra.bin (shim FUN_EXTRA_TRACE): tick -> (extra id +0x970, live charge +0x978)."""
    if not path.is_file():
        return {}
    data = path.read_bytes()
    size = 116  # 29 u32 per tick: tick, +0x970, +0x974, ...
    rows = {}
    for off in range(0, len(data) - size + 1, size):
        vals = struct.unpack_from("<29I", data, off)
        rows[vals[0]] = (vals[1], vals[3])
    return rows


def read_ground_contact(path: Path) -> dict[int, int]:
    """Post-update original ground-contact byte (+0x7a5) by tick."""
    if not path.is_file():
        return {}
    data = path.read_bytes()
    return {row[0]: row[28] for row in struct.iter_unpack("<29I", data)}


DUMP_BIN = ROOT / "analysis/raw/qa-harness/bin/upgrade_native_dump"


def observed_levels(observed: dict, model: int, dump_bin: Path = DUMP_BIN,
                    runner=subprocess.run) -> list[tuple[int, int]]:
    """(engine, tire) pairs whose native top speed and acceleration equal the Original snapshot.

    MCR-13 round 19: a purchase that registers fewer garage clicks than requested gives a
    different car. The tick-504 snapshot (fun_upgrade_car.bin, decoded in the manifest) carries
    the purchased top speed (+0x848, engine only) and acceleration (+0x868, engine and tire),
    so the levels are read back from it rather than trusted from the requested arguments.
    """
    top = f"{struct.unpack('<Q', struct.pack('<d', float(observed['top_speed_848'])))[0]:016x}"
    accel = f"{int(observed['accel_868_bits']) & 0xFFFFFFFF:08x}"
    found = []
    for engine in range(6):
        for tire in range(6):
            out = runner([str(dump_bin)], input=f"{model} {engine} {tire} 0\n", text=True,
                         capture_output=True, check=True).stdout.split()
            if out[4] == top and out[5] == accel:
                found.append((engine, tire))
    return found


def check_purchased_levels(observed: dict, model: int, engine: int, tire: int,
                           dump_bin: Path = DUMP_BIN, runner=subprocess.run) -> list[tuple[int, int]]:
    """Return the observed (engine, tire) pairs; raise SystemExit unless (engine, tire) is one of them."""
    found = observed_levels(observed, model, dump_bin, runner)
    if (engine, tire) not in found:
        raise SystemExit(
            f"purchased engine/tire levels {found or 'none'} (tick-504 snapshot) differ from the "
            f"requested {engine},{tire}; compare with the observed levels or pass --skip-level-check")
    return found


def check_purchased_armor(observed: dict, model: int, armor: int,
                          dump_bin: Path = DUMP_BIN, runner=subprocess.run) -> int:
    """Check the purchased armor level against the snapshot's max health (+0x904).

    MCR-13 round 19 follow-up: the field +0xac0 reads 1 in every purchased snapshot, whatever the
    armor level, so it is not used. Native max health is model base plus 20 per armor level and
    does not depend on engine or tire, so the requested armor must reproduce the observed value.
    Returns the observed max health; raises SystemExit on a mismatch.
    """
    out = runner([str(dump_bin)], input=f"{model} 0 0 {armor}\n", text=True,
                 capture_output=True, check=True).stdout.split()
    native_max = int(out[6])
    observed_max = int(observed["max_health_904"])
    if native_max != observed_max:
        raise SystemExit(
            f"purchased armor level {armor} gives max health {native_max} natively, but the "
            f"tick-504 snapshot has {observed_max} (+0x904); compare with the observed levels or "
            "pass --skip-level-check")
    return observed_max


def parse_p0_keys(manifest: dict) -> str:
    spans = []
    for spec in manifest.get("p0_keys", []):
        # upgrade runs store "START:END:0xMASK" strings; purchase-runner runs store [start, end, mask] lists
        if isinstance(spec, str):
            start, end, mask = (int(v, 0) for v in spec.split(":"))
        else:
            start, end, mask = (int(v) for v in spec)
        spans.append(f"{start}:{end}:{mask}")
    return ",".join(spans)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--native-bin", required=True)
    ap.add_argument("--levels", default="0,0,0")
    ap.add_argument("--world", type=int, default=41)
    ap.add_argument("--end-tick", type=int, default=None)
    ap.add_argument("--tolerance", type=float, default=2e-5)
    ap.add_argument("--extra-id", type=int, default=-1, choices=(-1, 0, 1),
                    help="native extra id (0 Jumpjets, 1 Nitro); default: from the run's special cell")
    ap.add_argument("--pose-um", default="", metavar="X,Y,Z,YAW,FX,FY",
                    help="P0 prepared pose (micro-units) applied at the manifest's pose tick; default: "
                         "the manifest's prepared_pose if any, else the tick-0 telemetry pose (MCR-13 round 17)")
    ap.add_argument("--skip-level-check", action="store_true",
                    help="do not require --levels to match the purchased levels in the snapshot")
    args = ap.parse_args()

    run = Path(args.run_dir)
    manifest = json.loads((run / "manifest.json").read_text())
    sim = filter_sim_records(load_telemetry_bin(run / "qa-io" / "telemetry.bin"))
    by_tick = {rec.game_tick: rec for rec in sim}
    end_tick = args.end_tick or max(by_tick)
    first = by_tick[0]

    # A prepared pose (FUN_PREPARE_POSE, purchase runner --pose-um) is written at its race tick, so the
    # native car starts there and the comparison begins at that tick (before it the car is at its grid pose).
    prepared = manifest.get("prepared_pose") or {}
    pose_tick = 0
    if args.pose_um:
        pose_um = [int(v) for v in args.pose_um.split(",")]
        pose_tick = int(prepared.get("tick", 0))
        if len(pose_um) != 6:
            raise SystemExit("--pose-um needs six values: x,y,z,yaw,fx,fy")
    elif prepared:
        pose_um = prepared["p0_pose_um_x_y_z_yaw_fx_fy"]
        pose_tick = int(prepared["tick"])
    else:
        pose_um = None
    if pose_um is not None:
        pose0 = [v / 1_000_000 for v in pose_um]
    else:
        pose0 = [first.pos_x, first.pos_y, first.pos_z, first.yaw, first.fwd_x, first.fwd_y]
    pose0_args = [dbits(v) for v in pose0]
    # Participant 1 parked far off the course, out of P0's reach (the Original run has no P1).
    pose1_args = [dbits(v) for v in (60.0, 60.0, 0.0, 0.0, 0.0, 1.0)]
    keys = parse_p0_keys(manifest)
    if not keys:
        raise SystemExit("manifest has no p0_keys: nothing to replay")
    key_start = min(int(s.split(":")[0]) for s in keys.split(","))

    requested = manifest.get("requested") or {}
    extra_id = args.extra_id
    if extra_id < 0:
        # Round 18: purchase-runner manifests record the garage purchase as "special:N" (list cell N) and
        # the model as p0_model; the older "requested" block is used when present.
        cell = requested.get("special_cell")
        purchase = str(manifest.get("purchase") or "")
        if cell is None and purchase.startswith("special:"):
            cell = int(purchase.split(":", 1)[1])
        extra_id = EXTRA_CELL_TO_ID.get(int(cell or 0), -1)
    charges = read_extra_charge(run / "qa-io" / "fun_extra.bin")
    ground_contact = read_ground_contact(run / "qa-io" / "fun_extra.bin")

    env = dict(os.environ)
    env["FUN_PAIR_P0_KEYS"] = keys
    env["FUN_PAIR_LEVELS"] = args.levels
    if extra_id >= 0:
        env["FUN_PAIR_EXTRA"] = f"{extra_id}:1"  # garage special installs at level 1
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    # Round 15: the native car model is the run's model (Nitro ran on model 7 in round 14).
    model0 = int(manifest.get("requested", {}).get("model") or manifest.get("p0_model") or 0)
    observed_pairs = None
    observed_max_health = None
    if manifest.get("observed") and not args.skip_level_check:
        engine_arg, tire_arg, armor_arg = (int(v) for v in args.levels.split(",")[:3])
        observed_pairs = check_purchased_levels(manifest["observed"], model0, engine_arg, tire_arg)
        observed_max_health = check_purchased_armor(manifest["observed"], model0, armor_arg)
    cmd = [args.native_bin, str(DAT), str(args.world), str(model0), "-1", "0", *pose0_args,
           "0", *pose1_args, str(key_start), str(key_start), str(end_tick),
           str(fbits(first.half_extent))]
    out = subprocess.run(cmd, env=env, capture_output=True, text=True, check=True).stdout

    native: dict[int, tuple[float, float, float, float, int]] = {}
    native_extra: dict[int, tuple[float, float, int, int]] = {}
    native_contact: dict[int, int] = {}
    for line in out.splitlines():
        fields = line.split(",")
        if fields[0] == "p" and fields[2] == "0":
            native[int(fields[1])] = (float(fields[13]), float(fields[14]),
                                      float(fields[15]), float(fields[16]), int(fields[4]))
            if len(fields) >= 25:
                native_extra[int(fields[1])] = (float(fields[21]), float(fields[22]),
                                                int(fields[23]), int(fields[24]))
            if len(fields) >= 26:
                native_contact[int(fields[1])] = int(fields[25])

    fields = {"x": [], "y": [], "vx": [], "vy": [], "health": [], "z": [], "vz": []}
    first_diff: dict[str, int | None] = {k: None for k in fields}
    max_abs = {k: 0.0 for k in fields}
    compared = 0
    speed_trace = []
    charge_diff = {"first_diff_tick": None, "original_charges": {}, "native_charges": {}}
    contact_diff = {"rows": 0, "first_diff_tick": None, "original_changes": [], "native_changes": [],
                    "missing_native_ticks": []}
    previous_contact = None
    for tick in range(pose_tick, end_tick + 1):
        if tick not in by_tick:
            continue
        if tick not in native:
            raise ValueError(f"native replay missing participant 0 at original tick {tick}")
        rec = by_tick[tick]
        if tick in ground_contact and tick not in native_contact:
            raise ValueError(f"native replay missing contact state at original tick {tick}")
        if tick in ground_contact and tick in native_contact:
            original_contact, replay_contact = ground_contact[tick], native_contact[tick]
            contact_diff["rows"] += 1
            if original_contact != replay_contact and contact_diff["first_diff_tick"] is None:
                contact_diff["first_diff_tick"] = tick
            if previous_contact is None or original_contact != previous_contact[0]:
                contact_diff["original_changes"].append([tick, original_contact])
            if previous_contact is None or replay_contact != previous_contact[1]:
                contact_diff["native_changes"].append([tick, replay_contact])
            previous_contact = (original_contact, replay_contact)
        nx, ny, nvx, nvy, nhealth = native[tick]
        pairs = {"x": (rec.pos_x, nx), "y": (rec.pos_y, ny),
                 "vx": (rec.planar_vx, nvx), "vy": (rec.planar_vy, nvy),
                 "health": (float(rec.current_health), float(nhealth))}
        if tick in native_extra:
            nz, nvz, ncharge, _ = native_extra[tick]
            pairs["z"] = (rec.pos_z, nz)
            pairs["vz"] = (rec.vel_z, nvz)
            if tick in charges:
                oid, ocharge = charges[tick]
                if extra_id >= 0 and tick in (500, 504, 506, 510, 520, 560, 600):
                    charge_diff["original_charges"][tick] = [oid, ocharge]
                    charge_diff["native_charges"][tick] = ncharge
                if ocharge != ncharge and charge_diff["first_diff_tick"] is None:
                    charge_diff["first_diff_tick"] = tick
        compared += 1
        for name, (orig, nat) in pairs.items():
            if not math.isfinite(orig) or not math.isfinite(nat):
                raise ValueError(f"non-finite {name} at tick {tick}")
            diff = abs(orig - nat)
            max_abs[name] = max(max_abs[name], diff)
            if diff > args.tolerance and first_diff[name] is None:
                first_diff[name] = tick
        if tick % 50 == 0:
            speed_trace.append({"tick": tick,
                                "original_speed": round((rec.planar_vx ** 2 + rec.planar_vy ** 2) ** 0.5, 6),
                                "native_speed": round((nvx ** 2 + nvy ** 2) ** 0.5, 6),
                                "original_xy": [round(rec.pos_x, 6), round(rec.pos_y, 6)]})
    if compared == 0:
        raise ValueError("no original/native telemetry rows overlap")
    # Jumpjets launch term (static +0x748 = dot(forward, planar velocity) * sin(pitch) + 0.88, FUN_0040d190):
    # the tick where the live charge is spent, from the Original telemetry (observed pitch and velocity).
    jump_term = None
    if extra_id == 0 and charges:
        ticks = sorted(charges)
        for before, after in zip(ticks, ticks[1:]):
            if charges[after][1] < charges[before][1] and after in by_tick:
                rec = by_tick[after]
                dot = rec.fwd_x * rec.planar_vx + rec.fwd_y * rec.planar_vy
                term = dot * math.sin(rec.pitch)
                jump_term = {
                    "activation_tick": after,
                    "pitch_rad": rec.pitch,
                    "dot_forward_planar": dot,
                    "dot_sin_pitch": term,
                    "observed_vel_z": rec.vel_z,
                    "observed_vel_z_minus_0p88": rec.vel_z - 0.88,
                    "observed_term_minus_formula": (rec.vel_z - 0.88) - term,
                    "planar_speed": math.hypot(rec.planar_vx, rec.planar_vy),
                }
                break
    result = {
        "run": run.name,
        "levels": args.levels,
        "observed_levels": observed_pairs,
        "observed_max_health": observed_max_health,
        "extra_id": extra_id,
        "extra_charge": charge_diff,
        "ground_contact": contact_diff,
        "jump_term": jump_term,
        "pose_tick": pose_tick,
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
