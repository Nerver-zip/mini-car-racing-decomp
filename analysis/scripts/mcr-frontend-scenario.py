#!/usr/bin/env python3
"""Replay a named frontend scenario against the real native frontend in Xvfb."""

import argparse
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    "mcr_frontend_smoke", ROOT / "analysis/scripts/mcr-native-frontend-smoke.py")
smoke = importlib.util.module_from_spec(spec)
spec.loader.exec_module(smoke)

from frontend_run_integrity import record_success, record_versus_seed


def wait_state(path, step, previous_lines, process, timeout=10):
    expected = step["expect"]
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native frontend exited before checkpoint " + expected)
        lines = path.read_text().splitlines() if path.exists() else []
        for line in lines[previous_lines:]:
            values = line.split()
            if (values[0] == expected and
                    ("expect_vehicle" not in step or int(values[2]) == step["expect_vehicle"]) and
                    ("expect_course" not in step or int(values[3]) == step["expect_course"]) and
                    ("expect_single_player_choice" not in step or
                     int(values[4]) == step["expect_single_player_choice"]) and
                    ("expect_driver" not in step or
                     int(values[1]) == step["expect_driver"]) and
                    ("expect_emblem" not in step or
                     int(values[5]) == step["expect_emblem"])):
                return len(lines)
        time.sleep(0.05)
    raise RuntimeError("native frontend did not reach checkpoint " + expected)


def wait_race_box(path, number, process, timeout=180):
    """Wait until the run's number-th race box (from 1) is on screen."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native frontend exited before a race box")
        opened = path.read_text(errors="replace").splitlines().count("race_box_open")
        if opened >= number:
            return
        time.sleep(0.1)
    raise RuntimeError(f"race box {number} did not open")


def wait_race_frame(path, process, timeout=180):
    """Wait for a complete 640x480 QA frame from the current race."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native frontend exited before the race frame")
        header = b"P6\n640 480\n255\n"
        if path.is_file() and path.stat().st_size == len(header) + 640 * 480 * 3:
            with path.open("rb") as stream:
                if stream.read(len(header)) == header:
                    return
        time.sleep(0.02)
    raise RuntimeError("race frame did not arrive: " + path.name)


def require_identical_region(first, second, rect):
    """Verify an explicitly named static region in two real captures."""
    from PIL import Image, ImageChops
    with Image.open(first) as a, Image.open(second) as b:
        left, top, right, bottom = rect
        if (a.size != b.size or left < 0 or top < 0 or
                right <= left or bottom <= top or
                right > a.width or bottom > a.height):
            raise ValueError("invalid comparison region")
        difference = ImageChops.difference(
            a.convert("RGB").crop(rect), b.convert("RGB").crop(rect))
        if difference.getbbox() is not None:
            raise RuntimeError(f"capture region differs: {first.name} {second.name}")


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def settled_capture(directory, settle_seconds):
    """Newest complete frame after trailing hover and click redraws finish."""
    time.sleep(settle_seconds)
    frames = [(path.stat(), path) for path in directory.glob("frontend-*.bmp")]
    full = max(stat.st_size for stat, _ in frames)
    return max((item for item in frames if item[0].st_size == full),
               key=lambda item: item[0].st_mtime_ns)[1]


