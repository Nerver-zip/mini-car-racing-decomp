"""Source-owned differential suites. A selected subset can never certify a checkout."""
from __future__ import annotations

from collections import Counter
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

from . import drive_oracle as drive, fun_cases, fun_capture, fun_grid, fun_repeat
from .build_shim import REPO_ROOT
from .scenario import PRESETS, resolve_scenario, summary_dict

SCHEMA = "mcr.oracle-suite.v1"
ROOT = REPO_ROOT / "analysis/raw/qa-harness"
CONTROLS = ("left_turn", "brake_reverse", "wall_hit", "c4_ramp_booster_jump",
            "bridge_c10_round_trip_s20", "c27_volcanic_ground_s20", "lap_c0_finish_full_s20")
BOUNDARIES = ("c24_reverse", "c4_bounce_recovery", "c3_drift_recovery", "c21_ice_slide")
GRID = ("n1", "n1-control")
SYNTHETIC = ("test_state_oracle.py", "test_fun_capture.py", "test_fun_pair_compare.py",
             "test_oracle_suite.py", "mcr_fun_vehicle_collision_pass_tests")
REPEATS = ("repeat", "repeat-n1", "repeat-n1-control", "repeat-r225")
CACHED = (*CONTROLS, *BOUNDARIES, *fun_cases.PREPARED, *GRID)
# The readiness plan requires each of these independent comparisons. Until
# there is an executable adapter, a complete certification must fail closed.
OUTSTANDING = ("ordered-events-rng", "moving-ram-control", "lap-negative-control",
               "n2", "n3", "n4", "e1", "e2", "e3", "e4", "p1-substitution", "computer-lap")
PROFILES = {"synthetic": SYNTHETIC, "cached": CACHED,
            "certification": (*SYNTHETIC, *CACHED, *REPEATS, *OUTSTANDING)}


def synthetic(name, build):
    env = dict(os.environ, MCR_QA_ORACLE=str(build / "mcr_state_oracle"))
    cmd = ([sys.executable, str(REPO_ROOT / "tests" / name)] if name.endswith(".py")
           else [str(build / name)])
    run = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=120, cwd=REPO_ROOT)
    log = run.stdout + run.stderr
    if run.returncode or "skipped=" in log:
        raise ValueError(f"synthetic check failed or skipped: {log[-1000:]}")
    return dict(status="PASS", mode="synthetic", evidence_class="synthetic")


def drive_case(name, args):
    repeat = name == "repeat"
    key = "left_turn" if repeat else name
    src = args.root / ("oracle-v1" if key in CONTROLS else "readiness") / key
    if key == "c24_reverse":
        scenario = resolve_scenario("left_turn", course=24, model=7)
    else:
        case = key.removesuffix("_s20")
        source = case if case in PRESETS else str(Path(__file__).parent / "scenarios" / f"{case}.json")
        scenario = resolve_scenario(source)
    stride = 20 if key.endswith("_s20") or key in BOUNDARIES[1:] else 1
    plan = json.loads((src / "manifest.json").read_text())["scenario"]
    fun_capture.require(plan == summary_dict(scenario), f"wrong driving scenario for {key}")
    if not repeat:
        drive.verify_dat(drive.DEFAULT_DAT)
    report = drive.check_drive(src, args.build / "mcr_state_oracle", drive.DEFAULT_DAT, False,
                               src.parent / "repeat" if repeat else None)
    fun_capture.require(report["render_stride"] == stride, f"wrong render stride for {key}")
    report.update(evidence_class="input-only", first_tick=0, last_tick=report["ticks"]-1, drivers=1)
    return report


def evaluate(name, args):
    if name in SYNTHETIC:
        return synthetic(name, args.build)
    if name in CONTROLS + BOUNDARIES or name == "repeat":
        return drive_case(name, args)
    if name in OUTSTANDING:
        raise ValueError("required comparison has no verified adapter")
    case_name = name.removeprefix("repeat-")
    case = fun_cases.PLANS[case_name]
    src = args.root / "readiness" / (case_name + "a")
    if name in REPEATS:
        case.verify(json.loads((src/"plan.json").read_text()))
        result = fun_repeat.check(src, src.with_name(case_name+"b"))
    elif name in GRID:
        result = fun_grid.check(src, args.build / "mcr_fun_grid", drive.DEFAULT_DAT, case)
    else:
        result = fun_cases.replay(name, src, args.build / "mcr_fun_pair_replay", drive.DEFAULT_DAT)
    result.update(required_events=list(case.events), drivers=len(case.roster))
    return result


def run_suite(args):
    required = PROFILES[args.profile]
    names = args.case or required
    fun_capture.require(len(names) == len(set(names)) and set(names) <= set(required),
                        "unknown or duplicate case for this profile")
    started = time.monotonic()
    reports = []
    for name in names:
        start = time.monotonic()
        try:
            result = evaluate(name, args)
        except (OSError, TypeError, KeyError, ValueError, IndexError, OverflowError, struct.error,
                subprocess.TimeoutExpired) as exc:
            result = dict(status="INVALID", reason=str(exc))
        result.update(case=name, seconds=round(time.monotonic() - start, 6))
        reports.append(result)
    counts = Counter(r["status"] for r in reports)
    passed = counts["PASS"]
    invalid = counts["INVALID"]
    complete = len(required) == passed and not args.case
    return dict(schema=SCHEMA, profile=args.profile, required=len(required), selected=len(names),
                completed=passed+counts["DIVERGED"], passed=passed, invalid=invalid,
                diverged=counts["DIVERGED"], filtered=bool(args.case),
                certified=complete and args.profile == "certification",
                status="INVALID" if invalid else "PASS" if passed == len(names) else "DIVERGED",
                seconds=round(time.monotonic()-started, 6), reports=reports)


def run(args):
    result = run_suite(args)
    if args.json:
        print(json.dumps(result, indent=2, allow_nan=False))
    else:
        for row in result["reports"]:
            print(row["case"], row["status"], f"{row['seconds']:.3f}s",
                  row.get("reason") or row.get("first_divergence") or "")
        print(f"{result['status']} {result['profile']} {result['passed']}/{result['required']} passed, "
              f"{result['selected']} selected, {result['invalid']} invalid, certified={result['certified']}")
    return {"PASS": 0, "DIVERGED": 1, "INVALID": 2}[result["status"]]


def register(sub):
    parser = sub.add_parser("oracle-suite", help="Run the versioned state comparison matrix")
    parser.add_argument("--profile", choices=PROFILES, required=True)
    parser.add_argument("--case", action="append", help="diagnostic subset only, repeatable")
    parser.add_argument("--build", type=Path, default=REPO_ROOT / "build/core")
    parser.add_argument("--root", type=Path, default=ROOT, help="local capture root")
    parser.add_argument("--json", action="store_true")
    parser.set_defaults(func=run)
