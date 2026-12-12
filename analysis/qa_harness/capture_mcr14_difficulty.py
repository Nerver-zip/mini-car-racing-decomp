#!/usr/bin/env python3
"""Capture Versus difficulty/model variants through the pinned original frontend.

Each run uses the isolated QA runner and the existing cpu-lap trace protocol. A
menu screenshot is taken at 117 s (after the difficulty radio click and before
the next slider click); the runner's normal screenshot is taken 44 s after the
course-selector start click. No writes occur outside the ignored readiness run
folder and the runner's ignored evidence folder; the Wine profile is restored.
"""
from __future__ import annotations

import argparse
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
from analysis.qa_harness.telemetry import (  # noqa: E402
    mask_to_original_input, QA_FLAG_FRAME_CAPTURED, RECORD_SIZE_V2,
)

MENU_CAPTURE_SECOND = 117
DIFFICULTY_Y = {"easy": 100, "medium": 130, "hard": 161}
FIELD_OFFSETS = (*range(0x110, 0x140, 4), 0x170, 0x174, 0x1ac,
                 0x1b8, 0x21c, 0x224, 0x228)
FIELD_TYPES = {offset: ("f" if offset in {
    0x110, 0x118, 0x120, 0x124, 0x128, 0x12c, 0x138, 0x13c,
    0x170, 0x174, 0x1b8,
} else "I") for offset in FIELD_OFFSETS}
CAR_FIELDS = (
    ("health_limit", 0x904, "i"), ("health", 0x908, "i"),
    ("top_speed_power", 0x848, "d"), ("base_acceleration", 0x868, "f"),
    ("steering_sensitivity", 0x86c, "f"), ("nominal_speed", 0xaa8, "f"),
    ("current_speed", 0x730, "d"), ("setup_argument_4", 0xac0, "i"),
    ("front0_id", 0x910, "i"), ("front0_level", 0x914, "i"),
    ("front0_ammo", 0x91c, "i"), ("front1_id", 0x928, "i"),
    ("front1_level", 0x92c, "i"), ("front1_ammo", 0x934, "i"),
    ("front2_id", 0x940, "i"), ("front2_level", 0x944, "i"),
    ("front2_ammo", 0x94c, "i"), ("rear_id", 0x958, "i"),
    ("rear_level", 0x95c, "i"), ("rear_ammo", 0x964, "i"),
    ("extra_id", 0x970, "i"), ("extra_level", 0x974, "i"),
    ("extra_ammo", 0x978, "i"),
)


def p1_replay_spans():
    """Turn Hard's captured CPU1 commands into held P0 keys sampled every 6 ticks."""
    _, _, _, decisions, _ = validate("hard", 0)
    decision_index = 0
    spans = []
    run_start = 360
    run_mask = None
    end = vc.CASES["cpu-lap"][0]
    for tick in range(360, end + 1, 6):
        while (decision_index + 1 < len(decisions) and
               decisions[decision_index + 1].tick <= tick):
            decision_index += 1
        current = decisions[decision_index]
        mask = 0
        if current.command.throttle > 0.05:
            mask |= 0x01  # up
        elif current.command.throttle < -0.05:
            mask |= 0x02  # down
        if current.command.steering < -0.30:
            mask |= 0x04  # left
        elif current.command.steering > 0.30:
            mask |= 0x08  # right
        if run_mask is None:
            run_mask = mask
        elif mask != run_mask:
            spans.append([run_start, tick, run_mask])
            run_start, run_mask = tick, mask
    spans.append([run_start, end + 1, run_mask])
    return spans


