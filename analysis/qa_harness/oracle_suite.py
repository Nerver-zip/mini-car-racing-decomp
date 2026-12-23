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
from . import championship_league, championship_ledger, championship_local
from . import damage_oracle, keep_oracle, pool_oracle, route_oracle, upgrade_oracle, versus_capture, versus_replay
from .build_shim import REPO_ROOT
from .drive_events import BOUNDARIES, ROUTES
from .scenario import PRESETS, resolve_scenario, summary_dict

SCHEMA = "mcr.oracle-suite.v1"
ROOT = REPO_ROOT / "analysis/raw/qa-harness"
CONTROLS = ("left_turn", "brake_reverse", "wall_hit", "c4_ramp_booster_jump",
            "bridge_c10_round_trip_s20", "c27_volcanic_ground_s20", "lap_c0_finish_full_s20")
GRID = ("n1", "n1-control", "moving-ram", "moving-ram-control",
        "n2-p0", "n2-p1", "n2-both", "n2-recovery",
        "n3-busy", "n3-persistent", "n3-retarget", "n4-armor", "n4-full", *fun_cases.EQUIPMENT)
KEEP = ("n4-keep", "repeat-n4-keep")
RESTART = ("mcr_fun_mode_session_tests", "mcr_fun_objective_candidates_tests")
VERSUS = ("commands-versus", "p1-substitution", "computer-lap")
CHAMPIONSHIP = {f"championship-{level}": (level, 0) for level in ("easy", "medium", "hard")}
CHAMPIONSHIP.update({f"championship-easy-league{i}": ("easy", i) for i in range(1, 8)})
SHOPPING_RESTORE = "championship-easy-league1-shopping"
CHAMPIONSHIP[SHOPPING_RESTORE] = ("easy", 1)
LUNAR = {f"championship-easy-league7-resource{i}": i for i in range(36, 40)}
CHAMPIONSHIP_LOCAL = tuple(championship_local.CASES)
CHAMPIONSHIP_LEDGER = tuple(championship_ledger.CASES)
CHAMPIONSHIP_LEAGUE = {f"championship-league-{case}": case for case in championship_league.CASES}
CHAMPIONSHIP_FINISH = "championship-easy-finish"
CHAMPIONSHIP_DRIVE = "championship-easy-drive"
CAMPAIGN_TESTS = tuple(f"mcr_championship_{case}_tests" for case in
                       ("qualification", "rewards", "moon", "flight", "progress", "input", "session",
                        "restore", "shopping", "ending", "route", "viewports", "pickups"))
SYNTHETIC = ("test_state_oracle.py", "test_fun_capture.py", "test_fun_pair_compare.py", "test_circuit_ledger.py",
             "test_damage_oracle.py", "test_oracle_suite.py", "test_race_commands.py", "test_pool_oracle.py",
             "test_fun_shot_motion.py", "test_keep_oracle.py", "mcr_fun_vehicle_collision_pass_tests",
             "mcr_combat_scenario_tests", *RESTART, *CAMPAIGN_TESTS)
ROUTE_REPEAT = "repeat-route-c0_start_return"
REPEATS = ("repeat", ROUTE_REPEAT, "repeat-n1", "repeat-n1-control", "repeat-r225",
           "repeat-n2-recovery", "repeat-n3-busy", "repeat-n3-persistent", "repeat-e1-layer", "repeat-computer-lap", KEEP[1])
CACHED = (*CONTROLS, *BOUNDARIES, *ROUTES, *fun_cases.PREPARED, *GRID, *VERSUS, KEEP[0], "e2", "e3-branches", "e4-pool",
          *CHAMPIONSHIP, CHAMPIONSHIP_DRIVE, CHAMPIONSHIP_FINISH, *LUNAR, *CHAMPIONSHIP_LOCAL,
          *CHAMPIONSHIP_LEDGER, *CHAMPIONSHIP_LEAGUE, "championship-flags", "championship-awards",
          "championship-pickups", "championship-flight", "championship-shopping", "championship-profiles",
          *route_oracle.CHECKS)
PROFILES = {"synthetic": SYNTHETIC, "cached": CACHED,
            "certification": (*SYNTHETIC, *CACHED, *REPEATS)}

