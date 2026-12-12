#!/usr/bin/env python3
"""Capture the normal one-human, seven-CPU Versus setup in the pinned game.

This is an observation-only route. It leaves the Computer slider untouched at
the normal one-human default (7), captures 400 simulation ticks, and records
the eight initialized cars, all CPU decision states, and setup/race RNG stream.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from analysis.qa_harness import fun_capture as fc, race_commands, versus_capture as vc  # noqa: E402
from analysis.qa_harness.telemetry import VEHICLE_RESOURCE_IDS  # noqa: E402

END_TICK = 400
MENU_CAPTURE_SECOND = 117
RUN_NAME = "cpu-max-roster-7cpu-course0-easy-400ticks"
REPEAT_SUFFIX = "-repeat-c2e5b1-capture15s"
REPEAT_SHIM_SHA256 = "c2e5b13da3dbd7179c7563fd1234f8040272dbb647f20d1900dabb376c1cf8e7"
FIELDS = (*range(0x110, 0x140, 4), 0x170, 0x174, 0x1ac,
          0x1b8, 0x21c, 0x224, 0x228)
FLOAT_FIELDS = {0x110, 0x118, 0x120, 0x124, 0x128, 0x12c,
                0x138, 0x13c, 0x170, 0x174, 0x1b8}
COMMAND_PREFIX = struct.Struct("<15I")
DECISION_SITE = 0x420250
RNG_SETUP_SITES = set(range(0x421b78, 0x42308e))
CAR_FIELDS = (
    ("health_limit", 0x904, "i"), ("health", 0x908, "i"),
    ("top_speed_power", 0x848, "d"), ("base_acceleration", 0x868, "f"),
    ("steering_sensitivity", 0x86c, "f"), ("nominal_speed", 0xaa8, "f"),
    ("current_speed", 0x730, "d"), ("setup_argument_4", 0xac0, "i"),
    ("front0_id", 0x910, "i"), ("front0_level", 0x914, "i"),
    ("front0_ammo", 0x91c, "i"),
)


def build_plan(shim_sha256: str, repeat: bool = False):
    contract, _ = vc.plan("cpu-lap", shim_sha256)
    route = [list(step) for step in contract["route"]]
    # The default CPU slider is 8 - local player count; omit the existing
    # one-CPU click at [121,406,234]. The remaining clicks keep one lap and
    # minimum money, then choose the normal model-0 player car/course 0 route.
    del route[7]
    config = f"""MODE=batch
