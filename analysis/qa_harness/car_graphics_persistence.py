#!/usr/bin/env python3
"""MCR-17: Car Graphics and shadow persistence through real menus.

Runs the five frontend-options-car-graphics scenarios in order. Each later
session relaunches the executable on the profile the previous one saved,
after quitting through the main menu. The sequence covers Options, Done,
quit and relaunch, and Cancel, for all three levels and both shadow states.
Every session runs in a private Xvfb display.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUNNER = ROOT / "analysis/scripts/mcr-frontend-scenario.py"
STEPS = ("1-normal", "2-cancel", "3-excellent", "4-good", "5-check")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    args = parser.parse_args()
    previous = None
    for step in STEPS:
        scenario = ROOT / f"analysis/qa_harness/scenarios/frontend-options-car-graphics-{step}.json"
        command = [sys.executable, str(RUNNER), str(scenario), "--exe", str(args.exe)]
        if previous:
            command += ["--profile-in", str(previous)]
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        print(result.stdout.strip() or result.stderr.strip())
        match = re.search(r"PASS: \S+ captures: (\S+)", result.stdout)
        if result.returncode or not match:
            return 1
        previous = Path(match[1]) / "profile.ini"
    print("PASS: car graphics and shadow persisted across Done, Cancel and relaunch")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
