"""Isolated Single Player launches from New or a native promotion."""
import argparse
from hashlib import sha256
import json
import struct
import subprocess
from functools import partial
from pathlib import Path

from . import fun_capture as fc, versus_capture as capture
from . import cpu_comparison as cpu
from .versus_grid import unpack
from .circuit_launch import compare_launch, decode_launch
from .drive_oracle import DEFAULT_DAT, verify_dat


# The C–G controls use the files written during one uninterrupted native
# Easy season (pilot 24). B and H retain the earlier prepared controls.
PREPARED = {
    1: "80f705a37b21c820abfc17c516eff3dbd319e769b116ed56b2a36b8506558ea6",
    7: "da205e57cba206fb510c4fe86f5f43a9a2f3fcb3ed0cd716c44a815e3b44a1af",
}
EARNED = {
    2: "38ab2ae51c359c2199d2f74c9868d864853257919abf028b866792f7a663048f",
    3: "2613d26304db57a4596a941818324604a5164539776755faaf2e735e6e1ef8e7",
    4: "1a18f7944258897d376c02e625d975fdd15f8783b4d93df329b3dfadc90ad5b2",
    5: "09722e4f47c2b8693a64c956f14b46f958ae81dd45b37af8d8bb17081c2cbd1f",
    6: "6246c61e8b11bb6785b16382f3c1d723751e7e875199ac492b8cd72b1cb736bd",
}

SHOPPING_SHA = "123436b323d0d7d1d45f823000ffcb952840fae9fb94be87013f7eccaf7f3165"


def shopping_profile(profile):
    """Prepared B restore. Five nearly full cars and two unfinished front rows."""
    fc.require(sha256(profile).hexdigest() == PREPARED[1], "expected the standard B snapshot")
    raw = bytearray(profile)
    for slot in range(1, 8):
        car = 0x330 + 0xc4 + slot*0x40
        paint, = struct.unpack_from("<i", raw, car+4)
        if slot <= 5:
            fields = (6, paint, 5, 1, 5, 5, 0, 5, 1, 5, -1, 0, slot-1, 4, 0, 5)
            credits = 25000
        else:
            fields = (3, paint, 0, -1, 1, 1, 0, 1, -1, 0, -1, 0, -1, 0, -1, 0)
            credits = 2900 if slot == 6 else 13000
        struct.pack_into("<16i", raw, car, *fields)
        struct.pack_into("<i", raw, 0x330 + 0x84 + slot*4, credits)
    return bytes(raw)


def circuit_entry(contract, *, multiplayer):
    gated = 3 if multiplayer else 2
    route = contract["route"]
    contract.update(route=[[5+i, x, y] for i, (_, x, y) in enumerate(route[:gated])],
                    trace_bpf=True, menu_frames=[], qa_clicks=[])
    for _, x, y in route[gated:]:
        contract["qa_clicks"].append(["menu", 0, 3000, x, y])
    return contract["qa_clicks"]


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


def plan(level, shim, *, league=0, profile=None, driven=False, lunar_course=None, shopping=False,
         earned_final=None):
    difficulty = ("easy", "medium", "hard").index(level)
    if earned_final is not None:
        fc.require(league == 7 and lunar_course is None and not shopping,
                   "earned final requires an unmodified League H launch")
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
                   profile[0x3af] == difficulty, "expected a native promotion")
        contract.update(schema="mcr.championship-restore.v1", league=league,
                        seed_profile="native-prepared-promotion", profile_sha256=sha256(profile).hexdigest(),
                        route=route[:3] + [[113, 444, 449], [136, 55, 440]],
                        menu_frames=[108, 128])
    if shopping:
        fc.require(league == 1 and contract["profile_sha256"] == SHOPPING_SHA,
                   "expected the prepared B shopping control")
        contract.update(seed_profile="prepared-shopping")
        circuit_entry(contract, multiplayer=False)
    elif league in EARNED or earned_final is not None:
        fc.require(contract["profile_sha256"] == EARNED.get(league, earned_final),
                   "unexpected earned promotion")
        contract.update(seed_profile="native-earned-promotion")
        circuit_entry(contract, multiplayer=False)
    elif league:
        fc.require(contract["profile_sha256"] == PREPARED.get(league), "unexpected prepared promotion")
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


def observe(level, root, league=0, driven=False, *, lunar_course=None, shopping=False):
    profile = (root / "promotion.ini").read_bytes() if league else None
    expected = partial(plan, league=league, profile=profile, driven=driven, lunar_course=lunar_course,
                       shopping=shopping)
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
    frames, trace = decode_launch(io, end, DRIVE if driven else (), ("easy", "medium", "hard").index(level),
                                  course=lunar_course or league * 5)
    start = frames[0]
    kind = "earned-native-save-load" if league in EARNED else "prepared" if league else "observation-only"
    if shopping:
        # The prepared CPU rows must reach the continuation of the rear queue.
        rear = [(start.car(i, 0x958), start.car(i, 0x95c)) for i in range(1, 6)]
        fc.require(rear == list(enumerate((9, 6, 6, 9, 5))), f"unexpected restored rear rows: {rear}")
    return frames, dict(schema=contract["schema"], evidence_class=kind,
                profile_sha256=contract["profile_sha256"],
                run=Path(m["evidence_dir"]).name, difficulty=level, ticks=end+1,
                resources=[start.car(i, 0xb00) for i in range(8)],
                laps=[start.car(i, 0xac8) for i in range(8)],
                profiles=[unpack(trace.snapshots[i, 1, 0][1], 0x228, "I") for i in range(1, 8)],
                initial_draws=start.draws), trace