# Each entry is a dependency on an actual comparison, not a separate passing
# case. Never count a shared window twice in the suite denominator.
MATRIX = {
    "H1": (*SYNTHETIC, *REPEATS),
    "H2": ("n1", "n1-control", "repeat-n1", "repeat-n1-control", "n2-recovery"),
    "H3": (*CONTROLS, *BOUNDARIES, *ROUTES, "moving-ram", "moving-ram-control"),
    "H4": (*GRID, *fun_cases.PREPARED, *KEEP, "e4-pool", "computer-lap", "repeat-n3-persistent"),
    "N1": ("n1", "n1-control"),
    "N2": ("n2-p0", "n2-p1", "n2-both", "n2-recovery", "repeat-n2-recovery"),
    "N3": ("n3-busy", "n3-persistent", "n3-retarget", "repeat-n3-busy", "repeat-n3-persistent",
           "mcr_combat_scenario_tests"),
    "N4": ("n3-busy", "n4-armor", "n4-full", *KEEP, *RESTART),
    "E1": (*fun_cases.EQUIPMENT, "e1-layer", "repeat-e1-layer", "n3-busy", "n3-persistent",
           "n3-retarget", "r226", "armor-control", "moving-ram", "moving-ram-control"),
    "E2": ("e2",),
    "E3": ("e3-branches", "n2-recovery", "r13-parked", "r13-moving", "r20", "r225", "r227", "r228"),
    "E4": ("e4-pool", "n3-busy", "e1-fragments", "r225"),
    "Route progress": (*route_oracle.CHECKS, *ROUTES, ROUTE_REPEAT),
    "Championship launch": tuple(name for name, (_, league) in CHAMPIONSHIP.items() if not league),
    "Championship restore": tuple(name for name, (_, league) in CHAMPIONSHIP.items() if league),
    "Championship Moon": ("championship-easy-league7", *LUNAR, "championship-flight"),
    "Championship local": CHAMPIONSHIP_LOCAL,
    "Championship ledger": CHAMPIONSHIP_LEDGER,
    "Championship leagues": tuple(CHAMPIONSHIP_LEAGUE),
    "Championship finish": (CHAMPIONSHIP_FINISH,),
    "Championship collections": (CHAMPIONSHIP_DRIVE,),
    "Championship rules": (*CAMPAIGN_TESTS, "championship-flags", "championship-awards",
                           "championship-pickups", "championship-shopping", "championship-profiles"),
    "H6": (*VERSUS, "repeat-computer-lap", "test_race_commands.py"),
}
MATRIX["H5"] = tuple(dict.fromkeys(case for row in ("N1", "N2", "N3", "N4", "E1", "E2", "E3", "E4")
                                   for case in MATRIX[row]))


def coverage(reports):
    success = {item["case"] for item in reports if item["status"] == "PASS"}
    rows = {}
    for key, required in MATRIX.items():
        missing = [case for case in required if case not in success]
        rows[key] = dict(passed=len(required)-len(missing), required=len(required), missing=missing)
    return rows


def synthetic(name, build):
    env = dict(os.environ, MCR_QA_ORACLE=str(build / "mcr_state_oracle"),
               MCR_QA_DAMAGE=str(build / "mcr_damage_oracle"))
    cmd = ([sys.executable, str(REPO_ROOT / "tests" / name)] if name.endswith(".py")
           else [str(build / name)])
    run = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=120, cwd=REPO_ROOT)
    log = run.stdout + run.stderr
    if run.returncode or "skipped=" in log:
        raise ValueError(f"synthetic check failed or skipped: {log[-1000:]}")
    return dict(status="PASS", mode="synthetic", evidence_class="synthetic",
                producer_sha256=fun_capture.digest(Path(cmd[-1])))


def drive_case(name, args, controls=None):
    repeat = name in ("repeat", ROUTE_REPEAT)
    key = "left_turn" if name == "repeat" else name.removeprefix("repeat-")
    src = args.root / ("oracle-v1" if key in CONTROLS else "readiness") / key
    if controls is not None and key in CONTROLS:
        src = controls / key
    if key == "c24_reverse":
        scenario = resolve_scenario("left_turn", course=24, model=7)
    else:
        case = key.removeprefix("route-").removesuffix("_s20")
        source = case if case in PRESETS else str(Path(__file__).parent / "scenarios" / f"{case}.json")
        scenario = resolve_scenario(source)
    stride = 20 if key.endswith("_s20") or key in BOUNDARIES[1:] + ROUTES else 1
    plan = json.loads((src / "manifest.json").read_text())["scenario"]
    fun_capture.require(plan == summary_dict(scenario), f"wrong driving scenario for {key}")
    if not repeat:
        drive.verify_dat(drive.DEFAULT_DAT)
    other = src.with_name(key + "_repeat") if name == ROUTE_REPEAT else src.parent / "repeat"
    report = drive.check_drive(src, args.build / "mcr_state_oracle", drive.DEFAULT_DAT, False,
                               other if repeat else None,
                               maneuver=key if key in BOUNDARIES + ROUTES else None)
    fun_capture.require(report["render_stride"] == stride, f"wrong render stride for {key}")
    report.update(evidence_class="input-only", first_tick=0, last_tick=report["ticks"]-1, drivers=1)
    return report


