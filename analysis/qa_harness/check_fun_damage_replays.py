#!/usr/bin/env python3
"""Recheck the local MCR-13 damage captures without changing their stored results."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
ROOT = HERE.parents[1]
CAPTURES = ROOT / "analysis/raw/qa-harness"
EXE_HASH = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT_HASH = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
CLUSTER = "--model0 6 --weapon -1 --model1 4 --fire-tick 0 --hold-until 0 --rear-id 4 --collision"
# Run, inclusive range, arguments. R225 has a shorter rear-object trace.
HAZARD = "--world 46 --model0 0 --weapon -1 --model1 0 --fire-tick 0 --hold-until 0"
CASES = [
    ("mcr13-r13-haz46-parked-a", 499, 560, HAZARD),
    ("mcr13-r13-haz46-a", 499, 700, HAZARD),
    ("mcr13-v-armor-ctrl-a", 499, 900,
     "--model0 0 --weapon 3 --model1 0 --fire-tick 504 --hold-until 506 --collision"),
    ("mcr13-r20-ram-sep-a", 560, 700,
     "--model0 0 --weapon -1 --model1 0 --fire-tick 560 --hold-until 560 --collision"),
    ("mcr13-r219-homing-retarget-a", 504, 700,
     "--model0 4 --weapon 1 --model1 0 --extra-models 4 --fire-tick 510 --hold-until 516"),
    ("mcr13-r225-self-mine-lethal-b", 499, 780, CLUSTER),
    ("mcr13-r226-ammo-armor-b", 499, 700,
     "--model0 4 --weapon 3 --model1 4 --fire-tick 504 --hold-until 506 --collision"),
    ("mcr13-r227-cluster-penalty-a", 499, 800, CLUSTER),
    ("mcr13-r228-cluster-penalty-b", 499, 800, CLUSTER),
]


def check(run, start, end, result):
    ticks = end - start + 1
    fields = {"ammo": result["p0_ammo"]}
    for section in ("players", "special"):
        if section == "special" and run.startswith(("mcr13-r13-", "mcr13-r219", "mcr13-r225")):
            continue  # These captures did not enable the signed clock trace.
        for who in range(3 if run.startswith("mcr13-r219") else 2):
            values = result[section][f"p{who}"]
            expected = ("alive",) if section == "players" else ("recent_ticks", "protection")
            for key in ("health", "score", "cause", *expected):
                if key not in values:
                    raise ValueError(f"{run} missing {section} P{who} {key}")
            fields.update({f"{section} P{who} {key}": v for key, v in values.items()})
    if run.startswith(("mcr13-r227", "mcr13-r228")):
        fields["penalty"] = result["penalty_latch"]
    for label, field in fields.items():
        if field["rows"] != ticks or field["first_diff_tick"] is not None:
            raise ValueError(f"{run} {label} {field}")
    shots = result["projectiles"]
    if (shots["ticks_compared"] != ticks or shots["first_count_mismatch"] is not None or
            shots["first_field_mismatch"] is not None):
        raise ValueError(f"{run} projectile discrepancy {shots}")
    if run.startswith("mcr13-r219") and shots["slots_compared_by_owner"] != {"0": 98, "2": 168}:
        raise ValueError(f"{run} incomplete shooter coverage")
    if run.startswith(("mcr13-r225", "mcr13-r227", "mcr13-r228")):
        rear = result["rear_items"]
        last = 640 if run.startswith("mcr13-r225") else end
        if (rear["first_set_mismatch"] or rear["first_position_mismatch"] or
                rear["original_ticks_compared"] != last - start + 1 or
                rear["first_missing_original_tick"] != (last + 1 if last < end else None)):
            raise ValueError(f"{run} rear discrepancy {rear}")
    print(f"PASS {run} {ticks} updates, max projectile delta {shots['max_abs_diff']:.3g}" +
          (", rear through 640 only" if run.startswith("mcr13-r225") else ""))


def check_purchased_armor(source, level, native_bin, dat, env):
    """R229 has one car and an upgrade manifest, unlike the duel captures."""
    import fun_pair_compare as pair
    from fun_upgrade_runtime import decode_upgrade_car

    meta = json.loads((source / "manifest.json").read_text())
    qa = source / "qa-io"
    snapshot = (qa / "fun_upgrade_car.bin").read_bytes()
    ending = dict(line.split("=", 1) for line in (qa / "step_state.txt").read_text().splitlines())
    if (meta["run"] != source.name or meta["status"] != "captured" or meta["runner_exit"] or
            meta["mode"] != "ctf_garage" or meta["requested"]["model"] != 0 or
            meta["requested"]["motor"] != 0 or meta["requested"]["tires"] != 0 or
            meta["requested"]["special_cell"] != 0 or meta["observed_special"]["active_armor_b09"] != 0 or
            not meta["hooks_verified"] or meta["exe_sha256"] != EXE_HASH or
            not meta["profile_sha_before"] or meta["profile_sha_before"] != meta["profile_restored_sha"] or
            meta["upgrade_car_sha256"] != hashlib.sha256(snapshot).hexdigest() or
            level not in (1, 5) or decode_upgrade_car(snapshot)["max_health_904"] != 60 + 20 * level or
            ending["STATE"] != "DONE" or ending["LAST_SIM_TICK"] != "899" or ending["COURSE_ID"] != "46"):
        raise ValueError(f"invalid armor {level} capture {source.name}")

    # The parked second car is required by the pair CLI. No pair contacts,
    # firing or pickups. Only P0 has a reference trace.
    pose = "-278514 7002097 0 1570796 0 1000000 0".split()
    replay = subprocess.run(
        [native_bin, dat, "46", "0", "-1", "0", *pose, *pose, "0", "899", "1035384259"],
        env={**env, "FUN_PAIR_LEVELS": f"0,0,{level}", "FUN_PAIR_POSE_AT": "499:0:1031380,-999920,0,0,0,0"},
        capture_output=True, text=True, check=True)
    players, _ = pair.read_native(replay.stdout)
    ticks = range(480, 900)
    emp = pair.read_emp(qa / "fun_duel_emp.bin")
    rows = pair.compare_players(emp, players, ticks, [0])
    pair.require_player_rows(rows, ticks)
    special = pair.compare_special(qa / "fun_duel_special.bin", players, ticks, [0])
    for table in (rows, special):
        for name, field in table["p0"].items():
            if field["rows"] != len(ticks) or field["first_diff_tick"] is not None:
                raise ValueError(f"{source.name} P0 {name} {field}")
    print(f"PASS {source.name} {len(ticks)} updates, armor {level} by maximum health")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native-bin", type=Path, required=True)
    parser.add_argument("--armor-run", nargs=2, action="append", default=[], metavar=("LEVEL", "DIR"),
                        help="also check an R229 solo capture at the stated level (1 or 5, repeatable)")
    parser.add_argument("--oracle", action="store_true", help="Also check every available paired state field")
    args = parser.parse_args()
    dat = ROOT / "extracted/asphalt-duell/datfile.dat"
    missing = [p for p in [dat, *(CAPTURES / r / "manifest.json" for r, *_ in CASES)] if not p.is_file()]
    for _, directory in args.armor_run:
        manifest = Path(directory) / "manifest.json"
        if not manifest.is_file():
            missing.append(manifest)
    if missing:
        print("SKIP missing local inputs", *missing)
        return 77
    with dat.open("rb") as data:
        if hashlib.file_digest(data, "sha256").hexdigest() != DAT_HASH:
            raise ValueError("unexpected DAT hash")
    env = {k: v for k, v in os.environ.items() if not k.startswith("FUN_PAIR_")}
    for level, directory in args.armor_run:
        check_purchased_armor(Path(directory), int(level), args.native_bin.resolve(), dat, env)
    with tempfile.TemporaryDirectory(dir=CAPTURES) as tmp:
        for run, start, end, flags in CASES:
            source, target = CAPTURES / run, Path(tmp) / run
            target.mkdir()
            shutil.copyfile(source / "manifest.json", target / "manifest.json")
            m = json.loads((target / "manifest.json").read_text())
            if (m["run"] != run or m["status"] != "captured" or m["exe_sha256"] != EXE_HASH or
                    m["dat_sha256"] != DAT_HASH or not m["profile_restored"] or m["runner_exit"]):
                raise ValueError(f"invalid capture manifest for {run}")
            (target / "qa-io").symlink_to(source / "qa-io", target_is_directory=True)
            subprocess.run([sys.executable, "-I", HERE / "fun_pair_compare.py", target,
                            "--native-bin", args.native_bin.resolve(), "--pose-at", "--rounds", "1",
                            "--end-tick", str(end), *flags.split()],
                           stdout=subprocess.DEVNULL, check=True, env=env)
            check(run, start, end, json.loads((target / "pair_compare.json").read_text()))
            if args.oracle:
                # R225 ends at 640 on the rear channel. Keep the longer
                # legacy checks above for other channels.
                scope = ["--end-tick", "640"] if run.startswith("mcr13-r225") else []
                subprocess.run([sys.executable, "-I", ROOT / "analysis/scripts/mcr_qa_harness.py",
                                "oracle-fun", "--pair-dir", target, *scope], check=True, env=env)
    return 0


if __name__ == "__main__":
    sys.exit(main())
