#!/usr/bin/env python3
"""Compares what a frame costs on original courses and on tracks of the experimental league.

  experimental_league_times.py --out build/evidence/times --original 1 9 17 25 33 --tracks 1 5 7

Races each course for --seconds with the throttle held, in a private window,
and prints the times that the game reports with MCR_QA_FRAME_TIMES=1. Without a
graphics card on the private display the processor draws, so only the
comparison counts. Use an idle machine.
"""
import argparse
import json
from pathlib import Path
import re
import sys
import tempfile
import time

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from analysis.qa_harness.experimental_league import choose_car, first_driver, league_of, open_cars, open_league, rows
from analysis.qa_harness.menu_driver import ROOT, game

LINE = re.compile(r"frame_times=(\w+) \w+=(\d+) median_ms=([\d.]+) mean_ms=[\d.]+ p99_ms=([\d.]+)")


def measure(args, name: str, choose) -> dict:
    out = args.out / name
    out.mkdir(parents=True, exist_ok=True)
    keys = out / "throttle.keys"
    keys.write_text("365 100000 1\n")
    extra = dict(MCR_QA_INPUT_SCRIPT=str(keys), MCR_QA_INPUT_RACES="1", MCR_QA_INPUT_PACED="1", MCR_QA_FRAME_TIMES="1")
    command = [args.game, "--experience", "enhanced", "--data", args.data, "--resolution", "{}x{}".format(*args.size)]
    with tempfile.TemporaryDirectory(prefix="mcr-times-") as home:
        if args.plain:
            settings = Path(home) / "mini-car-racing/enhancements.json"
            settings.parent.mkdir()
            settings.write_text(json.dumps({"schema": 1, "experience": "enhanced", "features": {"enhanced-textures": False}}))
        with game(command, Path(home), tuple(args.size), extra, out / "game.log") as (desk, process):
            time.sleep(2.5), desk.focus(), desk.tap("Escape"), time.sleep(1.8)
            first_driver(desk), open_cars(desk), choose_car(desk, args.car), choose(desk)
            time.sleep(.8), desk.click(440, 449), time.sleep(args.seconds)
            desk.picture().save(out / "race.png")  # shows which course it was
            status = Path(f"/proc/{process.pid}/status").read_text()
    result = {"course": name, "peak_mb": int(re.search(r"VmHWM:\s+(\d+)", status)[1]) // 1024}
    for kind, count, median, high in LINE.findall((out / "game.log").read_text()):
        result[kind] = {"count": int(count), "median_ms": float(median), "p99_ms": float(high)}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", type=Path, default=ROOT / "build/release/mini-car-racing")
    parser.add_argument("--data", type=Path, default=ROOT / "extracted/asphalt-duell")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--original", nargs="*", type=int, default=[], help="original courses, 1 to 35")
    parser.add_argument("--tracks", nargs="*", type=int, default=[], help="new tracks, from 1")
    parser.add_argument("--plain", action="store_true", help="switch the pictures in high definition off")
    parser.add_argument("--car", type=int, default=4)
    parser.add_argument("--seconds", type=float, default=20)
    parser.add_argument("--size", nargs=2, type=int, default=(1280, 720))
    args = parser.parse_args()
    args.game, args.data, args.out = (p.resolve() for p in (args.game, args.data, args.out))

    def original(number: int):
        def choose(desk):
            league, stage = divmod(number - 1, 5)
            for _ in range(league):
                desk.click(582, 238), time.sleep(.35)
            for _ in range(stage):
                desk.click(512, 241), time.sleep(.35)
        return choose

    places = rows(league_of(args.game.parent / "assets"))

    def track(number: int):
        return lambda desk: (open_league(desk), desk.click(*places[number - 1]))

    for number in args.original:
        print(json.dumps(measure(args, f"original-{number}", original(number))), flush=True)
    for number in args.tracks:
        print(json.dumps(measure(args, f"track-{number}", track(number))), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
