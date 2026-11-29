#!/usr/bin/env python3
"""Run frontend scenarios, each on its own private Xvfb, several at a time.

Scenarios that enter a race run one at a time afterwards: their inputs and
checkpoints depend on real time. The caller's display is never passed on.
"""

import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[2]
SCENARIOS = ROOT / "analysis/qa_harness/scenarios"
LOGS = ROOT / "analysis/raw/qa-harness/scenario-logs"
DISPLAY_VARIABLES = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "XAUTHORITY",
                     "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")


def enters_race(scenario):
    return any(step.get("expect", "").endswith("_race") for step in scenario["steps"])


def private_environment():
    return {name: value for name, value in os.environ.items()
            if name not in DISPLAY_VARIABLES}


def command(path, index, logs):
    # A distinct starting server number avoids two xvfb-run -a picking one.
    return ["xvfb-run", "-a", "-n", str(120 + 3 * index),
            "-e", str(logs / (path.stem + ".xvfb")),
            "-s", "-screen 0 640x480x24",
            sys.executable, str(ROOT / "analysis/scripts/mcr-frontend-scenario.py"),
            str(path)]


def run(path, index, logs):
    started = time.monotonic()
    log = logs / (path.stem + ".log")
    with log.open("wb") as output:
        try:
            code = subprocess.run(command(path, index, logs), cwd=ROOT,
                                  env=private_environment(), stdout=output,
                                  stderr=output, timeout=600).returncode
        except subprocess.TimeoutExpired:
            output.write(b"FAIL: timed out after 600 s\n")
            code = 124
    return path, code, time.monotonic() - started, log


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="*",
                        help="scenario names; default: every frontend-* scenario")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    paths = ([SCENARIOS / (name.removesuffix(".json") + ".json") for name in args.names]
             if args.names else sorted(SCENARIOS.glob("frontend-*.json")))
    LOGS.mkdir(parents=True, exist_ok=True)
    indexed = list(enumerate(paths))
    race = {index for index, path in indexed
            if enters_race(json.loads(path.read_text()))}
    started = time.monotonic()
    results = []

    def report(result):
        path, code, seconds, log = result
        results.append(result)
        if code:
            lines = [line for line in log.read_text(errors="replace").splitlines()
                     if "kill:" not in line]
            print(f"FAIL {path.stem} ({seconds:.0f} s): "
                  f"{lines[-1][:200] if lines else code}; log {log}", flush=True)

    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        pending = [pool.submit(run, path, index, LOGS)
                   for index, path in indexed if index not in race]
        for done in concurrent.futures.as_completed(pending):
            report(done.result())
    for index, path in indexed:
        if index in race:
            report(run(path, index, LOGS))
    failed = sum(1 for result in results if result[1])
    print(f"scenarios {len(results)} fail {failed} "
          f"({len(race)} race scenarios serial, {args.jobs} jobs otherwise, "
          f"{(time.monotonic() - started) / 60:.1f} min)")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