def seeded_profile(seed):
    """A synthetic version-2 profile: {"drivers": [[name, emblem]], "players": [..],
    "bindings": [[driver, slot, code]]}.

    Records carry the default bindings; no course record is set. An optional
    "championships" map gives a driver slot a synthetic saved championship:
    {"league", "difficulty", "credits", "car": [16 words]}.
    """
    data = bytearray(0x1a54)
    data[0:4] = seed.get("car_graphics", 1).to_bytes(4, "little")
    data[4:8] = seed.get("shadow", 1).to_bytes(4, "little")  # 1 off, 2 realistic
    data[8] = 1
    data[0xa] = 100
    players = (list(seed["players"]) + [-1] * 4)[:4]
    data[0xb:0xf] = bytes(value & 255 for value in players)
    data[0x290:0x330] = b"\xff" * 0xa0
    bindings = (0xcd, 0xc8, 0xcb, 0xd0, 0x1d, 0x2a, 0x3a, 0x39, 0x38)
    for index, (name, emblem) in enumerate(seed["drivers"]):
        start = 0x330 + index * 0x2e4
        data[start:start + 0x11] = name.encode("cp1252", "surrogateescape").ljust(0x11, b"\0")
        for slot, code in enumerate(bindings):
            at = start + 0x11 + slot * 12
            data[at:at + 12] = b"".join(
                value.to_bytes(4, "little") for value in (4, code, 1))
        data[start + 0x7d] = emblem
    for key, saved in seed.get("championships", {}).items():
        start = 0x330 + int(key) * 0x2e4
        data[start + 0x7e] = saved["league"]
        data[start + 0x7f] = saved["difficulty"]
        for i in range(8):
            # Computer participants are placeholders; native reads car 0.
            car = saved["car"] if i == 0 else [0, 0, 0, -1, 0, 0] + [-1, 0] * 5
            for offset, value in ((0x84 + 4 * i, saved["credits"] if i == 0 else 0),
                                  (0xa4 + 4 * i, i - 1), (0x2c4 + 4 * i, i),
                                  *((0xc4 + 0x40 * i + 4 * w, v)
                                    for w, v in enumerate(car))):
                data[start + offset:start + offset + 4] = value.to_bytes(
                    4, "little", signed=True)
    # Optional [driver, binding index, scan code] changes.
    for driver, slot, code in seed.get("bindings", []):
        at = 0x330 + driver * 0x2e4 + 0x11 + slot * 12 + 4
        data[at:at + 4] = code.to_bytes(4, "little")
    data[0x1a50:] = (2).to_bytes(4, "little")
    return bytes(data)


def screen_grab(path, env):
    """Copy the private Xvfb frame; the race window has no capture hook."""
    from PIL import ImageGrab
    ImageGrab.grab(bbox=(0, 0, 640, 480), xdisplay=env["DISPLAY"]).convert("RGB").save(path)


