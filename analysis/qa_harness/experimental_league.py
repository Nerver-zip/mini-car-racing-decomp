#!/usr/bin/env python3
"""Plays tracks of the experimental league in the real game, from the menu to the result.

  experimental_league.py --game build/release/mini-car-racing --data extracted/asphalt-duell \
      --keys DIR --out DIR --tracks 1 4 --car 4

It opens the league through Time Trial on a private display, picks each track
and car with the mouse and feeds the race the key presses that
`track_studio drive` found (DIR/keys/<id>-<car>.keys). The finish that the game
then reports is its own: only the keys come from outside.
"""
import argparse
import json
from pathlib import Path
import shutil
import sys
import time

from PIL import ImageChops

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from analysis.qa_harness.menu_driver import ROOT, game


def first_driver(desk):
    """The questions of a fresh profile."""
    desk.click(320, 296), time.sleep(1.5)
    desk.tap("Return"), time.sleep(1.5)
    desk.tap("Return"), time.sleep(1.8)


def open_cars(desk):
    """From the main menu to the choice of a car for a time trial."""
    desk.turn_page(lambda: desk.click(80, 110))
    desk.turn_page(lambda: desk.click(95, 400))
    desk.click(95, 244), time.sleep(.5)  # include/mcr/app/mode_menu.hpp
    desk.turn_page(lambda: desk.click(430, 411))


def choose_car(desk, car: int):
    for _ in range(car):
        desk.click(530, 376), time.sleep(.35)
    desk.turn_page(lambda: desk.click(440, 430))


def open_league(desk):
    for _ in range(8):
        desk.click(582, 238), time.sleep(.25)


def rows(league: dict):
    """Where the list shows every track: `experimental_blocks` in experimental_league.hpp."""
    sizes = [len(series["tracks"]) for series in league["series"]]
    best = None
    for cut in range(sum(sizes), 0, -1):
        bottom, places, split, first = [168, 168], [], False, 0
        for size in sizes:
            middle = min(max(cut, first), first + size)
            split |= first < middle < first + size
            for start, end in ((first, middle), (middle, first + size)):
                if start < end:
                    column = int(start >= cut)
                    places += [((88, 260)[column], bottom[column] + 21 + 14 * i) for i in range(end - start)]
                    bottom[column] += 14 * (end - start + 1) + 4
            first += size
        cost = max(bottom) - 4 + 42 * split
        if max(bottom) - 4 <= 440 and (best is None or cost < best[0]):
            best = cost, places
    return best[1]


def league_of(assets: Path) -> dict:
    package = sorted((assets / "experimental-league").iterdir())[-1]
    return json.loads((package / "league.json").read_text())


def play(args, place: tuple, track: dict, car: int):
    out = args.out / track["id"]
    out.mkdir(parents=True, exist_ok=True)
    keys = args.keys / f"{track['id']}-{car}.keys"
    last = int(keys.read_text().split()[-2])
    every = args.every
    ticks = list(range(330, last + 200, every)) if every else []
    shots = sorted(set(ticks) | set(args.at) | {int(360 + (last - 360) * k / (args.shots + 1)) for k in range(1, args.shots + 1)})
    extra = dict(MCR_QA_INPUT_SCRIPT=str(keys.resolve()), MCR_QA_RACE_CAPTURE_DIR=str(out.resolve()),
                 MCR_QA_RACE_CAPTURE_TICKS=",".join(f"1:{t}" for t in shots), MCR_QA_INPUT_RACES="1")
    home = args.out / "home" / f"{track['id']}-{car}"
    size = tuple(args.size)
    with game([args.game, "--experience", "enhanced", "--data", args.data, "--resolution", "{}x{}".format(*size), *args.option], home, size, extra, out / "game.log") as (desk, process):
        fresh = not (home / "mini-car-racing/enhanced/AsphaltDuell.ini").exists()
        time.sleep(2.5), desk.focus(), desk.tap("Escape"), time.sleep(1.8)
        if fresh:
            first_driver(desk)
        open_cars(desk)
        choose_car(desk, car)
        open_league(desk)
        desk.click(*place), time.sleep(.8)
        desk.picture().save(out / "menu.png")
        desk.click(440, 449)
        file = home / "mini-car-racing/enhanced/ExperimentalLeague.json"
        # The keys run ahead of the clock. The question "Race again?" stops
        # everything, so a picture that stands still is the end of the race.
        end = time.monotonic() + args.patience
        time.sleep(4)
        while time.monotonic() < end and process.poll() is None:
            one = desk.picture()
            time.sleep(.7)
            if ImageChops.difference(one, desk.picture()).getbbox() is None:
                break
        desk.picture().save(out / "finish.png")
        desk.click(407, 297), time.sleep(3)  # "No"
        desk.picture().save(out / "after.png")
        record = json.loads(file.read_text()) if file.exists() else {}
        return dict(track=track["id"], car=car, finished=file.exists(), records=record, alive=process.poll() is None)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", type=Path, default=ROOT / "build/release/mini-car-racing")
    parser.add_argument("--data", type=Path, default=ROOT / "extracted/asphalt-duell")
    parser.add_argument("--assets", type=Path, help="folder of asset packages (default: beside the game)")
    parser.add_argument("--keys", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--tracks", nargs="*", type=int, help="numbers from 1; all by default")
    parser.add_argument("--car", type=int, default=4)
    parser.add_argument("--shots", type=int, default=4, help="pictures spread over the race")
    parser.add_argument("--every", type=int, default=0, help="one more picture every so many ticks")
    parser.add_argument("--at", nargs="*", type=int, default=[], help="more pictures at these ticks")
    parser.add_argument("--size", nargs=2, type=int, default=(640, 480))
    parser.add_argument("--patience", type=float, default=150)
    parser.add_argument("--option", action="append", default=[], help="passed on to the game")
    args = parser.parse_args()
    args.game, args.data, args.keys, args.out = (p.resolve() for p in (args.game, args.data, args.keys, args.out))
    league = league_of(args.assets or args.game.parent / "assets")
    tracks = [track for series in league["series"] for track in series["tracks"]]
    places = rows(league)
    failures = 0
    for number in args.tracks or range(1, len(tracks) + 1):
        for left in (2, 1, 0):
            try:
                result = play(args, places[number - 1], tracks[number - 1], args.car)
                break
            except RuntimeError as error:
                # A busy computer can miss a click in the menu. Once more, with a new profile.
                print(f"{tracks[number - 1]['id']}: {error}, {left} more tries", file=sys.stderr, flush=True)
                shutil.rmtree(args.out / "home" / f"{tracks[number - 1]['id']}-{args.car}", ignore_errors=True)
                if not left:
                    raise
        failures += not result["finished"]
        print(json.dumps(result), flush=True)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
