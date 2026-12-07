#!/usr/bin/env python3
"""Two-driver original Deathmatch fixture on the isolated headless Wine runner (MCR-13).

Builds a synthetic two-driver profile (Alpha = participant 0, Bravo = participant 1),
enters the local split-screen Fun route through the original menus, selects
Deathmatch on world 41, and starts the race. Participant 1 receives no input and
stays on the grid. Participant 0 is steered toward participant 1 with the
heading-error controller from fun_ctf_route_driver (6-tick STEP commands through
the interactive channel), so the car-to-car contact is a natural contact between
two original cars.

Prepared state (research only, labelled in the manifest):
  --ram-booster P   sets the Ram-Booster source byte (+0xb08) of participant P at
                    the first update at or after --ram-tick (shim
                    FUN_PREPARE_RAM_BOOSTER). Off by default.

Outputs under the ignored analysis/raw/qa-harness/<NAME>/:
  qa-io/fun_collision_calls.bin  car bodies before/after each FUN_0040d9b0 call
                                 (shim FUN_COLLISION_TRACE=1, 1 row per pair within 3 units)
  qa-io/fun_duel_pose.bin        per-tick pose, health, score, source for both participants
  contact_steps.csv              one row per STEP with P0/P1 state and the steering mask
  manifest.json                  route, profile hashes, prepared state, outcome

The synthetic profile is written only into the isolated prefix profile; the prefix
profile is backed up before the run and restored by hash afterwards.

Usage:
  fun_duel_run.py --name RUN [--ram-booster 1 --ram-tick 500] [--max-steps 240]
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import importlib.util
import json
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

from analysis.qa_harness.fun_ctf_route_driver import (  # noqa: E402
    DOWN,
    LEFT,
    RIGHT,
    STEP_TICKS,
    UP,
    drive_mask,
    heading_error,
    purge_frames,
    read_latest_telemetry,
    wait_paused,
)
from analysis.qa_harness.interactive import write_step_cmd_atomic  # noqa: E402

RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
PROFILE = ROOT / "analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini"
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
UNSET_ENV = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")
EXE = ROOT / "original/asphalt-duell/AsphaltDuell.exe"
EXE_SHA = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT_SHA = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
POSE_ROW = struct.Struct("<II5diiiI")

# Menu route, world 41 two-driver Deathmatch. Coordinates come from the native Fun
# smoke (multiplayer, split screen, Fun options, mode radio y=96) and the local-players
# scenario (per-driver vehicle selector, championship menu, next player at (55,440)).
# Times are absolute seconds from runner start, spaced about 4 s apart.
ROUTE = [
    (35, 320, 240),  # intro skip
    (48, 82, 155),   # multiplayer entry
    (61, 78, 399),   # entry Ok -> split screen
    (66, 531, 411),  # split-screen Ok
    (68, 444, 449),  # Fun options
    (72, 319, 96),   # Deathmatch radio (mode y=96)
    (76, 245, 302),  # Fun options Ok -> vehicle selector (participant 0)
    (80, 439, 432),  # championship menu (participant 0)
    (84, 55, 440),   # next -> vehicle selector (participant 1)
    (90, 439, 432),  # championship menu (participant 1); 87 s was too early in one run
    (96, 55, 440),   # next -> course selector
    (102, 443, 449),  # start race
]
SEED = {"drivers": [["Alpha", 0], ["Bravo", 4]], "players": [0, 1, -1, -1]}
CONTACT_RADIUS = 3.0  # units; shim records pairs closer than this


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_seeded_profile() -> bytes:
    scripts = str(ROOT / "analysis/scripts")
    if scripts not in sys.path:
        sys.path.insert(0, scripts)  # the scenario module imports its sibling helpers
    spec = importlib.util.spec_from_file_location(
        "mcr_frontend_scenario", ROOT / "analysis/scripts/mcr-frontend-scenario.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.seeded_profile(SEED)


def latest_pose(path: Path, participant: int) -> tuple[int, float, float, int, int, int] | None:
    """Return (tick, x, y, health, source, active) of the newest row for one participant."""
    if not path.is_file():
        return None
    size = POSE_ROW.size
    with path.open("rb") as stream:
        stream.seek(0, os.SEEK_END)
        end = stream.tell()
        pos = end - (end % size)
        while pos >= size:
            pos -= size
            stream.seek(pos)
            tick, who, x, y, _z, _fx, _fy, health, _score, source, active = POSE_ROW.unpack(stream.read(size))
            if who == participant:
                return tick, x, y, health, source, active
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", required=True)
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--max-steps", type=int, default=240)
    ap.add_argument("--max-tick", type=int, default=3000)
    ap.add_argument("--timeout", type=int, default=900)
    ap.add_argument("--ram-booster", type=int, default=None,
                    help="prepared state: participant whose +0xb08 source flag is set")
    ap.add_argument("--ram-tick", type=int, default=500)
    ap.add_argument("--capture-at", type=int, action="append", default=[],
                    help="runner root-window capture at this second (route diagnosis)")
    ap.add_argument("--diagnose", action="store_true",
                    help="run the menu route and captures only; no pause or steering")
    ap.add_argument("--start-timeout", type=int, default=300,
                    help="seconds to wait for the first pause before failing")
    args = ap.parse_args()

    for path in (EXE, ROOT / "extracted/asphalt-duell/datfile.dat"):
        if not path.is_file():
            raise SystemExit(f"missing local canonical file: {path}")
    if sha256(EXE) != EXE_SHA:
        raise SystemExit("AsphaltDuell.exe is not the pinned reference")
    if sha256(ROOT / "extracted/asphalt-duell/datfile.dat") != DAT_SHA:
        raise SystemExit("datfile.dat is not the canonical reference")

    session = RUN_ROOT / args.name
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)

    prepared = []
    config_lines = [
        "MODE=interactive", "FUN_TRACE=1", "FUN_DUEL_POSE_TRACE=1", "FUN_COLLISION_TRACE=1",
        "ALLOW_FALSE_START=1", "CAPTURE_EVERY=0", "RENDER_STRIDE=1000000000",
        f"MAX_SIM_TICKS={args.max_tick}", "MAX_TOTAL_STEPS=9000", "EXIT_ON_DONE=1",
        "PAUSE_AT_START=1",
    ]
    if args.ram_booster is not None:
        config_lines += [f"FUN_PREPARE_RAM_BOOSTER={args.ram_booster}",
                         f"FUN_PREPARE_RAM_TICK={args.ram_tick}"]
        prepared.append({"kind": "ram_booster_source_flag", "participant": args.ram_booster,
                         "tick_at_or_after": args.ram_tick, "field": "+0xb08 = 1",
                         "label": "prepared state (not observed in the original)"})
    config = session / "interactive-config.txt"
    config.write_text("\n".join(config_lines) + "\n", encoding="ascii")

    backup = session / "profile-before.ini"
    before_hash = sha256(PROFILE) if PROFILE.is_file() else None
    if PROFILE.is_file():
        shutil.copy2(PROFILE, backup)
    PROFILE.parent.mkdir(parents=True, exist_ok=True)
    PROFILE.write_bytes(load_seeded_profile())
    seeded_hash = sha256(PROFILE)

    env = {k: v for k, v in os.environ.items() if k not in UNSET_ENV}
    last_click = ROUTE[-1][0]
    env["MCR03_TIMEOUT_SECONDS"] = str(args.timeout)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(last_click + 5)
    cmd = ["bash", str(RUNNER), "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io)]
    for sec, x, y in ROUTE:
        cmd += ["--click-after", str(sec), str(x), str(y)]
    for sec in args.capture_at:
        cmd += ["--capture-at", str(sec)]
    cmd.append(args.iso)

    manifest = {
        "run": args.name,
        "route": [list(step) for step in ROUTE],
        "seed_profile": SEED,
        "seeded_profile_sha256": seeded_hash,
        "profile_before_sha256": before_hash,
        "exe_sha256": EXE_SHA,
        "dat_sha256": DAT_SHA,
        "shim_dll_sha256": sha256(ROOT / "analysis/raw/qa-harness/bin/dinput.dll"),
        "prepared_state": prepared,
        "input": "participant 0 only; participant 1 receives no input",
        "status": "running",
    }
    steps_csv = (session / "contact_steps.csv").open("w", newline="", encoding="utf-8")
    writer = csv.writer(steps_csv)
    writer.writerow(["step", "tick", "p0_x", "p0_y", "p0_fx", "p0_fy", "p0_speed", "p1_x", "p1_y",
                     "p1_health", "p1_source", "p1_active", "p0_health", "distance", "mask"])
    out = (session / "runner_stdout.log").open("w", encoding="utf-8")
    err = (session / "runner_stderr.log").open("w", encoding="utf-8")
    proc = None
    seq = 0
    turning = False
    start = time.time()
    try:
        proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=out, stderr=err, start_new_session=True)
        if args.diagnose:
            proc.wait(timeout=args.timeout + 60)
            manifest["runner_exit"] = proc.returncode
            manifest["status"] = "diagnose"
            return 0
        state = wait_paused(qa_io, 0, args.start_timeout, proc)
        if state.get("STATE") != "PAUSED":
            raise RuntimeError(f"no pause at start: {state}")
        p1 = latest_pose(qa_io / "fun_duel_pose.bin", 1)
        if p1 is None:
            raise RuntimeError("no participant 1 pose rows: two participants were not started")
        purge_frames(qa_io)
        initial_p1_health = p1[3]
        contact_tick = None
        for step in range(args.max_steps):
            rec = read_latest_telemetry(qa_io / "telemetry.bin")
            p1 = latest_pose(qa_io / "fun_duel_pose.bin", 1)
            p0 = latest_pose(qa_io / "fun_duel_pose.bin", 0)
            if p1 is None or p0 is None:
                raise RuntimeError("pose trace lost a participant")
            target = (p1[1], p1[2])
            error = heading_error(rec, target)
            distance = ((rec.pos_x - target[0]) ** 2 + (rec.pos_y - target[1]) ** 2) ** 0.5
            mask, turning = drive_mask(error, turning)
            writer.writerow([step, p0[0], f"{rec.pos_x:.6f}", f"{rec.pos_y:.6f}", f"{rec.fwd_x:.6f}",
                             f"{rec.fwd_y:.6f}", f"{rec.speed:.6f}", f"{p1[1]:.6f}", f"{p1[2]:.6f}",
                             p1[3], p1[4], p1[5], p0[3], f"{distance:.6f}", mask])
            steps_csv.flush()
            if p1[3] != initial_p1_health and contact_tick is None:
                contact_tick = p1[0]
            if contact_tick is not None and p0[0] >= contact_tick + 60:
                break
            seq += 1
            write_step_cmd_atomic(qa_io, seq, "STEP", ticks=STEP_TICKS, mask=mask)
            state = wait_paused(qa_io, seq, 20, proc)
            if state.get("STATE") != "PAUSED":
                raise RuntimeError(f"run ended while driving: {state}")
            purge_frames(qa_io)
        seq += 1
        write_step_cmd_atomic(qa_io, seq, "STOP")
        proc.wait(timeout=120)
        manifest["runner_exit"] = proc.returncode
        manifest["contact_tick"] = contact_tick
        manifest["initial_p1_health"] = initial_p1_health
        p1 = latest_pose(qa_io / "fun_duel_pose.bin", 1)
        p0 = latest_pose(qa_io / "fun_duel_pose.bin", 0)
        manifest["final_pose"] = {"p0": p0, "p1": p1}
        manifest["status"] = "contact" if contact_tick is not None else "no_contact"
    except (RuntimeError, TimeoutError, subprocess.SubprocessError) as error:
        manifest["status"] = "error"
        manifest["error"] = str(error)
        raise
    finally:
        if proc is not None and proc.poll() is None:
            try:
                os.killpg(proc.pid, signal.SIGTERM)
                proc.wait(timeout=10)
            except Exception:
                pass
        steps_csv.close()
        out.close()
        err.close()
        purge_frames(qa_io)
        for sub in ("frames", "frames_full"):
            shutil.rmtree(qa_io / sub, ignore_errors=True)
        if backup.exists():
            shutil.copy2(backup, PROFILE)
        elif PROFILE.exists():
            PROFILE.unlink()
        manifest["profile_restored_sha256"] = sha256(PROFILE) if PROFILE.is_file() else None
        manifest["profile_restored"] = manifest["profile_restored_sha256"] == before_hash
        manifest["seconds"] = round(time.time() - start, 1)
        shim_log = qa_io / "shim.log"
        manifest["hooks_verified"] = shim_log.is_file() and (
            "verified QA hooks on canonical AsphaltDuell.exe" in shim_log.read_text(errors="replace"))
        collision = qa_io / "fun_collision_calls.bin"
        manifest["collision_rows"] = (collision.stat().st_size // (16 + 4 * 0x418)) if collision.is_file() else 0
        (session / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({k: manifest.get(k) for k in ("run", "status", "contact_tick", "final_pose",
                                                         "collision_rows", "hooks_verified",
                                                         "profile_restored")}, indent=2))
    return 0 if manifest["status"] == "contact" else 1


if __name__ == "__main__":
    sys.exit(main())
