#!/usr/bin/env python3
"""Exercise all 33 Fun selections in three isolated local frontend processes.

Run under xvfb-run. Requires canonical DAT/font assets and the built game.
Keeps screenshots and synthetic profiles temporary unless --capture-output is
provided. The timed input and frame checks are a smoke test; they do not prove
physics or rules parity. --objective-fixture exercises flag contact and scoring
through the real collision and crossing update paths.
"""

import argparse
import importlib.util
import math
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


def load_script(filename, name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "analysis/scripts" / filename)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


smoke = load_script("mcr-native-frontend-smoke.py", "mcr_smoke")
scenario = load_script("mcr-frontend-scenario.py", "mcr_scenario")


def last_session(output):
    """Return the log text from the most recent Fun session start."""
    starts = list(re.finditer(r"fun_session=mode=", output))
    return output[starts[-1].start():] if starts else ""


# Controlled machine-gun fixture (MCR-13 round 2 and 3). The Original held KEY 500:560 (mask 0x40)
# and fired at 504, 528 and 552 (fun_proj_state.bin of mcr13-v4-mg-line-c); native tick = Original - 104.
CONTROLLED_MACHINEGUN_FIRES = ((400, 9), (424, 8), (448, 7))


def controlled_input_script(first_laser_tick, machinegun):
    """Key spans (start end mask) for --controlled-participants.

    The machine gun needs the key held across its 24-update cadence; the Laser pulls
    (two spans) would fire only at 400 and 480.
    """
    if machinegun:
        return "400 456 64\n"
    return f"{first_laser_tick} {first_laser_tick + 10} 64\n480 490 64\n"


def check_controlled_machinegun_fire(session_output):
    missing = [(tick, ammo) for tick, ammo in CONTROLLED_MACHINEGUN_FIRES
               if f"fun_qa_fire tick={tick} ammo={ammo} " not in session_output]
    if missing:
        raise RuntimeError(f"machine-gun fixture fire cadence differs from the Original: missing {missing}")


def check_controlled_combat(session_output):
    """QA fixture: two Laser pulls (ticks 400, 480) destroy participant 1,
    which is credited to the owner and respawns 120 updates later."""
    fires = re.findall(r"fun_qa_fire tick=(\d+) ammo=(\d+) projectiles=2", session_output)
    first_tick = os.environ.get("MCR_QA_FUN_FIRST_FIRE_TICK", "400")
    if [(tick, ammo) for tick, ammo in fires[:2]] != [(first_tick, "1"), ("480", "0")]:
        raise RuntimeError(f"controlled Laser pulses mismatch: {fires[:3]}")
    destroyed = re.search(r"fun_qa_participant_destroyed tick=(\d+) owner_score=1 combat_0_1=1",
                          session_output)
    if not destroyed:
        raise RuntimeError("controlled participant was not destroyed and credited to the owner")
    respawn = re.search(r"fun_qa_participant_respawn tick=(\d+) count=1", session_output)
    if not respawn or int(respawn.group(1)) - int(destroyed.group(1)) != 120:
        raise RuntimeError("controlled participant did not respawn 120 updates after destruction")


def check_controlled_rows(session_output):
    """Results must list both participants with ranks, owner first."""
    rows = [tuple(row) for row in re.findall(
        r"fun_qa_standing participant=(\d+) rank=(\d+) score=(-?\d+) eliminations=(\d+) "
        r"self_destructions=(-?\d+)", session_output)]
    if rows != [("0", "1", "1", "1", "0"), ("1", "2", "0", "0", "0")]:
        raise RuntimeError(f"controlled Deathmatch result rows mismatch: {rows}")


def check_countdown_escape(session_output, name):
    """Pickup at countdown tick 120, QA pause at tick 200 (green is 359), then cancel."""
    pickups = re.findall(r"fun_qa_objective tick=(\d+) carrier=1 score=(\d+)", session_output)
    pauses = re.findall(r"fun_qa_pause tick=(\d+) countdown_stage=(\d+)", session_output)
    if "fun_qa_fixture=flag_contact" not in session_output or not pickups:
        raise RuntimeError(f"{name}: countdown pickup did not run: {session_output[-1500:]}")
    # Logged ticks count completed updates, so the QA pause (script tick 200) logs 201.
    if not pauses or not 120 < int(pauses[0][0]) < 359 or int(pauses[0][1]) >= 3:
        raise RuntimeError(f"{name}: escape was not during countdown: {pauses}")
    if not 0 < int(pickups[0][0]) < int(pauses[0][0]):
        raise RuntimeError(f"{name}: pickup was not before the escape: {pickups}")
    results = re.findall(r"fun_qa_result score=(-?\d+) self_destructions=(-?\d+)", session_output)
    expected = 1 if name == "keep" else 0  # Keep scores on pickup; Capture scores only on capture
    if not results or int(results[-1][0]) != expected:
        raise RuntimeError(f"{name}: cancelled result score mismatch: {results[-1:]}")


def check_finish_output(output, name, *, objective, timed, controlled):
    session = last_session(output)
    if name == "deathmatch" and controlled:
        check_controlled_combat(session)
        check_controlled_rows(session)
    elif name == "deathmatch":
        if "fun_qa_result score=0 self_destructions=0" not in session:
            raise RuntimeError("solo Deathmatch result did not preserve its actual values")
    elif objective:
        carrier = 0 if name == "capture" else 1
        if not re.search(rf"fun_qa_objective tick=\d+ carrier={carrier} score=1", session):
            raise RuntimeError(f"{name} did not produce the finish score")
        if timed and name == "keep":
            results = re.findall(r"fun_qa_result score=(-?\d+) self_destructions=(-?\d+)", session)
            if not results or int(results[-1][0]) < 1:
                raise RuntimeError(f"{name}: timed finish lost the carried score: {results[-1:]}")
    elif timed:
        if "fun_qa_result score=0 self_destructions=0" not in session:
            raise RuntimeError("timed result did not preserve the zero score")
    else:
        raise RuntimeError(f"{name}: finish output has no expectation")
    return session


def finish_tick(session):
    """Last update tick logged by the QA pose trace (the finish tick for these fixtures)."""
    ticks = re.findall(r"fun_qa_pose tick=(\d+) ", session)
    return ticks[-1] if ticks else "unknown"


