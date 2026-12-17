#!/usr/bin/env python3
"""Drive the one-player Versus frontend in a private xvfb-run display.

Only P0 receives scripted key spans. The second session checks teardown and
relaunch through the course selector. Keep the output in analysis/raw/.
"""
import argparse
import importlib.util
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("scenario", Path(__file__).with_name("mcr-frontend-scenario.py"))
scenario = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scenario)
smoke = scenario.smoke


def check_stallion_idle(dat, recording):
    """Verify the clip that reached SDL before the countdown, including pitch."""
    # SDL disk capture on the Linux viewer is interleaved stereo float at 48 kHz.
    with recording.open("rb") as f:
        samples = [left for left, _ in struct.iter_unpack("<ff", f.read(48000 * 8))]
    first = next((i for i, v in enumerate(samples) if v != 0), len(samples))
    window = samples[first:first + 4096]
    if len(window) != 4096 or max(map(abs, window)) >= 1:
        raise RuntimeError("missing or clipped idle engine recording")
    with dat.open("rb") as f:
        f.seek(370 * 8)
        offset, length = struct.unpack("<II", f.read(8))
        f.seek(offset)
        clip = f.read(min(length, 4096))
    reference = []
    for i in range(len(window)):
        pos = i * 13913 / 48000
        j = int(pos)
        reference.append((clip[j] - 128 + (clip[j + 1] - clip[j]) * (pos - j)) / 128)
    # The number and distance of audible opponents change the fitted level.
    gain = sum(a*b for a, b in zip(reference, window)) / sum(a*a for a in reference)
    error = sum((a*gain - b)**2 for a, b in zip(reference, window))
    if not (gain > 0 and error < 0.001 * sum(b*b for b in window)):
        raise RuntimeError("idle PCM differs from Stallion engine 370 at 13913 Hz")


