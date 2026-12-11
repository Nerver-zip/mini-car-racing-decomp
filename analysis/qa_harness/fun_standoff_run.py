#!/usr/bin/env python3
"""Prepared-standoff two-driver run on the isolated headless Wine runner (MCR-13).

Builds the same synthetic two-driver Deathmatch profile and menu route as
fun_duel_run.py (world 41), but drives the session in batch mode:

  * P0 (participant 0) is placed by the shim at a fixed pose before the original
    update at --pose-tick (FUN_PREPARE_POSE, car 0 only), with one round of
    --weapon in front slot 1. This is an INITIAL-CONDITION preparation: the car
    is not driven there.
  * P0 fires with a scripted front-1 key span (--fire-tick .. --fire-hold-until).
    The original trigger, projectile manager, collision and damage run unchanged.
  * P1 (participant 1) is parked on the grid unless --p1-key spans are given. Those
    spans drive P1 through its seeded W/A/S/D/Z/X bindings via the shim's P1KEY
    config key, independently of P0.

No damage, health, score or projectile field is written by this script or the
shim. The prepared state is recorded in manifest.json and must be labelled as such.

Outputs under the ignored analysis/raw/qa-harness/<NAME>/: qa-io/ (duel pose,
EMP, collision and projectile traces) and manifest.json. The prefix profile is
backed up before the run and restored by hash afterwards.

Usage:
  fun_standoff_run.py --name RUN --weapon 6 [--pose-um ...] [--fire-tick 500]
      [--p1-key START:END:0xMASK ...] [--end-tick 900]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))

from analysis.qa_harness.fun_duel_run import (  # noqa: E402
    DAT_SHA,
    EXE_SHA,
    PROFILE,
    ROUTE,
    SEED,
    UNSET_ENV,
    load_seeded_profile,
    sha256,
)

RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
SHIM_DLL = RUN_ROOT / "bin/dinput.dll"
EXE = ROOT / "original/asphalt-duell/AsphaltDuell.exe"
MICRO = 1_000_000
FRONT1_MASK = 0x40
REAR_MASK = 0x80
WEAPON_IDS = set(range(9))
# Default standoff: P1 sits on the grid at (4.852646, -2.439214) facing +Y (see
# analysis/raw/qa-harness/fun-contact-emp-d pose rows). P0 is placed 6 units behind
# P1 on the same lane, facing +Y, so a straight front-1 shot runs into P1.
DEFAULT_POSE_UM = (4_852_646, -8_439_213, 0, 1_570_796, 0, 1_000_000)


def pose_check(values: tuple[int, ...]) -> None:
    x, y, z, yaw, fx, fy = (v / MICRO for v in values)
    if abs(math.hypot(fx, fy) - 1.0) > 2e-6:
        raise SystemExit("forward vector must be unit length within 2e-6")
    if abs(fx - math.cos(yaw)) > 2e-6 or abs(fy - math.sin(yaw)) > 2e-6:
        raise SystemExit("forward vector must equal (cos yaw, sin yaw) within 2e-6")


def parse_p1_span(text: str) -> tuple[int, int, int]:
    start, end, mask = text.split(":")
    s, e, m = int(start), int(end), int(mask, 0)
    if not (0 <= s < e) or not 0 <= m <= 0xFF:
        raise SystemExit(f"bad --p1-key span {text!r}")
    return s, e, m


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", required=True)
    ap.add_argument("--weapon", type=int, required=True, choices=sorted(WEAPON_IDS),
                    help="front ID prepared in P0 slot 1 (EMP-Missile 6, Swarmer 5, Disruptor 8)")
    ap.add_argument("--pose-tick", type=int, default=499)
    ap.add_argument("--pose-um", default=",".join(str(v) for v in DEFAULT_POSE_UM),
                    help="P0 x,y,z,yaw(urad),fx,fy in micro-units")
    ap.add_argument("--fire-tick", type=int, default=500)
    ap.add_argument("--fire-hold-until", type=int, default=506)
    ap.add_argument("--end-tick", type=int, default=900)
    ap.add_argument("--p1-key", action="append", default=[],
                    help="P1 scripted span START:END:0xMASK (batch P1KEY); none = parked")
    ap.add_argument("--capture-tick", type=int, action="append", default=[],
                    help="FUN_CAPTURE tick (repeatable); with any tick, SCENE_DUMP=1 writes the effect pool")
    ap.add_argument("--shim", action="append", default=[], metavar="KEY=VALUE",
                    help="extra read-only shim config line (research keys such as FUN_IMPACT_SPRITE_PIXELS=1)")
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--timeout", type=int, default=600)
    args = ap.parse_args()

    if not SHIM_DLL.is_file():
        raise SystemExit("build the shim first: python3 analysis/qa_harness/build_shim.py")
    values = tuple(int(v) for v in args.pose_um.split(","))
    if len(values) != 6:
        raise SystemExit("--pose-um needs six values")
    pose_check(values)
    if not (args.pose_tick < args.fire_tick < args.fire_hold_until <= args.end_tick):
        raise SystemExit("require pose_tick < fire_tick < fire_hold_until <= end_tick")
    p1_spans = [parse_p1_span(s) for s in args.p1_key]
    for path in (EXE, ROOT / "extracted/asphalt-duell/datfile.dat"):
        if not path.is_file():
            raise SystemExit(f"missing local canonical file: {path}")
    if sha256(EXE) != EXE_SHA or sha256(ROOT / "extracted/asphalt-duell/datfile.dat") != DAT_SHA:
        raise SystemExit("canonical executable or DAT hash mismatch")

    session = RUN_ROOT / args.name
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)

    lines = [
        "MODE=batch", "ALLOW_FALSE_START=1", "CAPTURE_EVERY=0", "RENDER_STRIDE=1000000000",
        f"MAX_SIM_TICKS={args.end_tick + 10}", "MAX_TOTAL_STEPS=9000", "EXIT_ON_DONE=1",
        "FUN_TRACE=1", "FUN_DUEL_POSE_TRACE=1", "FUN_COLLISION_TRACE=1", "FUN_DUEL_EMP_TRACE=1",
        f"FUN_PREPARE_POSE_TICK={args.pose_tick}",
        f"FUN_PREPARE_POSE={','.join(str(v) for v in values)}",
        f"FUN_PREPARE_POSE_WEAPON={args.weapon}",
        f"KEY={args.fire_tick}:{args.fire_hold_until}:0x{FRONT1_MASK:02x}",
        f"FUN_PROJ_STATE_FROM={args.pose_tick}",
        f"FUN_PROJ_STATE_TRACE={args.end_tick}",
    ]
    lines += [f"P1KEY={s}:{e}:0x{m:02x}" for s, e, m in p1_spans]
    if any(tick < 0 or tick > args.end_tick for tick in args.capture_tick):
        raise SystemExit("capture ticks must fall within the run")
    if args.capture_tick:
        lines += ["SCENE_DUMP=1"] + [f"FUN_CAPTURE={tick}" for tick in args.capture_tick]
    for item in args.shim:
        if "=" not in item or any(c in item for c in "\r\n"):
            raise SystemExit(f"invalid --shim value: {item!r}")
        lines.append(item)
    config = session / "config.txt"
    config.write_text("\n".join(lines) + "\n", encoding="ascii")

    backup = session / "profile-before.ini"
    before_hash = sha256(PROFILE) if PROFILE.is_file() else None
    if PROFILE.is_file():
        shutil.copy2(PROFILE, backup)
    PROFILE.parent.mkdir(parents=True, exist_ok=True)
    PROFILE.write_bytes(load_seeded_profile())

    env = {k: v for k, v in os.environ.items() if k not in UNSET_ENV}
    env["MCR03_TIMEOUT_SECONDS"] = str(args.timeout)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(ROUTE[-1][0] + 5)
    cmd = ["bash", str(RUNNER), "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io)]
    for sec, x, y in ROUTE:
        cmd += ["--click-after", str(sec), str(x), str(y)]
    cmd.append(args.iso)

    manifest = {
        "run": args.name,
        "label": "PREPARED standoff: P0 pose, weapon and fire script are initial conditions; "
                 "no damage, health, score or projectile field is injected",
        "p0_pose_um_x_y_z_yaw_fx_fy": list(values),
        "p0_weapon_id": args.weapon,
        "pose_tick": args.pose_tick,
        "fire_tick": args.fire_tick,
        "fire_hold_until": args.fire_hold_until,
        "end_tick": args.end_tick,
        "p1_scripted_spans": [list(s) for s in p1_spans],
        "p1_mode": "scripted" if p1_spans else "parked",
        "route": [list(step) for step in ROUTE],
        "seed_profile": SEED,
        "seeded_profile_sha256": sha256(PROFILE),
        "profile_before_sha256": before_hash,
        "exe_sha256": EXE_SHA,
        "dat_sha256": DAT_SHA,
        "shim_dll_sha256": sha256(SHIM_DLL),
        "status": "running",
    }
    started = time.time()
    try:
        proc = subprocess.run(cmd, cwd=str(ROOT), env=env, text=True, capture_output=True,
                              check=False, timeout=args.timeout + 120)
        (session / "runner_stdout.log").write_text(proc.stdout, encoding="utf-8")
        (session / "runner_stderr.log").write_text(proc.stderr, encoding="utf-8")
        manifest["runner_exit"] = proc.returncode
    except subprocess.TimeoutExpired:
        manifest["status"] = "timeout"
    finally:
        if backup.exists():
            shutil.copy2(backup, PROFILE)
        elif PROFILE.exists():
            PROFILE.unlink()
        manifest["profile_restored"] = (sha256(PROFILE) if PROFILE.is_file() else None) == before_hash
        manifest["seconds"] = round(time.time() - started, 1)
        shim_log = qa_io / "shim.log"
        text = shim_log.read_text(errors="replace") if shim_log.is_file() else ""
        manifest["hooks_verified"] = "verified QA hooks on canonical AsphaltDuell.exe" in text
        manifest["shim_prepare_lines"] = [ln for ln in text.splitlines() if "FUN_PREPARE" in ln][:20]
        manifest["outputs"] = {}
        for name in ("fun_duel_pose.bin", "fun_duel_emp.bin", "fun_collision_calls.bin",
                     "fun_proj_state.bin", "fun_proj_edge_calls.bin", "fun_proj_ground_calls.bin",
                     "telemetry.bin", "fun_state.bin"):
            path = qa_io / name
            if path.is_file():
                manifest["outputs"][name] = {"bytes": path.stat().st_size, "sha256": sha256(path)}
        for sub in ("frames", "frames_full"):
            shutil.rmtree(qa_io / sub, ignore_errors=True)
        manifest["capture_ticks"] = args.capture_tick
        manifest["extra_shim_lines"] = list(args.shim)
        manifest["race_entered"] = "hook_init_step race entered" in text
        if manifest["status"] == "running":
            if manifest.get("runner_exit") != 0:
                manifest["status"] = "runner_failed"
            elif not manifest["race_entered"] or "fun_duel_pose.bin" not in manifest["outputs"]:
                manifest["status"] = "no_race"
            else:
                manifest["status"] = "captured"
        (session / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({k: manifest.get(k) for k in
                          ("run", "status", "runner_exit", "hooks_verified", "profile_restored",
                           "p1_mode", "seconds")}, indent=2))
    return 0 if manifest["status"] == "captured" else 1


if __name__ == "__main__":
    sys.exit(main())
