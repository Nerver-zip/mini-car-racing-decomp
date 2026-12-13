"""Two consecutive Versus races with a CPU win, live results and one shared seed."""
from __future__ import annotations

import argparse
import dataclasses
import hashlib
import io
import json
import struct
import subprocess
from pathlib import Path

from . import (cpu_comparison as cpu, fun_capture as fc, race_commands as rc,
               versus_capture as vc, versus_grid as grid, versus_replay as replay)
from .fun_capture import require
from .state_oracle import compare
from .versus_setup import compare_setup

SCHEMA = "mcr.versus-rematch.v1"
FIRST_END, SECOND_END = 3656, 960
INPUT_SHA256 = "6c1564df10f4dcfbae03a93dc9a96c4a91148aec7f162cd3ad730467e36e3f06"
NATIVE_SHA256 = "d05fc0214289991a1ffcec8106b37641142e9992a13962ec8cfc21fd4a44b5a3"
CHANNELS = (*vc.CHANNELS, "controller.bin", "fun_finish_trace.bin")


def run_name(repeat=False):
    return "versus-rematch-easy-c0" + ("-repeat" if repeat else "")


def plan(shim, script, repeat=False):
    # Bind the P0 key spans independently of future changes in the pilot.
    vc.require(hashlib.sha256(script.encode("ascii")).hexdigest() == INPUT_SHA256,
               "wrong rematch pilot script")
    contract, config = vc.plan("cpu-lap", shim)
    contract["route"] += [[234, 319, 386], [250, 319, 386], [262, 55, 440], [275, 443, 449]]
    config = "\n".join(line for line in config.splitlines() if not line.startswith("KEY=")) + "\n"
    config = config.replace("RENDER_STRIDE=20", "RENDER_STRIDE=1000000000")
    config += f"FUN_SECOND_END={SECOND_END}\nFUN_FINISH_TRACE=1\n" + script
    contract.update(schema=SCHEMA, seed=10000, difficulty="easy", computer_count=1,
                    expected_money=11000, independent_repeat=repeat, menu_frames=[228, 240],
                    first_end=FIRST_END, second_end=SECOND_END, input_sha256=INPUT_SHA256,
                    config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest())
    return contract, config


def inputs(script, end):
    masks = [[0, 0, 0] for _ in range(end+1)]
    for line in script.splitlines():
        first, stop, mask = map(lambda s: int(s, 0), line.removeprefix("KEY=").split(":"))
        for tick in range(first, min(stop, end+1)):
            masks[tick][0] = mask
    return masks


def verify_finish(data, native=None, *, ends=(FIRST_END, SECOND_END), finishes=(2986, 3058)):
    require(len(data) % 28 == 0, "truncated finish sample")
    rows = iter(struct.iter_unpack("<7I", data))
    actual = iter(native) if native is not None else None
    for race, end in enumerate(ends):
        for tick in range(499, end+1):
            count = sum(tick >= finish for finish in finishes) if race == 0 else 0
            original = next(rows, ())[:3]
            require(original == (tick, count, min(600, end+1-tick) if race == 0 else 600),
                    f"wrong finish order or timer at race {race+1}, tick {tick}")
            if actual is not None:
                row = next(actual, None)
                require(row == original, f"race {race+1} finish mismatch {row} vs {original}")
    require(next(rows, None) is None and (actual is None or next(actual, None) is None),
            "trailing finish samples")


