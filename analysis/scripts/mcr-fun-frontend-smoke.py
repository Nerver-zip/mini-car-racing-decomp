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


def run_mode(name, mode_y, exe, dat, font, env, directory, timeout,
             objective_fixture=False, capture_output=None, track_count=11):
    state_log = directory / "states.txt"
    process_log = directory / "process.log"
    profile = directory / "profile.ini"
    profile.write_bytes(scenario.seeded_profile({"drivers": [["Alpha", 0]], "players": [0]}))
    script = directory / "inputs.txt"
    fixture_active = objective_fixture and name in ("capture", "keep")
    script.write_text("360 8 1\n368 960 0\n" if fixture_active else "360 600 1\n")
    env = env.copy()
    env.update({"MCR_FRONTEND_STATE_LOG": str(state_log), "MCR_QA_RACE_BOX_LOG": "1",
                "MCR_QA_INPUT_SCRIPT": str(script), "MCR_QA_FUN_TELEMETRY": "1",
                "MCR_QA_RACE_CAPTURE_DIR": str(directory),
                "MCR_QA_RACE_CAPTURE_TICKS": "1:380,1:480,1:720"})
    if fixture_active:
        env["MCR_QA_FUN_OBJECTIVE_FIXTURE"] = "1"
    else:
        env.pop("MCR_QA_FUN_OBJECTIVE_FIXTURE", None)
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
                                (319, mode_y, "fun_options"), (245, 302, "vehicle_selector"),
                                (439, 432, "championship_menu"), (55, 440, "course_selector")):
                checkpoint("click", state, x=x, y=y)

            for track in range(track_count):
                frames = [directory / "race1_380.ppm", directory / "race1_480.ppm"]
                keep_frame = directory / "race1_720.ppm"
                for frame in [*frames, keep_frame]:
                    frame.unlink(missing_ok=True)
                smoke.send_input(smoke.CLICK_HELPER, "443", "449", environment=env)
                for frame in frames:
                    scenario.wait_race_frame(frame, process, timeout=timeout)
                if fixture_active and name == "keep":
                    scenario.wait_race_frame(keep_frame, process, timeout=timeout)
                if not objective_fixture and frames[0].read_bytes() == frames[1].read_bytes():
                    raise RuntimeError(f"{name} track {track}: race frames did not change")
                smoke.key("Escape", 320, 240, env)
                box_count += 1
                scenario.wait_race_box(process_log, box_count, process, timeout=timeout)
                output = process_log.read_text(errors="replace")
                starts = re.findall(r"drive_start=course_resource=(\d+)", output)
                if not starts or int(starts[-1]) != 41 + track:
                    raise RuntimeError(f"{name} track {track}: wrong loaded world: {starts[-1:]}")
                sessions = list(re.finditer(r"fun_session=mode=(\d+) limit_kind=(\w+) limit=(\d+) participants=(\d+)", output))
                expected_mode = {"deathmatch": 0, "capture": 1, "keep": 2}[name]
                if not sessions or int(sessions[-1].group(1)) != expected_mode or int(sessions[-1].group(4)) != 1:
                    raise RuntimeError(f"{name} track {track}: incorrect mode or participant count")
                session_output = output[sessions[-1].start():]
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
                poses = re.findall(r"fun_qa_pose tick=(\d+) x=([-+0-9.eE]+) y=([-+0-9.eE]+)",
                                   session_output)
                by_tick = {int(tick): (float(x), float(y)) for tick, x, y in poses}
                if not objective_fixture and (
                        360 not in by_tick or 480 not in by_tick or
                        math.dist(by_tick[360], by_tick[480]) < 1e-5):
                    raise RuntimeError(f"{name} track {track}: no observed movement under scripted input: {poses[-5:]}")
                selected_frame = keep_frame if fixture_active and name == "keep" else frames[1]
                keep_capture = name == "keep" and track == 0
                if capture_output is not None and (track == 10 or keep_capture):
                    capture_output.mkdir(parents=True, exist_ok=True)
                    with Image.open(selected_frame) as image:
                        image.convert("RGB").save(
                            capture_output / f"{name}-track-{track}.png",
                            format="PNG", optimize=True)
                checkpoint("click", "course_selector", x=319, y=261, course=track)
                suffix = " objective=passed" if fixture_active else ""
                print(f"PASS mode={name} track={track} resource={41 + track}{suffix}", flush=True)
                if track < 10:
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
    parser.add_argument("--objective-fixture", action="store_true",
                        help="exercise real flag contact, capture crossing, and Keep scoring")
    parser.add_argument("--capture-output", type=Path,
                        help="save representative gameplay frames for selected modes")
    parser.add_argument("--track-count", type=int, choices=range(1, 12), default=11,
                        help="number of tracks to run from the first selection (default: 11)")
    args = parser.parse_args()
    if args.capture_output is not None:
        args.capture_output = args.capture_output.resolve()
    env = smoke.private_display_environment()
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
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
                     env, directory, args.timeout, args.objective_fixture, args.capture_output,
                     args.track_count)
            with args.exe.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != executable_hash:
                    raise RuntimeError("executable changed during matrix")
    print("PASS: bounded frontend sessions completed; input and frame smoke is not parity proof")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, TimeoutError, subprocess.SubprocessError) as error:
        raise SystemExit("FAIL: " + str(error)) from error
