"""Versioned, source-owned Fun reference plans. Never execute arguments from private files."""
from __future__ import annotations

import argparse
import dataclasses
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if __name__ == "__main__":
    sys.path.insert(0, str(ROOT))

from analysis.qa_harness import fun_capture, fun_grid, fun_oracle, fun_repeat
from analysis.qa_harness.check_fun_damage_replays import CASES, CAPTURES
from analysis.qa_harness.drive_oracle import DEFAULT_DAT

SEED = 10000
HAZARD = "1031380,-999920,0,0,1000000,0"
CONTACT = "5482646,-2439214,0,3141593,-1000000,0"
REAR = "4852646,-2139214,0,3141593,-1000000,0"
PARK = "FUN_PREPARE_POSE_CAR1=4852646,-3500000,0,1570796,0,1000000"
PENALTY = (PARK, "FUN_PREPARE_ARMOR_LOW_HEALTH=1", "FUN_PREPARE_DEATHMATCH_POINT=1")
DROP = ((530, 536, 128), (537, 562, 1), (563, 650, 2))
DRIVE = ((500, 506, 129), (506, 640, 1))
DEFAULT_ROOT = CAPTURES / "readiness"


@dataclasses.dataclass(frozen=True)
class Case:
    end: int
    roster: tuple
    events: tuple
    p0: tuple = ()
    p1: tuple = ()
    p2: tuple = ()
    pose: str = ""
    tick: int = 499
    extra: tuple = ()
    world: int = 41
    audio: bool = False
    deployments: tuple = ()
    recovery: tuple = ()

    def arguments(self):
        args = ["--end-tick", str(self.end), "--world", str(self.world),
                "--drivers", str(len(self.roster)), "--oracle-seed", str(SEED)]
        # The fixed-time three-driver route can miss the first vehicle change
        # under load. Leave a full garage interval for each selector arrow.
        if len(self.roster) == 3:
            args += ["--selector-gap", "6"]
        if self.audio:
            args.append("--audio-trace")
        if self.pose:
            args += ["--pose-um=" + self.pose, "--pose-tick", str(self.tick)]
        for i, (model, buy) in enumerate(self.roster):
            suffix = str(i) if i else ""
            args += ["--model" + suffix, str(model)]
            if buy:
                args += ["--buy" + suffix, buy]
            for start, end, mask in (self.p0, self.p1, self.p2)[i]:
                args += [f"--p{i}-key", f"{start}:{end}:{mask:#x}"]
        for value in self.extra:
            args += ["--shim", value]
        for event in self.events:
            args += ["--require-event", event]
        return args

    def verify(self, p):
        setup = list(self.extra)
        if self.pose:
            setup += [f"FUN_PREPARE_POSE_TICK={self.tick}", "FUN_PREPARE_POSE="+self.pose]
        expected = dict(end=self.end, roster=self.roster, world=self.world, events=self.events, seed=SEED,
                        controls=(self.p0, self.p1, self.p2)[:len(self.roster)], setup=setup)
        for key, value in json.loads(json.dumps(expected)).items():
            fun_capture.require(p[key] == value, f"wrong case plan: {key}")


PLANS = {
    "r13-parked": Case(560, ((0, "none"), (0, None)), ("health:0:523:20", "health:0:547:0"),
                       pose=HAZARD, world=46, audio=True),
    "r13-moving": Case(700, ((0, "none"), (0, None)), ("moving:0", "health:0:539:40"),
                       ((500, 560, 1),), pose="1031380,-1299920,0,1570796,0,1000000", world=46),
    "armor-control": Case(900, ((0, "weapon:3"), (0, None)),
                          ("health:1:531:20", "health:1:652:-20", "health:1:772:60"),
                          ((500, 506, 64), (620, 626, 64)), pose=CONTACT,
                          extra=("FUN_PREPARE_FRONT_TICK=600", "FUN_PREPARE_FRONT_CAR=0",
                                 "FUN_PREPARE_FRONT_ID=3")),
    "r20": Case(700, ((0, "none"), (0, None)), ("health:0:561:58", "health:1:561:32"),
                p1=((480, 700, 1),), pose="4852646,-1640000,0,1570796,0,1000000", tick=560,
                extra=("FUN_PREPARE_RAM_BOOSTER=0", "FUN_PREPARE_RAM_TICK=0")),
    "r219": Case(700, ((4, "weapon:8"), (0, None), (4, "weapon:7")),
                 ("shots:7", "health:1:532:-60", "health:1:652:60"),
                 ((510, 516, 64),), p2=((500, 506, 64),), pose=CONTACT,
                 extra=("FUN_PREPARE_POSE_CAR1=4852646,-2439214,0,3141593,-1000000,0",
                        "FUN_PREPARE_POSE_CAR2=4852646,-3000000,0,1570796,0,1000000")),
    "r225": Case(780, ((6, "defense:5"), (4, "weapon:8")), ("health:0:615:0",),
                 DROP, ((500, 506, 64),), pose=REAR, extra=(PARK,), audio=True),
    "r226": Case(700, ((4, "weapon:3"), (4, "special:2")), ("shots:1", "undamaged:1"),
                 ((500, 506, 64),), pose=CONTACT,
                 extra=("FUN_PREPARE_REFILL=3", "FUN_PREPARE_REFILL_CAR=1"), audio=True),
    "r227": Case(800, ((6, "defense:5"), (4, None)), ("shots:8", "health:0:699:11"),
                 DROP, pose=REAR, extra=PENALTY, audio=True),
    "r228": Case(800, ((6, "defense:5"), (4, None)), ("health:0:621:-20", "health:0:741:80"),
                 ((530, 536, 128), (537, 570, 1), (570, 650, 2)), pose=REAR, extra=PENALTY, audio=True),
    "n2-recovery": Case(850, ((4, "special:1"), (0, None)),
                        ("moving:0", "moving:1", "health:1:648:-1", "health:1:768:60"),
                        ((500, 850, 1),), ((500, 560, 9), (560, 850, 1)), recovery=(648, 768, 1, 0)),
    **{f"n2-{order}": Case(640, ((4, "defense:1"), (4, "defense:1")),
                          ("moving:0", "moving:1", "health:0:586:99", "health:1:586:97"),
                          ((500, 640, 1), (a, a+6, 128)),
                          ((480, 570, 9), (570, 640, 1), (b, b+6, 128)),
                          deployments=tuple(sorted(((a+4, 0), (b+4, 1)))))
       for order, a, b in (("p0", 500, 506), ("p1", 506, 500), ("both", 500, 500))},
    "n1": Case(640, ((4, "defense:1"), (0, None)), ("moving:1", "health:0:584:94"),
               DRIVE, ((500, 580, 9), (580, 640, 1))),
    "moving-ram": Case(640, ((4, "special:1"), (0, None)),
                       ("moving:0", "moving:1", "health:0:584:94", "health:1:584:36"),
                       ((500, 640, 1),), ((500, 580, 9), (580, 640, 1))),
    "moving-ram-control": Case(640, ((4, "none"), (0, None)),
                               ("moving:0", "moving:1", "health:0:584:94", "health:1:584:55"),
                               ((500, 640, 1),), ((500, 580, 9), (580, 640, 1))),
    "n1-control": Case(640, ((4, "defense:1"), (0, None)), ("moving:0", "undamaged:1"), DRIVE),
}