def run_mode(name, mode_y, exe, dat, font, env, directory, timeout,
             objective_fixture=False, capture_output=None, track_count=11,
             weapon_fixture=False, laser_physical=False, armor_fixture=False,
             machinegun_fixture=False, finish_fixture=False, repair_fixture=False,
             ammo_pickup_fixture=False, plasma_fixture=False, missile_fixture=False,
             disruptor_fixture=False, swarmer_fixture=False, quantum_fixture=False,
             homing_fixture=False, timed_finish_fixture=False, fatal_flag_fixture=False, mine_fixture=False, mine_physical=False, oil_fixture=False, glue_fixture=False, emp_mine_fixture=False, cluster_fixture=False, cluster_hit_fixture=False, rear_hud_fixture=False, nitro_fixture=False, jumpjet_fixture=False, nitro_motion_fixture=False, upgrade_fixture=False, upgraded_motion_fixture=False, extra_ammo_fixture=False,
             controlled_participants=0, countdown_escape_fixture=False):
    state_log = directory / "states.txt"
    process_log = directory / "process.log"
    profile = directory / "profile.ini"
    # r196's Original model-0 face data identifies paint 8 (resource 274).
    steep_visual = env.get("MCR_QA_FUN_STEEP_MISSILE") or env.get("MCR_QA_FUN_STEEP_PLASMA")
    bank_visual = env.get("MCR_QA_FUN_BANK_PLASMA")
    emblem = 8 if steep_visual or bank_visual else 0
    profile_data = bytearray(scenario.seeded_profile({"drivers": [["Alpha", emblem]], "players": [0]}))
    if env.get("MCR_QA_MATCH_REALISTIC_SHADOWS"):
        profile_data[4:8] = (2).to_bytes(4, "little")
    # MCR-17: profile dword 0, Car Graphics 0 Normal, 1 Good, 2 Excellent.
    if env.get("MCR_QA_CAR_GRAPHICS"):
        profile_data[0:4] = int(env["MCR_QA_CAR_GRAPHICS"]).to_bytes(4, "little")
    profile.write_bytes(profile_data)
    script = directory / "inputs.txt"
    fixture_active = objective_fixture and name in ("capture", "keep")
    # Two Laser pulls (ticks 400 and 480) are needed to destroy one controlled participant.
    # The optional first-pull offset aligns the inter-hit interval with an
    # independently captured Original encounter; it does not alter game state.
    first_laser_tick = int(env.get("MCR_QA_FUN_FIRST_FIRE_TICK", "400"))
    if controlled_participants and not 390 <= first_laser_tick <= 460:
        raise ValueError("MCR_QA_FUN_FIRST_FIRE_TICK must be between 390 and 460")
    # MCR-13 visual match: the Original clustermine run (rear 0x80 mapped to 0x200, left 0x04,
    # up 0x01), offset by the 102-tick Original-to-native index difference.
    cluster_match = bool(cluster_fixture and env.get("MCR_QA_FUN_CLUSTER_MATCH"))
    script.write_text(controlled_input_script(first_laser_tick, machinegun_fixture) if controlled_participants else
                      "398 404 517\n405 443 5\n" if cluster_match else
                      "400 700 1\n500 510 1024\n" if upgraded_motion_fixture else
                      "360 600 0\n" if timed_finish_fixture and not fixture_active else
                      "400 410 1024\n420 430 1024\n600 610 1024\n" if jumpjet_fixture or nitro_motion_fixture else
                      "400 410 1024\n420 430 1024\n" if nitro_fixture else
                      "400 410 512\n" if mine_fixture else
                      "404 464 64\n" if ((quantum_fixture and env.get("MCR_QA_FUN_QUANTUM_OCCLUSION")) or
                                         (weapon_fixture and env.get("MCR_QA_FUN_LASER_OCCLUSION"))) else
                      "400 460 64\n" if weapon_fixture or ammo_pickup_fixture else
                      "360 8 1\n368 960 0\n" if fixture_active else "360 600 1\n")
    env = env.copy()
    env.update({"MCR_FRONTEND_STATE_LOG": str(state_log), "MCR_QA_RACE_BOX_LOG": "1",
                "MCR_QA_INPUT_SCRIPT": str(script), "MCR_QA_FUN_TELEMETRY": "1",
                "MCR_QA_RACE_CAPTURE_DIR": str(directory),
                "MCR_QA_RACE_CAPTURE_TICKS": ("1:380,1:480,1:540,1:720" if repair_fixture or ammo_pickup_fixture or cluster_fixture
                                               else "1:380,1:480,1:720")})
    # Optional visual evidence frames from the same isolated race, in addition
    # to the fixed smoke checkpoints. The temporary directory is still private.
    evidence_ticks = [int(t) for t in env.get("MCR_QA_EVIDENCE_TICKS", "").split(",") if t]
    if any(t < 0 or t > 10000 for t in evidence_ticks):
        raise ValueError("MCR_QA_EVIDENCE_TICKS must be comma-separated ticks in 0..10000")
    if evidence_ticks:
        env["MCR_QA_RACE_CAPTURE_TICKS"] += "".join(f",1:{t}" for t in evidence_ticks)
    if laser_physical or mine_physical:
        env["MCR_QA_INPUT_PACED"] = "1"
        env["MCR_QA_WEAPON_PHYSICAL"] = "1"
    if fixture_active:
        env["MCR_QA_FUN_OBJECTIVE_FIXTURE"] = "1"
    else:
        env.pop("MCR_QA_FUN_OBJECTIVE_FIXTURE", None)
    if controlled_participants:
        env["MCR_QA_FUN_CONTROLLED_PARTICIPANT"] = str(controlled_participants)
        env["MCR_QA_FUN_CONTROLLED_ROUNDS"] = "2"
    else:
        env.pop("MCR_QA_FUN_CONTROLLED_PARTICIPANT", None)
        env.pop("MCR_QA_FUN_CONTROLLED_ROUNDS", None)
    if countdown_escape_fixture:
        # Pickup during countdown (before green at tick 359), then a QA pause at tick 200.
        env["MCR_QA_FUN_OBJECTIVE_TICK"] = "120"
        env["MCR_QA_RACE_PAUSE_TICKS"] = "1:200"
    else:
        env.pop("MCR_QA_FUN_OBJECTIVE_TICK", None)
        env.pop("MCR_QA_RACE_PAUSE_TICKS", None)
    if fatal_flag_fixture:
        env["MCR_QA_FUN_FATAL_FLAG_FIXTURE"] = "1"
    else:
        env.pop("MCR_QA_FUN_FATAL_FLAG_FIXTURE", None)
    if fixture_active or repair_fixture or ammo_pickup_fixture or armor_fixture or mine_fixture or jumpjet_fixture or upgraded_motion_fixture:
        env["MCR_AUDIO"] = "1"
        env["MCR_AUDIO_EVENT_LOG"] = str(directory / "pickup-audio.csv")
    if jumpjet_fixture:
        env["MCR_QA_FUN_JUMPJET_TRACE"] = "1"
    if upgraded_motion_fixture:
        env["MCR_QA_FUN_UPGRADED_MOTION_TRACE"] = "1"
    if extra_ammo_fixture:
        env["MCR_QA_FUN_EXTRA_AMMO_PICKUP_FIXTURE"] = "1"
    if nitro_motion_fixture:
        env["MCR_QA_FUN_NITRO_PREPARED"] = "1"
    if mine_fixture and not cluster_fixture:
        env["MCR_QA_FUN_REAR_CONTACT"] = "1"
    if cluster_hit_fixture:
        env["MCR_QA_FUN_CLUSTER_HIT"] = "1"
    if armor_fixture:
        env["MCR_QA_FUN_SHIELD_HIT"] = "1"
    else:
        env.pop("MCR_QA_FUN_SHIELD_HIT", None)
    if repair_fixture:
        env["MCR_QA_FUN_REPAIR_FIXTURE"] = "1"
        env["MCR_AUDIO_EVENT_LOG"] = str(directory / "pickup-audio.csv")
    else:
        env.pop("MCR_QA_FUN_REPAIR_FIXTURE", None)
    if ammo_pickup_fixture:
        env["MCR_QA_FUN_AMMO_PICKUP_FIXTURE"] = "1"
        env["MCR_AUDIO_EVENT_LOG"] = str(directory / "pickup-audio.csv")
    else:
        env.pop("MCR_QA_FUN_AMMO_PICKUP_FIXTURE", None)
    if finish_fixture:
        env["MCR_QA_FUN_FINISH_FIXTURE"] = "1"
    else:
        env.pop("MCR_QA_FUN_FINISH_FIXTURE", None)
    if timed_finish_fixture:
        env["MCR_QA_FUN_TIMED_FINISH_FIXTURE"] = "1"
    else:
        env.pop("MCR_QA_FUN_TIMED_FINISH_FIXTURE", None)
    with process_log.open("wb") as log:
        process = subprocess.Popen([str(exe), "--dat", str(dat), "--font8", str(font),
                                    "--profile", str(profile)], cwd=ROOT, env=env,
                                   stdout=log, stderr=log)
        count = 0
        box_count = 0
        try:
            def checkpoint(action, expected, *, x=None, y=None, key=None, course=None):
                nonlocal count
                before = len(state_log.read_text().splitlines()) if state_log.exists() else 0
                if action == "key":
                    smoke.key(key, 320, 240, env)
                else:
                    smoke.send_input(smoke.CLICK_HELPER, str(x), str(y), environment=env)
                step = {"expect": expected}
                if course is not None:
                    step["expect_course"] = course
                count = scenario.wait_state(state_log, step, before, process, timeout=timeout)

            checkpoint("key", "main_menu", key="Escape")
            for x, y, state in ((82, 155, "multiplayer_entry"), (78, 399, "split_screen"),
                                (531, 411, "split_screen"), (444, 449, "fun_options"),
                                (319, mode_y, "fun_options")):
                checkpoint("click", state, x=x, y=y)
            if weapon_fixture or upgrade_fixture:
                checkpoint("click", "fun_options", x=555, y=259)
            checkpoint("click", "vehicle_selector", x=245, y=302)
            if armor_fixture:
                for _ in range(4):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if emp_mine_fixture:
                for _ in range(4):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if cluster_fixture or nitro_fixture:
                # Model 6 is the Original clustermine run's car; the default is model 3.
                for _ in range(6 if cluster_match else 3):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if glue_fixture:
                checkpoint("click", "vehicle_selector", x=530, y=372)
            if mine_fixture and not oil_fixture and not glue_fixture and not emp_mine_fixture and not cluster_fixture:
                for _ in range(2):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if disruptor_fixture:
                # Model 2 is the first captured car row that can mount ID 8.
                for _ in range(2):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if swarmer_fixture:
                # Model 3 is the first vehicle that can mount ID 5.
                for _ in range(4 if env.get("MCR_QA_FUN_SWARMER_MATCH") else 3):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if quantum_fixture:
                # Model 5 is the first vehicle that can mount ID 7.
                for _ in range(5):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if homing_fixture:
                # Model 4 is the first vehicle that can mount ID 1.
                for _ in range(4):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            if missile_fixture and env.get("MCR_QA_FUN_EMP_MISSILE_MATCH"):
                for _ in range(4):
                    checkpoint("click", "vehicle_selector", x=530, y=372)
            checkpoint("click", "championship_menu", x=439, y=432)
            if weapon_fixture:
                checkpoint("click", "championship_garage", x=170, y=441)
                weapon_x = (516 if homing_fixture else 582 if quantum_fixture else 450 if swarmer_fixture else 318 if disruptor_fixture else
                            120 if machinegun_fixture else 274 if plasma_fixture else
                            (384 if env.get("MCR_QA_FUN_EMP_MISSILE_MATCH") else 197) if missile_fixture else 43)
                if nitro_fixture or jumpjet_fixture:
                    checkpoint("click", "championship_garage", x=572, y=357)
                    weapon_x = 186 if jumpjet_fixture else 252
                if mine_fixture:
                    checkpoint("click", "championship_garage", x=450, y=357)
                if oil_fixture:
                    weapon_x = 120
                elif glue_fixture:
                    weapon_x = 197
                elif emp_mine_fixture:
                    weapon_x = 274
                elif cluster_fixture:
                    weapon_x = 318
                checkpoint("click", "championship_garage", x=weapon_x, y=395)
                if rear_hud_fixture or nitro_fixture or jumpjet_fixture:
                    checkpoint("click", "championship_garage", x=weapon_x, y=395)
                if armor_fixture:
                    checkpoint("click", "championship_garage", x=572, y=357)
                    checkpoint("click", "championship_garage", x=120, y=402)
                checkpoint("click", "championship_menu", x=596, y=456)
            if upgrade_fixture:
                checkpoint("click", "championship_garage", x=170, y=441)
                for x, y in ((200, 195), (180, 105), (330, 95)):
                    checkpoint("click", "championship_garage", x=x, y=y)
                checkpoint("click", "championship_garage", x=572, y=357)
                checkpoint("click", "championship_garage", x=186, y=395)
                checkpoint("click", "championship_menu", x=596, y=456)
            checkpoint("click", "course_selector", x=55, y=440)
            if steep_visual:
                checkpoint("click", "course_selector", x=510, y=239, course=1)
                checkpoint("click", "course_selector", x=510, y=239, course=2)

            if bank_visual:
                for course in range(1, 7):
                    checkpoint("click", "course_selector", x=510, y=239, course=course)

            for track in range(track_count):
                frames = [directory / "race1_380.ppm", directory / "race1_480.ppm"]
                keep_frame = directory / "race1_720.ppm"
                repair_frame = directory / "race1_540.ppm"
                for frame in [*frames, keep_frame, repair_frame]:
                    frame.unlink(missing_ok=True)
                smoke.send_input(smoke.CLICK_HELPER, "443", "449", environment=env)
                if countdown_escape_fixture:
                    # The QA pause at tick 200 opens the race box during countdown; no frame waits apply.
                    box_count += 1
                    scenario.wait_race_box(process_log, box_count, process, timeout=timeout)
                    checkpoint("click", "race_results", x=319, y=261)
                    session_output = last_session(process_log.read_text(errors="replace"))
                    check_countdown_escape(session_output, name)
                    checkpoint("click", "overall_rating", x=319, y=386)
                    checkpoint("click", "course_selector", x=319, y=386, course=track)
                    print(f"PASS mode={name} track={track} countdown_escape=passed "
                          "-> results -> overall rating -> fun tracks", flush=True)
                    if track == track_count - 1:
                        return 0
                    checkpoint("click", "course_selector", x=510, y=239, course=track + 1)
                    continue
                scenario.wait_race_frame(frames[0], process, timeout=timeout)
                if laser_physical:
                    smoke.key("Control_L", 320, 240, env)
                if mine_physical:
                    smoke.send_input(smoke.KEY_HELPER, "Alt_L", "320", "240", "--hold-ms", "300", environment=env)
                scenario.wait_race_frame(frames[1], process, timeout=timeout)
                if (steep_visual or bank_visual) and evidence_ticks:
                    scenario.wait_race_frame(directory / f"race1_{max(evidence_ticks)}.ppm", process, timeout=timeout)
                if (fixture_active and name == "keep") or cluster_hit_fixture or nitro_motion_fixture or jumpjet_fixture or upgraded_motion_fixture or controlled_participants:
                    scenario.wait_race_frame(keep_frame, process, timeout=timeout)
                if repair_fixture or ammo_pickup_fixture or cluster_fixture:
                    scenario.wait_race_frame(repair_frame, process, timeout=timeout)
                if not objective_fixture and not weapon_fixture and frames[0].read_bytes() == frames[1].read_bytes():
                    raise RuntimeError(f"{name} track {track}: race frames did not change")
                if finish_fixture:
                    scenario.wait_state(state_log, {"expect": "race_results"}, count, process, timeout=timeout)
                    if capture_output is not None:
                        capture_output.mkdir(parents=True, exist_ok=True)
                        time.sleep(0.25)  # let the private display present the new screen
                        subprocess.run(["import", "-window", "root",
                                        str(capture_output / f"{name}-results.png")], env=env, check=True)
                    checkpoint("click", "overall_rating", x=319, y=386)
                    if capture_output is not None:
                        time.sleep(0.25)
                        subprocess.run(["import", "-window", "root",
                                        str(capture_output / f"{name}-rating.png")], env=env, check=True)
                    checkpoint("click", "course_selector", x=319, y=386, course=track)
                    session = check_finish_output(process_log.read_text(errors="replace"), name,
                                                  objective=fixture_active, timed=timed_finish_fixture,
                                                  controlled=controlled_participants > 0)
                    print(f"PASS mode={name} track={track} limit=finish last_pose_tick={finish_tick(session)} "
                          "-> results -> overall rating -> fun tracks", flush=True)
                    if track == track_count - 1:
                        return 0
                    # Relaunch from the Fun tracks screen without restarting the process.
                    checkpoint("click", "course_selector", x=510, y=239, course=track + 1)
                    continue
                smoke.key("Escape", 320, 240, env)
                box_count += 1
                scenario.wait_race_box(process_log, box_count, process, timeout=timeout)
                output = process_log.read_text(errors="replace")
                starts = re.findall(r"drive_start=course_resource=(\d+)", output)
                expected_world = 47 if bank_visual else 43 if steep_visual else 41 + track
                if not starts or int(starts[-1]) != expected_world:
                    raise RuntimeError(f"{name} track {track}: wrong loaded world: {starts[-1:]}")
                sessions = list(re.finditer(r"fun_session=mode=(\d+) limit_kind=(\w+) limit=(\d+) participants=(\d+)", output))
                expected_mode = {"deathmatch": 0, "capture": 1, "keep": 2}[name]
                expected_participants = 1 + controlled_participants
                if not sessions or int(sessions[-1].group(1)) != expected_mode or int(sessions[-1].group(4)) != expected_participants:
                    raise RuntimeError(f"{name} track {track}: incorrect mode or participant count")
                session_output = output[sessions[-1].start():]
                if capture_output is not None:
                    # Keep the native session log with the captures (the temporary directory is removed).
                    capture_output.mkdir(parents=True, exist_ok=True)
                    (capture_output / f"{name}-track{track}-session.log").write_text(session_output)
                if steep_visual and (
                        not (missile_fixture or plasma_fixture) or "fun_qa_fixture=steep_missile_pose tick=399" not in session_output):
                    raise RuntimeError("steep Missile pose fixture did not run")
                if bank_visual and (not plasma_fixture or "fun_qa_fixture=bank_plasma_pose tick=399" not in session_output):
                    raise RuntimeError("banked Plasma pose fixture did not run")
                if env.get("MCR_QA_FUN_SWARMER_MATCH") and (
                        not swarmer_fixture or "fun_qa_fixture=swarmer_match_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: Swarmer pose fixture did not run")
                if env.get("MCR_QA_FUN_MISSILE_MATCH") and (
                        not missile_fixture or "fun_qa_fixture=swarmer_match_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: Missile pose fixture did not run")
                if env.get("MCR_QA_FUN_HOMING_MATCH") and (
                        not homing_fixture or "fun_qa_fixture=swarmer_match_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: Homing pose fixture did not run")
                if env.get("MCR_QA_FUN_EMP_MISSILE_MATCH") and (
                        not missile_fixture or "fun_qa_fixture=swarmer_match_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: EMP missile pose fixture did not run")
                if env.get("MCR_QA_FUN_QUANTUM_OCCLUSION") and (
                        not quantum_fixture or "fun_qa_fixture=weapon_occlusion_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: Quantumtorpedo pose fixture did not run")
                if env.get("MCR_QA_FUN_LASER_OCCLUSION") and (
                        not weapon_fixture or "fun_qa_fixture=weapon_occlusion_pose tick=399" not in session_output):
                    raise RuntimeError(f"{name} track {track}: Laser pose fixture did not run")
                if controlled_participants:
                    if env.get("MCR_QA_FUN_EMP_IMPACT"):
                        # MCR_QA_FUN_MISSILE_MATCH without the EMP match buys the Missile (weapon 3).
                        impact_weapon = 3 if env.get("MCR_QA_FUN_MISSILE_MATCH") and not env.get("MCR_QA_FUN_EMP_MISSILE_MATCH") else 6
                        if not re.search(rf"fun_qa_participant_hit tick=\d+[^\n]*weapon={impact_weapon}", session_output):
                            raise RuntimeError("EMP impact fixture did not hit the target")
                    elif env.get("MCR_QA_FUN_MG_POSE"):
                        if not re.search(r"fun_qa_participant_hit tick=\d+", session_output):
                            raise RuntimeError("machine-gun fixture did not hit the target")
                        check_controlled_machinegun_fire(session_output)
                    else:
                        check_controlled_combat(session_output)
                    for event in re.findall(r"fun_qa_participant_(?:hit|destroyed|respawn) tick=\d+[^\n]*", session_output):
                        print(event, flush=True)
                if fixture_active:
                    if "fun_qa_fixture=flag_contact" not in session_output:
                        raise RuntimeError(f"{name} track {track}: flag-contact fixture did not run")
                    events = [(int(tick), int(carrier), int(score)) for tick, carrier, score in
                              re.findall(r"fun_qa_objective tick=(\d+) carrier=(\d+) score=(\d+)",
                                         session_output)]
                    if name == "capture":
                        if "fun_qa_fixture=capture_crossing" not in session_output or not any(
                                carrier == 1 and score == 0 for _, carrier, score in events
                        ) or not any(carrier == 0 and score >= 1 for _, carrier, score in events):
                            raise RuntimeError(f"{name} track {track}: pickup/capture scoring failed: {events}")
                    elif fatal_flag_fixture:
                        if ("fun_qa_fatal tick=370 active=0 carrier=1 score=1 counter=239" not in session_output or
                                "fun_qa_fatal tick=371 active=0 carrier=0 score=1 counter=238" not in session_output):
                            raise RuntimeError(f"{name}: fatal flag contact sequence mismatch: {session_output[-3000:]}")
                    else:
                        carried_scores = [
                            (int(tick), int(flag_carried), int(score))
                            for tick, flag_carried, score in re.findall(
                                r"fun_qa_pose tick=(\d+) .*flag_carried=(\d+) score=(\d+)",
                                session_output)
                        ]
                        if not any(carrier == 1 and score >= 1 for _, carrier, score in events) or not any(
                                tick >= 610 and score >= 2
                                for tick, flag_carried, score in carried_scores
                        ):
                            raise RuntimeError(
                                f"{name} track {track}: pickup/periodic scoring failed: "
                                f"events={events} poses={carried_scores}")
                    audio = (directory / "pickup-audio.csv").read_text()
                    capture_sounds = re.findall(r"^\d+,422,422$", audio, re.MULTILINE)
                    periodic_sounds = re.findall(r"^\d+,424,424$", audio, re.MULTILINE)
                    if any(problem in output for problem in (
                            "audio unavailable:", "audio resource 422:", "audio resource 424:")):
                        raise RuntimeError(f"{name}: objective audio could not initialize: {output[-3000:]}")
                    if name == "capture" and (len(capture_sounds) != 1 or periodic_sounds):
                        raise RuntimeError(f"{name}: capture sound sequence mismatch: {audio}")
                    if name == "keep":
                        if fatal_flag_fixture:
                            if capture_sounds or periodic_sounds:
                                raise RuntimeError(f"{name}: periodic sound sequence mismatch: {audio}")
                        else:
                            periodic_ticks = [
                                int(m.group(1))
                                for m in re.finditer(r"^(\d+),424,424$", audio, re.MULTILINE)
                            ]
                            if capture_sounds or not (1 <= len(periodic_ticks) <= 2):
                                raise RuntimeError(f"{name}: periodic sound sequence mismatch: {audio}")
                            if len(periodic_ticks) == 2 and periodic_ticks[1] - periodic_ticks[0] not in (240, 241):
                                raise RuntimeError(f"{name}: periodic sound cadence mismatch: {audio}")
                if (repair_fixture or ammo_pickup_fixture) and (
                        "audio unavailable:" in output or "audio resource 419:" in output or
                        "audio resource 420:" in output or "audio resource 423:" in output):
                    raise RuntimeError(f"{name}: pickup audio could not initialize: {output[-3000:]}")
                if repair_fixture:
                    repaired = re.search(r"fun_qa_repair after=(\d+) max=(\d+)", session_output)
                    if "fun_qa_repair_prepared before=20" not in session_output or not repaired or repaired.group(1) != repaired.group(2):
                        raise RuntimeError(f"{name}: repair pickup failed: {session_output[-3000:]}")
                    audio = (directory / "pickup-audio.csv").read_text()
                    if not re.search(r"^\d+,420,420$", audio, re.MULTILINE):
                        raise RuntimeError(f"{name}: repair pickup sound event missing: {audio}")
                    if not re.search(r"^\d+,423,423$", audio, re.MULTILINE):
                        raise RuntimeError(f"{name}: replacement spawn sound event missing: {audio}")
                if ammo_pickup_fixture:
                    audio = (directory / "pickup-audio.csv").read_text()
                    if ("fun_qa_ammo_contact before=0 capacity=1" not in session_output or
                            "fun_qa_ammo after=1" not in session_output or
                            not re.search(r"^\d+,419,419$", audio, re.MULTILINE) or
                            not re.search(r"^\d+,423,423$", audio, re.MULTILINE)):
                        raise RuntimeError(f"{name}: fired round was not restored by ammunition pickup: {session_output[-3000:]} {audio}")
                poses = re.findall(r"fun_qa_pose tick=(\d+) x=([-+0-9.eE]+) y=([-+0-9.eE]+)",
                                   session_output)
                by_tick = {int(tick): (float(x), float(y)) for tick, x, y in poses}
                if not objective_fixture and not weapon_fixture and (
                        360 not in by_tick or 480 not in by_tick or
                        math.dist(by_tick[360], by_tick[480]) < 1e-5):
                    raise RuntimeError(f"{name} track {track}: no observed movement under scripted input: {poses[-5:]}")
                if upgrade_fixture and "fun_qa_vehicle_setup motor=1 tires=1 armor=1" not in session_output:
                    raise RuntimeError(f"{name}: purchased garage upgrades not applied: {session_output[-3000:]}")
                if upgraded_motion_fixture:
                    events = re.findall(r"fun_qa_jumpjet tick=(\d+) ammo=(\d+) vel_z=([0-9.eE+-]+)", session_output)
                    if len(events) != 1 or events[0][:2] != ("504", "0"):
                        raise RuntimeError(f"{name}: bought Jumpjet activation mismatch: {events}")
                    audio = (directory / "pickup-audio.csv").read_text()
                    if ("audio unavailable:" in session_output or "audio resource 366:" in session_output or
                            len(re.findall(r"^\d+,366,366$", audio, re.MULTILINE)) != 1):
                        raise RuntimeError(f"{name}: bought Jumpjet sound request mismatch: {audio}")
                    rows = re.findall(r"fun_qa_upgraded_motion tick=(\d+) x=([0-9.eE+-]+) y=([0-9.eE+-]+) z=([0-9.eE+-]+) vx=([0-9.eE+-]+) vy=([0-9.eE+-]+) vz=([0-9.eE+-]+) pitch=([0-9.eE+-]+) air=(\d+) ammo=(\d+)", session_output)
                    motion = {int(row[0]): (*map(float, row[1:8]), int(row[8]), int(row[9])) for row in rows}
                    # Original purchased-car CTF run 20261206T192409Z-1945049.
                    original = {
                        498: (5.482646468944402, -1.1872736174200291, 0.0, -4.3230638139529124e-10, 2.107748195729034, 0.0, 0.0, 0, 1),
                        500: (5.482646468937193, -1.1521258078595389, 0.0, -4.3260929099485344e-10, 2.109225058411203, 0.0, 0.0, 0, 1),
                        503: (5.482646468926371, -1.099363367138766, 0.0, -4.3299199496779793e-10, 2.1110909656547383, 0.0, 0.0, 0, 1),
                        504: (5.482646468922762, -1.0817664359193804, 0.0, -4.3310291093760625e-10, 2.1116317463262764, 0.8799999952316284, 0.0, 0, 0),
                        505: (5.482646468919166, -1.0642326867589609, 0.007124999951985148, -4.315478481078395e-10, 2.10404989925035, 0.8549999942382177, -0.003926990553736687, 1, 0),
                        510: (5.4826464689014545, -0.9778816426190989, 0.03962499958773455, -4.2089268058171273e-10, 2.052099682702774, 0.7299999892711642, -0.02356194332242012, 1, 0),
                        516: (5.482646468880748, -0.8769237301234492, 0.07174999887744588, -4.0950234372027263e-10, 1.9965650827022847, 0.5799999833106999, -0.04712388664484024, 1, 0),
                        522: (5.482646468860573, -0.7785602044847024, 0.096374997869134, -3.9935681230122227e-10, 1.9470996423028233, 0.4299999773502355, -0.07068582996726036, 1, 0),
                        540: (5.482646468802748, -0.4966278080612734, 0.12524999305605897, -3.740938510661968e-10, 1.8239278288541372, -0.02000004053115805, -0.14137165993452072, 1, 0),
                        560: (5.482646468742478, -0.20277308207274874, 0.07816665122906381, -3.5074701992542503e-10, 1.7100982780292644, -0.5200000603993731, -0.21991147100925446, 1, 0),
                        580: (5.337277473245252, -0.12923189142954808, 0.009182501503427884, -0.33081953975202, 0.16281784680723374, 0.12115002758503078, -0.02356194332242012, 1, 0),
                        600: (5.282928633415419, -0.10216176844869065, 0.0001715241273268969, -0.3129783516226054, 0.16175154955239296, -0.04588342293097597, -0.019634952768683434, 1, 0),
                        650: (5.135144206329847, 0.13828361443876275, 0.0, -0.7710731625556946, 0.5101925134658813, 0.0, 0.0, 0, 0),
                        680: (4.95856141913033, 0.32493894859837574, 0.0, -0.7111151814460754, 0.7109125852584839, 0.0, 0.0, 0, 0),
                    }
                    if extra_ammo_fixture:
                        original.pop(680)  # the prepared pickup moves the car after tick 650
                    if any(t not in motion or motion[t][7:] != sample[7:] or
                           max(abs(a - b) for a, b in zip(motion[t][:7], sample[:7])) > 3e-6
                           for t, sample in original.items()):
                        raise RuntimeError(f"{name}: upgraded-car trajectory mismatch: {motion}")
                if extra_ammo_fixture:
                    audio = (directory / "pickup-audio.csv").read_text()
                    if ("fun_qa_extra_ammo_contact before=0 capacity=1" not in session_output or
                            "fun_qa_extra_ammo after=1" not in session_output or
                            not re.search(r"^\d+,419,419$", audio, re.MULTILINE) or
                            not re.search(r"^\d+,423,423$", audio, re.MULTILINE)):
                        raise RuntimeError(f"{name}: purchased Jumpjet was not refilled: {session_output[-3000:]} {audio}")
                if upgrade_fixture:
                    setup = re.search(r"fun_qa_vehicle_setup motor=1 tires=1 armor=1 base=([0-9.eE+-]+) power=([0-9.eE+-]+) max_health=(\d+)", session_output)
                    if (not setup or abs(float(setup.group(1)) - 9.409500122070312) > 1e-6 or
                            abs(float(setup.group(2)) - 5.849999785423279) > 1e-6 or setup.group(3) != "80"):
                        raise RuntimeError(f"{name}: upgraded vehicle parameters incorrect: {setup}")
                    if not re.search(r"fun_qa_equipment .* extra=1(?:\s|$)", session_output):
                        raise RuntimeError(f"{name}: purchased Jumpjet charge not applied")
                if armor_fixture and "fun_qa_equipment weapon0=4 ammo=1 protection=1" not in session_output:
                    raise RuntimeError(f"{name} track {track}: purchased Active armor not initialized")
                if armor_fixture:
                    audio = (directory / "pickup-audio.csv").read_text()
                    if ("audio unavailable:" in session_output or "audio resource 416:" in session_output or
                            len(re.findall(r"^\d+,416,416$", audio, re.MULTILINE)) != 1):
                        raise RuntimeError(f"{name}: shield sound request mismatch: {audio}")
                if mine_fixture:
                    if cluster_fixture:
                        if ("fun_qa_rear tick=402 ammo=0 mines=1 contacts=0" not in session_output or
                                "fun_qa_cluster tick=510 projectiles=8" not in session_output):
                            raise RuntimeError(f"{name}: cluster expiry failed: {session_output[-3000:]}")
                        if cluster_hit_fixture:
                            drop = re.search(r"fun_qa_rear tick=402 ammo=0 mines=1 contacts=0 health=(\d+)", session_output)
                            hit = re.search(r"fun_qa_cluster_hit tick=630 health=(\d+) blocked=0", session_output)
                            if not drop or not hit or int(drop.group(1)) - int(hit.group(1)) != 20:
                                raise RuntimeError(f"{name}: cluster impact failed: {session_output[-3000:]}")
                    elif emp_mine_fixture:
                        drop = re.search(r"fun_qa_rear tick=402 ammo=0 mines=1 contacts=0 health=(\d+)", session_output)
                        hit = re.search(r"fun_qa_rear tick=440 ammo=0 mines=0 contacts=1 health=(\d+) recovery=0 glue=0 emp=(\d+)", session_output)
                        if not drop or not hit or int(drop.group(1)) - int(hit.group(1)) != 10 or int(hit.group(2)) == 0:
                            raise RuntimeError(f"{name}: EMP mine drop/contact failed: {session_output[-3000:]}")
                    elif glue_fixture:
                        drop = re.search(r"fun_qa_rear tick=402 ammo=0 mines=1 contacts=0 health=(\d+)", session_output)
                        hit = re.search(r"fun_qa_rear tick=440 ammo=0 mines=1 contacts=1 health=(\d+) recovery=0 glue=1", session_output)
                        if not drop or not hit or drop.group(1) != hit.group(1):
                            raise RuntimeError(f"{name}: glue drop/contact failed: {session_output[-3000:]}")
                    elif oil_fixture:
                        drop = re.search(r"fun_qa_rear tick=402 ammo=0 mines=1 contacts=0 health=(\d+)", session_output)
                        hit = re.search(r"fun_qa_rear tick=440 ammo=0 mines=1 contacts=1 health=(\d+) recovery=180", session_output)
                        if not drop or not hit or drop.group(1) != hit.group(1):
                            raise RuntimeError(f"{name}: oil drop/contact failed: {session_output[-3000:]}")
                    else:
                        rear_ammo = 1 if rear_hud_fixture else 0
                        drop = re.search(rf"fun_qa_rear tick=(\d+) ammo={rear_ammo} mines=1 contacts=0 health=(\d+)", session_output)
                        hit = re.search(rf"fun_qa_rear tick=440 ammo={rear_ammo} mines=0 contacts=1 health=(\d+)", session_output)
                        if not drop or (not mine_physical and
                                (not hit or int(drop.group(2)) - int(hit.group(1)) != 30 or
                                 int(drop.group(1)) != 402)):
                            raise RuntimeError(f"{name}: mine drop/contact failed: {session_output[-3000:]}")
                    audio = (directory / "pickup-audio.csv").read_text()
                    drop_id = 412 if glue_fixture else 410 if oil_fixture else 408
                    contact_id = 413 if glue_fixture else 411 if oil_fixture else 409
                    if (not re.search(rf"^\d+,{drop_id},{drop_id}$", audio, re.MULTILINE) or
                            (not mine_physical and not emp_mine_fixture and not re.search(rf"^\d+,{contact_id},{contact_id}$", audio, re.MULTILINE))):
                        raise RuntimeError(f"{name}: rear sound requests missing: {audio}")
                    if cluster_hit_fixture and len(re.findall(r"^\d+,409,409$", audio, re.MULTILINE)) != 2:
                        raise RuntimeError(f"{name}: cluster expiry/impact sounds missing: {audio}")
                if nitro_motion_fixture:
                    events = re.findall(r"fun_qa_nitro tick=(\d+) ammo=(\d+) timer=(\d+)", session_output)
                    if events != [("402", "2", "168"), ("600", "1", "168")]:
                        raise RuntimeError(f"{name}: prepared Nitro activation mismatch: {events}")
                    motion = {int(t): (float(x), float(y), float(vx), float(vy), int(timer), int(ammo))
                              for t, x, y, vx, vy, timer, ammo in re.findall(
                        r"fun_qa_nitro_motion tick=(\d+) x=([0-9.eE+-]+) y=([0-9.eE+-]+) vx=([0-9.eE+-]+) vy=([0-9.eE+-]+) timer=(\d+) ammo=(\d+)", session_output)}
                    # Prepared original Nitro run 20261206T145849Z-1675683;
                    # original tick = native tick + 102, same world and car.
                    original = {
                        402: (5.482646469201176, -2.4392135366797447, 0.0, 0.0, 168, 2),
                        403: (5.4826464692011205, -2.4389454826674406, -6.597455634171541e-12, 0.03216648147650707, 167, 2),
                        408: (5.482646469200021, -2.433585525619128, -3.956957492797734e-11, 0.19292498040630965, 162, 2),
                        414: (5.482646469196892, -2.418330991517131, -7.896058600148796e-11, 0.3849793568653449, 156, 2),
                        420: (5.482646469191809, -2.393547174907749, -1.177612463953159e-10, 0.5741554261017744, 150, 2),
                        438: (5.482646469165488, -2.2652231208078097, -2.2369835278604644e-10, 1.090661206412354, 132, 2),
                        462: (5.482646469109955, -1.9944622176112436, -3.1721201210044494e-10, 1.5465953660233747, 108, 2),
                        498: (5.482646469005575, -1.4855457170980157, -3.649254483104808e-10, 1.7792264661222152, 72, 2),
                        548: (5.482646468850874, -0.7312826612753461, -3.7393252006428695e-10, 1.8231412452115567, 22, 2),
                        570: (5.482646468782265, -0.39677607788830616, -3.74410602146459e-10, 1.8254721769060098, 0, 2),
                        571: (5.482646468779199, -0.3818269948871908, -3.6793298120631004e-10, 1.7938899601338463, 0, 2),
                        600: (5.305117431177031, -0.22309408229011835, -0.573947893510561, 0.4994938121545015, 168, 1),
                    }
                    if any(t not in motion or motion[t][4:] != sample[4:] or
                           math.dist(motion[t][:4], sample[:4]) > 1e-7
                           for t, sample in original.items()):
                        raise RuntimeError(f"{name}: prepared Nitro motion mismatch: {motion}")
                if nitro_fixture:
                    events = re.findall(r"fun_qa_nitro tick=(\d+) ammo=(\d+) timer=(\d+)", session_output)
                    if events != [("402", "1", "168")]:
                        raise RuntimeError(f"{name}: unexpected nitro activations: {events}")
                if jumpjet_fixture:
                    events = re.findall(r"fun_qa_jumpjet tick=(\d+) ammo=(\d+) vel_z=([0-9.eE+-]+)", session_output)
                    if len(events) != 2 or [event[:2] for event in events] != [("402", "1"), ("600", "0")]:
                        raise RuntimeError(f"{name}: unexpected jumpjet activations: {events}")
                    if abs(float(events[0][2]) - 0.8799999952316284) > 1e-7:
                        raise RuntimeError(f"{name}: Jumpjet vertical velocity differs from prepared original: {events}")
                    motion = {int(t): (float(z), float(v)) for t, z, v in re.findall(
                        r"fun_qa_jumpjet_motion tick=(\d+) z=([0-9.eE+-]+) vel_z=([0-9.eE+-]+)", session_output)}
                    expected_motion = {
                        403: (0.007124999951985148, 0.8549999942382177),
                        408: (0.03962499958773455, 0.7299999892711642),
                        420: (0.096374997869134, 0.4299999773502355),
                        438: (0.12524999305605897, -0.02000004053115805),
                    }
                    if any(t not in motion or math.dist(motion[t], sample) > 1e-5
                           for t, sample in expected_motion.items()):
                        raise RuntimeError(f"{name}: Jumpjet motion differs from prepared original: {motion}")
                    audio = (directory / "pickup-audio.csv").read_text()
                    if ("audio unavailable:" in session_output or "audio resource 366:" in session_output or
                            len(re.findall(r"^\d+,366,366$", audio, re.MULTILINE)) != 2):
                        raise RuntimeError(f"{name}: Jumpjet sound request mismatch: {audio}")
                if weapon_fixture and not mine_fixture and not nitro_fixture and not jumpjet_fixture and not controlled_participants:
                    if swarmer_fixture:
                        pattern = r"fun_qa_fire tick=400 ammo=0 projectiles=6"
                    elif machinegun_fixture:
                        pattern = r"fun_qa_fire tick=400 ammo=9 projectiles=1"
                    elif quantum_fixture and env.get("MCR_QA_FUN_QUANTUM_OCCLUSION"):
                        pattern = r"fun_qa_fire tick=404 ammo=0 projectiles=1"
                    elif plasma_fixture or missile_fixture or quantum_fixture or homing_fixture:
                        pattern = r"fun_qa_fire tick=400 ammo=0 projectiles=1"
                    elif env.get("MCR_QA_FUN_LASER_OCCLUSION"):
                        pattern = r"fun_qa_fire tick=404 ammo=0 projectiles=2"
                    else:
                        pattern = r"fun_qa_fire tick=\d+ ammo=0 projectiles=2" if laser_physical else r"fun_qa_fire tick=400 ammo=0 projectiles=2"
                    if not re.search(pattern, session_output):
                        raise RuntimeError(f"{name} track {track}: purchased weapon did not fire: {session_output[-3000:]}")
                    if machinegun_fixture and not all(
                        f"fun_qa_fire tick={tick} ammo={ammo} " in session_output
                        for tick, ammo in ((424, 8), (448, 7))
                    ):
                        raise RuntimeError(f"{name} track {track}: machine-gun repeat cadence failed")
                selected_frame = (repair_frame if repair_fixture or ammo_pickup_fixture else
                                  keep_frame if fixture_active and name == "keep" else frames[1])
                if upgrade_fixture:
                    # Original purchased Jumpjet, upgraded car, tick 509.
                    with Image.open(selected_frame) as image:
                        rgb = image.convert("RGB").crop((120, 462, 144, 478)).tobytes()
                    pixels = bytearray()
                    for i in range(0, len(rgb), 3):
                        value = ((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3)
                        pixels.extend(value.to_bytes(2, "little"))
                    if hashlib.sha256(pixels).hexdigest() != "b5a1859e37189705652d111d92e1493ed7a15b82521c8b0e4de4c39a2ef548f0":
                        raise RuntimeError(f"{name}: purchased Jumpjet HUD differs from original")
                if jumpjet_fixture:
                    # Prepared original tick 849: Jumpjet ID 0 and one charge.
                    with Image.open(selected_frame) as image:
                        rgb = image.convert("RGB").crop((120, 462, 144, 478)).tobytes()
                    pixels = bytearray()
                    for i in range(0, len(rgb), 3):
                        value = ((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3)
                        pixels.extend(value.to_bytes(2, "little"))
                    if hashlib.sha256(pixels).hexdigest() != "b5a1859e37189705652d111d92e1493ed7a15b82521c8b0e4de4c39a2ef548f0":
                        raise RuntimeError(f"{name}: Jumpjet HUD differs from prepared original icon/count")
                if nitro_fixture:
                    # Prepared original tick 849: Nitro ID 1 and one charge.
                    with Image.open(selected_frame) as image:
                        rgb = image.convert("RGB").crop((120, 462, 144, 478)).tobytes()
                    pixels = bytearray()
                    for i in range(0, len(rgb), 3):
                        value = ((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3)
                        pixels.extend(value.to_bytes(2, "little"))
                    if hashlib.sha256(pixels).hexdigest() != "f06a6deae203bd7c5cb27e9c398c8794cf4e2338fa4ce5e886888d69506fdac1":
                        raise RuntimeError(f"{name}: Nitro HUD differs from prepared original icon/count")
                if rear_hud_fixture:
                    # Original prepared standard-mine run 20261206T080103Z-1258959:
                    # DAT 231 icon 0 and DAT 229 count 1 at (90,462), RGB565.
                    with Image.open(selected_frame) as image:
                        rgb = image.convert("RGB").crop((90, 462, 114, 478)).tobytes()
                    pixels = bytearray()
                    for i in range(0, len(rgb), 3):
                        value = ((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3)
                        pixels.extend(value.to_bytes(2, "little"))
                    if hashlib.sha256(pixels).hexdigest() != "f327186ebd7fa49283873a0c91e8a2c64c1d32b6b972dfb124c6f77bce0f5756":
                        raise RuntimeError(f"{name}: rear HUD differs from the original captured icon/count region")
                keep_capture = name == "keep" and track == 0
                if capture_output is not None and (track == track_count - 1 or keep_capture):
                    capture_output.mkdir(parents=True, exist_ok=True)
                    if env.get("MCR_QA_SAVE_PROCESS_LOG") and process_log.is_file():
                        # Opt-in: keep the viewer's stdout (QA probes) with the captures.
                        shutil.copyfile(process_log, capture_output / f"{name}-track-{track}-process.log")
                    with Image.open(selected_frame) as image:
                        image.convert("RGB").save(
                            capture_output / f"{name}-track-{track}.png",
                            format="PNG", optimize=True)
                    for tick in evidence_ticks:
                        evidence_frame = directory / f"race1_{tick}.ppm"
                        if not evidence_frame.is_file():
                            raise RuntimeError(f"missing requested evidence frame {tick}")
                        with Image.open(evidence_frame) as image:
                            image.convert("RGB").save(
                                capture_output / f"{name}-track-{track}-tick-{tick}.png",
                                format="PNG", optimize=True)
                        if (env.get("MCR_QA_FUN_QUANTUM_OCCLUSION") or env.get("MCR_QA_FUN_LASER_OCCLUSION") or
                                env.get("MCR_QA_FUN_CAPTURE_STATE") or env.get("MCR_QA_FUN_SWARMER_MATCH")):
                            trace = directory / f"race1_{tick}.txt"
                            if not trace.is_file():
                                raise RuntimeError(f"missing projectile trace for tick {tick}")
                            shutil.copyfile(trace, capture_output / f"{name}-track-{track}-tick-{tick}.txt")
                        if (env.get("MCR_QA_FUN_SWARMER_MATCH") or env.get("MCR_QA_FUN_HOMING_MATCH") or
                                env.get("MCR_QA_FUN_EMP_SAME_MODEL") or env.get("MCR_QA_FUN_STEEP_MISSILE")):
                            smoke_trace = directory / f"race1_{tick}-smoke.txt"
                            if not smoke_trace.is_file():
                                raise RuntimeError(f"missing smoke trace for tick {tick}")
                            shutil.copyfile(smoke_trace, capture_output / f"{name}-track-{track}-tick-{tick}-smoke.txt")
                checkpoint("click", "race_results", x=319, y=261)
                result_output = process_log.read_text(errors="replace")
                results = re.findall(r"fun_qa_result score=(-?\d+) self_destructions=(-?\d+)", result_output)
                if not results or (fixture_active and int(results[-1][0]) < 1):
                    raise RuntimeError(f"{name} track {track}: cancel lost its result score: {results[-1:]}")
                if controlled_participants and not env.get("MCR_QA_FUN_EMP_IMPACT") and not env.get("MCR_QA_FUN_MG_POSE"):
                    check_controlled_rows(last_session(result_output))
                checkpoint("click", "overall_rating", x=319, y=386)
                checkpoint("click", "course_selector", x=319, y=386,
                           course=6 if bank_visual else 2 if steep_visual else track)
                suffix = " objective=passed" if fixture_active else ""
                if missile_fixture:
                    suffix += " missile_fire=passed@400"
                if swarmer_fixture:
                    suffix += " swarmer_fire=passed@400"
                if quantum_fixture:
                    suffix += " quantum_fire=passed@404" if env.get("MCR_QA_FUN_QUANTUM_OCCLUSION") else " quantum_fire=passed@400"
                if homing_fixture:
                    suffix += " homing_fire=passed@400"
                if ammo_pickup_fixture:
                    suffix += " ammo_pickup=passed"
                if controlled_participants:
                    suffix += f" controlled_participants={controlled_participants}" + ("_emp_hit=passed" if env.get("MCR_QA_FUN_EMP_IMPACT") else "_kill=passed")
                print(f"PASS mode={name} track={track} resource={expected_world}{suffix}", flush=True)
                if track < 10 and not (steep_visual or bank_visual):
                    checkpoint("click", "course_selector", x=510, y=239, course=track + 1)
            return 0
        except Exception:
            print("process log tail:", process_log.read_text(errors="replace")[-4000:], flush=True)
            raise
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=4)
            if process.returncode not in (0, -15):
                print("process log tail:\n" + process_log.read_text(errors="replace")[-4000:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path, default=ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    parser.add_argument("--timeout", type=int, default=90)
    parser.add_argument("--mode", choices=("deathmatch", "capture", "keep", "all"), default="all")
    parser.add_argument("--ammo-pickup-fixture", action="store_true",
                        help="prepare an empty configured slot and contact an ammunition pickup")
    parser.add_argument("--repair-fixture", action="store_true",
                        help="prepare damage and contact with an original-style repair pickup")
    parser.add_argument("--machinegun-fixture", action="store_true",
                        help="buy and exercise the standard machine gun")
    parser.add_argument("--plasma-fixture", action="store_true",
                        help="buy Plasma and exercise its native projectile path")
    parser.add_argument("--missile-fixture", action="store_true",
                        help="buy and fire ID-3; combine with --ammo-pickup-fixture to test reload")
    parser.add_argument("--disruptor-fixture", action="store_true",
                        help="buy and fire ID-8 through the native projectile manager")
    parser.add_argument("--swarmer-fixture", action="store_true",
                        help="buy and fire ID-5 through the native projectile manager")
    parser.add_argument("--quantum-fixture", action="store_true",
                        help="buy and fire ID-7 through the native projectile manager")
    parser.add_argument("--homing-fixture", action="store_true",
                        help="buy and fire ID-1 through the native projectile manager")
    parser.add_argument("--armor-fixture", action="store_true",
                        help="buy Active armor and Laser on a compatible model")
    parser.add_argument("--laser-physical", action="store_true",
                        help="exercise bound left-Control in the isolated display")
    parser.add_argument("--emp-mine-fixture", action="store_true",
                        help="buy an EMP mine and prepare a bounded owner return")
    parser.add_argument("--cluster-fixture", action="store_true",
                        help="buy a cluster mine and observe its timed split")
    parser.add_argument("--cluster-hit-fixture", action="store_true",
                        help="prepare a cluster-fragment owner impact after the split")
    parser.add_argument("--glue-fixture", action="store_true",
                        help="buy glue and prepare a bounded owner return")
    parser.add_argument("--oil-fixture", action="store_true",
                        help="buy oil and prepare a bounded owner return")
    parser.add_argument("--mine-physical", action="store_true",
                        help="use a physical left-Alt press for the standard-mine fixture")
    parser.add_argument("--mine-fixture", action="store_true",
                        help="buy a standard mine and prepare a bounded owner return")
    parser.add_argument("--extra-ammo-fixture", action="store_true",
                        help="buy and use Jumpjet, then prepare Ammo Up contact")
    parser.add_argument("--upgraded-motion-fixture", action="store_true",
                        help="compare motion of a bought upgraded car and Jumpjet")
    parser.add_argument("--upgrade-fixture", action="store_true",
                        help="buy motor, tires and armor and verify the race receives their levels")
    parser.add_argument("--nitro-motion-fixture", action="store_true",
                        help="compare a prepared Nitro on the first car with the original")
    parser.add_argument("--jumpjet-fixture", action="store_true",
                        help="buy Jumpjets and test grounded and airborne activation")
    parser.add_argument("--nitro-fixture", action="store_true",
                        help="buy Nitro and test activation and the active-boost guard")
    parser.add_argument("--rear-hud-fixture", action="store_true",
                        help="buy two standard mine charges, fire one and capture the rear HUD")
    parser.add_argument("--laser-fixture", action="store_true",
                        help="buy a Laser and exercise scripted front-slot firing")
    parser.add_argument("--finish-fixture", action="store_true",
                        help="exercise a bounded solo finish and result screens")
    parser.add_argument("--timed-finish-fixture", action="store_true",
                        help="exercise a one-minute solo CTF finish without scoring")
    parser.add_argument("--objective-fixture", action="store_true",
                        help="exercise real flag contact, capture crossing, and Keep scoring")
    parser.add_argument("--fatal-flag-fixture", action="store_true",
                        help="prepare fatal health and Keep flag contact on the same update")
    parser.add_argument("--controlled-participants", type=int, choices=(0, 1), default=0,
                        help="QA only, NOT ORIGINAL: add one stationary Deathmatch target; needs "
                             "--laser-fixture and expects the owner's two-pulse kill and two result rows")
    parser.add_argument("--countdown-escape-fixture", action="store_true",
                        help="QA only: carry the flag from countdown tick 120, escape at tick 200, cancel")
    parser.add_argument("--capture-output", type=Path,
                        help="save representative gameplay frames for selected modes")
    parser.add_argument("--track-count", type=int, choices=range(1, 12), default=11,
                        help="number of tracks to run from the first selection (default: 11)")
    args = parser.parse_args()
    if args.extra_ammo_fixture:
        args.upgraded_motion_fixture = True
    if args.upgraded_motion_fixture:
        args.upgrade_fixture = True
    if args.upgrade_fixture and (args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("--upgrade-fixture requires --mode capture --track-count 1")
    if args.nitro_motion_fixture and (args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("--nitro-motion-fixture requires --mode capture --track-count 1")
    if args.jumpjet_fixture and (args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("--jumpjet-fixture requires --mode capture --track-count 1")
    if args.nitro_fixture and (args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("--nitro-fixture requires --mode capture --track-count 1")
    if args.rear_hud_fixture:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--rear-hud-fixture requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.cluster_hit_fixture:
        args.cluster_fixture = True
    if args.cluster_fixture:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--cluster-fixture requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.emp_mine_fixture:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--emp-mine-fixture requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.glue_fixture:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--glue-fixture requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.oil_fixture:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--oil-fixture requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.mine_physical:
        if args.mode != "capture" or args.track_count != 1:
            raise RuntimeError("--mine-physical requires --mode capture --track-count 1")
        args.mine_fixture = True
    if args.fatal_flag_fixture:
        if args.mode != "keep" or args.track_count != 1:
            raise RuntimeError("--fatal-flag-fixture requires --mode keep --track-count 1")
        args.objective_fixture = True
    if args.timed_finish_fixture:
        if args.mode not in ("capture", "keep") or (args.mode == "capture" and args.objective_fixture):
            raise RuntimeError("--timed-finish-fixture requires --mode capture without objective, or --mode keep")
        args.finish_fixture = True
    if args.controlled_participants:
        if args.mode != "deathmatch" or (not args.laser_fixture and not (args.missile_fixture and os.environ.get("MCR_QA_FUN_EMP_IMPACT")) and not (args.machinegun_fixture and os.environ.get("MCR_QA_FUN_MG_POSE"))) or args.laser_physical:
            raise RuntimeError("--controlled-participants requires --mode deathmatch and --laser-fixture")
    if args.countdown_escape_fixture:
        if args.mode not in ("capture", "keep") or args.finish_fixture:
            raise RuntimeError("--countdown-escape-fixture requires --mode capture or keep")
        args.objective_fixture = True
    if args.capture_output is not None:
        args.capture_output = args.capture_output.resolve()
    env = smoke.private_display_environment()
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    env["MCR_QA_FUN_RNG_SEED"] = "1"  # reproducible bounded smoke sessions
    for path in (args.exe, args.dat, args.font8):
        if not path.is_file():
            raise RuntimeError(f"missing required local file: {path}")
    with args.exe.open("rb") as stream:
        executable_hash = hashlib.file_digest(stream, "sha256").hexdigest()
    print("executable_sha256=" + executable_hash, flush=True)
    with args.dat.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    if digest != "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4":
        raise RuntimeError("DAT SHA-256 is not the canonical reference")
    if args.ammo_pickup_fixture:
        if args.mode == "all" or args.track_count != 1 or args.repair_fixture:
            raise RuntimeError("--ammo-pickup-fixture requires one mode and track and cannot be combined with --repair-fixture")
    if args.plasma_fixture and (
            args.mode != "capture" or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.ammo_pickup_fixture or args.repair_fixture or
            args.missile_fixture or args.objective_fixture or args.finish_fixture):
        raise RuntimeError("--plasma-fixture requires --mode capture --track-count 1 and no other fixture")
    if os.environ.get("MCR_QA_FUN_STEEP_MISSILE") and (
            not args.missile_fixture or args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("steep Missile evidence requires a single Capture Missile fixture")
    if os.environ.get("MCR_QA_FUN_STEEP_PLASMA") and (
            not args.plasma_fixture or args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("steep Plasma evidence requires a single Capture Plasma fixture")
    if os.environ.get("MCR_QA_FUN_BANK_PLASMA") and (
            not args.plasma_fixture or args.mode != "capture" or args.track_count != 1):
        raise RuntimeError("banked Plasma evidence requires a single Capture Plasma fixture")
    if args.missile_fixture and (
            (args.mode != "capture" and not (args.mode == "deathmatch" and args.controlled_participants and os.environ.get("MCR_QA_FUN_EMP_IMPACT"))) or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.repair_fixture or
            args.plasma_fixture or args.objective_fixture or args.finish_fixture):
        raise RuntimeError("--missile-fixture requires --mode capture --track-count 1; only Ammo Up may be combined")
    if args.homing_fixture and (
            args.mode != "capture" or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.ammo_pickup_fixture or args.repair_fixture or
            args.plasma_fixture or args.missile_fixture or args.disruptor_fixture or
            args.swarmer_fixture or args.quantum_fixture or args.objective_fixture or args.finish_fixture):
        raise RuntimeError("--homing-fixture requires --mode capture --track-count 1 and no other fixture")
    if args.quantum_fixture and (
            args.mode != "capture" or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.ammo_pickup_fixture or args.repair_fixture or
            args.plasma_fixture or args.missile_fixture or args.disruptor_fixture or
            args.swarmer_fixture or args.objective_fixture or args.finish_fixture):
        raise RuntimeError("--quantum-fixture requires --mode capture --track-count 1 and no other fixture")
    if args.swarmer_fixture and (
            args.mode != "capture" or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.ammo_pickup_fixture or args.repair_fixture or
            args.plasma_fixture or args.missile_fixture or args.disruptor_fixture or
            args.objective_fixture or args.finish_fixture):
        raise RuntimeError("--swarmer-fixture requires --mode capture --track-count 1 and no other fixture")
    if args.disruptor_fixture and (
            args.mode != "capture" or args.track_count != 1 or
            args.laser_fixture or args.laser_physical or args.machinegun_fixture or
            args.armor_fixture or args.ammo_pickup_fixture or args.repair_fixture or
            args.plasma_fixture or args.missile_fixture or args.objective_fixture or
            args.finish_fixture):
        raise RuntimeError("--disruptor-fixture requires --mode capture --track-count 1 and no other fixture")
    if args.repair_fixture and (args.mode not in ("deathmatch", "capture") or args.track_count != 1):
        raise RuntimeError("--repair-fixture requires deathmatch or capture and --track-count 1")
    if args.finish_fixture:
        if args.mode == "all" or (
                args.mode != "deathmatch" and not args.objective_fixture and not args.timed_finish_fixture):
            raise RuntimeError("--finish-fixture needs one mode; flag modes need --objective-fixture or --timed-finish-fixture")
    modes = (("deathmatch", 96), ("capture", 126), ("keep", 156))
    with tempfile.TemporaryDirectory(prefix="mcr-fun-smoke-") as temp:
        for name, y in modes:
            if args.mode != "all" and args.mode != name:
                continue
            with args.exe.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != executable_hash:
                    raise RuntimeError("executable changed during matrix")
            directory = Path(temp) / name
            directory.mkdir()
            run_mode(name, y, args.exe.resolve(), args.dat.resolve(), args.font8.resolve(),
                     env, directory, args.timeout,
                     objective_fixture=args.objective_fixture,
                     capture_output=args.capture_output,
                     track_count=args.track_count,
                     weapon_fixture=any((args.laser_fixture, args.laser_physical,
                                         args.armor_fixture, args.machinegun_fixture,
                                         args.ammo_pickup_fixture, args.plasma_fixture,
                                         args.missile_fixture, args.disruptor_fixture,
                                         args.swarmer_fixture, args.quantum_fixture, args.homing_fixture, args.mine_fixture, args.nitro_fixture, args.jumpjet_fixture)),
                     laser_physical=args.laser_physical,
                     armor_fixture=args.armor_fixture,
                     machinegun_fixture=args.machinegun_fixture,
                     finish_fixture=args.finish_fixture,
                     timed_finish_fixture=args.timed_finish_fixture,
                     fatal_flag_fixture=args.fatal_flag_fixture,
                     repair_fixture=args.repair_fixture,
                     ammo_pickup_fixture=args.ammo_pickup_fixture,
                     plasma_fixture=args.plasma_fixture,
                     missile_fixture=args.missile_fixture,
                     disruptor_fixture=args.disruptor_fixture,
                     swarmer_fixture=args.swarmer_fixture,
                     quantum_fixture=args.quantum_fixture,
                     homing_fixture=args.homing_fixture, mine_fixture=args.mine_fixture, mine_physical=args.mine_physical, oil_fixture=args.oil_fixture, glue_fixture=args.glue_fixture, emp_mine_fixture=args.emp_mine_fixture, cluster_fixture=args.cluster_fixture, cluster_hit_fixture=args.cluster_hit_fixture, rear_hud_fixture=args.rear_hud_fixture, nitro_fixture=args.nitro_fixture, jumpjet_fixture=args.jumpjet_fixture, nitro_motion_fixture=args.nitro_motion_fixture, upgrade_fixture=args.upgrade_fixture, upgraded_motion_fixture=args.upgraded_motion_fixture, extra_ammo_fixture=args.extra_ammo_fixture,
                     controlled_participants=args.controlled_participants,
                     countdown_escape_fixture=args.countdown_escape_fixture)
            with args.exe.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != executable_hash:
                    raise RuntimeError("executable changed during matrix")
    print("PASS: bounded frontend sessions completed; input and frame smoke is not parity proof")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, TimeoutError, subprocess.SubprocessError) as error:
        raise SystemExit("FAIL: " + str(error)) from error