def evaluate(name, args):
    if name in SYNTHETIC:
        return synthetic(name, args.build)
    if name in CONTROLS + BOUNDARIES + ROUTES + ("repeat", ROUTE_REPEAT):
        return drive_case(name, args)
    if name in CHAMPIONSHIP or name in LUNAR or name == CHAMPIONSHIP_DRIVE:
        from . import championship_capture
        driven = name == CHAMPIONSHIP_DRIVE
        course = LUNAR.get(name)
        level, league = CHAMPIONSHIP.get(name, ("easy", 7 if course else 0))
        return championship_capture.check(level, args.root / "readiness" / name,
                                          args.build / "mcr_versus_tracks", drive.DEFAULT_DAT,
                                          league, driven, course, shopping=name == SHOPPING_RESTORE)
    if name in CHAMPIONSHIP_LOCAL:
        return championship_local.check(args.root / "readiness" / name,
                                        args.build / "mcr_versus_tracks", drive.DEFAULT_DAT, name)
    if name == championship_ledger.CONTENTION:
        from . import championship_pickups
        return championship_pickups.check_contention(args.root / "readiness" / name,
                                                    args.build / "mcr_championship_pickups_tests",
                                                    drive.DEFAULT_DAT)
    if name in CHAMPIONSHIP_LEDGER:
        return championship_ledger.compare_pair(args.root / "readiness" / name,
                                               args.build / "mcr_versus_tracks", drive.DEFAULT_DAT, name)
    if name in CHAMPIONSHIP_LEAGUE:
        return championship_league.observe(CHAMPIONSHIP_LEAGUE[name], args.root / "readiness" / name,
                                            args.build / "mcr_versus_tracks", drive.DEFAULT_DAT)
    if name == CHAMPIONSHIP_FINISH:
        from . import championship_finish
        return championship_finish.compare_pair(args.root / "readiness" / name,
                                                  args.build / "mcr_versus_tracks", drive.DEFAULT_DAT)
    if name == "championship-awards":
        from . import championship_awards
        return championship_awards.check()
    if name == "championship-pickups":
        from . import championship_pickups
        return championship_pickups.run(args.build / "mcr_championship_pickups_tests")
    if name == "championship-shopping":
        from . import championship_shopping
        return championship_shopping.run(args.build / "mcr_championship_shopping_tests")
    if name == "championship-profiles":
        from . import championship_profiles
        return championship_profiles.run(args.build / "mcr_versus_tracks")
    if name == "championship-flight":
        from . import championship_flight
        return championship_flight.run(args.build / "mcr_championship_flight_tests")
    if name == "championship-flags":
        from . import championship_qualification
        return championship_qualification.run(args.build / "mcr_championship_qualification_tests")
    if name in KEEP:
        root = args.root / "readiness"
        return keep_oracle.check(root / "keep-a", args.build / "mcr_fun_grid", drive.DEFAULT_DAT,
                                 root / "keep-b" if name in REPEATS else None)
    if name in route_oracle.CHECKS:
        return route_oracle.check(name, args.build / "mcr_route_replay")
    if name == "e4-pool":
        return pool_oracle.check(args.build / "mcr_pool_oracle")
    if name == "e3-branches":
        return damage_oracle.check(args.build / "mcr_damage_oracle")
    if name == "e2":
        return upgrade_oracle.check(args.build / "mcr_state_oracle")
    if name in VERSUS or name == "repeat-computer-lap":
        root = args.root / "readiness"
        if name == "commands-versus":
            result = versus_capture.observe("versus-2", root / "versus-2")
            fun_capture.require(result["acknowledgements"] == [796, 920] and not result["decision_draws"],
                                "unexpected acknowledgement or decision draw")
            return result
        if name == "repeat-computer-lap":
            return versus_replay.repeat(root / "versus-lap", root / "versus-lap-repeat")
        action = versus_replay.substitution if name == "p1-substitution" else versus_replay.check
        return action(root / "versus-lap", args.build / "mcr_versus_replay", drive.DEFAULT_DAT)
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
    result.update(required_events=list(case.events), drivers=len(case.roster), world=case.world)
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
                ImportError, subprocess.SubprocessError) as exc:
            result = dict(status="INVALID", reason=str(exc))
        result.update(case=name, seconds=round(time.monotonic() - start, 6))
        reports.append(result)
    counts = Counter(r["status"] for r in reports)
    passed = counts["PASS"]
    invalid = counts["INVALID"]
    matrix = coverage(reports)
    complete = (len(required) == passed and not args.case and
                all(not row["missing"] for row in matrix.values()))
    return dict(schema=SCHEMA, profile=args.profile, required=len(required), selected=len(names),
                completed=passed+counts["DIVERGED"], passed=passed, invalid=invalid,
                diverged=counts["DIVERGED"], filtered=bool(args.case),
                certified=complete and args.profile == "certification", coverage=matrix,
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
