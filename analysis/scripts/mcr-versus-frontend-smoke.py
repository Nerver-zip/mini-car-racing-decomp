#!/usr/bin/env python3
"""Drive the one-player Versus frontend in a private xvfb-run display.

Only P0 receives scripted key spans. The second session checks teardown and
relaunch through the course selector. Keep the output in analysis/raw/.
"""
import argparse
import importlib.util
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("scenario", Path(__file__).with_name("mcr-frontend-scenario.py"))
scenario = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scenario)
smoke = scenario.smoke


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--level", choices=("easy", "medium", "hard"), default="easy")
    parser.add_argument("--computers", type=int, choices=range(8), default=1)
    parser.add_argument("--money", type=int, choices=(10000, 11000, 162000), default=11000)
    parser.add_argument("--laps", type=int, choices=range(1, 9), default=1)
    parser.add_argument("--seed", type=int, default=10000)
    scenario_group = parser.add_mutually_exclusive_group()
    scenario_group.add_argument("--finish", type=Path, help="P0 key spans completing a lap")
    scenario_group.add_argument("--idle", action="store_true", help="keep P0 still for the grid comparison")
    scenario_group.add_argument("--observe", action="store_true", help="continue through the CPU lap")
    args = parser.parse_args()
    if args.observe and (args.computers, args.money, args.laps, args.seed) != (1, 11000, 1, 10000):
        parser.error("observation requires the two-car reference grid")
    env = smoke.private_display_environment()
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    directory = args.output.resolve()
    if not directory.is_relative_to(ROOT / "analysis/raw"):
        parser.error("store captures under analysis/raw")
    directory.mkdir(parents=True, exist_ok=False)
    state_log = directory / "states.txt"
    process_log = directory / "process.log"
    profile = directory / "profile.ini"
    profile.write_bytes(scenario.seeded_profile({"drivers": [["Alpha", 0]], "players": [0]}))
    script = directory / "inputs.txt"
    script.write_text(args.finish.read_text() if args.finish else
                      "0 1 0\n" if args.idle else "360 438 5\n438 540 1\n")
    env.update(MCR_FRONTEND_STATE_LOG=str(state_log), MCR_QA_RACE_BOX_LOG="1",
               MCR_QA_INPUT_SCRIPT=str(script), MCR_QA_RACE_CAPTURE_DIR=str(directory),
               MCR_QA_RACE_CAPTURE_TICKS="1:100,1:380,1:410,1:480,1:1800,1:2950,1:3000,1:4010",
               MCR_QA_RACE_PAUSE_TICKS="1:200", MCR_FRONTEND_CAPTURE_SEQUENCE=str(directory),
               MCR_QA_VERSUS_LOG="1", MCR_QA_VERSUS_SEED=str(args.seed))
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
                    smoke.key("Escape", 320, 240, env)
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
                                (439, 432, "championship_menu"), (55, 440, "course_selector")):
                checkpoint(x, y, state)
                if y in (100, 130, 161):
                    shutil.copyfile(scenario.settled_capture(directory, .5), directory / "difficulty.bmp")
                if y == 267:
                    shutil.copyfile(scenario.settled_capture(directory, .5), directory / "options.bmp")
            click(443, 449)
            scenario.wait_race_box(process_log, 1, process)
            click(319, 296)  # Resume
            scenario.wait_race_frame(directory / "race1_480.ppm", process)
            if args.observe:
                scenario.wait_race_frame(directory / "race1_4010.ppm", process)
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
                shutil.copyfile(scenario.settled_capture(directory, .2), directory / "results.bmp")
                checkpoint(319, 386, "overall_rating")
                shutil.copyfile(scenario.settled_capture(directory, .2), directory / "rating.bmp")
                checkpoint(319, 386, "championship_menu")
                shutil.copyfile(scenario.settled_capture(directory, .2), directory / "return.bmp")
                checkpoint(55, 440, "course_selector")
                boxes = 1
            else:
                smoke.key("Escape", 320, 240, env)
                scenario.wait_race_box(process_log, 2, process)
                checkpoint(319, 261, "course_selector")
                boxes = 2
            (directory / "race1_100.ppm").unlink()
            click(443, 449)
            scenario.wait_race_box(process_log, boxes + 1, process)
            scenario.wait_race_frame(directory / "race1_100.ppm", process)
            checkpoint(319, 261, "course_selector")
            expected = f"versus_grid participants={1 + args.computers} difficulty={args.level} laps={args.laps} money={args.money}"
            lines = process_log.read_text(errors="replace").splitlines()
            setup = [s for s in lines if s.startswith("versus_setup ")]
            if args.finish and scenario.sha256(script) == (
                    "b553fb9225549da044d4ef3992a76c55b2af4b8aca6a985a70e314dde1e886ba"
            ) and (args.level, args.computers, args.laps, args.seed, args.money) == (
                    "easy", 1, 1, 10000, 11000):
                expected_results = [
                    "versus_result id=0 extras=300 total=1900 points=1000 credits=3100",
                    "versus_result id=1 extras=0 total=1400 points=600 credits=3100",
                ]
                if [s for s in lines if s.startswith("versus_result ")] != expected_results:
                    raise RuntimeError("wrong Versus result or post-race credits")
            if len(setup) != 2 * args.computers or setup[:args.computers] != setup[args.computers:]:
                raise RuntimeError("roster changed on course relaunch")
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


if __name__ == "__main__":
    main()