def build_plan(difficulty: str, model: int, shim_sha256: str,
               input_variant: str = "baseline"):
    if difficulty not in DIFFICULTY_Y or not 0 <= model <= 7:
        raise ValueError("difficulty must be easy/medium/hard and model must be 0..7")
    contract, config = vc.plan("cpu-lap", shim_sha256)
    route = [list(step) for step in contract["route"]]
    route[5] = [115, 320, DIFFICULTY_Y[difficulty]]
    # The vehicle selector's observed '>' control is at (528,368). Keep the
    # existing course, money, roster, seed and simulation inputs unchanged.
    tail = []
    tail.extend([130 + 2 * i, 528, 368] for i in range(model))
    buy_at = 135 + 2 * model
    tail.extend(([buy_at, 439, 432], [buy_at + 7, 55, 440],
                 [buy_at + 14, 442, 449]))
    route = route[:10] + tail
    contract.update(schema="mcr.versus-difficulty-observation.v1",
                    difficulty=difficulty, vehicle_model=model, route=route,
                    captures={"difficulty_menu_second": MENU_CAPTURE_SECOND,
                              "race_delay_after_start_seconds": 44,
                              "race_capture_second": route[-1][0] + 44})
    if input_variant == "p1-replay":
        spans = p1_replay_spans()
        config = "\n".join(line for line in config.splitlines()
                            if not line.startswith("KEY=")) + "\n"
        config += "".join(f"KEY={start}:{stop}:0x{mask:02x}\n"
                          for start, stop, mask in spans)
        contract["input_variant"] = input_variant
        contract["input_spans"] = spans
        contract["config_sha256"] = hashlib.sha256(config.encode("ascii")).hexdigest()
    elif input_variant == "effects":
        # Already-rendered frames in the stride-20 Hard run. Recording must
        # change only the requested frame flags in telemetry.
        fc.require((difficulty, model) == ("hard", 0), "effects requires Hard, model 0")
        contract["effect_ticks"] = [1660, 2960, 3000, 3120]
        config += "".join(f"CAPTURE={tick}\n" for tick in contract["effect_ticks"])
        contract["config_sha256"] = hashlib.sha256(config.encode("ascii")).hexdigest()
    elif input_variant != "baseline":
        raise ValueError("unknown input variant")
    return contract, config


def run_name(difficulty: str, model: int, repeat: bool = False):
    return f"cpu-lap-{difficulty}-m{model}" + ("-repeat" if repeat else "")


def capture(difficulty: str, model: int, repeat: bool = False,
            input_variant: str = "baseline"):
    contract, config = build_plan(difficulty, model, fc.digest(vc.SHIM_DLL), input_variant)
    contract["independent_repeat"] = repeat
    out_name = run_name(difficulty, model, repeat)
    if input_variant != "baseline":
        out_name += "-" + input_variant
    out = vc.DIRECTORY / out_name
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


def verify_effect_telemetry(baseline: bytes, captured: bytes, ticks: list[int]):
    # append_telemetry_record sets this flag at +6 only on requested frames.
    # Predict the changed byte explicitly. All other bits must stay identical.
    expected = bytearray(baseline)
    fc.require(len(expected) % RECORD_SIZE_V2 == 0, "partial telemetry record")
    for tick in ticks:
        offset = RECORD_SIZE_V2 * tick + 6
        fc.require(0 <= tick and offset < len(expected) and
                   not expected[offset] & QA_FLAG_FRAME_CAPTURED, "invalid capture tick")
        expected[offset] |= QA_FLAG_FRAME_CAPTURED
    fc.require(expected == captured, "unexpected effect telemetry difference")


