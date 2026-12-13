#!/usr/bin/env python3
"""Capture the Easy one-CPU normal Versus route on holdout course 4.

The menu path selects course 4 with four normal `>` clicks. The original CPU
runs freely for 4,001 post-initialization coordinator ticks. The inherited P0
keyboard plan comes from the existing course-0 observation and is retained in
the hashed contract and input file.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import shutil
import signal
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from analysis.qa_harness import fun_capture as fc, race_commands, versus_capture as vc  # noqa: E402
from analysis.qa_harness.telemetry import mask_to_original_input  # noqa: E402

RUN_NAME = "cpu-holdout-course4-easy-1cpu-4000ticks"
END_TICK = 4000
MENU_CAPTURE_SECOND = 117
COURSE_ID = 4
CHANNELS = (*vc.CHANNELS, "controller.bin")


def build_plan(shim_sha256: str, repeat: bool = False):
    contract, config = vc.plan("cpu-lap", shim_sha256)
    route = [list(step) for step in contract["route"]]
    ok = route.pop()
    # The game menu opens the course selector at t=142. Four observed `>`
    # presses at x=530,y=239 select stage 4 from the initial stage 0.
    route.extend([[143 + i, 530, 239] for i in range(COURSE_ID)])
    route.append([149, *ok[1:]])
    contract.update(
        schema="mcr.versus-course-holdout.v1",
        route=route,
        end=END_TICK,
        course=COURSE_ID,
        roster=[0, 1],
        local_humans=1,
        computer_count=1,
        difficulty="easy",
        money_slider_x=386,
        expected_money=11000,
        vehicle_model=0,
        seed=10000,
        input_source="course-0 P0 key plan, unchanged",
        captures={"difficulty_menu_second": MENU_CAPTURE_SECOND,
                  "race_delay_after_start_seconds": 15,
                  "race_capture_second": route[-1][0] + 15},
    )
    if repeat:
        contract["independent_repeat"] = True
    return contract, config


def run_name(repeat: bool = False):
    return RUN_NAME + ("-repeat" if repeat else "")


def capture(repeat: bool = False):
    contract, config = build_plan(fc.digest(vc.SHIM_DLL), repeat)
    out = vc.DIRECTORY / run_name(repeat)
    fc.require(out.resolve().parent == vc.DIRECTORY.resolve(), "unexpected output location")
    fc.require(not out.exists(), "output already exists; choose another run name")
    fc.require(fc.digest(vc.EXE) == fc.EXE_SHA and fc.digest(vc.DAT) == fc.DAT_SHA,
               "canonical media required")
    refs = vc.DIRECTORY / "entry-refs"
    gates = ("@visible", refs / "main_menu.bin", refs / "mp_entry.bin")
    fc.require(all(ref.is_file() for ref in gates[1:]), "missing private entry references")
    out.mkdir()
    io = out / "qa-io"
    io.mkdir()
    (out / "config.txt").write_text(config, encoding="ascii")
    (out / "plan.json").write_text(json.dumps(contract, indent=2))
    args = ["bash", str(vc.RUNNER), "--qa-shim-config", str(out / "config.txt"),
            "--qa-io-dir", str(io)]
    for i, step in enumerate(contract["route"]):
        if i < len(gates):
            args += ["--click-gated", *map(str, step), str(gates[i]), "60"]
        else:
            args += ["--click-after", *map(str, step)]
    args += ["--capture-at", str(MENU_CAPTURE_SECOND), "/mnt/asphalt"]
    env = {k: v for k, v in __import__("os").environ.items() if k not in vc.UNSET_ENV}
    env.update(MCR03_TIMEOUT_SECONDS="420", MCR03_CAPTURE_SCREEN="1",
               MCR03_CAPTURE_DELAY_SECONDS=str(contract["captures"]["race_capture_second"]))
    before = fc.digest(vc.PROFILE) if vc.PROFILE.exists() else None
    backup = out / "profile-before.ini"
    if before:
        shutil.copy2(vc.PROFILE, backup)
    manifest = {"status": "invalid", "plan_sha256": fc.digest(out / "plan.json"),
                "profile_before_sha256": before}

    def interrupted(*_):
        raise SystemExit(143)

    prior = signal.signal(signal.SIGTERM, interrupted)
    try:
        vc.PROFILE.write_bytes(vc.load_seeded_profile(vc.SEED))
        fc.require(fc.digest(vc.PROFILE) == contract["profile_sha256"], "profile write failed")
        result = subprocess.run(args, env=env, cwd=vc.ROOT, timeout=560,
                                text=True, capture_output=True)
        (out / "runner_stdout.log").write_text(result.stdout)
        (out / "runner_stderr.log").write_text(result.stderr)
        evidence, = [s.removeprefix("Evidence directory: ") for s in result.stdout.splitlines()
                     if s.startswith("Evidence directory: ")]
        manifest.update(runner_exit=result.returncode, evidence_dir=evidence)
        fc.verify_runner(out, manifest)
        fc.require(result.returncode == 0 and fc.digest(vc.SHIM_DLL) == contract["shim_sha256"],
                   "runner or shim changed")
        captures = {}
        for name in (f"picker-{MENU_CAPTURE_SECOND}s.ppm", "screen.png"):
            path = Path(evidence) / name
            fc.require(path.is_file(), f"missing requested screenshot {name}")
            captures[name] = {"bytes": path.stat().st_size, "sha256": fc.digest(path)}
        manifest.update(status="observed", captures=captures)
    finally:
        if before:
            shutil.copy2(backup, vc.PROFILE)
        else:
            vc.PROFILE.unlink(missing_ok=True)
        signal.signal(signal.SIGTERM, prior)
        restored = before == (fc.digest(vc.PROFILE) if vc.PROFILE.exists() else None)
        manifest.update(profile_restored=restored, outputs={
            f.name: {"bytes": f.stat().st_size, "sha256": fc.digest(f)}
            for f in io.iterdir() if f.is_file()})
        if not restored:
            manifest["status"] = "invalid"
        (out / "manifest.json").write_text(json.dumps(manifest, indent=2))
        fc.require(restored, "profile restore failed")
    print(json.dumps({"status": manifest["status"], "run": str(out),
                      "evidence_dir": manifest.get("evidence_dir"),
                      "captures": manifest.get("captures", {})}, indent=2))


def load(repeat: bool = False):
    root = vc.DIRECTORY / run_name(repeat)
    manifest = json.loads((root / "manifest.json").read_text())
    fc.require(manifest["status"] == "observed" and manifest["profile_restored"] is True
               and manifest["runner_exit"] == 0, "unfinished observation")
    if manifest["profile_before_sha256"] is not None:
        fc.require(fc.digest(root / "profile-before.ini") == manifest["profile_before_sha256"],
                   "changed profile backup")
    plan = json.loads((root / "plan.json").read_text())
    expected, config = build_plan(plan["shim_sha256"], repeat)
    fc.require(plan == expected and fc.digest(root / "plan.json") == manifest["plan_sha256"],
               "changed or misdeclared plan")
    fc.verify_runner(root, manifest)
    io = root / "qa-io"
    fc.verify_channels(io, manifest["outputs"], channels=CHANNELS)
    fc.require((root / "config.txt").read_bytes() ==
               (io / "config.txt").read_bytes() == config.encode("ascii"),
               "undeclared input or setup")
    state = dict(s.split("=", 1) for s in (io / "step_state.txt").read_text().splitlines()
                 if "=" in s)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == COURSE_ID and
               int(state["CALL_SEQ"]) == END_TICK + 10,
               "wrong selected course or incomplete capture")
    inputs = [[0, 0, 0] for _ in range(END_TICK + 1)]
    spans = vc.CASES["cpu-lap"][2]
    for start, stop, mask in spans:
        for tick in range(start, stop):
            inputs[tick][0] |= mask
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, {"end": END_TICK, "world": COURSE_ID,
                                         "roster": [0, 1]}, inputs, mode=0))
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    fc.require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == 10000 and
               all(row[3] != 0 for row, _ in draws[1:]), "unexpected RNG seed or reseed")
    fc.verify_checkpoints(frames, draws, presentation_sites=(0x40bfda,))
    controls = [mask_to_original_input(row[0]) for row in inputs]
    decisions = race_commands.decode((io / "commands.bin").read_bytes(), END_TICK,
                                    frames, controls,
                                    controller=(io / "controller.bin").read_bytes())
    fc.require(len(frames) == END_TICK + 3 and len(frames[-1].cars) == 2,
               "incomplete course-4 state oracle")
    fc.require(len(decisions) == END_TICK + 2 and
               all(d.draws_before == d.draws_after for d in decisions),
               "missing CPU decisions or unexpected RNG use")
    return manifest, frames, decisions, controls


def summarize(repeat: bool = False):
    root = vc.DIRECTORY / run_name(repeat)
    manifest, frames, decisions, controls = load(repeat)
    plan = json.loads((root / "plan.json").read_text())
    io = root / "qa-io"
    spans = vc.CASES["cpu-lap"][2]
    ammo = [frames[2].car(1, 0x91c)]
    fire_ticks = []
    damage_events = 0
    previous = frames[2]
    for frame in frames[3:]:
        current = frame.car(1, 0x91c)
        if current < ammo[-1]:
            fire_ticks.append(frame.tick)
        ammo.append(current)
        damage_events += sum(1 for who in range(len(frame.cars))
                             if previous.car(who, 0x908) > frame.car(who, 0x908))
        previous = frame
    summary = {
        "schema": "mcr.versus-course-holdout.v1", "status": "observed",
        "run": run_name(repeat), "repeat": repeat,
        "evidence_id": Path(manifest["evidence_dir"]).name,
        "course": COURSE_ID, "difficulty": "easy", "roster": [0, 1],
        "money": {"slider_x": plan["money_slider_x"],
                  "value": plan["expected_money"],
                  "basis": "normal menu Money slider click at x=386"},
        "decision_rows": len(decisions), "refreshes": sum(d.refresh for d in decisions),
        "holds": sum(not d.refresh for d in decisions),
        "fire_ticks": fire_ticks, "damage_state_changes": damage_events,
        "first_last_cpu_decision_ticks": [decisions[0].tick, decisions[-1].tick],
        "plan_sha256": manifest["plan_sha256"],
        "manifest_sha256": fc.digest(root / "manifest.json"),
        "commands_sha256": manifest["outputs"]["commands.bin"]["sha256"],
        "controller_sha256": manifest["outputs"]["controller.bin"]["sha256"],
        "oracle_sha256": manifest["outputs"]["fun_oracle.bin"]["sha256"],
        "rng_sha256": manifest["outputs"]["fun_oracle_rng.bin"]["sha256"],
        "screenshots": manifest.get("captures", {}),
        "inputs": spans,
    }
    (root / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary, indent=2))
    return summary


def compare_repeat():
    first, second = summarize(False), summarize(True)
    fc.require(first["evidence_id"] != second["evidence_id"], "independent runs required")
    first_root = vc.DIRECTORY / RUN_NAME
    second_root = vc.DIRECTORY / run_name(True)
    p, q = (json.loads((root / "plan.json").read_text())
            for root in (first_root, second_root))
    fc.require(p | {"independent_repeat": True} == q,
               "repeat plan differs beyond its provenance marker")
    comparisons = {}
    for name in CHANNELS:
        a, b = (root / "qa-io" / name for root in (first_root, second_root))
        left, right = a.read_bytes(), b.read_bytes()
        comparisons[name] = {"status": "PASS" if left == right else "DIFFER",
                             "bytes": [len(left), len(right)],
                             "sha256": [fc.digest(a), fc.digest(b)]}
    report = {"schema": "mcr.versus-course-holdout-repeat.v1",
              "status": "PASS" if all(v["status"] == "PASS" for v in comparisons.values())
                        else "DIVERGED",
              "first_run": first["evidence_id"], "repeat_run": second["evidence_id"],
              "channels": comparisons}
    out = ROOT / "analysis/raw/mcr14/course4-repeat-comparison.json"
    out.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "summarize", "repeat", "compare"))
    parser.add_argument("--independent-repeat", action="store_true")
    args = parser.parse_args()
    if args.action == "capture":
        capture(args.independent_repeat)
    elif args.action == "summarize":
        summarize(args.independent_repeat)
    elif args.action == "repeat":
        capture(False)
        capture(True)
        compare_repeat()
    else:
        compare_repeat()


if __name__ == "__main__":
    main()