def decode_matches(directory, script, ends, seed, players):
    """Split variable-size records on race boundaries without resetting draw or call order."""
    state = dict(s.split("=", 1) for s in (directory / "step_state.txt").read_text().splitlines() if "=" in s)
    require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 0 and
            int(state["CALL_SEQ"]) == ends[1] + 1 and
            (directory / "shim.log").read_text().count("hook_init_step race entered") == 2,
            "wrong course or incomplete second session")
    # The regular telemetry file is reopened on the second launch.
    telemetry = fc.load_telemetry_bin(directory / "telemetry.bin")
    masks = inputs(script, ends[1])
    require(len(telemetry) == len(masks) and all(
        r.oracle_magic == fc.ORACLE_MAGIC and r.game_tick == r.call_seq == r.sim_tick_index == t
        and r.inv_hz == 120 and r.course_id == r.race_type == 0 and r.participant_count == 1
        and r.input_mask == masks[t][0] for t, r in enumerate(telemetry)), "invalid second race telemetry")
    draws = list(fc.rng_rows((directory / "fun_oracle_rng.bin").read_bytes()))
    require(draws and draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == seed and
            all(row[3] for row, _ in draws[1:]), "unexpected seed or reseed")
    data, commands, controllers = [io.BytesIO((directory / f).read_bytes()) for f in
                                   ("fun_oracle.bin", "commands.bin", "controller.bin")]
    matches = []
    computers = players - 1
    previous = 0
    for end in ends:
        masks = inputs(script, end)
        controls = [vc.mask_to_original_input(row[0]) for row in masks]
        spec = dict(end=end, world=0, roster=list(range(players)))
        frames = list(fc.race_frames(data, spec, masks, mode=0))
        last = frames[-1].draws
        fc.verify_checkpoints([dataclasses.replace(f, draws=f.draws-previous) for f in frames],
                              draws[previous:last], presentation_sites=(0x40bfda,))
        previous = last
        start = commands.tell() // rc.ROW.size
        calls = computers * (end + 2)
        decisions = rc.decode_grid(
            commands.read((4*calls+2*(end//6+1))*rc.ROW.size), end, frames, controls,
            players=players, sequence_start=start, controller=controllers.read(2*calls*rc.CONTROLLER.size))
        require(all(d.draws_before == d.draws_after for rows in decisions.values() for d in rows),
                "unexpected CPU draw")
        matches.append((frames, decisions, controls))
    require(previous == len(draws) and not any(s.read(1) for s in (data, commands, controllers)),
            "trailing rematch data")
    return matches


def load(repeat=False):
    root = vc.DIRECTORY / run_name(repeat)
    script = "".join(line for line in (root / "config.txt").read_text("ascii").splitlines(True)
                     if line.startswith("KEY="))
    manifest, directory = vc.validate_observation(
        root.name, root, lambda _, sha: plan(sha, script, repeat), CHANNELS)
    verify_finish((directory / "fun_finish_trace.bin").read_bytes())
    decoded = decode_matches(directory, script, (FIRST_END, SECOND_END), 10000, 2)
    matches = [(frames, decisions[1], controls) for frames, decisions, controls in decoded]
    require(not any(frame.shots for frames, _, _ in matches for frame in frames), "unexpected shots")
    a, b = [m[0][0] for m in matches]
    require(all(a.car(i, off, "d") == b.car(1-i, off, "d") for off in (0x6f8, 0x700) for i in (0, 1))
            and (a.car(1, 0x914), b.car(1, 0x914)) == (1, 2), "missing grid swap or purchase")
    return manifest, matches


def reference(repeat):
    first, matches = load()
    if not repeat:
        return first, matches
    second, matches = load(True)
    require(first["evidence_dir"] != second["evidence_dir"] and
            all(first["outputs"][k] == second["outputs"][k] for k in (*CHANNELS, "config.txt")),
            "rematch repeat protocol or streams differ")
    return second, matches


def check_frontend(log, dat):
    replay.verify_dat(dat)
    manifest, matches = reference(True)
    rows = grid.frontend_commands(log)
    for index, (frames, decisions, _) in enumerate(matches, 1):
        maximum = max(grid.compare_frontend_row(rows, d.tick, 1, d.controller, frames[d.tick+2])
                      for d in decisions)
        print("PASS frontend", Path(manifest["evidence_dir"]).name, "race", index,
              "commands", len(decisions), "max XY error", maximum)


def native_input(matches):
    request = []
    for frames, _, controls in matches:
        request += [str(len(frames)-3), "0 0"]
        request.extend(f"{steer} {throttle}" for steer, throttle, _ in controls)
    return "\n".join(request)+"\n"


def check(native, dat, repeat=False):
    manifest, matches = reference(repeat)
    replay.verify_dat(dat)
    producer = fc.digest(native)
    run = subprocess.run([native, dat, "--live", "rematch"], text=True, capture_output=True,
                         input=native_input(matches), timeout=90)
    require(run.returncode == 0 and fc.digest(native) == producer, f"rematch failed {run.stderr[-500:]}")
    setup, awards, finish, reports = [], [], [], {}
    for number, (match, block) in enumerate(zip(matches, run.stdout.split("REMATCH\n"), strict=True), 1):
        frames, decisions, _ = match
        states, actions, observations, equipment = [], [], [], []
        for line in block.splitlines():
            tag = line.partition(",")[0]
            if tag == "I":
                setup.append(line)
            elif tag == "F":
                finish.append(tuple(map(int, line.split(",")[1:])))
            elif tag == "A":
                require(number == 1, "unexpected second results")
                awards.append(line)
            elif tag == "O":
                observations.append(cpu.parse(line, cpu.OBS, len(observations)-1, tag))
            elif tag == "N":
                actions.append(cpu.parse(line, cpu.DECISION, len(actions)-1, tag))
            elif tag == "P":
                equipment.append(cpu.parse(line, cpu.EQUIPMENT, len(equipment)-2, tag))
            else:
                states.append(line)
        _, _, vehicles = replay.export("\n".join(states), len(frames)-3)
        obs, cmd = zip(*(cpu.project(frames[d.tick+1], d, front_level=number) for d in decisions))
        for phase, fields, want, got, start, strict, pools in (
                ("observations", cpu.OBS, obs, observations, -1, False, {}),
                ("decisions", cpu.DECISION, cmd, actions, -1, True, {}),
                ("equipment", cpu.EQUIPMENT, cpu.equipment_samples(frames), equipment, -2, True, {}),
                ("vehicles", replay.FIELDS, replay.original(frames), vehicles, -2, False,
                 {"damage": replay.EVENT})):
            reports[f"race{number}_{phase}"] = grid.compact_comparison(compare(
                fields, want, got, start=start, expected=len(frames)-2-start, strict=strict, pools=pools))
    require(awards == ["A,1,0,0,0,100,1600,1000", "A,0,1,0,0,200,1400,600"],
            f"wrong rematch awards {awards}")
    root = vc.DIRECTORY / run_name(repeat)
    verify_finish((root / "qa-io/fun_finish_trace.bin").read_bytes(), finish)
    reports["setup"] = compare_setup(root, setup)
    return dict(schema=SCHEMA, status="PASS" if all(r["status"] == "PASS" for r in reports.values())
                else "DIVERGED", producer_sha256=producer, independent_repeat=repeat,
                original_run=Path(manifest["evidence_dir"]).name, awards=awards,
                finish_samples=len(finish), reports=reports)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repeat", action="store_true")
    parser.add_argument("--input", type=Path, help="capture using mcr_versus_tracks --format shim output")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_replay"))
    parser.add_argument("--dat", type=Path, default=vc.DAT)
    parser.add_argument("--local", action="store_true", help="skip if private assets or captures are absent")
    args = parser.parse_args()
    if args.input:
        vc.capture_observation(vc.DIRECTORY / run_name(args.repeat),
                               *plan(vc.digest(vc.SHIM_DLL), args.input.read_text("ascii"), args.repeat))
        manifest, _ = reference(args.repeat)
        print("Captured", Path(manifest["evidence_dir"]).name)
        return 0
    if args.local and (not args.dat.is_file() or any(
            not (vc.DIRECTORY / run_name(flag) / "manifest.json").is_file() for flag in (False, args.repeat))):
        print("SKIP missing local DAT or rematch capture")
        return 77
    report = check(args.native, args.dat, args.repeat)
    print(json.dumps(report, indent=2, allow_nan=False))
    return int(report["status"] != "PASS")


if __name__ == "__main__":
    raise SystemExit(main())