# Keep the historical command definitions in one place. A V2 comparison
# always uses the entire prepared window, including the old R225 gap.
LEGACY = {row[0]: row for row in CASES}
PREPARED = {name: LEGACY[run] for name, run in {
    "r13-parked": "mcr13-r13-haz46-parked-a",
    "r13-moving": "mcr13-r13-haz46-a",
    "armor-control": "mcr13-v-armor-ctrl-a",
    "r20": "mcr13-r20-ram-sep-a",
    "r219": "mcr13-r219-homing-retarget-a",
    "r225": "mcr13-r225-self-mine-lethal-b",
    "r226": "mcr13-r226-ammo-armor-b",
    "r227": "mcr13-r227-cluster-penalty-a",
    "r228": "mcr13-r228-cluster-penalty-b",
}.items()}


def replay(name, source, native, dat):
    case = PLANS[name]
    case.verify(json.loads((source / "plan.json").read_text()))
    _, _, end, flags = PREPARED[name]
    fun_capture.require(end == case.end, "scenario and native replay end ticks differ")
    from analysis.qa_harness import fun_pair_compare

    with tempfile.TemporaryDirectory(dir=CAPTURES) as tmp:
        target = Path(tmp)
        for file in ("plan.json", "config.txt", "manifest.json", "runner_stdout.log", "profile-before.ini"):
            if file == "profile-before.ini" and not (source/file).exists():
                continue
            shutil.copyfile(source/file, target/file)
        (target / "qa-io").symlink_to((source / "qa-io").resolve(), target_is_directory=True)
        try:
            fun_pair_compare.export([str(target), "--native-bin", str(native.resolve()),
                                     "--dat", str(dat.resolve()), "--pose-at", "--rounds", "1",
                                     "--end-tick", str(end), *flags.split()])
        except SystemExit as exc:
            raise ValueError(f"failed {name}: {exc}") from exc
        return fun_oracle.check_pair(target, None, False, native)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["capture", "repeat", "replay", "grid"])
    parser.add_argument("name", choices=PLANS)
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT)
    parser.add_argument("--second", action="store_true", help="capture independent run B")
    parser.add_argument("--gate-refs", type=Path)
    parser.add_argument("--native", type=Path)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--local", action="store_true", help="optional CTest data (skip 77 if absent)")
    args = parser.parse_args()
    if not args.native:
        args.native = ROOT/"build/core"/("mcr_fun_grid" if args.action == "grid" else "mcr_fun_pair_replay")
    case = PLANS[args.name]
    a, b = (args.root/(args.name + suffix) for suffix in ("a", "b"))
    if args.action == "capture":
        run = (b if args.second else a).resolve().relative_to(CAPTURES.resolve())
        gate = ["--gate-refs", args.gate_refs] if args.gate_refs else []
        return subprocess.call([sys.executable, "-I", HERE / "fun_purchase_contact_run.py",
                                "--name", str(run), *case.arguments(), *gate])
    if args.action == "replay" and args.name not in PREPARED:
        parser.error("the prepared producer cannot certify independent grid runs")
    if args.local and (not a.exists() or not (b if args.action == "repeat" else DEFAULT_DAT).exists()):
        print("SKIP missing local reference or DAT", args.name)
        return 77
    try:
        if args.action == "repeat":
            case.verify(json.loads((a/"plan.json").read_text()))
            report = fun_repeat.check(a, b)
        elif args.action == "grid":
            report = fun_grid.check(a, args.native, DEFAULT_DAT, case)
        else:
            report = replay(args.name, a, args.native, DEFAULT_DAT)
    except (OSError, KeyError, ValueError, TypeError, IndexError, struct.error, subprocess.TimeoutExpired) as exc:
        print(f"INVALID {args.name}: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, indent=2, allow_nan=False))
    else:
        print(report["status"], args.name, report["mode"], report["ticks"], report["first_divergence"] or "")
    return int(report["status"] != "PASS")


if __name__ == "__main__":
    sys.exit(main())