def check_stallion_launch(directory, lines, scenario_name, check_exhaust):
    # Snapshots are before the named tick. The first 24 ticks are on
    # clear road, before the full-grid cars can hit P0 in the regression.
    def motion(tick):
        row = next(s for s in lines if s.startswith(f"versus_motion tick={tick} id=0 "))
        return dict(pair.split("=") for pair in row.split()[1:])

    launch = motion(384)
    level = "0" if scenario_name == "stock" else "5"
    if launch["motor"] != level or launch["tires"] != level:
        raise RuntimeError("garage levels did not reach the Versus player")
    if abs(float(launch["speed"]) - (0.738601 if level == "0" else 1.623025)) > 0.001:
        raise RuntimeError(f"unexpected Stallion launch speed: {launch}")
    if scenario_name != "nitro":
        return
    if motion(420)["extra"] != "1" or motion(426)["nitro"] != "163":
        raise RuntimeError("Nitro charge or timer did not follow the scripted press")
    if not check_exhaust:
        return

    # Isolate orange pixels behind the car, excluding the moving road
    # texture. A missing or frozen emitter fails even when the timer runs.
    def flame(tick):
        ppm = (directory / f"race1_{tick}.ppm").read_bytes()
        header, size, depth, pixels = ppm.split(b"\n", 3)
        if (header, size, depth) != (b"P6", b"640 480", b"255"):
            raise RuntimeError("unexpected Stallion capture layout")
        region = b"".join(pixels[(640*y+275)*3:(640*y+311)*3] for y in range(210, 245))
        return bytes(r > 170 and 40 < g < 165 and b < 66 and r > 1.4*g
                     for r, g, b in struct.iter_unpack("BBB", region))

    frames = [flame(t) for t in range(420, 425)]
    if sum(flame(419)) or min(map(sum, frames)) < 100 or len(set(frames)) < 2:
        raise RuntimeError("expected animated exhaust only after the Nitro press")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--car-graphics", type=int, choices=(0, 1, 2), default=1,
                        help="profile Car Graphics; other than Good needs --effects (MCR-17)")
    parser.add_argument("--level", choices=("easy", "medium", "hard"), default="easy")
    parser.add_argument("--computers", type=int, choices=range(8), default=1)
    parser.add_argument("--money", type=int, choices=(10000, 11000, 162000), default=11000)
    parser.add_argument("--laps", type=int, choices=range(1, 9), default=1)
    parser.add_argument("--model", type=int, choices=range(8), default=0)
    parser.add_argument("--emblem", type=int, choices=range(13), default=0)
    parser.add_argument("--stallion", choices=("stock", "upgraded", "nitro"),
                        help="compare a straight launch with garage purchases on model 7")
    parser.add_argument("--record-audio", action="store_true",
                        help="save private SDL disk audio through tick 480")
    parser.add_argument("--seed", type=int, default=10000)
    scenario_group = parser.add_mutually_exclusive_group()
    scenario_group.add_argument("--finish", type=Path, help="P0 key spans completing a lap")
    scenario_group.add_argument("--compare-rematch", type=Path,
                                help="P0 inputs for the Easy single-CPU or Hard seven-CPU rematch")
    scenario_group.add_argument("--idle", action="store_true", help="keep P0 still for the grid comparison")
    scenario_group.add_argument("--compare-grid", action="store_true",
                                help="compare every CPU command and position to the same-seed Original grid")
    scenario_group.add_argument("--observe", action="store_true", help="continue through the CPU lap")
    parser.add_argument("--effects", action="store_true",
                        help="compare full RGB565 frames at the Hard grid's 20-tick render cadence")
    args = parser.parse_args()
    if args.effects and (not args.compare_grid or args.level != "hard"):
        parser.error("--effects requires --compare-grid --level hard")
    if args.compare_rematch:
        sys.path.insert(0, str(ROOT))
        if args.computers == 7:
            from analysis.qa_harness import versus_grid_rematch as versus_rematch
            preset = (0, 0, "hard", 7, 11000, 1, 42)
        else:
            from analysis.qa_harness import versus_rematch
            preset = (0, 0, "easy", 1, 11000, 1, 10000)
        args.finish = args.compare_rematch
        if ((args.model, args.emblem, args.level, args.computers, args.money, args.laps, args.seed)
                != preset or scenario.sha256(args.finish) != versus_rematch.NATIVE_SHA256):
            parser.error("rematch requires the pinned one- or seven-CPU grid and matching pilot script")
    if not 0 <= args.seed < 2**32:
        parser.error("--seed must fit in an unsigned 32-bit integer")
    comparison_grid = None
    if args.compare_grid:
        sys.path.insert(0, str(ROOT))
        from analysis.qa_harness import versus_grid
        defaults = (args.level, args.money, args.laps) == ("medium", 10000, 4)
        if ((args.model, args.emblem, args.computers) != (0, 0, 7) or not (defaults or
                ((args.money, args.laps) == (11000, 1) and
                 (args.level == "hard" or (args.level, args.seed) == ("easy", 10000))))):
            parser.error("grid comparison requires seven CPUs and stock car/paint 0. "
                         "Use Medium defaults, or $11k and one lap on Hard or Easy seed 10000")
        if args.level != "easy":
            comparison_grid = versus_grid.Grid(args.seed, defaults, args.effects, args.car_graphics)
    if args.stallion and (args.model != 7 or args.money != 162000 or args.finish or args.idle
                          or args.observe or args.compare_grid):
        parser.error("Stallion launch requires --model 7 --money 162000 and no other scenario")
    if args.observe and (args.computers, args.money, args.laps, args.seed) != (1, 11000, 1, 10000):
        parser.error("observation requires the two-car reference grid")
    env = smoke.private_display_environment()
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    env["SDL_AUDIO_DRIVER"] = "dummy"
    directory = args.output.resolve()
    if not directory.is_relative_to(ROOT / "analysis/raw"):
        parser.error("store captures under analysis/raw")
    directory.mkdir(parents=True, exist_ok=False)
    if args.record_audio:
        env.update(SDL_AUDIO_DRIVER="disk", SDL_AUDIO_DISK_OUTPUT_FILE=str(directory / "output.raw"))
    state_log = directory / "states.txt"
    process_log = directory / "process.log"
    profile = directory / "profile.ini"
    seed = {"drivers": [["Alpha", args.emblem]], "players": [0]}
    if args.car_graphics != 1:
        if not (args.compare_grid and args.effects):
            parser.error("--car-graphics other than Good requires --compare-grid --effects")
        seed["car_graphics"] = args.car_graphics
    profile.write_bytes(scenario.seeded_profile(seed))
    script = directory / "inputs.txt"
    script.write_text(args.finish.read_text() if args.finish else
                      "0 1 0\n" if args.idle or args.compare_grid else "360 438 5\n438 540 1\n")
    if args.stallion:
        script.write_text("360 550 1\n" + ("420 432 1024\n" if args.stallion == "nitro" else ""))
    audio_log = directory / "audio.csv"
    skid_log = directory / "skids.csv"
    env.update(MCR_AUDIO="1", MCR_AUDIO_EVENT_LOG=str(audio_log),
               MCR_QA_SKID_LOG=str(skid_log),
               MCR_FRONTEND_STATE_LOG=str(state_log), MCR_QA_RACE_BOX_LOG="1",
               MCR_QA_INPUT_SCRIPT=str(script), MCR_QA_RACE_CAPTURE_DIR=str(directory),
               MCR_QA_RACE_CAPTURE_TICKS="1:100,1:380,1:410,1:480,1:1800,1:2950,1:3000,1:4010",
               MCR_QA_RACE_PAUSE_TICKS="1:200", MCR_FRONTEND_CAPTURE_SEQUENCE=str(directory),
               MCR_QA_VERSUS_LOG="1", MCR_QA_VERSUS_SEED=str(args.seed))
    if args.compare_rematch:
        env["MCR_QA_RACE_CAPTURE_TICKS"] += ",1:980"
    if args.effects:
        # The Original render publishes the position used by the next
        # explosion. Extra renders change that position between checkpoints.
        env["MCR_QA_VERSUS_STRIDE20"] = "1"
        env["MCR_QA_RACE_CAPTURE_TICKS"] = ",".join(
            f"1:{tick}" for tick in (100, 380, 480, *versus_grid.EFFECT_TICKS, 4010))
    if args.compare_grid or args.compare_rematch:
        env["MCR_QA_VERSUS_COMMANDS"] = "1"
    if args.stallion:
        env["MCR_QA_VERSUS_MOTION"] = "1"
        env["MCR_QA_RACE_CAPTURE_TICKS"] += ",1:419,1:420,1:421,1:422,1:423,1:424,1:430,1:450"
    exe = args.exe.resolve()
    dat = ROOT / "extracted/asphalt-duell/datfile.dat"
    font = dat.with_name("resources") / "GDATA_CGSYSTEMFONT8.bin"
    print("SHA-256", scenario.sha256(exe), scenario.sha256(dat), scenario.sha256(script), flush=True)
    with process_log.open("wb") as log:
        process = subprocess.Popen([str(exe), "--dat", str(dat), "--font8", str(font),
                                    "--profile", str(profile)], cwd=ROOT, env=env,
                                   stdout=log, stderr=log)
        try:
            def click(x, y):
                smoke.send_input(smoke.CLICK_HELPER, str(x), str(y), environment=env)

            def checkpoint(x, y, expected):
                before = len(state_log.read_text().splitlines()) if state_log.exists() else 0
                if x is None:
                    # A Windows build under Wine maps its window later.
                    deadline = time.monotonic() + 30
                    while True:
                        try:
                            smoke.key("Escape", 320, 240, env)
                            break
                        except subprocess.CalledProcessError:
                            if time.monotonic() > deadline or process.poll() is not None:
                                raise
                            time.sleep(1)
                else:
                    click(x, y)
                scenario.wait_state(state_log, {"expect": expected}, before, process, timeout=30)

            checkpoint(None, None, "main_menu")
            for x, y, state in ((82, 155, "multiplayer_entry"), (78, 399, "split_screen"),
                                (319, 412, "split_screen"), (444, 449, "versus_options"),
                                (320, dict(easy=100, medium=130, hard=161)[args.level], "versus_options"),
                                (386 + round(100*(args.laps-1)/7), 201, "versus_options"),
                                (386 + round(100*args.computers/7), 234, "versus_options"),
                                ({10000:380, 11000:386, 162000:486}[args.money], 267, "versus_options"), (231, 300, "vehicle_selector"),
                                *((528, 368, "vehicle_selector"),) * args.model,
                                (439, 432, "championship_menu")):
                checkpoint(x, y, state)
                if y in (100, 130, 161):
                    shutil.copyfile(scenario.settled_capture(directory, .5), directory / "difficulty.bmp")
                if y == 267:
                    shutil.copyfile(scenario.settled_capture(directory, .5), directory / "options.bmp")
            if args.stallion in ("upgraded", "nitro"):
                garage = "championship_garage"
                checkpoint(170, 441, garage)
                for xy in [(203, 193)] * 5 + [(184, 106)] * 5:
                    checkpoint(*xy, garage)
                if args.stallion == "nitro":
                    checkpoint(572, 357, garage)
                    checkpoint(252, 402, garage)
                shutil.copyfile(scenario.settled_capture(directory, .3), directory / "garage.bmp")
                checkpoint(596, 456, "championship_menu")
            checkpoint(55, 440, "course_selector")
            click(443, 449)
            scenario.wait_race_box(process_log, 1, process)
            click(319, 296)  # Resume
            scenario.wait_race_frame(directory / "race1_480.ppm", process)
            if args.stallion:
                check_stallion_launch(directory, process_log.read_text(errors="replace").splitlines(),
                                      args.stallion, args.seed == 10000 and args.level == "hard"
                                      and args.computers in (0, 7) and args.emblem == 8)
            if args.record_audio:
                # SDL truncates its output on each device open. Preserve the race
                # while it is still running, before returning to the frontend.
                shutil.copyfile(directory / "output.raw", directory / "race1-start.raw")
                if (args.model, args.computers, args.money, args.seed) == (7, 7, 162000, 10000):
                    check_stallion_idle(dat, directory / "race1-start.raw")
            if args.observe or comparison_grid is not None:
                scenario.wait_race_frame(directory / "race1_4010.ppm", process)
            if args.observe:
                lines = process_log.read_text(errors="replace").splitlines()
                def read_state(tick, slot):
                    row, = [s for s in lines if s.startswith(f"versus_state tick={tick} id={slot} ")]
                    return dict(pair.split("=") for pair in row.split()[1:])
                if read_state(3960, 1)["lock"] != "1":
                    raise RuntimeError("computer did not finish the lap")
                if args.level == "hard":
                    if read_state(3000, 0)["active"] != "0" or read_state(3120, 0)["active"] != "1":
                        raise RuntimeError("missing Hard destruction or respawn")
            if args.finish:
                scenario.wait_state(state_log, {"expect": "race_results"}, 0, process, timeout=180)
                boxes = 1
            else:
                smoke.key("Escape", 320, 240, env)
                scenario.wait_race_box(process_log, 2, process)
                checkpoint(319, 261, "race_results")
                boxes = 2
            shutil.copyfile(scenario.settled_capture(directory, .2), directory / "results.bmp")
            checkpoint(319, 386, "overall_rating")
            shutil.copyfile(scenario.settled_capture(directory, .2), directory / "rating.bmp")
            checkpoint(319, 386, "championship_menu")
            shutil.copyfile(scenario.settled_capture(directory, .2), directory / "return.bmp")
            checkpoint(55, 440, "course_selector")
            # The next race reopens the log. Preserve the completed first run.
            shutil.copyfile(audio_log, directory / "race1-audio.csv")
            # A wheel can only continue its own stepped raster endpoint.
            # A gap starts at the projected wheel, even if another car slid.
            shutil.copyfile(skid_log, directory / "race1-skids.csv")
            trails = {}
            for row in skid_log.read_text().splitlines()[1:]:
                tick, driver, wheel, x, y, sx, sy, _, _, ex, ey = map(int, row.split(","))
                if not (0 <= driver <= args.computers and 0 <= wheel < 4):
                    raise RuntimeError(f"invalid tire owner at {tick}: {driver}/{wheel}")
                previous = trails.get((driver, wheel))
                expected_start = previous[1:] if previous and previous[0] + 1 == tick else (x, y)
                if (sx, sy) != expected_start:
                    raise RuntimeError(f"wrong tire trail at {tick}: {driver}/{wheel}")
                trails[driver, wheel] = tick, ex, ey
            if (args.level, args.model, args.computers, args.laps, args.money, args.seed) == (
                    "hard", 7, 7, 4, 162000, 10000) and scenario.sha256(script) == (
                    "74960062dacfed533f37222bf93bd06a9893d20472232c6b19e396e918f32030"):
                if len(trails) != 32:
                    raise RuntimeError("missing driver or wheel in the full-grid skid replay")
            events = [tuple(map(int, row.split(",")[:2]))
                      for row in audio_log.read_text().splitlines()[1:]]
            countdown = [(tick, key) for tick, key in events if key in (360, 361)]
            if countdown != [(119, 360), (239, 360), (359, 361)]:
                raise RuntimeError(f"missing or duplicated countdown cues: {countdown}")
            finish = [tick for tick, key in events if key in (362, 363)]
            if any(tick < 480 for tick in finish) or len(finish) > args.computers + 1:
                raise RuntimeError("premature or repeated finish sound")
            if args.finish and args.computers and not finish:
                raise RuntimeError("missing finish sound")
            (directory / "race1_100.ppm").unlink()
            click(443, 449)
            scenario.wait_race_box(process_log, boxes + 1, process)
            scenario.wait_race_frame(directory / "race1_100.ppm", process)
            if args.compare_rematch:
                # Each selector launch starts a new drive loop at QA race 1.
                (directory / "race1_980.ppm").unlink()
                click(319, 296)
                scenario.wait_race_frame(directory / "race1_980.ppm", process)
                smoke.key("Escape", 320, 240, env)
                scenario.wait_race_box(process_log, boxes + 2, process)
            checkpoint(319, 261, "race_results")
            expected = f"versus_grid participants={1 + args.computers} difficulty={args.level} laps={args.laps} money={args.money}"
            lines = process_log.read_text(errors="replace").splitlines()
            setup = [dict(pair.split("=") for pair in line.split()[1:])
                     for line in lines if line.startswith("versus_setup ")]
            if not any(f"vehicle_model={args.model} vehicle_variant={args.emblem} " in line
                       for line in lines):
                raise RuntimeError("wrong local car or paint")
            expected_results = None
            if args.compare_rematch and args.computers == 1:
                expected_results = [
                    "versus_result id=1 extras=100 total=1700 points=1000 credits=700",
                    "versus_result id=0 extras=200 total=1600 points=600 credits=2800",
                ]
                expected_setup = ("2", "700", "0")
            elif args.finish and args.model == 0 and scenario.sha256(script) in (
                    "b553fb9225549da044d4ef3992a76c55b2af4b8aca6a985a70e314dde1e886ba",
                    "2bc9588d457c6ca90a1c44831125d26aadb1d73bc92c817e04e04be76b86e7a6"
            ) and (args.level, args.computers, args.laps, args.seed, args.money) == (
                    "easy", 1, 1, 10000, 11000):
                expected_results = [
                    "versus_result id=0 extras=300 total=1900 points=1000 credits=3100",
                    "versus_result id=1 extras=0 total=1400 points=600 credits=400",
                ]
                expected_setup = ("2", "400", "1")
            results = [s for s in lines if s.startswith("versus_result ")]
            if len(results) != 2 * (1 + args.computers):
                raise RuntimeError("expected one result per participant on each exit")
            if expected_results is not None:
                if results[:1 + args.computers] != expected_results:
                    raise RuntimeError("wrong Versus result or post-race credits")
                if len(setup) != 2 or (setup[1]["level"], setup[1]["credits"], setup[1]["grid"]) != expected_setup:
                    raise RuntimeError("wrong CPU purchase or grid position after finish")
            if len(setup) != 2 * args.computers:
                raise RuntimeError("missing CPU setup on course relaunch")
            for first, second in zip(setup[:args.computers], setup[args.computers:], strict=True):
                for key in ("seed", "id", "profile", "model", "paint"):
                    if first[key] != second[key]:
                        raise RuntimeError(f"CPU {first['id']} changed {key} on relaunch")
            if lines.count(expected) != 2:
                raise RuntimeError("wrong roster, level, laps or relaunch")
            for slot in range(1, args.computers + 1):
                state = f"versus_state tick=480 id={slot} "
                if state not in process_log.read_text(errors="replace"):
                    raise RuntimeError(f"missing running CPU slot {slot}")
            print("PASS", args.level, args.computers, "finish" if args.finish else "cancel", "relaunch")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
    if args.compare_rematch:
        versus_rematch.check_frontend(process_log, dat)
    if args.compare_grid:
        versus_grid.check_frontend(process_log, dat, comparison_grid)


if __name__ == "__main__":
    main()
