#!/usr/bin/env python3
"""Garage-purchase two-driver contact run on the isolated headless Wine runner (MCR-13).

Batch-mode counterpart of fun_duel_run.py for absolute-tick key scripts:

  * P0 (participant 0) buys one item through the original garage (--buy weapon:N,
    defense:N or special:N (Ram-Booster is special:1), the same menu route as
    fun_duel_run.py); --buy none runs the same route with no garage visit (control).
    Nothing is prepared: no pose, no weapon round, no health, score or projectile field
    is written.
  * P0 keys are scripted per race tick with --p0-key START:END:0xMASK (shim KEY).
    Bits: 0x01 up, 0x40 front 1 (EMP-Missile), 0x80 rear (mine drop).
  * P1 (participant 1) is parked unless --p1-key spans are given (shim P1KEY with
    FUN_P1_INPUT_SCRIPT=1; seeded W/A/S/D, Z, X bindings, independent of P0).

Outputs under the ignored analysis/raw/qa-harness/<NAME>/: qa-io/ (duel pose, EMP,
collision and projectile traces), config.txt, manifest.json with a compact summary of
the observed health, source, EMP and velocity rows. The prefix profile is backed up
before the run and restored by hash afterwards.

Usage:
  fun_purchase_contact_run.py --name RUN --buy weapon:6 --p0-key 500:506:0x40
      [--p1-key 500:540:0x09] [--end-tick 900]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))

from analysis.qa_harness.fun_duel_run import SEED3  # noqa: E402
from analysis.qa_harness import fun_capture  # noqa: E402
from analysis.qa_harness.fun_duel_run import (  # noqa: E402
    DAT_SHA,
    DEFENSE_CELLS,
    EXE_SHA,
    SPECIAL_CELLS,
    PROFILE,
    SEED,
    UNSET_ENV,
    WEAPON_CELLS,
    build_route,
    load_seeded_profile,
    plan_route,
    parse_p1_span,
    sha256,
)

RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
SHIM_DLL = RUN_ROOT / "bin/dinput.dll"
EXE = ROOT / "original/asphalt-duell/AsphaltDuell.exe"
DAT = ROOT / "extracted/asphalt-duell/datfile.dat"
POSE_ROW = struct.Struct("<II5diiiI")
EMP_ROW = struct.Struct("<IIiii9I4d")  # fun_duel_emp.bin: 14 words then 4 doubles per participant
EMP_FIELDS = ("tick", "who", "health", "score", "a0c", "emp_mask", "emp_0", "emp_1",
              "emp_2", "emp_3", "emp_4", "emp_5", "glue", "alive")
QA_KEY_BITS = {"up": 0x01, "front1": 0x40, "rear": 0x80}
REAR_ROW_HEAD = struct.Struct("<4I")  # tick, rear ID (car+0x958), ammo (+0x964), latch (+0xa38)
REAR_POOL_BYTES = 600 * 32
REAR_CONTACT_ROW = struct.Struct("<4I")  # tick, glue current, glue previous, recovery (P0 only)
RECOVERY_ROW = struct.Struct("<4I")  # tick, who, recovery (+0x878), glue previous (+0x7a7)
SPECIAL_ROW = struct.Struct("<IIiiiIIIi")  # fun_duel_special.bin: tick, who, health, score, a0c, b08, b09, b8c, b0c
SPECIAL_FIELDS = ("tick", "who", "health", "score", "a0c", "ram_b08", "armor_b09",
                  "protection_b8c", "recent_b0c")


def parse_key_span(spec: str) -> tuple[int, int, int]:
    """P0 span: START:END:0xMASK, where bit 0x100 (QA_KEY_EXTRA) is allowed for driver 0 only."""
    parts = spec.split(":")
    if len(parts) != 3:
        raise ValueError(f"--p0-key must be START:END:0xMASK, got {spec!r}")
    start, end, mask = int(parts[0]), int(parts[1]), int(parts[2], 0)
    if not (0 <= start < end) or not (0 <= mask <= 0x1FF):
        raise ValueError(f"invalid --p0-key span {spec!r}")
    return start, end, mask


def read_pose(path: Path) -> list[tuple]:
    if not path.is_file():
        return []
    data = path.read_bytes()
    return [POSE_ROW.unpack_from(data, i) for i in range(0, len(data) - POSE_ROW.size + 1,
                                                          POSE_ROW.size)]


def read_emp(path: Path) -> list[dict]:
    if not path.is_file():
        return []
    rows = []
    size = EMP_ROW.size + 0  # one participant row per record (EMP_ROW covers 14 u32 + 4 f64)
    data = path.read_bytes()
    for i in range(0, len(data) - size + 1, size):
        vals = EMP_ROW.unpack_from(data, i)
        rec = dict(zip(EMP_FIELDS, vals[:14]))
        rec.update({"vx": vals[14], "vy": vals[15], "x": vals[16], "y": vals[17]})
        rows.append(rec)
    return rows


def summarise_special(qa_io: Path, drivers: int = 2) -> dict:
    """Owner-hit state per participant (fun_duel_special.bin, FUN_DUEL_SPECIAL_TRACE).

    Reports the first tick of each change in health, damage source, Active armor
    (+0xb09), protection (+0xb8c) and the recent-damage window (+0xb0c). Observed only.
    """
    path = qa_io / "fun_duel_special.bin"
    if not path.is_file():
        return {}
    rows = [dict(zip(SPECIAL_FIELDS, row)) for row in SPECIAL_ROW.iter_unpack(path.read_bytes())]
    out: dict = {}
    for who in range(drivers):
        mine = [r for r in rows if r["who"] == who]
        if not mine:
            continue
        changes = []
        for key in ("health", "score", "a0c", "armor_b09", "protection_b8c", "recent_b0c"):
            prev = None
            for r in mine:
                if prev is not None and r[key] != prev:
                    changes.append({"tick": r["tick"], "field": key, "from": prev, "to": r[key]})
                prev = r[key]
        out[f"p{who}"] = {"rows": len(mine), "first": mine[0], "changes": changes[:24]}
    return out


def summarise_rear(qa_io: Path, drivers: int = 2) -> dict:
    """Rear objects (fun_rear_objects.bin, shim FUN_REAR_TRACE), contact and recovery rows.

    Lists every live object by pool slot with its kind, deployer and first/last live tick
    and records the tick each slot is freed. Recovery rows give oil timers per participant.
    """
    out: dict = {}
    objects = qa_io / "fun_rear_objects.bin"
    row_size = REAR_ROW_HEAD.size + REAR_POOL_BYTES
    if objects.is_file():
        data = objects.read_bytes()
        seen: dict[int, dict] = {}
        ammo_rows = []
        for off in range(0, len(data) - row_size + 1, row_size):
            tick, rear_id, ammo, latch = REAR_ROW_HEAD.unpack_from(data, off)
            ammo_rows.append({"tick": tick, "rear_id": rear_id, "ammo": ammo, "latch": latch})
            pool = data[off + REAR_ROW_HEAD.size: off + row_size]
            for slot in range(600):
                rec = pool[slot * 32:(slot + 1) * 32]
                lifetime = struct.unpack_from("<i", rec, 0x10)[0]
                if lifetime < 0:
                    if slot in seen and "freed_tick" not in seen[slot]:
                        seen[slot]["freed_tick"] = tick
                    continue
                kind = struct.unpack_from("<h", rec, 0x0C)[0]
                info = seen.setdefault(slot, {
                    "slot": slot, "first_tick": tick, "kind": kind,
                    "deployer": rec[0x14],
                    "x": round(struct.unpack_from("<f", rec, 0)[0], 6),
                    "y": round(struct.unpack_from("<f", rec, 4)[0], 6),
                    "z": round(struct.unpack_from("<f", rec, 8)[0], 6),
                    "lifetime_first": lifetime})
                info["last_live_tick"] = tick
        out["rear_objects_rows"] = len(ammo_rows)
        out["rear_objects_first_row"] = ammo_rows[0] if ammo_rows else None
        out["rear_objects_last_row"] = ammo_rows[-1] if ammo_rows else None
        out["rear_objects"] = list(seen.values())[:12]
    contact = qa_io / "fun_rear_contact.bin"
    if contact.is_file():
        rows = [REAR_CONTACT_ROW.unpack_from(contact.read_bytes(), i)
                for i in range(0, contact.stat().st_size, REAR_CONTACT_ROW.size)]
        out["p0_glue_rows"] = {"rows": len(rows),
                               "first_glue_tick": next((r[0] for r in rows if r[1]), None),
                               "max_recovery": max((r[3] for r in rows), default=0)}
    recovery = qa_io / "fun_duel_recovery.bin"
    if recovery.is_file():
        rows = [RECOVERY_ROW.unpack_from(recovery.read_bytes(), i)
                for i in range(0, recovery.stat().st_size, RECOVERY_ROW.size)]
        for who in range(drivers):
            mine = [r for r in rows if r[1] == who]
            armed = [r for r in mine if r[2] > 0]
            out[f"recovery_p{who}"] = {
                "rows": len(mine),
                "first_recovery_tick": armed[0][0] if armed else None,
                "max_recovery": max((r[2] for r in mine), default=0),
                "first_glue_tick": next((r[0] for r in mine if r[3]), None),
            }
    return out


def summarise(qa_io: Path, drivers: int = 2) -> dict:
    """Observed events only: health changes, EMP flag/counters, positions at key ticks."""
    out: dict = {}
    pose = read_pose(qa_io / "fun_duel_pose.bin")
    for who in range(drivers):
        rows = [r for r in pose if r[1] == who]
        if not rows:
            continue
        first_health = rows[0][7]
        changes = [(r[0], r[7], r[9]) for prev, r in zip(rows, rows[1:]) if r[7] != prev[7]]
        out[f"p{who}"] = {
            "first_tick": rows[0][0], "initial_health": first_health,
            "start_pose": {"x": rows[0][2], "y": rows[0][3], "fx": rows[0][5], "fy": rows[0][6]},
            "end_pose": {"x": rows[-1][2], "y": rows[-1][3], "fx": rows[-1][5], "fy": rows[-1][6],
                         "tick": rows[-1][0]},
            "health_changes": changes[:8],
            "final_health": rows[-1][7],
        }
    emp = read_emp(qa_io / "fun_duel_emp.bin")
    if emp:
        for who in range(drivers):
            mine = [r for r in emp if r["who"] == who]
            if not mine:
                continue
            flagged = [r for r in mine if r["emp_mask"] != 0]
            out[f"emp_p{who}"] = {
                "rows": len(mine),
                "first_emp_tick": flagged[0]["tick"] if flagged else None,
                "emp_counter_at_first": flagged[0]["emp_0"] if flagged else None,
                "last_emp_tick": flagged[-1]["tick"] if flagged else None,
                "health_source_at_last": mine[-1]["a0c"],
                "score_at_last": mine[-1]["score"],
            }
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", required=True)
    ap.add_argument("--buy", required=True, help="P0 garage item: weapon:N (1..9) or defense:N (1..5)")
    ap.add_argument("--oracle-seed", type=int, help="capture a complete Fun v2 run with this launch seed")
    ap.add_argument("--require-event", action="append", default=[],
                    help="required oracle event predicate, repeatable")
    ap.add_argument("--entry-delay", type=int, default=0,
                    help="extra seconds before menu selection after the intro (0..90)")
    ap.add_argument("--selector-gap", type=int, default=3, help="seconds between vehicle selector clicks")
    ap.add_argument("--gap", type=int, default=6, help="seconds between garage clicks")
    ap.add_argument("--model", type=int, default=0,
                    help="P0 car model 0..7 (weapon 6 needs 4, 5 or 6; default 0 = Micro)")
    ap.add_argument("--p0-key", action="append", default=[], metavar="START:END:0xMASK")
    ap.add_argument("--p1-key", action="append", default=[], metavar="START:END:0xMASK")
    ap.add_argument("--p2-key", action="append", default=[], metavar="START:END:0xMASK",
                    help="driver 2 (--drivers 3 only): shim P2KEY, batch keys I/J/K/L, U, O")
    ap.add_argument("--drivers", type=int, choices=(2, 3), default=2,
                    help="local drivers in the route (3 adds the inferred third-driver turn)")
    ap.add_argument("--buy1", default=None, metavar="weapon:N|defense:N|special:N",
                    help="garage purchase for participant 1 (after its Buy car click)")
    ap.add_argument("--model1", type=int, default=0,
                    help="participant 1 car model 0..7 ('>' steps before its Buy car; a Special "
                         "purchase needs 1..7, the Micro has no Special slot)")
    ap.add_argument("--buy2", default=None, metavar="weapon:N|defense:N|special:N",
                    help="garage purchase for driver 2 (--drivers 3 only)")
    ap.add_argument("--model2", type=int, default=0,
                    help="driver 2 car model 0..7 ('>' steps before its Buy car; --drivers 3 only)")
    ap.add_argument("--gate-refs", default=None, metavar="DIR",
                    help="readiness gate (MCR-13 round 11): click each step only after the root "
                         "window matches DIR/<screen>.bin (fun_gate_refs.py); steps without a "
                         "reference keep the fixed time. Default: fixed-time clicks")
    ap.add_argument("--gate-timeout", type=int, default=45,
                    help="seconds a gate waits before it clicks anyway (logged as timeout)")
    ap.add_argument("--capture-screens", action="store_true",
                    help="calibration: root capture one second before each step's click "
                         "(picker-<s>s.ppm), the source of fun_gate_refs.py references")
    ap.add_argument("--world", type=int, default=41,
                    help="Fun track 41..51 (course selector '>' steps from 41; only 41 has "
                         "a gate reference for the selector)")
    ap.add_argument("--end-tick", type=int, default=900)
    ap.add_argument("--timeout", type=int, default=600, help="hard runner timeout, seconds")
    ap.add_argument("--pose-um", default="", metavar="X,Y,Z,YAW,FX,FY",
                    help="prepare P0's pose (micro-units, as fun_standoff_run.py); no weapon round")
    ap.add_argument("--pose-tick", type=int, default=499, help="race tick of the pose preparation")
    ap.add_argument("--capture-at", type=int, action="append", default=[], metavar="SECONDS",
                    help="runner root-window screenshot at this second (menu diagnosis)")
    ap.add_argument("--keep-frames", action="store_true",
                    help="retain requested race frames in the ignored run directory")
    ap.add_argument("--d27-probe", action="store_true",
                    help="shim FUN_D27_PROBE=1: log the stored ground (+0x314) of each projectile "
                         "slot at the edge gate (fun_d27_edge.bin); read-only")
    ap.add_argument("--contact-probe", action="store_true",
                    help="shim FUN_CONTACT_PROBE=1: log every owner-contact predicate call "
                         "FUN_0040a680 (vehicle, result, shot prev/cur, car ellipse fields) to "
                         "fun_contact_pred.bin; read-only")
    ap.add_argument("--rear-trace", action="store_true",
                    help="shim FUN_TRACE=1 and FUN_REAR_TRACE=1: record the rear object pool "
                         "(fun_rear_objects.bin) and P0 glue rows; trace only, nothing prepared")
    ap.add_argument("--special-trace", action="store_true",
                    help="shim FUN_DUEL_SPECIAL_TRACE=1: per-tick health, source, Active armor "
                         "(+0xb09), protection (+0xb8c) and recent-damage window "
                         "(fun_duel_special.bin); read-only")
    ap.add_argument("--audio-trace", action="store_true",
                    help="shim AUDIO_TRACE=1: log every race sound enqueue (tick, caller, sound id, "
                         "result) to qa-io/audio_events.txt; read-only (MCR-13 round 13)")
    ap.add_argument("--shim", action="append", default=[], metavar="KEY=VALUE",
                    help="extra shim config line (FUN_* preparation keys, e.g. FUN_PREPARE_CAR=1, "
                         "FUN_PREPARE_ACTIVE_ARMOR=1, FUN_PREPARE_FRONT_TICK=600); appended "
                         "verbatim after the preset lines")
    ap.add_argument("--face-trace", action="store_true", help="capture projectile terrain decisions")
    ap.add_argument("--car-graphics", type=int, choices=(0, 1, 2), default=1,
                    help="profile dword 0: Normal, Good (default) or Excellent")
    ap.add_argument("--shadow", type=int, choices=(1, 2), default=1,
                    help="profile dword 1: realistic car shadow off (1, default) or on (2)")
    ap.add_argument("--iso", default="/mnt/asphalt")
    args = ap.parse_args()
    oracle = args.oracle_seed is not None
    if oracle:
        if not 0 <= args.oracle_seed < 2**32 or not 500 <= args.end_tick <= fun_capture.MAX_TICK:
            ap.error("expected an unsigned 32-bit seed and last tick in 500..4000")
        if not args.require_event:
            ap.error("declare at least one --require-event for an oracle capture")
        try:
            fun_capture.verify_events(args.require_event, players=args.drivers, end=args.end_tick)
            fun_capture.verify_purchases([(args.model, args.buy), (args.model1, args.buy1),
                                          (args.model2, args.buy2)][:args.drivers])
        except ValueError as err:
            ap.error(str(err))
        args.rear_trace = args.special_trace = True
    elif args.require_event:
        ap.error("--require-event needs --oracle-seed")

    kind, _, number = args.buy.partition(":")
    if args.buy != "none" and not (
            (kind == "weapon" and number.isdigit() and int(number) in WEAPON_CELLS) or
            (kind == "defense" and number.isdigit() and int(number) in DEFENSE_CELLS) or
            (kind == "special" and number.isdigit() and int(number) in SPECIAL_CELLS)):
        raise SystemExit("--buy must be weapon:N (1..9), defense:N (1..5), special:N (1..4) "
                         "or none (control: no garage purchase)")
    try:
        plan = plan_route(args.buy, args.gap, args.model, drivers=args.drivers, buy1=args.buy1,
                          model1=args.model1, buy2=args.buy2, model2=args.model2,
                          world=args.world, selector_gap=args.selector_gap)
    except ValueError as err:
        raise SystemExit(f"route: {err}")
    if not 0 <= args.entry_delay <= 90:
        ap.error("--entry-delay must be between 0 and 90")
    # Timed garage clicks run independently of the gated intro. Give the
    # latter time to finish on busy hosts without touching any race input.
    route = [(t if name == "@visible" else t + args.entry_delay, x, y) for t, x, y, name in plan]
    screens = [name for _, _, _, name in plan]
    if args.capture_screens:
        for (sec, _, _), name in zip(route, screens, strict=True):
            if name != "@visible" and sec - 1 not in args.capture_at:
                args.capture_at.append(int(sec) - 1)
    gate_dir = Path(args.gate_refs).resolve() if args.gate_refs else None
    if gate_dir is not None and not gate_dir.is_dir():
        raise SystemExit(f"--gate-refs is not a directory: {gate_dir}")
    if args.gate_timeout < 1 or args.gate_timeout > 90:
        raise SystemExit("--gate-timeout must be 1 through 90 seconds")
    seed = dict(SEED3 if args.drivers == 3 else SEED)
    if args.car_graphics != 1:
        seed["car_graphics"] = args.car_graphics
    if args.shadow != 1:
        seed["shadow"] = args.shadow
    p2_spans = [parse_key_span(s) for s in args.p2_key]
    if p2_spans and args.drivers != 3:
        raise SystemExit("--p2-key needs --drivers 3")
    p0_spans = [parse_key_span(s) for s in args.p0_key]
    p1_spans = [parse_key_span(s) for s in args.p1_key]
    if any(s[0] < 500 for s in p0_spans):
        raise SystemExit("P0 key spans start at race tick 500 or later (EMP trace starts at 480)")
    if any(s[0] < 480 for s in p1_spans):
        raise SystemExit("P1 key spans start at race tick 480 or later (EMP trace starts at 480)")
    if any(s[0] < 480 for s in p2_spans):
        raise SystemExit("P2 key spans start at race tick 480 or later")
    if max((s[1] for s in p0_spans + p1_spans + p2_spans), default=0) > args.end_tick:
        raise SystemExit("key spans must end at or before --end-tick")
    if max(map(len, (p0_spans, p1_spans, p2_spans))) > 4096:
        raise SystemExit("too many spans for shim")

    for path in (EXE, DAT):
        if not path.is_file():
            raise SystemExit(f"missing local canonical file: {path}")
    if sha256(EXE) != EXE_SHA or sha256(DAT) != DAT_SHA:
        raise SystemExit("canonical executable or DAT hash mismatch")
    if not SHIM_DLL.is_file():
        raise SystemExit("build the shim first: python3 analysis/qa_harness/build_shim.py")

    session = (RUN_ROOT / args.name).resolve()
    if not session.is_relative_to(RUN_ROOT.resolve()) or session == RUN_ROOT.resolve():
        raise SystemExit("run must be under analysis/raw/qa-harness")
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)

    lines = [
        "MODE=batch", "ALLOW_FALSE_START=1", "CAPTURE_EVERY=0", "RENDER_STRIDE=1000000000",
        f"MAX_SIM_TICKS={args.end_tick + 10}", "MAX_TOTAL_STEPS=9000", "EXIT_ON_DONE=1",
        "FUN_TRACE=1", "FUN_DUEL_POSE_TRACE=1", "FUN_COLLISION_TRACE=1", "FUN_DUEL_EMP_TRACE=1",
        "FUN_PROJ_STATE_FROM=480", f"FUN_PROJ_STATE_TRACE={args.end_tick}",
    ]
    if args.face_trace:
        lines += ["FUN_FACE_TRACE=1"]
    if args.d27_probe:
        lines += ["FUN_D27_PROBE=1"]
    if args.contact_probe:
        lines += ["FUN_CONTACT_PROBE=1"]
    if args.rear_trace:
        lines += ["FUN_REAR_TRACE=1", f"FUN_REAR_TRACE_END={args.end_tick}"]
    if oracle:
        lines += [f"FUN_ORACLE_END={args.end_tick}", f"FUN_ORACLE_SEED={args.oracle_seed}",
                  "FUN_RNG_TRACE=1", "FUN_COSMETIC_RNG_FULL=1"]
    if args.special_trace:
        lines += ["FUN_DUEL_SPECIAL_TRACE=1"]
    if args.audio_trace:
        lines += ["AUDIO_TRACE=1"]
    for extra in args.shim:
        key, sep, value = extra.partition("=")
        if any(ord(c) < 32 for c in extra) or key.startswith("FUN_ORACLE_"):
            ap.error("invalid or reserved shim option")
        if oracle and not (fun_capture.setup_line(extra) or key == "FUN_CAPTURE"):
            ap.error(f"undeclared oracle configuration override: {key}")
        if (not sep or not (key.startswith("FUN_") or key == "SCENE_DUMP") or
                key in ("FUN_TRACE", "SCENE_DUMP") and value != "1"):
            raise SystemExit(f"--shim takes FUN_*=VALUE or SCENE_DUMP=1, got {extra!r}")
        lines += [f"{key}={value}"]
    lines += [f"KEY={s}:{e}:{m:#04x}" for s, e, m in p0_spans]
    pose_values: list[int] | None = None
    if args.pose_um:
        pose_values = [int(v) for v in args.pose_um.split(",")]
        if len(pose_values) != 6:
            raise SystemExit("--pose-um needs six values: x,y,z,yaw,fx,fy")
        if oracle and not 480 <= args.pose_tick <= args.end_tick:
            ap.error("pose must fall inside all declared channels")
        _, _, _, yaw, fx, fy = (v / 1_000_000 for v in pose_values)
        if abs(math.hypot(fx, fy) - 1.0) > 2e-6 or abs(fx - math.cos(yaw)) > 2e-6 \
                or abs(fy - math.sin(yaw)) > 2e-6:
            raise SystemExit("pose forward vector must equal (cos yaw, sin yaw) within 2e-6")
        # P1 may lead: its spans can start before the pose tick (a leader already moving at the
        # overlap, MCR-13 round 16). P0 is posed at the pose tick, so its spans must follow it.
        starts = [s for s, _, _ in p0_spans]
        if starts and args.pose_tick >= min(starts):
            raise SystemExit("--pose-tick must precede every P0 key span")
        lines += [f"FUN_PREPARE_POSE_TICK={args.pose_tick}",
                  "FUN_PREPARE_POSE=" + ",".join(str(v) for v in pose_values)]
    if p1_spans:
        lines += ["FUN_P1_INPUT_SCRIPT=1"]
        lines += [f"P1KEY={s}:{e}:{m:#04x}" for s, e, m in p1_spans]
    lines += [f"P2KEY={s}:{e}:{m:#04x}" for s, e, m in p2_spans]
    config = session / "config.txt"
    config.write_text("\n".join(lines) + "\n", encoding="ascii")

    backup = session / "profile-before.ini"
    before_hash = sha256(PROFILE) if PROFILE.is_file() else None
    if PROFILE.is_file():
        shutil.copy2(PROFILE, backup)
    PROFILE.parent.mkdir(parents=True, exist_ok=True)
    seeded = load_seeded_profile(seed)

    env = {k: v for k, v in os.environ.items() if k not in UNSET_ENV}
    env["MCR03_TIMEOUT_SECONDS"] = str(args.timeout)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    cmd = ["bash", str(RUNNER), "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io)]
    gate_steps: list[dict] = []
    for index, ((sec, x, y), name) in enumerate(zip(route, screens)):
        ref = None
        used = name
        if gate_dir is not None:
            if name == "@visible":
                ref = "@visible"
            else:
                # Driver 2 screens have the layout of driver 1's (only the name differs), so
                # they fall back to the p1_ reference when no p2_ reference exists.
                candidates = [name] + (["p1_" + name[3:]] if name.startswith("p2_") else [])
                for candidate in candidates:
                    if (gate_dir / f"{candidate}.bin").is_file():
                        ref = str(gate_dir / f"{candidate}.bin")
                        used = candidate
                        break
        if ref is None:
            cmd += ["--click-after", str(sec), str(x), str(y)]
        else:
            cmd += ["--click-gated", str(sec), str(x), str(y), ref, str(args.gate_timeout)]
        gate_steps.append({"index": index, "time": sec, "click": [x, y], "screen": name,
                           "mode": "fixed" if ref is None else "gated",
                           "reference": None if ref is None else Path(ref).name,
                           "reference_alias": used != name})
    for sec in args.capture_at:
        cmd += ["--capture-at", str(sec)]
    cmd.append(args.iso)
    if gate_dir is not None:
        # Gated clicks can fire after their nominal time: leave room for the last one.
        capture_delay = route[-1][0] + 5 + args.gate_timeout
    else:
        capture_delay = route[-1][0] + 5
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(capture_delay)

    manifest = {
        "run": args.name,
        "screens": screens,
        "gate": {"refs": None if gate_dir is None else str(gate_dir),
                 "timeout": args.gate_timeout,
                 "gated_steps": sum(1 for s in gate_steps if s["mode"] == "gated"),
                 "fixed_steps": [s["index"] for s in gate_steps if s["mode"] == "fixed"],
                 "steps": gate_steps},
        "capture_screens": args.capture_screens,
        "buy2": args.buy2,
        "model2": args.model2,
        "label": "garage purchase and scripted keys with additional shim settings (see shim_config_extra)"
                 if args.shim else
                 ("garage purchase, scripted keys and prepared P0 pose only: no weapon round, "
                  "health, score or projectile field is prepared or injected")
                 if pose_values else
                 ("garage purchase and scripted keys only: no pose, weapon round, health, score "
                  "or projectile field is prepared or injected"),
        "purchase": args.buy,
        "p0_model": args.model,
        "prepared_pose": None if pose_values is None else {
            "tick": args.pose_tick, "p0_pose_um_x_y_z_yaw_fx_fy": pose_values,
            "weapon_round": "none (the garage purchase is the only weapon source)"},
        "capture_at_seconds": args.capture_at,
        "rear_trace": args.rear_trace,
        "face_trace": args.face_trace,
        "d27_probe": args.d27_probe,
        "contact_probe": args.contact_probe,
        "special_trace": args.special_trace,
        "audio_trace": args.audio_trace,
        "shim_config_extra": args.shim,
        "route": [list(step) for step in route],
        "p0_keys": [list(s) for s in p0_spans],
        "p1_mode": "scripted" if p1_spans else "parked",
        "p1_keys": [list(s) for s in p1_spans],
        "p1_leads_pose": bool(p1_spans) and min(s for s, _, _ in p1_spans) < args.pose_tick,
        "end_tick": args.end_tick,
        "seed_profile": seed,
        "drivers": args.drivers,
        "buy1": args.buy1,
        "model1": args.model1,
        "p2_keys": [list(s) for s in p2_spans],
        "seeded_profile_sha256": hashlib.sha256(seeded).hexdigest(),
        "profile_before_sha256": before_hash,
        "exe_sha256": EXE_SHA,
        "dat_sha256": DAT_SHA,
        "shim_dll_sha256": sha256(SHIM_DLL),
        "status": "running",
    }
    if oracle:
        prepared = pose_values is not None or any(map(fun_capture.setup_line, args.shim))
        contract = {
            "schema": fun_capture.SCHEMA, "mode": "deathmatch",
            "world": 10 if fun_capture.DECK in args.shim else args.world,
            "class": "prepared" if prepared else "input-only", "seed": args.oracle_seed,
            "stride": 1000000000, "start": 0, "end": args.end_tick, "phases": ["grid", "init", "post"],
            "roster": [[args.model, args.buy], [args.model1, args.buy1], [args.model2, args.buy2]][:args.drivers],
            "controls": [p0_spans, p1_spans, p2_spans][:args.drivers],
            "config_sha256": sha256(config), "events": args.require_event,
            "channels": list(fun_capture.CHANNELS),
            "setup": [line for line in lines if fun_capture.setup_line(line)],
            "profile_sha256": manifest["seeded_profile_sha256"], "shim_sha256": manifest["shim_dll_sha256"],
        }
        plan_file = session / "plan.json"
        plan_file.write_text(json.dumps(contract, indent=2) + "\n")
        manifest["plan_sha256"] = sha256(plan_file)
        manifest["schema"] = contract["schema"]
        fun_capture.check_plan(json.loads(plan_file.read_text()), json.loads(json.dumps(manifest)),
                               config.read_text())
    def interrupted(signum, _frame):
        raise SystemExit(128+signum)

    started = time.time()
    prior_term = signal.signal(signal.SIGTERM, interrupted)
    try:
        PROFILE.write_bytes(seeded)
        if sha256(PROFILE) != manifest["seeded_profile_sha256"]:
            raise RuntimeError("could not install seeded QA profile")
        proc = subprocess.run(cmd, cwd=str(ROOT), env=env, text=True, capture_output=True,
                              check=False, timeout=args.timeout + 120)
        (session / "runner_stdout.log").write_text(proc.stdout, encoding="utf-8")
        (session / "runner_stderr.log").write_text(proc.stderr, encoding="utf-8")
        manifest["runner_exit"] = proc.returncode
        for line in proc.stdout.splitlines():
            if line.startswith("Evidence directory: "):
                manifest["evidence_dir"] = line.split(": ", 1)[1].strip()
    except subprocess.TimeoutExpired:
        manifest["status"] = "timeout"
    except (SystemExit, KeyboardInterrupt):
        manifest["status"] = "interrupted"
        raise
    finally:
        if backup.exists():
            shutil.copy2(backup, PROFILE)
        elif PROFILE.exists():
            PROFILE.unlink()
        signal.signal(signal.SIGTERM, prior_term)
        manifest["profile_restored"] = (sha256(PROFILE) if PROFILE.is_file() else None) == before_hash
        manifest["seconds"] = round(time.time() - started, 1)
        evidence = manifest.get("evidence_dir")
        gate_log = Path(evidence) / "gate-log.txt" if evidence else None
        if gate_log is not None and gate_log.is_file():
            shutil.copy2(gate_log, session / "gate-log.txt")
            manifest["gate"]["log"] = [line for line in gate_log.read_text(errors="replace").splitlines() if line]
        shim_log = qa_io / "shim.log"
        text = shim_log.read_text(errors="replace") if shim_log.is_file() else ""
        manifest["hooks_verified"] = "verified QA hooks on canonical AsphaltDuell.exe" in text
        manifest["race_entered"] = "hook_init_step race entered" in text
        manifest["outputs"] = {}
        for path in sorted(qa_io.iterdir()):
            if path.is_file():
                manifest["outputs"][path.name] = {"bytes": path.stat().st_size, "sha256": sha256(path)}
        if not args.keep_frames:
            for sub in ("frames", "frames_full"):
                shutil.rmtree(qa_io / sub, ignore_errors=True)
        if manifest["status"] == "running":
            if (manifest.get("runner_exit") != 0 or not manifest["hooks_verified"] or
                    not manifest["profile_restored"] or "QA session finished cleanly" not in text):
                manifest["status"] = "runner_failed"
            elif oracle and ("ERROR Fun oracle" in text or
                             any(not manifest["outputs"].get(k, {}).get("bytes") for k in contract["channels"])):
                manifest["status"] = "incomplete"
            elif not manifest["race_entered"] or "fun_duel_pose.bin" not in manifest["outputs"]:
                manifest["status"] = "no_race"
            else:
                manifest["status"] = "captured"
        manifest["summary"] = summarise(qa_io, args.drivers)
        if args.rear_trace:
            manifest["summary_rear"] = summarise_rear(qa_io, args.drivers)
        if args.special_trace:
            manifest["summary_special"] = summarise_special(qa_io, args.drivers)
        manifest_path = session / "manifest.json"
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        if oracle and manifest["status"] == "captured":
            try:
                fun_capture.load_capture(session)
            except (ValueError, TypeError, KeyError, OSError, struct.error) as exc:
                manifest.update(status="invalid", reason=str(exc))
                manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
                print(f"INVALID Fun capture: {exc}", file=sys.stderr)
        print(json.dumps({k: manifest.get(k) for k in
                          ("run", "status", "runner_exit", "hooks_verified", "race_entered",
                           "profile_restored", "p1_mode", "summary")}, indent=2))
    return 0 if manifest["status"] == "captured" else 1


if __name__ == "__main__":
    sys.exit(main())