ALLOW_FALSE_START=1
CAPTURE_EVERY=0
RENDER_STRIDE=20
MAX_SIM_TICKS={END_TICK + 10}
MAX_TOTAL_STEPS=9000
EXIT_ON_DONE=1
COMMAND_TRACE=2
FUN_ORACLE_END={END_TICK}
FUN_ORACLE_SEED=10000
FUN_RNG_TRACE=1
FUN_COSMETIC_RNG_FULL=1
FUN_COLLISION_TRACE=1
"""
    contract.update(
        schema="mcr.versus-max-roster-observation.v1",
        route=route,
        end=END_TICK,
        roster=list(range(8)),
        local_humans=1,
        computer_count=7,
        difficulty="easy",
        computer_slider="untouched default: 8 - local_humans",
        money_slider_x=386,
        expected_money=10000,
        model=0,
        paint=0,
        captures={"difficulty_menu_second": MENU_CAPTURE_SECOND,
                  "race_capture_second": route[-1][0] + 44},
        config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest(),
    )
    if repeat:
        contract["captures"].update(
            race_delay_after_start_seconds=15,
            race_capture_second=route[-1][0] + 15,
        )
        contract["independent_repeat"] = True
    return contract, config


def run_name(repeat: bool = False):
    return RUN_NAME + (REPEAT_SUFFIX if repeat else "")


def capture(repeat: bool = False):
    contract, config = build_plan(fc.digest(vc.SHIM_DLL), repeat)
    out = vc.DIRECTORY / run_name(repeat)
    fc.require(out.resolve().parent == vc.DIRECTORY.resolve(), "unexpected output location")
    fc.require(not out.exists(), "output already exists; choose a new run name")
    fc.require(fc.digest(vc.EXE) == fc.EXE_SHA and fc.digest(vc.DAT) == fc.DAT_SHA,
               "canonical media required")
    refs = vc.DIRECTORY / "entry-refs"
    gates = ("@visible", refs / "main_menu.bin", refs / "mp_entry.bin")
    fc.require(all(ref.is_file() for ref in gates[1:]), "missing private entry references")

    out.mkdir()
    io = out / "qa-io"
    io.mkdir()
    cfg = out / "config.txt"
    cfg.write_text(config, encoding="ascii")
    (out / "plan.json").write_text(json.dumps(contract, indent=2))
    args = ["bash", str(vc.RUNNER), "--qa-shim-config", str(cfg),
            "--qa-io-dir", str(io)]
    for i, step in enumerate(contract["route"]):
        if i < len(gates):
            args += ["--click-gated", *map(str, step), str(gates[i]), "60"]
        else:
            args += ["--click-after", *map(str, step)]
    args += ["--capture-at", str(MENU_CAPTURE_SECOND), "/mnt/asphalt"]

    env = {k: v for k, v in os.environ.items() if k not in vc.UNSET_ENV}
    capture_delay = contract["captures"]["race_capture_second"]
    env.update(MCR03_TIMEOUT_SECONDS="420", MCR03_CAPTURE_SCREEN="1",
               MCR03_CAPTURE_DELAY_SECONDS=str(capture_delay))
    before = fc.digest(vc.PROFILE) if vc.PROFILE.exists() else None
    backup = out / "profile-before.ini"
    if before:
        shutil.copy2(vc.PROFILE, backup)
    manifest = dict(status="invalid", plan_sha256=fc.digest(out / "plan.json"),
                    profile_before_sha256=before)

    def interrupted(*_):
        raise SystemExit(143)

    prior = signal.signal(signal.SIGTERM, interrupted)
    try:
        vc.PROFILE.write_bytes(vc.load_seeded_profile(vc.SEED))
        fc.require(fc.digest(vc.PROFILE) == contract["profile_sha256"], "profile write failed")
        run = subprocess.run(args, env=env, cwd=vc.ROOT, timeout=560,
                             text=True, capture_output=True)
        (out / "runner_stdout.log").write_text(run.stdout)
        (out / "runner_stderr.log").write_text(run.stderr)
        evidence, = [s.removeprefix("Evidence directory: ") for s in run.stdout.splitlines()
                     if s.startswith("Evidence directory: ")]
        manifest.update(runner_exit=run.returncode, evidence_dir=evidence)
        fc.verify_runner(out, manifest)
        fc.require(not run.returncode and fc.digest(vc.SHIM_DLL) == contract["shim_sha256"],
                   "runner or shim changed")
        captures = {}
        for name in (f"picker-{MENU_CAPTURE_SECOND}s.ppm", "screen.png"):
            path = Path(evidence) / name
            fc.require(path.is_file(), f"missing requested screenshot: {name}")
            captures[name] = {"bytes": path.stat().st_size, "sha256": fc.digest(path)}
        manifest.update(captures=captures, status="observed")
    finally:
        if before:
            shutil.copy2(backup, vc.PROFILE)
        else:
            vc.PROFILE.unlink(missing_ok=True)
        signal.signal(signal.SIGTERM, prior)
        restored = before == (fc.digest(vc.PROFILE) if vc.PROFILE.exists() else None)
        manifest.update(profile_restored=restored, outputs={
            f.name: dict(bytes=f.stat().st_size, sha256=fc.digest(f))
            for f in io.iterdir() if f.is_file()})
        if not restored:
            manifest["status"] = "invalid"
        (out / "manifest.json").write_text(json.dumps(manifest, indent=2))
        fc.require(restored, "profile restore failed")
    print(json.dumps({"status": manifest["status"], "run": str(out),
                      "evidence_dir": manifest.get("evidence_dir"),
                      "captures": manifest.get("captures", {})}, indent=2))


def summarize(repeat: bool = False):
    root = vc.DIRECTORY / run_name(repeat)
    manifest = json.loads((root / "manifest.json").read_text())
    fc.require(manifest["status"] == "observed" and manifest["profile_restored"] is True
               and manifest["runner_exit"] == 0, "unfinished observation")
    plan = json.loads((root / "plan.json").read_text())
    if repeat:
        fc.require(plan["shim_sha256"] == REPEAT_SHIM_SHA256,
                   "repeat must use the original pinned QA shim")
    expected, config = build_plan(plan["shim_sha256"], repeat)
    fc.require(plan == expected and fc.digest(root / "plan.json") == manifest["plan_sha256"],
               "plan changed")
    io = root / "qa-io"
    fc.verify_channels(io, manifest["outputs"],
                       channels=("commands.bin", "controller.bin", "fun_oracle.bin",
                                 "fun_oracle_rng.bin", "telemetry.bin"))
    fc.require((root / "config.txt").read_bytes() == (io / "config.txt").read_bytes()
               == config.encode("ascii"), "undeclared setup/input")

    state = dict(s.split("=", 1) for s in (io / "step_state.txt").read_text().splitlines()
                 if "=" in s)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 0
               and int(state["CALL_SEQ"]) == END_TICK + 10,
               "wrong course or incomplete bounded session")
    inputs = [[0, 0, 0] for _ in range(END_TICK + 1)]
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, dict(end=END_TICK, world=0, roster=list(range(8))),
                                inputs, mode=0))
    fc.require(len(frames[-1].cars) == 8, "oracle did not contain eight participant cars")

    # The original car record's +0xb00 word is the model/paint resource ID.
    reverse_resources = {resource: (model, paint)
                         for model, row in enumerate(VEHICLE_RESOURCE_IDS)
                         for paint, resource in enumerate(row)}
    roster = []
    for who, car in enumerate(frames[1].cars):
        resource = struct.unpack_from("<I", car, 0xb00 - fc.CAR_START)[0]
        resource_model, paint = reverse_resources.get(resource, (None, None))
        values = {name: struct.unpack_from("<" + kind, car, offset - fc.CAR_START)[0]
                  for name, offset, kind in CAR_FIELDS}
        roster.append({"participant": who, "model_resource_id": resource,
                       "model_index": resource_model, "paint_variant": paint, **values})

    rows = race_commands.ROW.iter_unpack((io / "commands.bin").read_bytes())
    commands = {}
    decision_counts = {who: 0 for who in range(8)}
    participant_counts = set()
    participant_words = set()
    flags = {who: set() for who in range(8)}
    for row in rows:
        commands[row[0]] = row
        if row[8] == DECISION_SITE:
            decision_counts[row[6]] += 1
            participant_counts.add(row[4])
            participant_words.add(row[5])
            flags[row[6]].add(row[7])
    fc.require(participant_counts == {8}, f"unexpected decision participant count: {participant_counts}")
    fc.require(all(decision_counts[who] for who in range(1, 8)),
               f"missing CPU decision rows: {decision_counts}")

    controller_rows = list(race_commands.CONTROLLER.iter_unpack(
        (io / "controller.bin").read_bytes()))
    controller_summary = {who: {"snapshots": 0, "fields": {}}
                          for who in range(1, 8)}
    controller_slots = {who: set() for who in range(1, 8)}
    for tag, seq, after, tick, phase, state_bytes in controller_rows:
        row = commands.get(seq)
        fc.require(tag == b"CPU1" and row is not None and row[9] == after
                   and row[2] == tick and row[1] == phase and row[8] == DECISION_SITE,
                   f"controller/decision join failed at command {seq}")
        who = row[6]
        fc.require(who in controller_summary, f"unexpected controller slot {who}")
        item = controller_summary[who]
        item["snapshots"] += 1
        controller_slots[who].add((tick, phase, after))
        for offset in FIELDS:
            value = struct.unpack_from("<I", state_bytes, offset)[0]
            item["fields"].setdefault(f"+0x{offset:03x}", set()).add(value)
    for who in range(1, 8):
        item = controller_summary[who]
        item["fields"] = {
            offset: {"unique_count": len(values), "values": [
                ({"bits": f"0x{value:08x}",
                  "value": struct.unpack("<f", struct.pack("<I", value))[0]}
                 if int(offset[3:], 16) in FLOAT_FIELDS else
                 {"bits": f"0x{value:08x}", "value": value})
                for value in sorted(values)[:16]]}
            for offset, values in item["fields"].items()}

    rng_data = (io / "fun_oracle_rng.bin").read_bytes()
    rng = list(fc.rng_rows(rng_data))
    setup_rng = [row for row, _ in rng if row[1] == 0 and row[3] == 1
                 and row[4] in RNG_SETUP_SITES]
    seed_rows = [row for row, _ in rng if row[1] == 0 and row[3] == 0]
    summary = {
        "status": "observed",
        "run": run_name(repeat),
        "evidence_id": Path(manifest["evidence_dir"]).name,
        "end_tick": END_TICK,
        "state": state,
        "screenshots": manifest["captures"],
        "roster_size": len(frames[1].cars),
        "oracle_phase1_tick0": roster,
        "decision_rows_by_slot": decision_counts,
        "controller_snapshots_by_slot": {who: item["snapshots"]
                                           for who, item in controller_summary.items()},
        "participant_count_values": sorted(participant_counts),
        "participant_word_values": [f"0x{value:08x}" for value in sorted(participant_words)],
        "participant_flags_by_slot": {who: [f"0x{x:08x}" for x in sorted(values)]
                                      for who, values in flags.items()},
        "controller_fields_by_cpu_slot": controller_summary,
        "rng": {"row_count": len(rng), "seed_rows": [list(r) for r in seed_rows],
                "setup_draw_count": len(setup_rng),
                "setup_draws": [list(row) for row in setup_rng]},
        "money": {"slider_x": plan["money_slider_x"],
                  "declared_expected_value": plan["expected_money"],
                  "menu_value": 11000,
                  "basis": "x=386 selects 11,000; retained expected_money field is a historical plan-label error"},
        "menu_route": plan["route"],
        "plan_sha256": manifest["plan_sha256"],
        "commands_sha256": manifest["outputs"]["commands.bin"]["sha256"],
        "controller_sha256": manifest["outputs"]["controller.bin"]["sha256"],
        "oracle_sha256": manifest["outputs"]["fun_oracle.bin"]["sha256"],
        "rng_sha256": manifest["outputs"]["fun_oracle_rng.bin"]["sha256"],
    }
    fc.require(summary["roster_size"] == 8 and
               all(len(controller_slots[who]) == 2 * (END_TICK + 2)
                   for who in range(1, 8)), "missing CPU controller snapshots")
    (root / "summary.json").write_text(json.dumps(summary, indent=2))
    mirror_name = "max-roster-repeat-summary.json" if repeat else "max-roster-summary.json"
    (ROOT / "analysis/raw/mcr14" / mirror_name).write_text(
        json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary, indent=2))
    return summary


def compare_repeat():
    first = summarize(False)
    second = summarize(True)
    first_root = vc.DIRECTORY / RUN_NAME
    second_root = vc.DIRECTORY / run_name(True)
    fc.require(first["evidence_id"] != second["evidence_id"],
               "independent Original runner IDs required")
    first_plan = json.loads((first_root / "plan.json").read_text())
    second_plan = json.loads((second_root / "plan.json").read_text())
    expected_repeat = first_plan | {"independent_repeat": True}
    expected_repeat["captures"].update(
        race_delay_after_start_seconds=15,
        race_capture_second=first_plan["route"][-1][0] + 15,
    )
    fc.require(expected_repeat == second_plan,
               "repeat plan differs beyond repeat marker and screenshot timing")
    channels = ("commands.bin", "controller.bin", "fun_oracle.bin",
                "fun_oracle_rng.bin", "telemetry.bin")
    comparisons = {}
    for channel in channels:
        a = first_root / "qa-io" / channel
        b = second_root / "qa-io" / channel
        left, right = a.read_bytes(), b.read_bytes()
        comparisons[channel] = {
            "status": "PASS" if left == right else "DIFFER",
            "first_bytes": len(left), "second_bytes": len(right),
            "first_sha256": fc.digest(a), "second_sha256": fc.digest(b),
        }
    report = {
        "schema": "mcr.versus-max-roster-repeat.v1",
        "status": "PASS" if all(x["status"] == "PASS" for x in comparisons.values()) else "DIVERGED",
        "first_run": first["evidence_id"], "repeat_run": second["evidence_id"],
        "first_plan_sha256": first["plan_sha256"],
        "repeat_plan_sha256": second["plan_sha256"],
        "declared_plan_changes": ["independent_repeat false->true",
                                  "race screenshot delay 44s->15s after menu start"],
        "channels": comparisons,
    }
    out = ROOT / "analysis/raw/mcr14/max-roster-repeat-comparison.json"
    out.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "summarize", "repeat"))
    args = parser.parse_args()
    if args.action == "capture":
        capture(False)
    elif args.action == "summarize":
        summarize(False)
    else:
        capture(True)
        compare_repeat()


if __name__ == "__main__":
    main()
