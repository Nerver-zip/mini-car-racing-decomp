"""Isolated Single Player launches from New or a prepared native promotion."""
import argparse
from hashlib import sha256
import json
import subprocess
from functools import partial
from pathlib import Path

from . import fun_capture as fc, versus_capture as capture
from . import cpu_comparison as cpu, versus_setup
from . import versus_grid as grid
from .versus_grid import unpack
from .circuit_launch import decode_launch, FIELDS, native_rows, reference
from .drive_oracle import DEFAULT_DAT, verify_dat
from .state_oracle import compare


# Frozen control samples from --championship --course 0 --emit-input, stock
# model 0. Verify the native pilot emits exactly the same keys on replay.
DRIVE = (
    (360, 384, 1), (384, 402, 5), (402, 438, 1), (438, 444, 9),
    (444, 456, 1), (456, 462, 5), (462, 468, 1), (468, 474, 9),
    (474, 570, 1), (570, 576, 5), (576, 582, 9), (582, 768, 1),
    (768, 780, 9), (780, 786, 5), (786, 792, 1), (792, 816, 9),
    (816, 828, 1), (828, 846, 9), (846, 852, 1), (852, 864, 9),
    (864, 876, 1), (876, 882, 9), (882, 888, 1), (888, 894, 5),
    (894, 900, 1), (900, 912, 9), (912, 1020, 1), (1020, 1026, 5),
    (1026, 1032, 1), (1032, 1038, 9), (1038, 1092, 1), (1092, 1098, 9),
    (1098, 1110, 1), (1110, 1116, 5), (1116, 1134, 9), (1134, 1152, 1),
    (1152, 1176, 9), (1176, 1182, 1), (1182, 1200, 9), (1200, 1206, 1),
    (1206, 1212, 9), (1212, 1248, 1), (1248, 1254, 9), (1254, 1260, 1),
    (1260, 1272, 5), (1272, 1278, 9), (1278, 1380, 1), (1380, 1398, 9),
    (1398, 1404, 1), (1404, 1422, 9), (1422, 1452, 1), (1452, 1470, 9),
    (1470, 1482, 1), (1482, 1494, 9), (1494, 1500, 1), (1500, 1506, 9),
    (1506, 1530, 1), (1530, 1536, 5), (1536, 1542, 1), (1542, 1548, 9),
    (1548, 1801, 1),
)
DRIVE_END = 1800


