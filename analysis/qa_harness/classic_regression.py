#!/usr/bin/env python3
"""Compare successful native frontend scenario runs from two game builds.

This checks preservation against a previous native release. The state
oracle is the separate comparison with original gameplay.
"""
from __future__ import annotations

import argparse
import hashlib
import itertools
import json
from pathlib import Path


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def race_frames(path: Path, scenario: dict) -> dict:
    """The scenario runner checks fixed-tick PPMs separately from the UI marker."""
    ticks = scenario.get("env", {}).get("MCR_QA_RACE_CAPTURE_TICKS", "")
    prefixes = [step["collect_race_frames"] + "-" for step in scenario["steps"]
                if "collect_race_frames" in step] or [""]
    frames = {}
    for checkpoint in filter(None, ticks.split(",")):
        race, tick = checkpoint.split(":")
        for prefix in prefixes:
            name = f"{prefix}race{race}_{tick}.ppm"
            if Path(name).name != name:
                raise ValueError(f"invalid race frame name {name}")
            data = (path / name).read_bytes()
            header = b"P6\n640 480\n255\n"
            if not data.startswith(header) or len(data) != len(header) + 640 * 480 * 3:
                raise ValueError(f"incomplete race frame {name}")
            frames[name] = hashlib.sha256(data).hexdigest()
    return frames


def read_run(path: Path, *, idle_gamepad: Path | None = None) -> dict:
    metadata = json.loads((path / "metadata.json").read_text())
    marker = json.loads((path / "success.json").read_text())
    scenario = metadata["scenario"]
    if (marker["schema"] != 1 or marker["status"] != "passed" or
            marker["metadata_sha256"] != digest(path / "metadata.json") or
            marker["scenario"] != scenario["name"]):
        raise ValueError(f"incomplete or altered scenario run in {path}")
    names = [s["capture"] + ".bmp" for s in scenario["steps"] if s.get("expect") != "exit"]
    if set(names) != set(marker["captures"]):
        raise ValueError(f"unexpected capture list in {path}")
    for name in names:
        if Path(name).name != name or digest(path / name) != marker["captures"][name]:
            raise ValueError(f"changed capture {name} in {path}")
    profile = scenario.get("profile")
    if profile and Path(profile).name != profile:
        raise ValueError("expected a local test profile")
    # An Enhanced run must be requested explicitly and name the exact fixture.
    # All other capture settings, resources and input schedules must match.
    fixture = metadata.pop("enhanced_idle_gamepad_sha256", None)
    if fixture != (digest(idle_gamepad) if idle_gamepad else None):
        raise ValueError(f"unexpected experience or idle controller in {path}")
    if fixture and profile:
        profile = "user/mini-car-racing/enhanced/AsphaltDuell.ini"
    # Consecutive identical redraws depend on the presentation clock. Keep
    # every change of screen, driver, vehicle, course, choice and emblem.
    states = (path / "states.txt").read_text().splitlines()
    if not states:
        raise ValueError(f"missing screen transitions in {path}")
    inputs = path / "input-script.txt"
    return dict(executable=metadata.pop("native_executable_sha256"), metadata=metadata,
                states=[value for value, _ in itertools.groupby(states)],
                sounds=(path / "sounds.txt").read_text().splitlines(),
                inputs=digest(inputs) if inputs.is_file() else None,
                race=race_frames(path, scenario),
                profile=digest(path / profile) if profile else None, frames=marker["captures"],
                idle_gamepad=fixture)


def compare(before: Path, after: Path, *, strict_menus: bool = False,
            idle_gamepad: Path | None = None) -> dict:
    a, b = read_run(before), read_run(after, idle_gamepad=idle_gamepad)
    if a["metadata"] != b["metadata"] or a["inputs"] != b["inputs"]:
        raise ValueError("different scenarios, game resources or capture settings")
    mismatches = {}
    for key in ("states", "sounds"):
        for index, pair in enumerate(itertools.zip_longest(a[key], b[key])):
            if pair[0] != pair[1]:
                mismatches[key] = dict(index=index, baseline=pair[0], candidate=pair[1])
                break
    if a["profile"] != b["profile"]:
        mismatches["profile"] = [a["profile"], b["profile"]]
    if a["race"] != b["race"]:
        mismatches["race"] = [key for key, value in a["race"].items() if b["race"].get(key) != value]
    # The game exports menu bitmaps. A live Xvfb screenshot can land on
    # different ticks or cursor frames even when the scenario pins previews.
    scenario = a["metadata"]["scenario"]
    menus = {step["capture"] + ".bmp" for step in scenario["steps"]
             if step.get("expect") != "exit" and not step.get("screen_capture")}
    differences = [name for name, value in a["frames"].items() if b["frames"].get(name) != value]
    if strict_menus and (changed := [name for name in differences if name in menus]):
        mismatches["menus"] = changed
    return dict(scenario=scenario["name"], baseline=a["executable"],
                candidate=b["executable"], states=len(a["states"]), sounds=len(a["sounds"]),
                race_frames=a["race"], inputs=a["inputs"],
                profile=a["profile"], mismatches=mismatches, frames=len(a["frames"]),
                menus=len(menus), strict_menus=strict_menus, different_frames=differences,
                enhanced_idle_gamepad_sha256=b["idle_gamepad"])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pair", type=Path, nargs=2, action="append", required=True,
                        metavar=("BASELINE_RUN", "CLASSIC_RUN"))
    parser.add_argument("--strict-menus", action="store_true",
                        help="require identical exported menus (use --fixed-previews on both runs)")
    parser.add_argument("--idle-gamepad", type=Path, metavar="SO",
                        help="expect Enhanced with this idle virtual gamepad in each candidate")
    args = parser.parse_args()
    rows = [compare(*pair, strict_menus=args.strict_menus, idle_gamepad=args.idle_gamepad)
            for pair in args.pair]
    print(json.dumps(rows, indent=2))
    return int(any(row["mismatches"] for row in rows))


if __name__ == "__main__":
    raise SystemExit(main())
