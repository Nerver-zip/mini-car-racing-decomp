"""Observe two Hard Versus grids with seven CPUs and a moving human."""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
from pathlib import Path

from . import (fun_capture as fc, versus_capture as vc, versus_grid as grid,
               versus_rematch as rematch, versus_setup)
from .fun_capture import require
from .versus_late_grid import Grid

SCHEMA = "mcr.versus-grid-rematch.v1"
SEED = 42
FIRST_END, SECOND_END = 3596, 960
ENDS = (FIRST_END, SECOND_END)
# The original entry samples count each crossing before +0xad3 latches.
FINISHES = (2939, 2978, 2998, 3010, 3035, 3077, 3141, 3150)
# Participant, kills, accidents, extras, rank credit, points in finishing order.
RESULTS = ((7, 0, 0, 200, 1600, 1000), (6, 1, 0, 150, 1400, 600),
           (0, 0, 0, 0, 1200, 400), (4, 0, 0, 100, 1000, 300),
           (5, 0, 0, 0, 800, 200), (1, 1, 1, 250, 600, 100),
           (3, 0, 0, 0, 400, 0), (2, 0, 0, 200, 200, 0))
CHANNELS = (*rematch.CHANNELS, "fun_collision_calls.bin")
NATIVE_SHA256 = "e228b77547b6650962f98d205b457ade4cc80eae0e72f45faa581e3e199eed12"
INPUT_SHA256 = "2f8c5f39790dfc02169a2dc7e40210d3be51f576ae204925d6cba46a4eb3b8ec"


def run_name(repeat=False):
    return "versus-rematch-hard-c0-seed42-seven" + ("-repeat" if repeat else "")


def plan(shim, script, repeat=False):
    vc.require(hashlib.sha256(script.encode("ascii")).hexdigest() == INPUT_SHA256,
               "wrong seven-CPU rematch input script")
    contract, config = Grid(SEED).build_plan(shim, repeat)
    contract["route"] += [[410, 319, 386], [426, 319, 386], [438, 55, 440], [451, 443, 449]]
    config = config.replace("RENDER_STRIDE=20", "RENDER_STRIDE=1000000000")
    config += f"FUN_SECOND_END={SECOND_END}\nFUN_FINISH_TRACE=1\n" + script
    contract.update(schema=SCHEMA, menu_frames=[404, 416], first_end=FIRST_END,
                    second_end=SECOND_END, input_sha256=INPUT_SHA256,
                    config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest())
    return contract, config


def verify_grid(first, second):
    def slot(frame, i):
        # Reverse FUN_0040d440's model-specific displacement. The same
        # course slot can hold cars with different half extents.
        extent = frame.car(i, 0x80c, "f")
        return tuple(frame.car(i, pos, "d") + extent * frame.car(i, direction, "d")
                     for pos, direction in ((0x6f8, 0x750), (0x700, 0x758)))

    for place, (who, *_) in enumerate(RESULTS):
        require(slot(first, place) == slot(second, who), f"wrong rematch grid position at slot {who}")


def load(repeat):
    root = vc.DIRECTORY / run_name(repeat)
    script = "".join(line for line in (root / "config.txt").read_text("ascii").splitlines(True)
                     if line.startswith("KEY="))
    manifest, directory = vc.validate_observation(
        root.name, root, lambda _, sha: plan(sha, script, repeat), CHANNELS)
    return manifest, directory, script


def reference(repeat):
    manifest, directory, script = load(False)
    if repeat:
        first = manifest
        manifest, directory, script = load(True)
        require(first["evidence_dir"] != manifest["evidence_dir"] and
                all(first["outputs"][k] == manifest["outputs"][k] for k in (*CHANNELS, "config.txt")),
                "grid rematch repeat protocol or streams differ")
    rematch.verify_finish((directory / "fun_finish_trace.bin").read_bytes(), ends=ENDS, finishes=FINISHES)
    matches = rematch.decode_matches(directory, script, ENDS, SEED, 8)
    first, second = (frames for frames, _, _ in matches)
    verify_grid(first[0], second[0])
    for who in range(8):
        for offset in (0x798, 0x79c, 0x7a0, 0x8fc, 0xafc, 0xb60, 0xb68, 0xb6c, 0xb70):
            require(first[-1].car(who, offset) == second[0].car(who, offset),
                    f"unexpected grid reset at driver {who} +{offset:#x}")
    for entry, (who, kills, accidents, extras, _, _) in zip(FINISHES, RESULTS, strict=True):
        lock = next((i for i, f in enumerate(first, -2) if f.car(who, 0xad3, "B")), None)
        require(lock == entry + 61, f"wrong finish lock at slot {who}")
        last = first[-1]
        hits = [last.car(who, 0xb38 + 4*v) for v in range(8)]
        require((sum(hits) - hits[who], hits[who]) == (kills, accidents)
                and last.car(who, 0x980)*100 + kills*150 + last.car(who, 0x988)*500 == extras,
                f"wrong result counters at slot {who}")
    return manifest, directory, matches


