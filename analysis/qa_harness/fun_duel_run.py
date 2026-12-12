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
# The same clicks as ROUTE with the screen before each click (plan_route names).
ROUTE_SCREENS = [
    (35, 320, 240, "@visible"),
    (48, 82, 155, "main_menu"),
    (61, 78, 399, "mp_entry"),
    (66, 531, 411, "split_screen"),
    (68, 444, 449, "split_screen_fun"),
    (72, 319, 96, "fun_options"),
    (76, 245, 302, "fun_options_dm"),
    (80, 439, 432, "p0_sel_m0"),
    (84, 55, 440, "p0_champ"),
    (90, 439, 432, "p1_sel_m0"),
    (96, 55, 440, "p1_champ"),
    (102, 443, 449, "course_selector"),
]
# The shim presents one keyboard state to the game, so every local driver reads the
# same arrows unless its own binding differs. Seeding Bravo (driver 1) with W/A/S/D,
# Z (front 1) and X (rear) keeps participant 1 off the keys the shim sends. Earlier
# runs without this seed moved participant 1 in lockstep with participant 0.
# Binding slots: 0 right, 1 up, 2 left, 3 down, 4 front 1, 8 rear (DIK codes).
P1_ISOLATED_BINDINGS = [[1, 0, 0x20], [1, 1, 0x11], [1, 2, 0x1E], [1, 3, 0x1F],
                        [1, 4, 0x2C], [1, 8, 0x2D]]
SEED = {"drivers": [["Alpha", 0], ["Bravo", 4]], "players": [0, 1, -1, -1],
        "bindings": P1_ISOLATED_BINDINGS}
CONTACT_RADIUS = 3.0  # units; shim records pairs closer than this
# Three-driver seed (THREE-DRIVER-ROUTE.md): Charlie is driver 2 with the I/J/K/L steering,
# U front 1 and O rear (DIK 0x17 up, 0x24 left, 0x25 down, 0x26 right, 0x16, 0x18). Inferred:
# the codes are free in the shim's key map, and no route rebinds keys.
DRIVER2_BINDINGS = [[2, 0, 0x26], [2, 1, 0x17], [2, 2, 0x24], [2, 3, 0x25], [2, 4, 0x16], [2, 8, 0x18]]
SEED3 = {"drivers": [["Alpha", 0], ["Bravo", 4], ["Charlie", 8]], "players": [0, 1, 2, -1],
         "bindings": P1_ISOLATED_BINDINGS + DRIVER2_BINDINGS}

# Garage list cells (FRONTEND-GARAGE-ROUTES.md; frontend-parity-garage.json clicks).
# Weapons tab is the entry tab; the Defense tab is at (460,358). Cell N sits at
# x = 54 + 66 * (N - 1), y = 402. Internal weapon IDs follow the parity matrix.
WEAPON_CELLS = {1: ("Laser", 4), 2: ("Standard machinegun", 0), 3: ("Missile", 3),
                4: ("Plasma", 2), 5: ("Disruptor", 8), 6: ("EMP-Missile", 6),
                7: ("Swarmer", 5), 8: ("Homing", 1), 9: ("Quantumtorpedo", 7)}
DEFENSE_CELLS = {1: "Standard mine", 2: "Oil", 3: "Glue", 4: "EMP-Mine", 5: "Clustermine"}
# Garage Special tab and list cells (fun_upgrade_runtime.py): cell 1 Ram-Booster, 2 Active armor.
SPECIAL_CELLS = {1: "Ram-Booster", 2: "Active armor", 3: "Jumpjets", 4: "Nitro"}
GARAGE_SPECIAL_TAB = (572, 357)
GARAGE_BACK = (596, 456)
GARAGE_DEFENSE_TAB = (460, 358)
MONEY_HIGH = (73, 555, 259)  # Fun options high money (as fun_upgrade_runtime.py)
FIRE_BITS = {"front1": 0x40, "rear": 0x80}  # STEP mask bits (shim key mapping)