def main():
    if "--lan" in sys.argv:
        # The paired supervisor enters disposable network namespaces before
        # starting each window under its own private X server.
        sys.argv.remove("--lan")
        sys.path.insert(0, str(ROOT))
        from analysis.qa_harness import lan_application
        return lan_application.main()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path, default=ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    parser.add_argument("--profile-in", type=Path,
                        help="start from a copy of this profile instead of the scenario seed")
    parser.add_argument("--fixed-previews", action="store_true",
                        help="pin animated vehicle and course previews for native comparisons")
    parser.add_argument("--window", default="640x480", metavar="WxH",
                        help="size of the game window; scenario positions are moved with the picture")
    parser.add_argument("--idle-gamepad", type=Path, metavar="SO",
                        help="replay the same inputs in Enhanced with an idle virtual-gamepad.so")
    args = parser.parse_args()
    scenario = json.loads(args.scenario.read_text())
    window_width, window_height = map(int, args.window.split("x"))
    # Software rendering of a large window can take longer than 0.4 s a picture.
    settle_seconds = 0.4 * max(1.0, window_width * window_height / (640 * 480))

    def place(step):
        """A menu fills the height of the window and stays in its middle."""
        left = (window_width - window_height * 4 / 3) / 2
        return (str(round(left + (step["x"] + 0.5) * window_height / 480 - 0.5)),
                str(round((step["y"] + 0.5) * window_height / 480 - 0.5)))

    if args.fixed_previews:
        # Both versions receive identical diagnostic inputs. Record them in
        # the run's scenario and preserve any existing per-scenario settings.
        controls = scenario.setdefault("env", {})
        controls.setdefault("MCR_FRONTEND_PREVIEW_PHASE", "0")
        # The renderer uses the first matching model or model/paint pair.
        # Fill in models visited between the scenario's named checkpoints.
        angles = controls.get("MCR_FRONTEND_VEHICLE_ANGLES", "")
        configured = {entry.partition(":")[0] for entry in angles.split(",")}
        defaults = [f"{car}:90" for car in range(8) if str(car) not in configured]
        controls["MCR_FRONTEND_VEHICLE_ANGLES"] = ",".join(filter(None, [angles, *defaults]))
    env = smoke.private_display_environment()
    for name, value in scenario.get("env", {}).items():
        if name not in ("MCR_FRONTEND_PREVIEW_PHASE", "MCR_QA_INPUT_SCRIPT",
                        "MCR_FRONTEND_POINTER_FRAME", "MCR_FRONTEND_VEHICLE_ANGLES",
                        "MCR_FRONTEND_GARAGE_FRAMES", "MCR_FRONTEND_POST_RACE",
                        "MCR_FRONTEND_NETWORK_PANEL", "MCR_QA_RACE_CAPTURE_TICKS",
                        "MCR_QA_INPUT_RACES", "MCR_QA_RACE_PAUSE_TICKS",
                        "MCR_QA_FUN_TELEMETRY", "MCR_QA_FUN_OBJECTIVE_FIXTURE",
                        "MCR_QA_RACE_BOX_LOG", "MCR_QA_VERSUS_SEED", "MCR_FRONTEND_SLIDE_DIR"):
            raise RuntimeError("unsupported scenario environment: " + name)
        env[name] = value
    record_versus_seed(scenario, env)
    spans_source = scenario.get("input_spans_from")
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    # Keep Enhanced runs out of the Classic capture cache.
    folder = "frontend-idle-gamepad" if args.idle_gamepad else "frontend-scenarios"
    out = ROOT / "analysis/raw/qa-harness" / folder / scenario["name"] / stamp
    out.mkdir(parents=True)
    if spans_source:
        # Reuse a QA race scenario's tick-indexed inputs in the live session.
        source = json.loads((ROOT / spans_source).read_text())
        spans = source["spans"]
        script = out / "input-script.txt"
        # The QA harness counts sim ticks from green, after the 360-tick
        # countdown that the live session also simulates.
        # Sources marked "race_ticks" already count from the race load.
        offset = 0 if source.get("race_ticks") else 360
        script.write_text("".join(
            f"{span['start_tick'] + offset} {span['end_tick'] + offset} "
            f"{int(span['mask_hex'], 16)}\n" for span in spans))
        env["MCR_QA_INPUT_SCRIPT"] = str(script)
    if "MCR_FRONTEND_SLIDE_DIR" in env:
        # "<screen>-<step>.bmp" slide frames go to the output directory.
        env["MCR_FRONTEND_SLIDE_DIR"] = str(out)
    if "MCR_QA_RACE_CAPTURE_TICKS" in env:
        # Race frames the viewer writes itself as race<N>_<tick>.ppm.
        env["MCR_QA_RACE_CAPTURE_DIR"] = str(out)
    # Steps may fix the garage item counters of their own capture.
    garage_file = None
    if any("garage_frames" in step for step in scenario["steps"]):
        if "MCR_FRONTEND_GARAGE_FRAMES" in env:
            raise RuntimeError("garage_frames steps conflict with the environment")
        garage_file = out / "garage-frames.txt"
        garage_file.write_text("\n")
        env["MCR_FRONTEND_GARAGE_FRAMES"] = f"@{garage_file}"
    env["MCR_FRONTEND_CAPTURE_SEQUENCE"] = str(out)
    env["MCR_FRONTEND_STATE_LOG"] = str(out / "states.txt")
    env["MCR_FRONTEND_SOUND_LOG"] = str(out / "sounds.txt")
    metadata = {"scenario": scenario, "native_executable_sha256": sha256(args.exe),
                "dat_sha256": sha256(args.dat), "font8_sha256": sha256(args.font8),
                "capture_size": [window_width, window_height], "backend": "isolated Xvfb",
                "fixed_preview_phase": env.get("MCR_FRONTEND_PREVIEW_PHASE")}
    game_env = env.copy()
    profile_path = out / scenario["profile"] if "profile" in scenario else None
    profile = ["--profile", str(profile_path)] if profile_path else ["--no-profile"]
    if args.idle_gamepad:
        metadata["enhanced_idle_gamepad_sha256"] = sha256(args.idle_gamepad)
        os.mkfifo(out / "idle-pad")
        game_env.update(LD_PRELOAD=str(args.idle_gamepad.resolve()),
                        MCR_VIRTUAL_GAMEPAD_GAME=str(out / "idle-pad"),
                        MCR_VIRTUAL_GAMEPAD_LOG=str(out / "devices.txt"),
                        SDL_JOYSTICK_HIDAPI="0", SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0x1209/0x4d43",
                        XDG_DATA_HOME=str(out / "user"))
        profile = ["--experience", "enhanced"]
        user = out / "user/mini-car-racing"
        if profile_path:
            profile_path = user / "enhanced/AsphaltDuell.ini"
            profile_path.parent.mkdir(parents=True)
        else:
            profile.append("--no-profile")
    (out / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
    if args.profile_in:
        # A relaunch: the previous session's saved profile, copied.
        if "profile" not in scenario:
            raise RuntimeError("--profile-in needs a scenario profile file")
        shutil.copyfile(args.profile_in, profile_path)
    elif "seed_profile" in scenario:
        profile_path.write_bytes(seeded_profile(scenario["seed_profile"]))
    with (out / "process.log").open("wb") as log:
        process = subprocess.Popen([str(args.exe), "--dat", str(args.dat),
                                    "--font8", str(args.font8), *profile],
                                   cwd=ROOT, env=game_env, stdout=log, stderr=log)
        try:
            smoke.wait_for_capture_after(out, 0, timeout_seconds=15)
            count = 0
            with (out / "actions.jsonl").open("w") as action_log:
                for step in scenario["steps"]:
                    if garage_file:
                        # Written before the input that triggers the redraw.
                        garage_file.write_text(step.get("garage_frames", "") + "\n")
                    before = time.time_ns()
                    action_log.write(json.dumps({"event": "input", "wall_ns": before,
                                                 "step": step}) + "\n")
                    action_log.flush()
                    if step["action"] == "key":
                        if "hold_ms" in step:
                            # A held race key, such as the throttle.
                            smoke.send_input(smoke.KEY_HELPER, step["key"], "320", "240",
                                             "--hold-ms", str(step["hold_ms"]), environment=env)
                        else:
                            smoke.key(step["key"], 320, 240, env)
                    elif step["action"] == "click":
                        smoke.send_input(smoke.CLICK_HELPER, *place(step),
                                         environment=env)
                    elif step["action"] == "move":
                        smoke.send_input(smoke.CLICK_HELPER, *place(step),
                                         "--move-only", environment=env)
                    elif step["action"] in ("press", "release"):
                        smoke.send_input(smoke.CLICK_HELPER, *place(step),
                                         f"--{step['action']}-only", environment=env)
                    elif step["action"] != "wait":
                        raise RuntimeError("unsupported scenario action: " + step["action"])
                    if "await_race_box" in step:
                        # Needs MCR_QA_RACE_BOX_LOG.
                        wait_race_box(out / "process.log", step["await_race_box"],
                                      process)
                    if "await_race_frame" in step:
                        # Captures are renamed after each race, so this names
                        # the current race and cannot reuse an earlier frame.
                        wait_race_frame(out / step["await_race_frame"], process)
                    time.sleep(step.get("sleep", 0))
                    if step.get("screen_capture"):
                        # Race frames have no state log; the screen is not
                        # machine verified and must be checked visually.
                        if process.poll() is not None:
                            raise RuntimeError("native frontend exited in the race")
                        screen_grab(out / (step["capture"] + ".bmp"), env)
                        source = "xvfb-screen"
                    elif step["action"] == "wait":
                        raise RuntimeError("wait steps require screen_capture")
                    elif step["expect"] == "exit":
                        # Quit through the menu: the process must end by itself.
                        if process.wait(timeout=10) != 0:
                            raise RuntimeError("native frontend quit with an error")
                        source = "exit"
                    else:
                        count = wait_state(out / "states.txt", step, count, process)
                        smoke.wait_for_capture_after(out, before)
                        capture = settled_capture(out, settle_seconds)
                        shutil.copyfile(capture, out / (step["capture"] + ".bmp"))
                        count = len((out / "states.txt").read_text().splitlines())
                        source = capture.name
                    if "collect_race_frames" in step:
                        # Race frame names restart with every race session.
                        for frame in out.glob("race[0-9]*.ppm"):
                            frame.rename(out / f"{step['collect_race_frames']}-{frame.name}")
                    action_log.write(json.dumps({"event": "checkpoint", "wall_ns": time.time_ns(),
                                                 "state": step["expect"],
                                                 "capture": source}) + "\n")
                    action_log.flush()
            if scenario["steps"][-1]["expect"] != scenario["expected_final_state"]:
                raise RuntimeError("final checkpoint disagrees with scenario final state")
            if "expected_sounds" in scenario:
                log = out / "sounds.txt"
                heard = ([int(line) for line in log.read_text().split()]
                         if log.exists() else [])
                if heard != scenario["expected_sounds"]:
                    raise RuntimeError(f"menu sound requests differ: {heard}")
            if "expected_players" in scenario:
                # Local player slots and driver emblems of the written profile.
                saved = profile_path.read_bytes()
                found = {
                    "players": [value if value < 128 else value - 256
                                for value in saved[0xb:0xf]],
                    "emblems": [saved[0x330 + i * 0x2e4 + 0x7d] for i in
                                range(len(scenario["expected_players"]["emblems"]))]}
                if found != scenario["expected_players"]:
                    raise RuntimeError(f"saved players differ: {found}")
            if "expected_championship_leagues" in scenario:
                # Record byte +0x7e of the leading drivers.
                saved = profile_path.read_bytes()
                expected = scenario["expected_championship_leagues"]
                found = [saved[0x330 + i * 0x2e4 + 0x7e] for i in range(len(expected))]
                if found != expected:
                    raise RuntimeError(f"saved championship bytes differ: {found}")
            if "expected_settings" in scenario:
                # Options dwords 0 (car graphics) and 1 (shadow, 1 off, 2 on).
                saved = profile_path.read_bytes()
                found = {"car_graphics": int.from_bytes(saved[0:4], "little"),
                         "shadow": int.from_bytes(saved[4:8], "little")}
                if found != scenario["expected_settings"]:
                    raise RuntimeError(f"saved settings differ: {found}")
            if "expected_drivers" in scenario:
                # Driver records of the profile the session wrote.
                saved = profile_path.read_bytes()
                names = [saved[0x330 + i * 0x2e4:][:0x11].split(b"\0")[0].decode("latin-1")
                         for i in range(8)]
                if list(filter(None, names)) != scenario["expected_drivers"]:
                    raise RuntimeError(f"saved drivers differ: {names}")
            if "expected_record_courses" in scenario:
                # Courses whose tick entry (index 160 + course) is positive.
                saved = profile_path.read_bytes()
                found = [course for course in range(35) if int.from_bytes(
                    saved[0x290 + 4 * course:][:4], "little", signed=True) > 0]
                if found != scenario["expected_record_courses"]:
                    raise RuntimeError(f"saved course records differ: {found}")
            if "expected_race_box_log" in scenario:
                # Needs MCR_QA_RACE_BOX_LOG; race screens have no state log.
                found = [line for line in
                         (out / "process.log").read_text(errors="replace").splitlines()
                         if line.startswith("race_box ")]
                if found != scenario["expected_race_box_log"]:
                    raise RuntimeError(f"race box states differ: {found}")
            for comparison in scenario.get("identical_regions", []):
                require_identical_region(
                    out / (comparison["first"] + ".bmp"),
                    out / (comparison["second"] + ".bmp"),
                    tuple(comparison["rect"]))
            collected = [step["collect_race_frames"] for step in scenario["steps"]
                         if "collect_race_frames" in step]
            for entry in filter(None, env.get("MCR_QA_RACE_CAPTURE_TICKS", "").split(",")):
                race, tick = entry.split(":")
                name = f"race{race}_{tick}.ppm"
                for prefix in [label + "-" for label in collected] or [""]:
                    if not (out / (prefix + name)).exists():
                        raise RuntimeError("missing race frame capture " + prefix + entry)
                for first, second in scenario.get("identical_race_frames", []):
                    if (out / f"{first}-{name}").read_bytes() != \
                            (out / f"{second}-{name}").read_bytes():
                        raise RuntimeError(f"race frames differ: {first} {second} {entry}")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=2)
    if args.idle_gamepad:
        devices = (out / "devices.txt").read_text()
        if "game connected 0 " not in devices or "disconnected" in devices:
            raise RuntimeError("the idle gamepad did not stay connected")
        if (user / "AsphaltDuell.ini").exists():
            raise RuntimeError("Enhanced created a Classic profile")
    # Only after all assertions and process cleanup succeed can a cached
    # comparison consume the captures. Interrupted or failed runs have no marker.
    record_success(out, scenario)
    print("PASS:", scenario["name"], "captures:", out)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit("FAIL: " + str(error)) from error