def validate(difficulty: str, model: int, repeat: bool = False,
             input_variant: str = "baseline"):
    root_name = run_name(difficulty, model, repeat)
    if input_variant != "baseline":
        root_name += "-" + input_variant
    root = vc.DIRECTORY / root_name
    m = json.loads((root / "manifest.json").read_text())
    fc.require(m["status"] == "observed" and m["profile_restored"] is True
               and m["runner_exit"] == 0, "unfinished observation")
    if m["profile_before_sha256"] is not None:
        fc.require(fc.digest(root / "profile-before.ini") == m["profile_before_sha256"],
                   "changed profile backup")
    p = json.loads((root / "plan.json").read_text())
    expected, config = build_plan(difficulty, model, p["shim_sha256"], input_variant)
    if repeat or "independent_repeat" in p:
        expected["independent_repeat"] = repeat
    fc.require(p == expected and len(bytes.fromhex(p["shim_sha256"])) == 32,
               "wrong observation plan")
    fc.verify_runner(root, m)
    io = root / "qa-io"
    channels = (*vc.CHANNELS, "controller.bin")
    fc.verify_channels(io, m["outputs"], channels=channels)
    fc.require((root / "config.txt").read_bytes() ==
               (io / "config.txt").read_bytes() == config.encode("ascii"),
               "undeclared control or setup")
    end = vc.CASES["cpu-lap"][0]
    spans = p.get("input_spans", vc.CASES["cpu-lap"][2])
    state = dict(s.split("=", 1) for s in
                 (io / "step_state.txt").read_text().splitlines() if "=" in s)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 0 and
               int(state["CALL_SEQ"]) == end + 10, "wrong course or incomplete session")
    inputs = [[0, 0, 0] for _ in range(end + 1)]
    for start, stop, mask in spans:
        for tick in range(start, stop):
            inputs[tick][0] |= mask
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, dict(end=end, world=0, roster=[0, 1]),
                                inputs, mode=0))
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    fc.require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == 10000 and
               all(row[3] != 0 for row, _ in draws[1:]),
               "unexpected race seed or reseed")
    fc.verify_checkpoints(frames, draws, presentation_sites=(0x40bfda,))
    controls = [mask_to_original_input(row[0]) for row in inputs]
    decisions = race_commands.decode((io / "commands.bin").read_bytes(), end, frames,
                                     controls,
                                     controller=(io / "controller.bin").read_bytes())
    if input_variant == "effects":
        base = validate("hard", 0, repeat)[2]
        for filename in channels:
            if filename == "telemetry.bin":
                verify_effect_telemetry((base / filename).read_bytes(),
                                        (io / filename).read_bytes(), p["effect_ticks"])
            else:
                fc.require(fc.digest(io / filename) == fc.digest(base / filename),
                           f"effect capture changed {filename}")
        for tick in p["effect_ticks"]:
            image = io / "frames_full" / f"frame_full_{tick:06}.ppm"
            fc.require(image.stat().st_size == 640*480*3 + 15, f"invalid frame at {tick}")
    return root, m, io, decisions, frames


def participant_setup(frames):
    """Report both initial setup snapshots around the first coordinator update."""
    result = {}
    for phase in (1, 2):
        frame = next(f for f in frames if f.phase == phase and f.tick == 0)
        participants = []
        for who, car in enumerate(frame.cars):
            row = {name: struct.unpack_from("<" + kind, car,
                                            offset - fc.CAR_START)[0]
                   for name, offset, kind in CAR_FIELDS}
            participants.append({"player": who, **row})
        result[f"phase{phase}_tick0"] = participants
    return result


def field_summary(path: Path):
    data = path.read_bytes()
    width = race_commands.CONTROLLER.size
    fc.require(len(data) == 2 * (vc.CASES["cpu-lap"][0] + 2) * width,
               "incomplete CPU1 controller stream")
    snapshots = [row[-1] for row in race_commands.CONTROLLER.iter_unpack(data)]
    result = {}
    for offset in FIELD_OFFSETS:
        values = [struct.unpack_from("<I", state, offset)[0] for state in snapshots]
        unique = list(dict.fromkeys(values))
        kind = FIELD_TYPES[offset]
        result[f"+0x{offset:03x}"] = {
            "unique_count": len(set(values)),
            "first_values": [
                {"bits": f"0x{value:08x}",
                 "value": (struct.unpack("<f", struct.pack("<I", value))[0]
                           if kind == "f" else value)}
                for value in unique[:16]
            ],
        }
    return result