def cell_xy(cell: int) -> tuple[int, int]:
    return (54 + 66 * (cell - 1), 402)


def garage_visit(buy: str, gap: int, t: int, who: int = 0
                 ) -> tuple[list[tuple[float, int, int, str]], int]:
    """One garage visit from a championship menu: garage, purchase cell(s), back.

    `t` is the time of the garage click and `who` the participant (names the screens).
    Returns the clicks as (time, x, y, screen-before) and the time after the return to
    the championship menu (one gap after the Back click).
    """
    kind, _, number = buy.partition(":")
    if not number.isdigit():
        raise ValueError("buy must be weapon:N, defense:N, special:N or none")
    cell = int(number)
    steps: list[tuple[float, int, int, str]] = [(t, 170, 441, f"p{who}_champ")]  # garage
    t += gap
    if kind == "special":
        if cell not in SPECIAL_CELLS:
            raise ValueError("special cell must be 1..4")
        steps.append((t, *GARAGE_SPECIAL_TAB, f"p{who}_garage_weapons"))
        t += gap
        steps.append((t, *cell_xy(cell), f"p{who}_garage_special"))
    elif kind == "weapon":
        if cell not in WEAPON_CELLS:
            raise ValueError("weapon cell must be 1..9")
        steps.append((t, *cell_xy(cell), f"p{who}_garage_weapons"))
    elif kind == "defense":
        if cell not in DEFENSE_CELLS:
            raise ValueError("defense cell must be 1..5")
        steps.append((t, *GARAGE_DEFENSE_TAB, f"p{who}_garage_weapons"))
        t += gap
        steps.append((t, *cell_xy(cell), f"p{who}_garage_defense"))
    else:
        raise ValueError("buy must be weapon:N, defense:N, special:N or none")
    t += gap
    steps.append((t, *GARAGE_BACK, f"p{who}_garage_bought"))  # championship menu
    t += gap
    return steps, t


def plan_route(buy: str | None, gap: float,
               model: int = 0, drivers: int = 2,
               buy1: str | None = None, model1: int = 0,
               buy2: str | None = None, model2: int = 0,
               world: int = 41, selector_gap: int = 3,
               ) -> list[tuple[float, int, int, str]]:
    """Menu route as (time, x, y, screen-before) for each click (MCR-13 round 11).

    The screen name is the screen shown before the click: `@visible` (the intro), `main_menu`,
    `p<d>_sel_m<j>` (driver d's vehicle selector after j '>' steps), `p<d>_champ` and
    `p<d>_champ_bought` (championship menu before and after a garage visit), and the garage
    screens `p<d>_garage_weapons`, `_special`, `_defense` and `_bought`. The names are the keys of
    the readiness-gate references (fun_gate_refs.py), so the same screen has the same name in
    every route variant. `build_route` returns the same clicks without the names.
    """
    if drivers not in (2, 3):
        raise ValueError("drivers must be 2 or 3")
    if not 41 <= world <= 51:
        raise ValueError("world must be 41..51 (Fun tracks)")
    if buy is None and buy1 is None and buy2 is None and drivers == 2 and model1 == 0 and world == 41:
        return list(ROUTE_SCREENS)
    gap = int(gap)  # the runner accepts integer click times only
    if selector_gap < 1:
        raise ValueError("selector gap must be positive")
    if gap < 1:
        raise ValueError("gap must be at least 1 second")
    if not 0 <= model <= 7:
        raise ValueError("model must be 0..7")
    if not 0 <= model1 <= 7:
        raise ValueError("model1 must be 0..7")
    if not 0 <= model2 <= 7:
        raise ValueError("model2 must be 0..7")
    if buy2 is not None and drivers != 3:
        raise ValueError("buy2 needs drivers=3")
    head = [step for step in ROUTE_SCREENS if step[0] <= 72]
    head.append((73, *MONEY_HIGH[1:], "fun_options_dm"))
    t = 76
    tail: list[tuple[float, int, int, str]] = [(t, 245, 302, "fun_options_money")]  # Ok -> P0 selector
    for j in range(model):  # P0 vehicle selector: next car ('>'), as fun_upgrade_runtime.py
        t += selector_gap
        tail.append((t, 528, 368, f"p0_sel_m{j}"))
    t += gap
    tail.append((t, 439, 432, f"p0_sel_m{model}"))  # P0 championship menu (Buy car)
    t += gap
    champ = "p0_champ"
    if buy is not None and buy != "none":
        steps, t = garage_visit(buy, gap, t, 0)  # P0 purchase; 'none' is the control route
        tail.extend(steps)
        champ = "p0_champ_bought"
    for driver in range(1, drivers):
        tail.append((t, 55, 440, champ))  # previous Start -> participant `driver` vehicle selector
        model_d = {1: model1, 2: model2}[driver]
        buy_d = {1: buy1, 2: buy2}[driver]
        for j in range(model_d):  # participant selector: next car ('>'), before Buy car
            t += selector_gap
            tail.append((t, 528, 368, f"p{driver}_sel_m{j}"))
        t += gap
        tail.append((t, 439, 432, f"p{driver}_sel_m{model_d}"))  # championship menu (Buy car)
        t += gap
        champ = f"p{driver}_champ"
        if buy_d is not None and buy_d != "none":
            steps, t = garage_visit(buy_d, gap, t, driver)  # participant purchase
            tail.extend(steps)
            champ = f"p{driver}_champ_bought"
    tail.append((t, 55, 440, champ))  # last Start -> course selector
    t += gap
    # Course selector: '>' (510,239) once per world step above 41, 2 s apart (fun_ctf_route_driver.py).
    # Only world 41 has a gate reference for its selector screen; other worlds keep the fixed time.
    for _ in range(world - 41):
        tail.append((t, 510, 239, "course_selector_arrow"))
        t += 2
    tail.append((t, 443, 449, "course_selector" if world == 41 else "course_selector_w"))  # start race
    return head + tail