def check(level, root, native, dat, league=0, driven=False, lunar_course=None, *, shopping=False):
    verify_dat(dat)
    kwargs = dict(lunar_course=lunar_course, shopping=shopping)
    first, primary, original = observe(level, root, league, driven, **kwargs)
    second, repeat, other = observe(level, root.with_name(root.name + "-repeat"), league, driven, **kwargs)
    fc.require(primary["run"] != repeat["run"] and
               all(primary[k] == repeat[k] for k in primary if k != "run"),
               "expected independent matching launch metadata")
    count = primary["ticks"]
    options = ["--championship", "--difficulty", level]
    options += ["--sample-objects"] if driven else ["--pilot-start", str(count)]
    if league:
        options.extend(["--load-promotion", root / "promotion.ini"])
    if lunar_course is not None:
        options.append("--prepared-lunar-resource")
    reports, objects = compare_launch(
        root, native, dat, options, lunar_course or league * 5, (DRIVE if driven else (),),
        primary, first, second, original, other)
    if driven:
        end = count - 1
        reports["objects"] = cpu.compare_objects(root, cpu.native_objects(objects, end), end)
        reports["repeat_objects"] = cpu.compare_objects(
            root, cpu.original_objects(root.with_name(root.name + "-repeat"), end), end)
        primary["collections"] = [(t, i) for t in range(count) for i in range(8)
                                  if first[t+2].car(i, 0x980) != first[t+1].car(i, 0x980)]
        fc.require(primary["collections"], "no event 0 collection in driven race")
    return dict(schema=primary["schema"], projection="mcr.championship-grid.v4",
                primary=primary, repeat=repeat["run"], native_sha256=fc.digest(native), **reports,
                status="PASS" if all(r["status"] == "PASS" for r in reports.values()) else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "observe", "check"))
    parser.add_argument("level", choices=("easy", "medium", "hard"))
    parser.add_argument("--league", type=int, choices=range(8), default=0)
    parser.add_argument("--promotion", type=Path, help="earned native League C–G INI for capture")
    parser.add_argument("--lunar-course", type=int, choices=range(36, 40))
    parser.add_argument("--shopping", action="store_true", help="prepared Easy B CPU equipment control")
    parser.add_argument("--drive", action="store_true")
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    if bool(args.promotion) != (args.action == "capture" and args.league in EARNED):
        parser.error("provide --promotion exactly when capturing League C–G")
    if args.drive and (args.league or args.level != "easy"):
        parser.error("--drive uses the Easy first race")
    if args.league and args.level != "easy":
        parser.error("the prepared promotion fixture plays Easy")
    if args.lunar_course is not None and args.league != 7:
        parser.error("--lunar-course requires --league 7")
    if args.shopping and args.league != 1:
        parser.error("--shopping requires --league 1")
    suffix = f"-league{args.league}" if args.league else "-drive" if args.drive else ""
    if args.lunar_course is not None:
        suffix += f"-resource{args.lunar_course}"
    if args.shopping:
        suffix += "-shopping"
    root = capture.DIRECTORY / ("championship-" + args.level + suffix + ("-repeat" if args.second else ""))
    if args.action == "check":
        if args.local and (not args.dat.is_file() or any(
                not (root.with_name(root.name + suffix) / "manifest.json").is_file()
                for suffix in ("", "-repeat"))):
            print("SKIP missing DAT or Championship launch captures")
            return 77
        result = check(args.level, root, args.native, args.dat, args.league, args.drive, args.lunar_course,
                       shopping=args.shopping)
        print(json.dumps(result, indent=2))
        return 0 if result["status"] == "PASS" else 1
    if args.action == "capture":
        profile = None
        if args.promotion:
            profile = args.promotion.read_bytes()
        elif args.league:
            generator = args.native.with_name("mcr_championship_route_tests")
            profile = subprocess.check_output([generator, "--snapshot", str(args.league)], timeout=60)
        if args.shopping:
            profile = shopping_profile(profile)
        protocol = plan(args.level, fc.digest(capture.SHIM_DLL), league=args.league, profile=profile,
                        driven=args.drive, lunar_course=args.lunar_course, shopping=args.shopping)
        capture.capture_observation(root, *protocol, multiplayer=False, profile=profile,
                                    timeout=900 if args.drive else 420)
        if profile:
            (root / "promotion.ini").write_bytes(profile)
    print(json.dumps(observe(args.level, root, args.league, args.drive, lunar_course=args.lunar_course,
                             shopping=args.shopping)[1], indent=2))


if __name__ == "__main__":
    raise SystemExit(main())
