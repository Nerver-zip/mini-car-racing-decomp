#!/usr/bin/env python3
"""Replay a named frontend scenario against the real native frontend in Xvfb."""

import argparse
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    "mcr_frontend_smoke", ROOT / "analysis/scripts/mcr-native-frontend-smoke.py")
smoke = importlib.util.module_from_spec(spec)
spec.loader.exec_module(smoke)


def wait_state(path, step, previous_lines, process, timeout=10):
    expected = step["expect"]
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native frontend exited before checkpoint " + expected)
        lines = path.read_text().splitlines() if path.exists() else []
        for line in lines[previous_lines:]:
            values = line.split()
            if (values[0] == expected and
                    ("expect_vehicle" not in step or int(values[2]) == step["expect_vehicle"]) and
                    ("expect_course" not in step or int(values[3]) == step["expect_course"]) and
                    ("expect_single_player_choice" not in step or
                     int(values[4]) == step["expect_single_player_choice"])):
                return len(lines)
        time.sleep(0.05)
    raise RuntimeError("native frontend did not reach checkpoint " + expected)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", type=Path)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path, default=ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    args = parser.parse_args()
    scenario = json.loads(args.scenario.read_text())
    env = smoke.private_display_environment()
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    out = ROOT / "analysis/raw/qa-harness/frontend-scenarios" / scenario["name"] / stamp
    out.mkdir(parents=True)
    env["MCR_FRONTEND_CAPTURE_SEQUENCE"] = str(out)
    env["MCR_FRONTEND_STATE_LOG"] = str(out / "states.txt")
    metadata = {"scenario": scenario, "native_executable_sha256": sha256(args.exe),
                "dat_sha256": sha256(args.dat), "font8_sha256": sha256(args.font8),
                "capture_size": [640, 480], "backend": "isolated Xvfb",
                "fixed_preview_phase": env.get("MCR_FRONTEND_PREVIEW_PHASE")}
    (out / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
    with (out / "process.log").open("wb") as log:
        process = subprocess.Popen([str(args.exe), "--dat", str(args.dat),
                                    "--font8", str(args.font8)],
                                   cwd=ROOT, env=env, stdout=log, stderr=log)
        try:
            smoke.wait_for_capture_after(out, 0, timeout_seconds=15)
            count = 0
            with (out / "actions.jsonl").open("w") as action_log:
                for step in scenario["steps"]:
                    before = time.time_ns()
                    action_log.write(json.dumps({"event": "input", "wall_ns": before,
                                                 "step": step}) + "\n")
                    action_log.flush()
                    if step["action"] == "key":
                        smoke.key(step["key"], 320, 240, env)
                    elif step["action"] == "click":
                        smoke.send_input(smoke.CLICK_HELPER, str(step["x"]), str(step["y"]),
                                         environment=env)
                    else:
                        raise RuntimeError("unsupported scenario action: " + step["action"])
                    count = wait_state(out / "states.txt", step, count, process)
                    capture = smoke.wait_for_capture_after(out, before)
                    shutil.copyfile(capture, out / (step["capture"] + ".bmp"))
                    action_log.write(json.dumps({"event": "checkpoint", "wall_ns": time.time_ns(),
                                                 "state": step["expect"],
                                                 "capture": capture.name}) + "\n")
                    action_log.flush()
            if scenario["steps"][-1]["expect"] != scenario["expected_final_state"]:
                raise RuntimeError("final checkpoint disagrees with scenario final state")
            print("PASS:", scenario["name"], "captures:", out)
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=2)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit("FAIL: " + str(error)) from error
