#!/usr/bin/env python3
"""Writes the catalogue part of docs/EXPERIMENTAL-LEAGUE.md from measured results.

  league_catalogue.py --collect DIR --races RACES.jsonl   take over new results
  league_catalogue.py                                     write the document
  league_catalogue.py --check                             is the document current?

DIR holds the *.drive.json files of `track_studio check` and catalogue.json, the
output of `track_studio catalogue`. RACES.jsonl is what
analysis/qa_harness/experimental_league.py printed. The results are kept in
analysis/evidence/experimental-league/results.json; what a person has to say
about a track, and the addresses of its pictures, in notes.json beside it.
"""
import argparse
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "analysis/evidence/experimental-league"
DOCUMENT = ROOT / "docs/EXPERIMENTAL-LEAGUE.md"
BEGIN, END = "<!-- catalogue: begin -->\n", "<!-- catalogue: end -->\n"
GRADES = ("Easy", "Medium", "Demanding", "Hard", "Expert")
TICKS = 120


def collect(folder: Path, races: Path | None):
    tracks = json.loads((folder / "catalogue.json").read_text())
    games = {}
    for line in races.read_text().splitlines() if races else ():
        if line.startswith("{"):
            race = json.loads(line)
            games.setdefault(race["track"], []).append(race)
    for number, track in enumerate(tracks, 1):
        track["number"] = number  # as the game counts; source files keep their own
        drives = json.loads((folder / f"{track['id']}.drive.json").read_text())["cars"]
        track["drives"] = [{k: d[k] for k in ("model", "way", "finished", "seconds", "crashes", "longest_air", "top",
                                              "longest_hidden", "hidden_share", "wild", "wild_recovered") if k in d}
                           for d in drives]
        track["races"] = [dict(car=r["car"], finished=r["finished"],
                               ticks=r["records"].get("records", {}).get(track["id"], {}).get("ticks"))
                          for r in games.get(track["id"], ())]
    DATA.mkdir(parents=True, exist_ok=True)
    (DATA / "results.json").write_text(json.dumps(tracks, indent=1) + "\n")


def time_of(drives: list, laps: int = 1) -> str:
    times = [d["seconds"] / laps for d in drives if d["finished"]]
    return f"{min(times):.0f} to {max(times):.0f} s" if times else "none"


def checked(track: dict) -> str:
    drives = track["drives"]
    done = sum(d["finished"] for d in drives)
    wild = sum(d.get("wild", 0) for d in drives)
    back = sum(d.get("wild_recovered", 0) for d in drives)
    text = f"Headless: {done} of {len(drives)} drives finished"
    if track["ways"] > 1:
        text += f" (8 cars on {track['ways']} ways)"
    if crashes := sum(d["crashes"] for d in drives):
        text += f", with {crashes} crash{'es' if crashes > 1 else ''}"
    text += f"; {back} of {wild} reckless drives came back."
    hidden = max(d.get("longest_hidden", 0) for d in drives)
    text += f" Mostly covered for at most {hidden:.1f} s at a time." if hidden >= .2 else " Always in sight."
    races = dict.fromkeys(f"car {r['car'] + 1} in {r['ticks'] / TICKS:.2f} s"
                          for r in track["races"] if r["finished"] and r["ticks"])
    return text + (f" In the game: {', '.join(races)}." if races else " Not raced in the game.")


def catalogue(tracks: list, notes: dict) -> str:
    out = ["| | Track | Theme | Difficulty | Race | Lap | Road |", "| --- | --- | --- | --- | --- | --- | --- |"]
    for t in tracks:
        way = f"{t['laps']} laps of {t['length']:.0f}" if t["laps"] > 1 else f"{t['length']:.0f}"
        out.append(f"| {t['number']} | [{t['name']}](#{t['number']}-{t['name'].lower().replace(' ', '-').replace(chr(39), '')}) "
                   f"| {t['theme']} | {GRADES[t['difficulty'] - 1]} | {time_of(t['drives'])} "
                   f"| {time_of(t['drives'], t['laps']) if t['laps'] > 1 else 'the same'} | {way} |")
    out += ["", "*Race* and *Lap* go from the fastest to the slowest of the eight cars, driven by the test driver of",
            "the Track Studio. No person has set a time yet. *Road* is in the game's units: a car is 0.42 long.", ""]
    out += ["## The tracks", ""]
    for t in tracks:
        note = notes.get(t["id"], {})
        out += [f"### {t['number']}. {t['name']}", ""]
        if picture := note.get("picture"):
            out += [f"![{t['name']}: the whole map and a moment of a race]({picture})", ""]
        out += [t["concept"], "", f"- **Theme:** {t['theme']}. **Difficulty:** {GRADES[t['difficulty'] - 1]}. **Id:** `{t['id']}`.",
                f"- **Driving:** {t['features']}."]
        if place := note.get("place"):
            out.append(f"- **Place:** {place}")
        out.append(f"- **Checked:** {checked(t)}")
        out.append(f"- **Limits:** {note.get('limits', 'None known.')}")
        out.append("")
    return "\n".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--collect", type=Path)
    parser.add_argument("--races", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.collect:
        collect(args.collect, args.races)
    tracks = json.loads((DATA / "results.json").read_text())
    notes = json.loads((DATA / "notes.json").read_text())
    text = DOCUMENT.read_text()
    head, rest = text.split(BEGIN)
    tail = rest.split(END)[1]
    new = head + BEGIN + catalogue(tracks, notes) + END + tail
    if args.check:
        return 0 if new == text else 1
    DOCUMENT.write_text(new)
    return 0


if __name__ == "__main__":
    sys.exit(main())