def build_route(buy: str | None, gap: float,
                model: int = 0, drivers: int = 2,
                buy1: str | None = None, model1: int = 0,
                buy2: str | None = None, model2: int = 0,
                world: int = 41) -> list[tuple[float, int, int]]:
    """Menu route. Without a purchase this is the MCR-13 two-driver route unchanged.

    With a purchase (buy = 'weapon:N', 'defense:N' or 'special:N') the Fun options money is
    set high (frontend route: the default garage has 200 credits) and P0 opens the garage
    from its championship menu, buys the cell, returns to the championship menu and
    continues to participant 1 as before. Times are seconds from runner start.

    `model` (0..7) steps P0's vehicle selector with '>' that many times before
    'Buy car'. The default Micro (model 0) cannot mount weapon 6 (EMP-Missile), so
    the EMP route needs model 4, 5 or 6 (frontend_vehicle_tables.hpp).

    `drivers` (2 or 3) sets the number of local drivers. Each driver after P0 takes the
    same clicks as P1: Start on the previous championship menu opens the next vehicle
    selector, then Buy car. Driver 2 (the third driver) is inferred from the graph and the
    four-player Versus route (THREE-DRIVER-ROUTE.md). `buy1` (same grammar) adds a garage
    visit for participant 1 from its championship menu; `buy2` and `model2` do the same for
    driver 2 (three drivers only).

    `model1` (0..7, default 0) steps participant 1's vehicle selector with '>' before its
    'Buy car'. The Micro (model 0) has no Special slot (FRONTEND-GARAGE-ROUTES.md, "Slots per
    model"), so a garage Active armor or Ram-Booster for participant 1 needs model 1..7; the
    garage then answers "Not available for this car!" and nothing is bought. With model1 = 0
    the route is the same as before.
    """
    return [(t, x, y) for t, x, y, _ in plan_route(buy, gap, model, drivers, buy1, model1,
                                                    buy2, model2, world)]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse_p1_span(spec: str) -> tuple[int, int, int]:
    """Parse START:END:0xMASK (sim ticks, QA_KEY_* bits) for the shim P1KEY key."""
    parts = spec.split(":")
    if len(parts) != 3:
        raise ValueError(f"--p1-key must be START:END:0xMASK, got {spec!r}")
    start, end = int(parts[0]), int(parts[1])
    mask = int(parts[2], 0)
    if not (0 <= start < end) or not (0 <= mask <= 0xFF):
        raise ValueError(f"invalid --p1-key span {spec!r}")
    return start, end, mask


