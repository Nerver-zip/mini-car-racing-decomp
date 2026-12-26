#!/usr/bin/env python3
"""Measures how the tracks of the experimental league drive, with the detector of the live review.

  league_drive_metrics.py build/release/experimental-league --json after.json
  league_drive_metrics.py OLD NEW --tracks sakura clockwork

Each folder is one that `mcr_track_studio build` and `check` have filled: courses, descriptions and
the key presses that the test driver found for all eight cars. `mcr_review_replay` plays them without
a window and reports every tick. With two folders the table shows both, for the same driver, cars and
rules, so only the tracks differ. Needs the owner's game data.

  league_drive_metrics.py OLD NEW --at motherboard:-0.85:3.78:0.03

says how many ticks the cars spend near a place (u, v and height), and how many of these they are
hidden, off the ground or over nothing. `hidden` is what makes the game show its arrow.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CARS = range(8)
REACH, LEVEL = .8, .25  # what counts as near a place, along the ground and in height


def inputs(keys: Path) -> tuple[str, int]:
    """Key presses "from to mask" as the input changes of a recorded attempt, and the last tick."""
    changes, last = [(0, 0.0, 0.0)], 0
    for line in keys.read_text().splitlines():
        start, end, mask = map(int, line.split())
        if start != last:
            changes.append((last, 0.0, 0.0))
        steer = -1.0 if mask & 4 else 1.0 if mask & 8 else 0.0
        throttle = 1.0 if mask & 1 else -1.0 if mask & 2 else 0.0
        changes.append((start, steer, throttle))
        last = end
    changes.append((last, 0.0, 0.0))

    def bits(value: float) -> int:
        return struct.unpack("<i", struct.pack("<f", value))[0]
    return "".join(json.dumps(dict(t=t, s=s, h=h, b=0, sb=bits(s), hb=bits(h))) + "\n" for t, s, h in changes), last


def measure(job: tuple) -> dict:
    folder, track, car, replay, data, places = job
    about = json.loads((folder / f"{track}.json").read_text())
    laps = about["laps"]
    text, last = inputs(folder / "keys" / f"{track}-{car}.keys")
    with tempfile.TemporaryDirectory(prefix="mcr-metrics-") as temporary:
        work = Path(temporary)
        (work / "inputs.jsonl").write_text(text)
        command = [replay, "--dat", data, "--course-file", folder / f"{track}.course", "--inputs", work / "inputs.jsonl",
                   "--model", car, "--variant", 0, "--laps", laps, "--total-ticks", last + 30, "--stride", 1,
                   "--out-telemetry", work / "ticks.jsonl", "--json"]
        if about.get("seams"):
            league = dict(name="x", series=[dict(name="x", tracks=[about])])
            (work / "league.json").write_text(json.dumps(league))
            command += ["--league-json", work / "league.json", "--track-id", track]
        done = subprocess.run([str(c) for c in command], capture_output=True, text=True, check=True)
        summary = json.loads(done.stdout)["summary"]
        with (work / "ticks.jsonl").open() as lines:
            ticks = [tick for tick in map(json.loads, lines) if tick["phase"] == "racing"]
    near = [[tick for tick in ticks if math.hypot(tick["u"] - u, tick["v"] - v) < REACH and abs(tick["pos"][2] - z) < LEVEL]
            for u, v, z in places]
    air = [tick["contact_state"] != "on_ground" for tick in ticks]
    return dict(track=track, car=car, laps=len(summary["lap_ticks_history"]), of=laps,
                bursts=sum(b and not a for a, b in zip(air, air[1:])) / laps, air=sum(air) / len(ticks),
                void=sum(tick["face_id"] < 0 for tick in ticks), crashes=summary["crashes"],
                hidden=summary["total_occluded_ticks"], jerks=summary["landing_jerks"],
                near=[dict(ticks=len(n), hidden=sum(tick["hidden_occluded"] for tick in n),
                           air=sum(tick["contact_state"] != "on_ground" for tick in n),
                           void=sum(tick["face_id"] < 0 for tick in n)) for n in near])


def table(results: list[dict], tracks: list[str]) -> str:
    """One row for each track: all cars together, and one more pair of columns for each folder."""
    head = "| Track |" + "".join(f" {name} |" for name in ("Times off the ground a lap", "Time in the air", "Ticks over nothing",
                                                            "Hidden ticks", "Crashes", "Finished"))
    out = [head, "| --- |" + " --- |" * 6]
    for track in tracks:
        cells = [[] for _ in range(6)]
        for result in results:
            cars = [r for r in result if r["track"] == track]
            if not cars:
                continue
            n = len(cars)
            for cell, value in zip(cells, (f"{sum(r['bursts'] for r in cars) / n:.1f}", f"{100 * sum(r['air'] for r in cars) / n:.1f} %",
                                           str(sum(r["void"] for r in cars)), str(sum(r["hidden"] for r in cars)),
                                           str(sum(r["crashes"] for r in cars)), f"{sum(r['laps'] == r['of'] for r in cars)} of {n}")):
                cell.append(value)
        out.append(f"| {track} | " + " | ".join(" → ".join(cell) for cell in cells) + " |")
    return "\n".join(out)


def places_table(results: list[dict], places: dict) -> str:
    out = ["| Track | u, v, height | Ticks near | Hidden | Off the ground | Over nothing |", "| --- |" + " --- |" * 5]
    for track, spots in places.items():
        for i, spot in enumerate(spots):
            cells = [" → ".join(str(sum(r["near"][i][key] for r in result if r["track"] == track)) for result in results)
                     for key in ("ticks", "hidden", "air", "void")]
            out.append(f"| {track} | {', '.join(f'{x:g}' for x in spot)} | " + " | ".join(cells) + " |")
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folders", nargs="+", type=Path)
    parser.add_argument("--tracks", nargs="*", help="short names; by default all of the last folder's package")
    parser.add_argument("--at", nargs="*", default=[], metavar="TRACK:U:V:Z", help="only what happens near these places")
    parser.add_argument("--replay", type=Path, default=ROOT / "build/release/mcr_review_replay")
    parser.add_argument("--data", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--json", type=Path, help="keep the numbers of every car")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    places = {}
    for text in args.at:
        track, *spot = text.split(":")
        places.setdefault(track, []).append(tuple(map(float, spot)))
    args.tracks = args.tracks or list(places)
    if not args.tracks:
        listed = subprocess.run([str(args.replay.parent / "mcr_track_studio"), "list"], capture_output=True, text=True, check=True)
        args.tracks = [line.split()[1] for line in listed.stdout.splitlines()]
    results = []
    with ProcessPoolExecutor(args.jobs) as pool:
        for folder in args.folders:
            jobs = [(folder, track, car, args.replay, args.data, places.get(track, [])) for track in args.tracks for car in CARS]
            results.append(list(pool.map(measure, jobs)))
    if args.json:
        args.json.write_text(json.dumps(results if len(results) > 1 else results[0], indent=1) + "\n")
    print(places_table(results, places) if places else table(results, args.tracks))
    return 0


if __name__ == "__main__":
    sys.exit(main())
