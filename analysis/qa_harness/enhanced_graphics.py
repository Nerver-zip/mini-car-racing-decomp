#!/usr/bin/env python3
"""Check Enhanced graphics against Classic, the port's own reference.

Enhanced pictures differ from the original on purpose, so nothing here compares
with the original game or supports a fidelity claim. Two things are checked:

* the simulation, sounds, menu states and saves are the same as in Classic;
* on whole original pixels with original art (only "wide" on, in a 640x480
  window) the picture is the Classic one, except for rounding along the edges
  of cars, in smoke and in translucent boxes.

  race   Time Trial laps with the autopilot, drawn offscreen (courses 0-34)
  menus  frontend scenarios, on a private Xvfb display

Both need the local game data. Pictures stay under analysis/raw.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "extracted/asphalt-duell/datfile.dat"
FEATURES = {"native": "hd-rendering", "wide": "widescreen", "textures": "enhanced-textures",
            "filter": "texture-filtering", "warning": "shortcut-warning"}
VISIBLE = 8  # levels of 255; RGB565 itself has steps of 4 to 8


def quiet_environment() -> dict:
    """No window on the desktop and no sound."""
    env = {k: v for k, v in os.environ.items()
           if k not in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY")}
    env["SDL_AUDIO_DRIVER"] = "dummy"
    return env


def difference(first: Path, second: Path) -> float:
    """The share of pixels that differ visibly, in percent."""
    from PIL import Image, ImageChops
    with Image.open(first) as a, Image.open(second) as b:
        if a.size != b.size:
            raise ValueError(f"{second} has another size than {first}")
        red, green, blue = ImageChops.difference(a.convert("RGB"), b.convert("RGB")).split()
        histogram = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()
    return 100.0 * sum(histogram[VISIBLE + 1:]) / sum(histogram)


def drive(viewer: Path, out: Path, course: int, ticks: list[int], size: str,
          graphics: str | None, art: Path | None) -> None:
    out.mkdir(parents=True)
    (out / "inputs.txt").write_text("0 1 0\n")
    env = quiet_environment() | {
        "SDL_VIDEO_DRIVER": "offscreen", "MCR_QA_AUTOPILOT": "1",
        "MCR_QA_INPUT_SCRIPT": str(out / "inputs.txt"),
        "MCR_QA_RACE_CAPTURE_DIR": str(out),
        "MCR_QA_RACE_CAPTURE_TICKS": ",".join(f"1:{t}" for t in ticks)}
    width, height = size.split("x")
    command = [viewer, "--drive", "--time-trial", "--no-audio", "--size", width, height,
               "--drive-diagnostic-trace", out / "trace.csv",
               "--course", str(course), "--model", str(course % 8), "--variant", str(course % 13)]
    if graphics:
        command += ["--graphics", graphics]
    if art:
        command += ["--art-cache", art, "--art", "mix-1/2"]
    last = out / f"race1_{ticks[-1]}.ppm"
    with (out / "log.txt").open("wb") as log:
        process = subprocess.Popen([str(part) for part in command], cwd=ROOT, env=env,
                                   stdout=log, stderr=log)
        deadline = time.monotonic() + 300
        while not last.exists() and process.poll() is None and time.monotonic() < deadline:
            time.sleep(0.05)
        time.sleep(0.3)
        process.terminate()
        process.wait(timeout=20)
    if not last.exists():
        raise RuntimeError(f"no picture of tick {ticks[-1]}; see {out / 'log.txt'}")


def same_trace(first: Path, second: Path, tick: int) -> int:
    """Rows both runs have up to `tick`; raises at the first difference."""
    a, b = (path.read_text().splitlines()[: tick + 1] for path in (first, second))
    rows = min(len(a), len(b))
    if rows < tick // 2:
        raise ValueError(f"only {rows} simulation rows")
    for row, (x, y) in enumerate(zip(a, b)):
        if x != y:
            raise ValueError(f"the simulation differs in row {row}: {x} / {y}")
    return rows


def race(args: argparse.Namespace) -> bool:
    good = True
    for course in args.courses:
        out = args.output / f"course{course}"
        if out.exists():
            shutil.rmtree(out)
        drive(args.viewer, out / "classic", course, args.ticks, "640x480", None, None)
        drive(args.viewer, out / "whole-pixels", course, args.ticks, "640x480", "wide", None)
        drive(args.viewer, out / "enhanced", course, args.ticks, args.size,
              "native,wide,textures,filter", args.art)
        shares = [difference(out / "classic" / f"race1_{t}.ppm",
                             out / "whole-pixels" / f"race1_{t}.ppm") for t in args.ticks]
        try:
            rows = min(same_trace(out / "classic/trace.csv", out / other / "trace.csv",
                                  args.ticks[-1]) for other in ("whole-pixels", "enhanced"))
            simulation = f"{rows} equal simulation rows"
        except ValueError as error:
            simulation = str(error)
            good = False
        good = good and max(shares) <= args.limit
        print(f"course {course}: {max(shares):.3f}% of pixels differ at most; {simulation}",
              flush=True)
    return good


def run_scenario(name: str, exe: Path, window: str = "640x480") -> Path:
    scenario = ROOT / f"analysis/qa_harness/scenarios/frontend-{name}.json"
    done = subprocess.run(
        ["xvfb-run", "-a", "-s", f"-screen 0 {window}x24", sys.executable,
         "analysis/scripts/mcr-frontend-scenario.py", "--window", window,
         "--fixed-previews", "--exe", str(exe), str(scenario)],
        cwd=ROOT, env=quiet_environment(), capture_output=True, text=True, errors="replace")
    found = re.search(r"^PASS: \S+ captures: (.+)$", done.stdout, re.MULTILINE)
    if done.returncode or not found:
        raise RuntimeError((done.stdout + done.stderr).strip().splitlines()[-1])
    out = Path(found[1])
    for frame in out.glob("frontend-*.bmp"):  # every redraw; about a megabyte each
        if re.fullmatch(r"frontend-\d+\.bmp", frame.name):
            frame.unlink()
    return out


def pictures(name: str, first: Path, second: Path) -> list[tuple[float, str]]:
    """Difference of every picture of a scenario, the largest first."""
    steps = json.loads((ROOT / f"analysis/qa_harness/scenarios/frontend-{name}.json").read_text())
    frames = {f.name for out in (first, second) for f in out.glob("race*_*.ppm")}
    # A live screen shot of a race is taken by the clock, so its race tick varies.
    # Where frames are saved at exact ticks, those are compared instead.
    live = {f"{step['capture']}.bmp" for step in steps["steps"]
            if step.get("screen_capture")} if frames else set()
    names = frames | {f.name for f in second.glob("*.bmp")} - live
    return sorted(((difference(first / n, second / n), n) for n in names), reverse=True)


def menus(args: argparse.Namespace) -> bool:
    from analysis.qa_harness.classic_regression import compare
    good = True
    with tempfile.TemporaryDirectory() as temporary:
        enhanced = Path(temporary) / "enhanced"
        enhanced.write_text(f'#!/bin/sh\ncd "{ROOT}" && exec "{sys.executable}" -m '
                            f'analysis.qa_harness.enhanced_graphics game wide "{args.exe}" "$@"\n')
        enhanced.chmod(enhanced.stat().st_mode | stat.S_IXUSR)
        for name in args.scenarios:
            try:
                first, second = run_scenario(name, args.exe), run_scenario(name, enhanced)
                mismatches = compare(first, second)["mismatches"]
                mismatches.pop("race", None)  # race frames are pictures too
                worst = pictures(name, first, second)[0]
            except (RuntimeError, ValueError, OSError) as error:
                print(f"{name}: FAILED {error}", flush=True)
                good = False
                continue
            good = good and not mismatches and worst[0] <= args.limit
            print(f"{name}: {worst[0]:.3f}% of pixels differ at most ({worst[1]}); "
                  f"states, sounds and saves {'differ: ' + str(mismatches) if mismatches else 'equal'}",
                  flush=True)
    return good


def game(args: argparse.Namespace) -> int:
    """Stand in for the game: Enhanced with these features on the caller's Classic arguments."""
    profile = None
    options = list(args.arguments)
    if "--profile" in options:
        at = options.index("--profile")
        profile = Path(options[at + 1])
        del options[at:at + 2]
    on = args.features.split(",")
    with tempfile.TemporaryDirectory() as temporary:
        user = Path(temporary) / "mini-car-racing"
        save = user / "enhanced/AsphaltDuell.ini"
        save.parent.mkdir(parents=True)
        if profile and profile.is_file():
            shutil.copyfile(profile, save)
        (user / "enhancements.json").write_text(json.dumps(
            {"schema": 1, "experience": "enhanced",
             "features": {key: name in on for name, key in FEATURES.items()}}))
        if args.art:
            (user / "enhanced-art").symlink_to(args.art.resolve())
        if args.window:
            options += ["--resolution", args.window]
        process = subprocess.Popen([args.exe, "--experience", "enhanced", *options],
                                   env=os.environ | {"XDG_DATA_HOME": temporary})
        for number in (signal.SIGTERM, signal.SIGINT):
            signal.signal(number, lambda *_: process.terminate())
        # Scenarios read the save while the game runs, so mirror every change.
        seen = save.stat().st_mtime_ns if save.is_file() else None
        while True:
            code = process.poll()
            if profile and save.is_file() and save.stat().st_mtime_ns != seen:
                seen = save.stat().st_mtime_ns
                part = profile.with_suffix(".part")
                shutil.copyfile(save, part)
                part.replace(profile)
            if code is not None:
                return code
            time.sleep(0.02)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    one = commands.add_parser("race")
    one.add_argument("courses", type=int, nargs="+", choices=range(35), metavar="COURSE")
    one.add_argument("--viewer", type=Path, default=ROOT / "build/release/mcr_race_viewer")
    one.add_argument("--ticks", type=int, nargs="+", default=[100, 480, 900, 1500, 2400])
    one.add_argument("--size", default="1920x1080", help="of the run with every feature on")
    one.add_argument("--art", type=Path, help="enhanced-art folder; otherwise original art")
    one.add_argument("--limit", type=float, default=1.0, metavar="PERCENT")
    one.add_argument("--output", type=Path, default=ROOT / "analysis/raw/enhanced-graphics/race")
    two = commands.add_parser("menus")
    two.add_argument("scenarios", nargs="+", metavar="NAME", help="frontend-NAME.json")
    two.add_argument("--exe", type=Path, default=ROOT / "build/release/mini-car-racing")
    two.add_argument("--limit", type=float, default=1.0, metavar="PERCENT")
    three = commands.add_parser("game", help="used by the menus check")
    three.add_argument("--art", type=Path, help="enhanced-art folder")
    three.add_argument("--window", metavar="WxH")
    three.add_argument("features")
    three.add_argument("exe")
    three.add_argument("arguments", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.command == "game":
        return game(args)
    if not DATA.is_file():
        print("SKIP: no local game data")
        return 77
    good = race(args) if args.command == "race" else menus(args)
    print("PASS" if good else "FAIL")
    return 0 if good else 1


if __name__ == "__main__":
    raise SystemExit(main())