def plan(level, shim, *, league=0, profile=None, driven=False, lunar_course=None):
    difficulty = ("easy", "medium", "hard").index(level)
    end = DRIVE_END if driven else 480
    route = [[35, 320, 240], [48, 82, 111], [100, 95, 398], [108, 100, 410],
             [116, 444, 449], [125, 320, 190 + 30 * difficulty], [131, 245, 300],
             [142, 439, 432], [153, 55, 440]]
    config = f"""MODE=batch
ALLOW_FALSE_START=1
CAPTURE_EVERY=0
RENDER_STRIDE=20
MAX_SIM_TICKS={end+10}
MAX_TOTAL_STEPS=9000
EXIT_ON_DONE=1
COMMAND_TRACE=2
FUN_ORACLE_END={end}
FUN_ORACLE_SEED=10000
FUN_RNG_TRACE=1
FUN_COSMETIC_RNG_FULL=1
FUN_COLLISION_TRACE=1
"""
    contract = dict(schema="mcr.championship-launch.v1", route=route, difficulty=level,
                seed_profile=capture.SEED, end=end, menu_frames=[105, 123, 139, 150],
                exe_sha256=fc.EXE_SHA, dat_sha256=fc.DAT_SHA, shim_sha256=shim,
                profile_sha256=sha256(capture.load_seeded_profile(capture.SEED)).hexdigest(),
                config_sha256=sha256(config.encode("ascii")).hexdigest())
    if league:
        fc.require(profile and len(profile) == 0x1a54 and profile[0x3ae] == league and
                   profile[0x3af] == difficulty, "expected a prepared native promotion")
        contract.update(schema="mcr.championship-restore.v1", league=league,
                        seed_profile="native-prepared-promotion", profile_sha256=sha256(profile).hexdigest(),
                        route=route[:3] + [[113, 444, 449], [136, 55, 440]],
                        menu_frames=[108, 128])
    if lunar_course is not None:
        fc.require(league == 7 and lunar_course in range(36, 40) and not driven,
                   "resource probe requires the Easy League H snapshot")
        config += f"FUN_COURSE_RESOURCE={lunar_course}\n"
        contract.update(schema="mcr.championship-lunar-resource.v1",
                        resource_override=lunar_course,
                        route=[[35, 320, 240], [48, 82, 111], [129, 95, 398],
                               [143, 444, 449], [166, 55, 440]],
                        menu_frames=[138, 161],
                        config_sha256=sha256(config.encode("ascii")).hexdigest())
    if driven:
        fc.require(level == "easy" and not league, "unexpected driven setup")
        config += f"FUN_TRACE=1\nFUN_REAR_TRACE=1\nFUN_REAR_TRACE_END={end}\n"
        config += "".join(f"KEY={a}:{b}:0x{m:02x}\n" for a, b, m in DRIVE)
        contract.update(schema="mcr.championship-drive.v1",
                        config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


def observe(level, root, league=0, driven=False, *, commands=None, lunar_course=None):
    profile = (root / "promotion.ini").read_bytes() if league else None
    expected = partial(plan, league=league, profile=profile, driven=driven, lunar_course=lunar_course)
    channels = (*capture.CHANNELS, "controller.bin")
    if driven:
        channels += ("fun_rear_objects.bin",)
    m, io = capture.validate_observation(level, root, expected, channels)
    contract = json.loads((root / "plan.json").read_text())
    end = contract["end"]
    if lunar_course is not None:
        writes = [s for s in (io / "shim.log").read_text().splitlines() if "FUN_COURSE_RESOURCE" in s]
        fc.require(writes == [f"INFO FUN_COURSE_RESOURCE loader call: previous=35 set={lunar_course}"],
                   f"wrong or duplicate prepared loader write: {writes}")
    applied = {}
    frames, snapshots = decode_launch(io, end, DRIVE if driven else (), ("easy", "medium", "hard").index(level),
                                     course=lunar_course or league * 5, applied_inputs=applied)
    if commands is not None:
        commands.extend((snapshots, applied))
    start = frames[0]
    return frames, dict(schema=contract["schema"], evidence_class="prepared" if league else "observation-only",
                profile_sha256=contract["profile_sha256"],
                run=Path(m["evidence_dir"]).name, difficulty=level, ticks=end+1,
                resources=[start.car(i, 0xb00) for i in range(8)],
                laps=[start.car(i, 0xac8) for i in range(8)],
                profiles=[unpack(snapshots[i, 1, 0][1], 0x228, "I") for i in range(1, 8)],
                initial_draws=start.draws)


def check(level, root, native, dat, league=0, driven=False, lunar_course=None):
    verify_dat(dat)
    commands = []
    first, primary = observe(level, root, league, driven, commands=commands, lunar_course=lunar_course)
    second, repeat = observe(level, root.with_name(root.name + "-repeat"), league, driven, commands=commands, lunar_course=lunar_course)
    fc.require(primary["run"] != repeat["run"] and
               all(primary[k] == repeat[k] for k in primary if k != "run"),
               "expected independent matching launch metadata")
    count = primary["ticks"]
    strict = compare(FIELDS, reference(first), reference(second), expected=count, strict=True)
    options = ["--championship", "--difficulty", level]
    options += ["--sample-objects"] if driven else ["--pilot-start", str(count)]
    if league:
        options.extend(["--load-promotion", root / "promotion.ini"])
    if lunar_course is not None:
        options.append("--prepared-lunar-resource")
    trace = []
    samples = native_rows(native, dat, options, count-1, DRIVE if driven else (), primary, course=lunar_course or league * 5, trace=trace)
    live = compare(FIELDS, reference(first), samples,
                   expected=count, strict=False)
    objects = [line for line in trace if line.startswith(("W,", "G,"))]
    output = "\n".join(line for line in trace if not line.startswith(("W,", "G,")))
    _, _, decisions, setup, roster, _, equipment, *_ = grid.parse_live(output)
    fields = grid.GRID_EQUIPMENT
    snapshots, applied, other_snapshots, other_applied = commands
    decision, controls, targets, *_ = grid.compare_shadow(decisions, snapshots, applied, count-1)
    # Check each original repeat independently, including resolved target identity.
    repeat_decision, repeat_controls, repeat_targets, *_ = grid.compare_shadow(
        decisions, other_snapshots, other_applied, count-1)
    models = [row[1] for row in roster.values()]
    paints = [row[2] for row in roster.values()]
    observed = list(cpu.equipment_samples(first, fields))
    reports = dict(original_repeat=strict, live=live,
                   roster=grid.compare_live_roster(roster, first, snapshots, models, paints),
                   repeat_roster=grid.compare_live_roster(roster, second, other_snapshots, models, paints),
                   decision=decision, controls=controls, targets=targets,
                   repeat_decision=repeat_decision, repeat_controls=repeat_controls,
                   repeat_targets=repeat_targets,
                   setup=versus_setup.compare_setup(root, setup),
                   repeat_setup=versus_setup.compare_setup(root.with_name(root.name + "-repeat"), setup),
                   equipment=compare(fields, observed, equipment,
                                     start=-2, expected=len(first), strict=True),
                   repeat_equipment=compare(fields, observed, cpu.equipment_samples(second, fields),
                                            start=-2, expected=len(first), strict=True))
    if driven:
        end = count - 1
        reports["objects"] = cpu.compare_objects(root, cpu.native_objects(objects, end), end)
        reports["repeat_objects"] = cpu.compare_objects(
            root, cpu.original_objects(root.with_name(root.name + "-repeat"), end), end)
        primary["collections"] = [(t, i) for t in range(count) for i in range(8)
                                  if first[t+2].car(i, 0x980) != first[t+1].car(i, 0x980)]
        fc.require(primary["collections"], "no event 0 collection in driven race")
    return dict(schema=primary["schema"], projection="mcr.championship-grid.v3",
                primary=primary, repeat=repeat["run"], native_sha256=fc.digest(native), **reports,
                status="PASS" if all(r["status"] == "PASS" for r in reports.values()) else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "observe", "check"))
    parser.add_argument("level", choices=("easy", "medium", "hard"))
    parser.add_argument("--league", type=int, choices=range(8), default=0)
    parser.add_argument("--lunar-course", type=int, choices=range(36, 40))
    parser.add_argument("--drive", action="store_true")
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    if args.drive and (args.league or args.level != "easy"):
        parser.error("--drive uses the Easy first race")
    if args.league and args.level != "easy":
        parser.error("the prepared promotion fixture plays Easy")
    if args.lunar_course is not None and args.league != 7:
        parser.error("--lunar-course requires --league 7")
    suffix = f"-league{args.league}" if args.league else "-drive" if args.drive else ""
    if args.lunar_course is not None:
        suffix += f"-resource{args.lunar_course}"
    root = capture.DIRECTORY / ("championship-" + args.level + suffix + ("-repeat" if args.second else ""))
    if args.action == "check":
        if args.local and (not args.dat.is_file() or any(
                not (root.with_name(root.name + suffix) / "manifest.json").is_file()
                for suffix in ("", "-repeat"))):
            print("SKIP missing DAT or Championship launch captures")
            return 77
        result = check(args.level, root, args.native, args.dat, args.league, args.drive, args.lunar_course)
        print(json.dumps(result, indent=2))
        return 0 if result["status"] == "PASS" else 1
    if args.action == "capture":
        profile = None
        if args.league:
            generator = args.native.with_name("mcr_championship_route_tests")
            profile = subprocess.check_output([generator, "--snapshot", str(args.league)], timeout=60)
        protocol = plan(args.level, fc.digest(capture.SHIM_DLL), league=args.league, profile=profile, driven=args.drive, lunar_course=args.lunar_course)
        capture.capture_observation(root, *protocol, multiplayer=False, profile=profile,
                                    timeout=900 if args.drive else 420)
        if profile:
            (root / "promotion.ini").write_bytes(profile)
    print(json.dumps(observe(args.level, root, args.league, args.drive, lunar_course=args.lunar_course)[1], indent=2))


if __name__ == "__main__":
    raise SystemExit(main())
