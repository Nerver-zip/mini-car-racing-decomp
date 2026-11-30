#!/usr/bin/env python3
"""Replay frontend scenarios on the original (headless Wine) and compare.

Each argument is NAME=DIR: a native scenario output directory (metadata.json
holds the scenario, <capture>.bmp the native frames). The same inputs are sent
to the original with the same seeded profile, one Wine session per scenario,
and every settled frame is compared with the native one outside the pointer.
The Wine profile is restored afterwards. Frames and report stay ignored.

    env -u DISPLAY -u WAYLAND_DISPLAY python3 \\
        analysis/scripts/mcr_frontend_walk_original.py NAME=DIR ...
"""

import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]
RUNS = ROOT / "analysis/raw/runtime-traces/mcr03/followup"
INI = ROOT / "analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini"
MOUNT = os.environ.get("MCR_ISO_MOUNT", "/mnt/asphalt")
spec = importlib.util.spec_from_file_location(
    "mcr_frontend_scenario", ROOT / "analysis/scripts/mcr-frontend-scenario.py")
scenario_module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scenario_module)


def commands(scenario):
    # Step 0 is the intro skip. Startup time varies and Escape on Main would
    # quit, so it is replaced by clicks on empty background.
    lines = ["wait 10"] + ["click 320 240", "wait 4"] * 3
    for index, step in enumerate(scenario["steps"]):
        if index == 0:
            if (step["action"], step.get("key")) != ("key", "Escape"):
                raise ValueError("a scenario must start with the intro skip")
            lines.append("shot w00")
            continue
        if step["action"] == "click":
            lines.append(f"click {step['x']} {step['y']}")
        elif step["action"] == "key" and len(step["key"]) > 1:
            lines.append(f"gamekey {step['key']}")
        elif step["action"] == "key" and scenario.get("original_dinput_keys"):
            # SendInput sets the key state the shim reads while the capture
            # loop (0x42ba60) blocks the message pump.
            lines.append(f"gamekey {step['key'].upper()} 400")
        elif step["action"] == "key":
            lines.append(f"key {step['key']}")
        else:
            raise ValueError("unsupported action: " + step["action"])
        # The intro hands over, and a race loads, more slowly than a menu.
        slow = step["expect"].endswith("_race")
        changed = step["expect"] != scenario["steps"][index - 1]["expect"]
        lines += [f"wait {8 if slow else 2.5 if changed else 1.2}", f"shot w{index:02d}"]
    return "\n".join(lines + ["quit"]) + "\n"


def run_original(scenario):
    if "seed_profile" in scenario:
        INI.write_bytes(scenario_module.seeded_profile(scenario["seed_profile"]))
    else:
        INI.unlink(missing_ok=True)
    before = set(RUNS.iterdir()) if RUNS.is_dir() else set()
    env = {k: v for k, v in os.environ.items()
           if k not in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY",
                        "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")}
    seconds = min(900, 120 + 5 * len(scenario["steps"]))
    options = []
    if scenario.get("original_dinput_keys"):
        # The original reads a binding capture through DirectInput, which Wine
        # does not feed from injected events; the QA shim supplies Q and W.
        config = RUNS.parent / "walk-shim-config.txt"
        config.parent.mkdir(parents=True, exist_ok=True)
        config.write_text("MODE=interactive\nPAUSE_AT_START=0\nEXIT_ON_DONE=0\nMENU_KEYS=1\n")
        options = ["--qa-shim-config", str(config)]
    env.update(MCR03_TIMEOUT_SECONDS=str(seconds), MCR03_GAME_LANGUAGE="english")
    process = subprocess.Popen(
        ["bash", str(ROOT / "analysis/scripts/run-mcr03-wine.sh"), "--drive", *options, MOUNT],
        cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    run = None
    try:
        while run is None and process.poll() is None:
            time.sleep(0.5)
            new = set(RUNS.iterdir()) - before if RUNS.is_dir() else set()
            run = min(new) if new else None
        if run is not None:
            (run / "drive.cmd").write_text(commands(scenario))
        output = process.communicate(timeout=seconds + 200)[0]
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=60)
    if run is None:
        raise RuntimeError("no run directory: " + output.decode(errors="replace")[-800:])
    return run


def difference(first, second, pointer):
    """Pixels over 8 levels outside a box around the pointer, and their box."""
    diff = ImageChops.difference(first, second)
    r, g, b = diff.split()
    mask = ImageChops.lighter(ImageChops.lighter(r, g), b).point(
        lambda value: 255 if value > 8 else 0)
    x, y = pointer
    mask.paste(0, (max(0, x - 24), max(0, y - 24), x + 40, y + 40))
    return mask.histogram()[255], mask.getbbox()


def compare(scenario, native, run):
    rows, pointer, previous = [], (320, 240), None
    for index, step in enumerate(scenario["steps"]):
        pointer = ((step["x"], step["y"]) if step["action"] == "click" else (320, 240))
        shot = run / f"w{index:02d}.png"
        if not shot.is_file():
            rows.append({"step": index, "missing": True})
            continue
        original = Image.open(shot).convert("RGB")
        mine = Image.open(native / f"{step['capture']}.bmp").convert("RGB")
        count, box = difference(original, mine, pointer)
        change = difference(original, previous, pointer)[0] if previous else None
        previous = original
        rows.append({"step": index,
                     "input": step.get("key") or f"{step['x']},{step['y']}",
                     "expect": step["expect"], "differing": count, "box": box,
                     "original_changed": change})
    return rows


def main():
    jobs = [argument.split("=", 1) for argument in sys.argv[1:]]
    if not jobs:
        raise SystemExit(__doc__)
    saved = INI.read_bytes() if INI.is_file() else None
    try:
        for name, directory in jobs:
            native = Path(directory).resolve()
            scenario = json.loads((native / "metadata.json").read_text())["scenario"]
            run = run_original(scenario)
            rows = compare(scenario, native, run)
            report = {"scenario": name, "run": run.name, "native": str(native),
                      "steps": rows}
            (run / "walk-report.json").write_text(json.dumps(report, indent=1) + "\n")
            print(f"{name}: run {run.name}")
            for row in rows:
                print(" ", *(f"{value}" for value in row.values()))
    finally:
        if saved is None:
            INI.unlink(missing_ok=True)
        else:
            INI.write_bytes(saved)


if __name__ == "__main__":
    main()