def check_frontend(log, dat):
    grid.verify_dat(dat)
    manifest, _, matches = reference(True)
    lines = log.read_text(errors="replace").splitlines()
    results = [line.partition(" credits=")[0] for line in lines if line.startswith("versus_result ")]
    require(results == [f"versus_result id={i} extras={extra} total={extra + rank} points={points}"
                        for i, _, _, extra, rank, points in RESULTS], "wrong frontend grid results")
    setups = [dict(pair.split("=", 1) for pair in line.split()[1:])
              for line in lines if line.startswith("versus_setup ")]
    require(len(setups) == 14, "missing frontend CPUs")
    places = {row[0]: rank for rank, row in enumerate(RESULTS)}
    for race, (frames, decisions, _) in enumerate(matches):
        for who in range(1, 8):
            setup = setups[7*race + who-1]
            first = frames[0]
            expected = (SEED, who, places[who] if race else who,
                        grid.unpack(decisions[who][0].controller, 0x228, "I"),
                        *(first.car(who, off) for off in (0x910, 0x914, 0x958, 0x970)))
            actual = tuple(int(setup[k]) for k in
                           ("seed", "id", "grid", "profile", "front", "level", "rear", "extra"))
            require(actual == expected, f"race {race+1} setup {who}: {actual} vs {expected}")
    rows = grid.frontend_commands(log)
    for index, (frames, decisions, _) in enumerate(matches, 1):
        maximum = max(grid.compare_frontend_row(rows, tick, who, decisions[who][tick+1].controller,
                                                frames[tick+2])
                      for tick in range(-1, len(frames)-2) for who in range(1, 8))
        print("PASS frontend", Path(manifest["evidence_dir"]).name, "race", index,
              "commands", (len(frames)-1)*7, "max XY error", maximum)


def check(native, dat, repeat):
    manifest, directory, matches = reference(repeat)
    grid.verify_dat(dat)
    collisions = grid.collision_summaries(directory / "fun_collision_calls.bin", ENDS)
    request = f"2 {SEED}\n" + rematch.native_input(matches)
    producer = fc.digest(native)
    run = subprocess.run([native, dat, "--live-rematch"], text=True, capture_output=True,
                         input=request, timeout=180)
    require(run.returncode == 0 and fc.digest(native) == producer, f"rematch failed {run.stderr[-500:]}")
    setup, awards, finish, reports = [], [], [], {}
    blocks = run.stdout.split("REMATCH\n")
    for number, (match, pairs, block) in enumerate(zip(matches, collisions, blocks, strict=True), 1):
        frames, decisions, _ = match
        lines = []
        for line in block.splitlines():
            if line.startswith("F,"):
                finish.append(tuple(map(int, line.split(",")[1:])))
            elif line.startswith("A,"):
                require(number == 1, "unexpected second results")
                awards.append(tuple(map(int, line.split(",")[1:])))
            else:
                lines.append(line)
        snapshots, applied = grid.controller_samples(decisions, 2)
        stream, models, paints, _ = grid.build_shadow_input(frames, snapshots)
        race, draws, probes, effects, _, _ = grid.compare_live_race(
            "\n".join(lines), frames, snapshots, applied, pairs, stream, models, paints)
        setup.extend(draws)
        race["cosmetics"] = grid.compare_effects(frames, effects, {})
        race["probes"] = grid.compare_probes(frames, probes)
        for name, report in race.items():
            reports[f"race{number}_{name}"] = (grid.compact_comparison(report, include_details=name == "ordered_damage")
                                                if "statistics" in report else report)
    require(awards == [(who, place, *row) for place, (who, *row) in enumerate(RESULTS)],
            f"wrong grid awards {awards}")
    rematch.verify_finish((directory / "fun_finish_trace.bin").read_bytes(), finish,
                          ends=ENDS, finishes=FINISHES)
    reports["setup"] = versus_setup.compare_setup(directory.parent, setup, SEED)
    passed = all(r["status"] == "PASS" or (name.endswith("_ordered_damage") and
                 r["status"] == "NOT_EXERCISED") for name, r in reports.items())
    return dict(schema=SCHEMA, status="PASS" if passed else "DIVERGED", producer_sha256=producer,
                original_run=Path(manifest["evidence_dir"]).name, independent_repeat=repeat, seed=SEED,
                awards=awards, finish_samples=len(finish), pair_rows=[r["rows"] for r in collisions],
                decisions=[7*(end+2) for end in ENDS], reports=reports)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, help="capture with the pinned seven-CPU pilot spans")
    parser.add_argument("--repeat", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_grid_shadow"))
    parser.add_argument("--dat", type=Path, default=vc.DAT)
    parser.add_argument("--local", action="store_true", help="skip if private assets or captures are absent")
    args = parser.parse_args()
    if args.input:
        vc.capture_observation(vc.DIRECTORY / run_name(args.repeat),
                               *plan(vc.digest(vc.SHIM_DLL), args.input.read_text("ascii"), args.repeat),
                               timeout=840)
        manifest, _, _ = reference(args.repeat)
        print("Captured", Path(manifest["evidence_dir"]).name)
        return 0
    if args.local and (not args.dat.is_file() or any(
            not (vc.DIRECTORY / run_name(flag) / "manifest.json").is_file() for flag in (False, args.repeat))):
        print("SKIP missing local DAT or grid rematch capture")
        return 77
    report = check(args.native, args.dat, args.repeat)
    print(json.dumps(report, indent=2, allow_nan=False))
    return int(report["status"] != "PASS")


if __name__ == "__main__":
    raise SystemExit(main())
