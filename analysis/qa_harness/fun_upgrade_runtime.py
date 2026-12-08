#!/usr/bin/env python3
"""Original purchased-upgrade runtime run for FUN_0040d440 parity (MCR-13 QA aid).

Drives the canonical AsphaltDuell.exe on the isolated headless Wine runner through
the Capture-the-Flag menu route of fun_ctf_route_driver.py, inserting the original
garage steps between the vehicle selector and the course selector:

  vehicle selector  -> '>' (528,368) once per model step
  championship menu -> garage (170,441)
  garage            -> motor (203,193) x MOTOR, tire (184,106) x TIRES,
                       armor (330,97) x ARMOR  (each click buys the next level)
  garage            -> back (596,456) to the championship menu
  championship menu -> course selector (55,440) -> start

The run is a batch run and stops at tick MAX_TICK. By default it has no driving
input; `--p0-key START:END:0xMASK` (repeatable, shim KEY) scripts participant 0. FUN_UPGRADE_TRACE=1 makes the shim write fun_upgrade_car.bin, the car
bytes 0x700..0xb0f at the coordinator's post-update tick 504: solver output, top,
drag, roll, acceleration, divisor, health, nominal speed and armor level.

The levels are purchased by the original game, not written by the shim, so the
run is a purchased-upgrade run. The model is also chosen by the original selector.
The run uses the Wine prefix profile; that file is backed up before the run and
restored afterwards.

Usage:
  fun_upgrade_runtime.py --name RUN_DIR --model 0 --motor 1 --tires 1 --armor 1

Outputs stay under the ignored analysis/raw/qa-harness/<RUN_DIR>/. Labels: this is
a purchased-state run; the route itself is observed, the car values are observed,
and the native comparison is in upgrade_runtime_compare.py.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
PROFILE = ROOT / "analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini"
UNSET_ENV = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")
CAR_BASE = 0x700
CAR_LEN = 0x410
MAX_LEVEL = 5


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


# Garage special slot (MCR-13, FRONTEND-GARAGE-ROUTES.md): the Special tab sits at
# (572,357); list cell N (1-based) at x = 54 + 66 * (N - 1), y = 402. Cell 1 is
# Ram-Booster, cell 2 Active armor, cell 3 Jumpjets, cell 4 Nitro. The Special slot
# holds one item with no level bar, so an installed item reads level 1.
GARAGE_SPECIAL_TAB = (572, 357)
SPECIAL_NAMES = {1: "Ram-Booster", 2: "Active armor", 3: "Jumpjets", 4: "Nitro"}


def special_cell_xy(cell: int) -> tuple[int, int]:
    return (54 + 66 * (cell - 1), 402)


def build_clicks(model: int, motor: int, tires: int, armor: int, gap: int = 3,
                 special: int = 0) -> list[tuple[int, int, int]]:
    """Absolute-second click schedule. Prefix and course clicks follow route_clicks()."""
    if not 0 <= model <= 7:
        raise ValueError("model must be 0..7")
    for name, level in (("motor", motor), ("tires", tires), ("armor", armor)):
        if not 0 <= level <= MAX_LEVEL:
            raise ValueError(f"{name} level must be 0..{MAX_LEVEL}")
    if special not in (0, *SPECIAL_NAMES):
        raise ValueError("special must be 0 (none) or a cell 1..4")
    clicks: list[tuple[int, int, int]] = [
        (35, 320, 240), (48, 80, 154), (61, 80, 398), (66, 531, 411), (68, 444, 449),
        (72, 199, 225), (73, 555, 259), (74, 430, 212), (77, 320, 126), (78, 245, 299),
    ]
    # (73, 555, 259) selects the Fun options' high money setting (fun_money_high in
    # frontend-parity-versus-fun.json). Without it the garage has 200 credits and
    # the purchases fail with "Not enough money!" (observed in control run 1).
    t = 80
    for _ in range(model):  # vehicle selector: next car
        clicks.append((t, 528, 368))
        t += 3
    t += 2
    clicks.append((t, 439, 432))  # championship menu
    t += 3
    clicks.append((t, 170, 441))  # garage
    t += 3
    for count, (x, y) in ((motor, (203, 193)), (tires, (184, 106)), (armor, (330, 97))):
        for _ in range(count):
            clicks.append((t, x, y))
            t += gap
    if special:
        clicks.append((t, *GARAGE_SPECIAL_TAB))  # Special tab
        t += gap
        clicks.append((t, *special_cell_xy(special)))  # install the special (one purchase)
        t += gap
    clicks.append((t, 596, 456))  # back to the championship menu
    t += 3
    clicks.append((t, 55, 440))  # course selector
    t += 4
    clicks.append((t, 443, 449))  # start race
    return clicks


def build_time_trial_clicks(model: int, gap: int = 4) -> list[tuple[int, int, int]]:
    """Time Trial setup with zero purchased levels (no garage path in Time Trial).

    Route from frontend-time-trial-cycles.json: intro skip, Player, driver picker,
    single-player setup with choice 2 (Time Trial), vehicle selector with the
    next-car button (530,373) once per model step, then course 0 and start.
    """
    if not 0 <= model <= 7:
        raise ValueError("model must be 0..7")
    clicks: list[tuple[int, int, int]] = [(35, 320, 240), (48, 80, 110), (61, 95, 398),
                                          (68, 530, 410), (72, 440, 449)]
    t = 72
    for _ in range(model):
        t += gap
        clicks.append((t, 530, 373))
    t += gap
    clicks.append((t, 440, 431))  # course selector (course 0)
    t += gap
    clicks.append((t, 443, 449))  # start race
    return clicks


def decode_upgrade_special(data: bytes) -> dict:
    """fun_upgrade_special.bin: bytes 0xb00..0xb8f of car 0 at tick 504 (research)."""
    if len(data) != 0x90:
        raise ValueError(f"fun_upgrade_special.bin has {len(data)} bytes, expected 144")
    return {
        "ram_booster_b08": data[0xb08 - 0xb00],
        "active_armor_b09": data[0xb09 - 0xb00],
        "protection_b8c": data[0xb8c - 0xb00],
        "raw_b00_b8f_sha256": hashlib.sha256(data).hexdigest(),
    }


def decode_upgrade_car(data: bytes) -> dict:
    if len(data) != CAR_LEN:
        raise ValueError(f"fun_upgrade_car.bin has {len(data)} bytes, expected {CAR_LEN}")

    def at(offset: int, fmt: str):
        size = struct.calcsize(fmt)
        pos = offset - CAR_BASE
        return struct.unpack_from("<" + fmt, data, pos)[0]

    return {
        "solver_double_730": at(0x730, "d"),
        "top_speed_848": at(0x848, "d"),
        "drag_850": at(0x850, "d"),
        "roll_858": at(0x858, "d"),
        "shape_860": at(0x860, "d"),
        "accel_868_bits": at(0x868, "I"),
        "accel_868": at(0x868, "f"),
        "divisor_8b8": at(0x8b8, "i"),
        "max_health_904": at(0x904, "i"),
        "health_908": at(0x908, "i"),
        "nominal_aa8_bits": at(0xAA8, "I"),
        "nominal_aa8": at(0xAA8, "f"),
        "armor_level_ac0": at(0xAC0, "i"),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", required=True)
    ap.add_argument("--model", type=int, default=0)
    ap.add_argument("--motor", type=int, default=0)
    ap.add_argument("--tires", type=int, default=0)
    ap.add_argument("--armor", type=int, default=0)
    ap.add_argument("--max-tick", type=int, default=520)
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--timeout", type=int, default=420)
    ap.add_argument("--gap", type=int, default=3,
                    help="seconds between garage purchase clicks (default 3)")
    ap.add_argument("--time-trial", action="store_true",
                    help="Time Trial route with zero levels (no garage in Time Trial)")
    ap.add_argument("--special", type=int, default=0, choices=(0, 1, 2, 3, 4),
                    help="install garage special cell N (1 Ram-Booster, 2 Active armor, "
                         "3 Jumpjets, 4 Nitro); default 0 = none")
    ap.add_argument("--p0-key", action="append", default=[], metavar="START:END:0xMASK",
                    help="driving input span for participant 0 in sim ticks (shim KEY; "
                         "0x01 throttle). Default: none (batch run, no driving)")
    args = ap.parse_args()
    for spec in args.p0_key:
        parts = spec.split(":")
        if len(parts) != 3 or not all(p.strip() for p in parts):
            raise SystemExit(f"--p0-key must be START:END:0xMASK, got {spec!r}")
        if int(parts[1], 0) > args.max_tick:
            raise SystemExit("--p0-key END must not exceed --max-tick")
    if args.time_trial and (args.motor or args.tires or args.armor):
        raise SystemExit("--time-trial has no garage: levels must be 0/0/0")

    session = RUN_ROOT / args.name
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)
    config = session / "config.txt"
    key_lines = "".join(f"KEY={spec}\n" for spec in args.p0_key)
    config.write_text(
        "MODE=batch\nMAX_TOTAL_STEPS=8000\nEXIT_ON_DONE=1\nRENDER_STRIDE=1000000000\n"
        "CAPTURE_EVERY=0\nALLOW_FALSE_START=1\nFUN_TRACE=1\nFUN_UPGRADE_TRACE=1\n"
        f"MAX_SIM_TICKS={args.max_tick}\n" + key_lines,
        encoding="ascii",
    )
    if args.time_trial:
        clicks = build_time_trial_clicks(args.model, max(args.gap, 4))
    else:
        clicks = build_clicks(args.model, args.motor, args.tires, args.armor, args.gap,
                              args.special)
    start_sec = clicks[-1][0]
    env = {k: v for k, v in os.environ.items() if k not in UNSET_ENV}
    env["MCR03_TIMEOUT_SECONDS"] = str(max(args.timeout, start_sec + 120))
    # The runner requires screen capture when the trailer is skipped (same as
    # mcr_qa_harness.capture_original_run); the delay lands after the start click.
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(start_sec + 8)

    backup = session / "profile-before.ini"
    before_hash = sha256(PROFILE) if PROFILE.is_file() else None
    if PROFILE.is_file():
        shutil.copy2(PROFILE, backup)
    cmd = ["bash", str(RUNNER), "--skip-trailer-after", "60",
           "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io)]
    for sec, x, y in clicks:
        cmd += ["--click-after", str(sec), str(x), str(y)]
    cmd.append(args.iso)

    manifest = {
        "run": args.name,
        "requested": {"model": args.model, "motor": args.motor,
                      "tires": args.tires, "armor": args.armor,
                      "special_cell": args.special,
                      "special": SPECIAL_NAMES.get(args.special)},
        "max_tick": args.max_tick,
        "p0_keys": list(args.p0_key),
        "garage_click_gap_s": args.gap,
        "clicks": clicks,
        "profile_sha_before": before_hash,
        "shim_dll_sha256": sha256(ROOT / "analysis/raw/qa-harness/bin/dinput.dll"),
        "exe_sha256": sha256(ROOT / "original/asphalt-duell/AsphaltDuell.exe"),
        "mode": "time_trial" if args.time_trial else "ctf_garage",
        "status": "running",
    }
    started = time.time()
    try:
        proc = subprocess.run(cmd, cwd=str(ROOT), env=env, text=True,
                              capture_output=True, check=False,
                              timeout=int(env["MCR03_TIMEOUT_SECONDS"]) + 90)
        (session / "runner_stdout.log").write_text(proc.stdout, encoding="utf-8")
        (session / "runner_stderr.log").write_text(proc.stderr, encoding="utf-8")
        manifest["runner_exit"] = proc.returncode
    finally:
        if backup.exists():
            shutil.copy2(backup, PROFILE)
            manifest["profile_restored_sha"] = sha256(PROFILE)
    manifest["seconds"] = round(time.time() - started, 1)

    shim_log = qa_io / "shim.log"
    log_text = shim_log.read_text(encoding="utf-8", errors="replace") if shim_log.is_file() else ""
    manifest["hooks_verified"] = "verified QA hooks on canonical AsphaltDuell.exe" in log_text
    car = qa_io / "fun_upgrade_car.bin"
    if car.is_file():
        manifest["observed"] = decode_upgrade_car(car.read_bytes())
        manifest["upgrade_car_sha256"] = sha256(car)
    special = qa_io / "fun_upgrade_special.bin"
    if special.is_file():
        manifest["observed_special"] = decode_upgrade_special(special.read_bytes())
        manifest["upgrade_special_sha256"] = sha256(special)
    manifest["status"] = "captured" if "observed" in manifest else "no_snapshot"
    # Keep the run compact: drop frame directories and large traces not used here.
    for sub in ("frames", "frames_full"):
        shutil.rmtree(qa_io / sub, ignore_errors=True)
    (session / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: manifest.get(k) for k in
                      ("run", "requested", "runner_exit", "hooks_verified", "status", "observed",
                       "observed_special")},
                     indent=2))
    return 0 if manifest["status"] == "captured" else 1


if __name__ == "__main__":
    sys.exit(main())