def load_seeded_profile(seed: dict = SEED) -> bytes:
    scripts = str(ROOT / "analysis/scripts")
    if scripts not in sys.path:
        sys.path.insert(0, scripts)  # the scenario module imports its sibling helpers
    spec = importlib.util.spec_from_file_location(
        "mcr_frontend_scenario", ROOT / "analysis/scripts/mcr-frontend-scenario.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.seeded_profile(seed)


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
    ap.add_argument("--buy", default=None,
                    help="P0 garage purchase: weapon:N (list cell 1..9) or defense:N (1..4)")
    ap.add_argument("--p1-key", action="append", default=[], metavar="START:END:0xMASK",
                    help="scripted driver 1 input span in sim ticks (shim P1KEY with "
                         "FUN_P1_INPUT_SCRIPT=1); repeatable. Default: driver 1 parked")
    ap.add_argument("--gap", type=int, default=6,
                    help="seconds between menu clicks after a purchase (default 6)")
    ap.add_argument("--attack", choices=("none", "front1", "rear"), default="none",
                    help="P0 key pulses once P1 is within --fire-range and aligned")
    ap.add_argument("--fire-range", type=float, default=25.0, help="units")
    ap.add_argument("--fire-min", type=float, default=10.0,
                    help="units; closer than this P0 reverses to open the standoff")
    ap.add_argument("--fire-tol", type=float, default=0.08, help="heading error, radians")
    ap.add_argument("--max-pulses", type=int, default=1)
    ap.add_argument("--pulse-every", type=int, default=6, help="steps between pulses")
    ap.add_argument("--post-ticks", type=int, default=600,
                    help="ticks to keep stepping after the last pulse or the hit")
    args = ap.parse_args()
    if args.attack != "none" and args.buy is None:
        raise SystemExit("--attack needs a --buy purchase for P0")
    route = build_route(args.buy, args.gap)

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
    if args.buy is not None:
        # Read-only probes for the purchase runs: both participants' EMP, health,
        # source and velocity rows, and the projectile manager per tick.
        config_lines += ["FUN_DUEL_EMP_TRACE=1", "FUN_PROJ_STATE_FROM=480",
                         f"FUN_PROJ_STATE_TRACE={args.max_tick}"]
    if args.ram_booster is not None:
        config_lines += [f"FUN_PREPARE_RAM_BOOSTER={args.ram_booster}",
                         f"FUN_PREPARE_RAM_TICK={args.ram_tick}"]
        prepared.append({"kind": "ram_booster_source_flag", "participant": args.ram_booster,
                         "tick_at_or_after": args.ram_tick, "field": "+0xb08 = 1",
                         "label": "prepared state (not observed in the original)"})
    p1_spans = [parse_p1_span(spec) for spec in args.p1_key]
    if p1_spans:
        config_lines += ["FUN_P1_INPUT_SCRIPT=1"] + [f"P1KEY={s[0]}:{s[1]}:{s[2]:#x}" for s in p1_spans]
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
    last_click = route[-1][0]
    env["MCR03_TIMEOUT_SECONDS"] = str(args.timeout)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(last_click + 5)
    cmd = ["bash", str(RUNNER), "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io)]
    for sec, x, y in route:
        cmd += ["--click-after", str(sec), str(x), str(y)]
    for sec in args.capture_at:
        cmd += ["--capture-at", str(sec)]
    cmd.append(args.iso)

    manifest = {
        "run": args.name,
        "route": [list(step) for step in route],
        "purchase": args.buy,
        "attack": {"mode": args.attack, "fire_range": args.fire_range, "fire_min": args.fire_min,
                   "fire_tol": args.fire_tol, "max_pulses": args.max_pulses,
                   "pulse_every": args.pulse_every, "post_ticks": args.post_ticks},
        "seed_profile": SEED,
        "seeded_profile_sha256": seeded_hash,
        "profile_before_sha256": before_hash,
        "exe_sha256": EXE_SHA,
        "dat_sha256": DAT_SHA,
        "shim_dll_sha256": sha256(ROOT / "analysis/raw/qa-harness/bin/dinput.dll"),
        "prepared_state": prepared,
        "input": ("participant 0 steered or pulsed; participant 1 scripted by --p1-key spans"
                  if p1_spans else "participant 0 only; participant 1 receives no input"),
        "p1_input": {"mode": "scripted" if p1_spans else "parked",
                     "spans": [{"start_tick": s[0], "end_tick": s[1], "mask": s[2]}
                               for s in p1_spans],
                     "bindings": "W/A/S/D, Z (front 1), X (rear); see P1_ISOLATED_BINDINGS"},
        "status": "running",
    }
    steps_csv = (session / "contact_steps.csv").open("w", newline="", encoding="utf-8")
    writer = csv.writer(steps_csv)
    writer.writerow(["step", "tick", "p0_x", "p0_y", "p0_fx", "p0_fy", "p0_speed", "p1_x", "p1_y",
                     "p1_health", "p1_source", "p1_active", "p0_health", "distance", "mask",
                     "fire", "pulses", "heading_error"])
    out = (session / "runner_stdout.log").open("w", encoding="utf-8")
    err = (session / "runner_stderr.log").open("w", encoding="utf-8")
    proc = None
    seq = 0
    turning = False
    pulses = 0
    last_pulse_step = -10**9
    last_pulse_tick = None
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
            fire = 0
            if args.attack != "none":
                # Attack policy (the grid start is about 0.6 units from P1):
                #  - closer than --fire-min: reverse straight back to open the standoff;
                #  - farther than --fire-range, or misaligned: normal heading controller;
                #  - aligned inside the band: coast (no throttle) and pulse the key.
                if distance < args.fire_min:
                    # Forward arc to the right, away from P1 (which sits on the left of
                    # P0 at the grid start). Reversing ran into a barrier in a pilot.
                    mask, turning = UP | RIGHT, False
                elif distance <= args.fire_range and abs(error) <= args.fire_tol:
                    turning = False
                    mask = 0
                    if pulses < args.max_pulses and step - last_pulse_step >= args.pulse_every:
                        fire = FIRE_BITS[args.attack]
                        pulses += 1
                        last_pulse_step = step
                        last_pulse_tick = p0[0]
                else:
                    mask, turning = drive_mask(error, turning)
            else:
                mask, turning = drive_mask(error, turning)
            mask |= fire
            writer.writerow([step, p0[0], f"{rec.pos_x:.6f}", f"{rec.pos_y:.6f}", f"{rec.fwd_x:.6f}",
                             f"{rec.fwd_y:.6f}", f"{rec.speed:.6f}", f"{p1[1]:.6f}", f"{p1[2]:.6f}",
                             p1[3], p1[4], p1[5], p0[3], f"{distance:.6f}", mask, fire, pulses,
                             f"{error:.6f}"])
            steps_csv.flush()
            if p1[3] != initial_p1_health and contact_tick is None:
                contact_tick = p1[0]
            post = args.post_ticks if args.attack != "none" else 60
            if contact_tick is not None and p0[0] >= contact_tick + post:
                break
            if args.attack != "none" and last_pulse_tick is not None and pulses >= args.max_pulses \
                    and p0[0] >= last_pulse_tick + args.post_ticks:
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
        manifest["pulses"] = pulses
        manifest["last_pulse_tick"] = last_pulse_tick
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