def compare(difficulty: str, model: int, repeat: bool = False,
            input_variant: str = "baseline"):
    candidate, manifest, _, _, candidate_frames = validate(
        difficulty, model, repeat, input_variant)
    candidate_fields = field_summary(candidate / "qa-io" / "controller.bin")
    if input_variant == "baseline":
        baseline_root = (vc.DIRECTORY / ("cpu-lap-repeat" if repeat else "cpu-lap")
                         if model == 0 else
                         vc.DIRECTORY / run_name("easy", model, repeat))
        baseline_difficulty = "easy"
        baseline_variant = "baseline"
    else:
        baseline_root = vc.DIRECTORY / run_name(difficulty, model, False)
        baseline_difficulty = difficulty
        baseline_variant = "baseline"
    report = {"candidate": str(candidate), "difficulty": difficulty,
              "vehicle_model": model, "independent_repeat": repeat,
              "input_variant": input_variant,
              "candidate_fields": candidate_fields,
              "candidate_participant_setup": participant_setup(candidate_frames),
              "screenshots": manifest.get("captures", {})}
    if baseline_root.is_dir():
        if model == 0 and input_variant == "baseline":
            baseline = (baseline_root / "qa-io" / "controller.bin").read_bytes()
            _, baseline_frames, _, _ = vc.load("cpu-lap", baseline_root)
        else:
            baseline, _, _, _, baseline_frames = validate(
                baseline_difficulty, model, False, baseline_variant)
            baseline = (baseline / "qa-io" / "controller.bin").read_bytes()
        before = field_summary_from_bytes(baseline)
        report["baseline"] = str(baseline_root)
        baseline_setup = participant_setup(baseline_frames)
        report["baseline_participant_setup"] = baseline_setup
        report["same_as_easy_participant_setup"] = baseline_setup == report[
            "candidate_participant_setup"]
        report["same_as_easy"] = {
            key: before[key]["first_values"] == candidate_fields[key]["first_values"]
            and before[key]["unique_count"] == candidate_fields[key]["unique_count"]
            for key in candidate_fields
        }
        report["baseline_fields"] = before
    else:
        report["baseline"] = None
        report["note"] = "capture Easy with this vehicle model for a matched comparison"
    print(json.dumps(report, indent=2))


def field_summary_from_bytes(data: bytes):
    width = race_commands.CONTROLLER.size
    fc.require(len(data) == 2 * (vc.CASES["cpu-lap"][0] + 2) * width,
               "incomplete CPU1 controller stream")
    states = [row[-1] for row in race_commands.CONTROLLER.iter_unpack(data)]
    result = {}
    for offset in FIELD_OFFSETS:
        values = [struct.unpack_from("<I", state, offset)[0] for state in states]
        unique = list(dict.fromkeys(values))
        kind = FIELD_TYPES[offset]
        result[f"+0x{offset:03x}"] = {
            "unique_count": len(set(values)),
            "first_values": [
                {"bits": f"0x{value:08x}",
                 "value": (struct.unpack("<f", struct.pack("<I", value))[0]
                           if kind == "f" else value)}
                for value in unique[:16]
            ],
        }
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    capture_parser = sub.add_parser("capture")
    capture_parser.add_argument("difficulty", choices=DIFFICULTY_Y)
    capture_parser.add_argument("--model", type=int, default=0, choices=range(8))
    capture_parser.add_argument("--repeat", action="store_true", help="write an independent repeat run")
    capture_parser.add_argument("--input-variant", choices=("baseline", "p1-replay", "effects"),
                                default="baseline")
    compare_parser = sub.add_parser("compare")
    compare_parser.add_argument("difficulty", choices=("medium", "hard"))
    compare_parser.add_argument("--model", type=int, default=0, choices=range(8))
    compare_parser.add_argument("--repeat", action="store_true", help="compare against the Easy repeat")
    compare_parser.add_argument("--input-variant", choices=("baseline", "p1-replay", "effects"),
                                default="baseline")
    args = parser.parse_args()
    try:
        if args.action == "capture":
            capture(args.difficulty, args.model, args.repeat, args.input_variant)
            if args.input_variant == "effects":
                validate(args.difficulty, args.model, args.repeat, args.input_variant)
        else:
            compare(args.difficulty, args.model, args.repeat, args.input_variant)
    except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as exc:
        print("INVALID", exc)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
