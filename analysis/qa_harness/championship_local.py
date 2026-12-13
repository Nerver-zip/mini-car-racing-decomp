"""Check two independently steered local Championship drivers and six CPUs."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess

from . import championship_capture as campaign, versus_capture as capture
from .circuit_launch import decode_launch, decode_motion, FIELDS, reference, verify_roster
from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import digest, load_telemetry_bin, ORACLE_MAGIC, require
from .fun_duel_run import P1_ISOLATED_BINDINGS
from .state_oracle import compare
from .versus_grid import unpack

NAME = "championship-local-2"
END = 480
SEED = dict(drivers=[["Alpha", 0], ["Bravo", 1]], players=[0, 1, -1, -1],
            bindings=P1_ISOLATED_BINDINGS)
# Freeze both keyboard pilots. They start steering differently at tick 390.
STREAMS = (tuple(s for s in campaign.DRIVE if s[0] <= END),
           ((360, 384, 1), (384, 390, 5), (390, 414, 1), (414, 420, 5),
            (420, 432, 1), (432, 444, 9), (444, 450, 5), (450, 481, 1)))


def plan(name, shim):
    require(name == NAME, "wrong local launch")
    contract, config = campaign.plan("easy", shim)
    for prefix, spans in zip(("KEY", "P1KEY"), STREAMS, strict=True):
        config += "".join(f"{prefix}={a}:{b}:0x{m:02x}\n" for a, b, m in spans)
    route = [[35, 320, 240], [48, 82, 155], [110, 78, 399], [143, 90, 410],
             [150, 444, 449], [158, 320, 190], [164, 245, 300],
             [175, 440, 432], [185, 55, 440], [196, 440, 432], [206, 55, 440]]
    contract.update(schema="mcr.championship-local.v1", route=route, menu_frames=[138, 182, 203],
                    seed_profile=SEED, profile_sha256=sha256(capture.load_seeded_profile(SEED)).hexdigest(),
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


def observe(root):
    manifest, io = capture.validate_observation(NAME, root, plan, (*capture.CHANNELS, "controller.bin"))
    frames, snapshots = decode_launch(io, END, STREAMS[0], 0, additional=STREAMS[1:])
    profiles = [unpack(snapshots[i, 1, 0][1], 0x228, "I") for i in range(2, 8)]
    require(profiles == list(range(6)), f"unexpected original CPU profiles {profiles}")
    telemetry = load_telemetry_bin(io / "telemetry.bin")
    # Batch telemetry continues to MAX_SIM_TICKS. The grid projection
    # stops at the inclusive FUN_ORACLE_END, nine ticks earlier.
    require(len(telemetry) == END + 10 and all(
        row.oracle_magic == ORACLE_MAGIC and row.game_tick == row.call_seq == row.sim_tick_index == t
        and row.inv_hz == 120 and row.course_id == 0 and row.race_type == 0
        and row.participant_count == 2 and row.input_mask == next((m for a, b, m in STREAMS[0] if a <= t < b), 0)
        for t, row in enumerate(telemetry)), "invalid two-player telemetry")
    return Path(manifest["evidence_dir"]).name, frames


def native_samples(native, dat, initial):
    verify_dat(dat)
    result = subprocess.run([native, dat, "--local-season", "2", "--difficulty", "easy",
                             "--sample-direction", str(END)], check=True, timeout=120,
                            text=True, capture_output=True)
    verify_roster(result.stdout.splitlines(),
                  dict(resources=[initial.car(i, 0xb00) for i in range(8)], profiles=range(6),
                       laps=[initial.car(i, 0xac8) for i in range(8)]), humans=2)
    return list(decode_motion(result.stderr, END, STREAMS[0], 0, additional=STREAMS[1:]))


def check(root, native, dat):
    run, first = observe(root)
    repeat, second = observe(root.with_name(root.name + "-repeat"))
    require(run != repeat, "expected independent original launches")
    for i in range(8):
        for offset in (0xb00, 0xac8):
            require(first[0].car(i, offset) == second[0].car(i, offset), "repeat roster mismatch")
    samples = native_samples(native, dat, first[0])
    strict = compare(FIELDS, reference(first), reference(second), expected=END+1, strict=True)
    live = compare(FIELDS, reference(first), samples, expected=END+1, strict=False)
    return dict(schema="mcr.championship-local.v1", run=run, repeat=repeat, native_sha256=digest(native),
                original_repeat=strict, live=live, evidence_class="input-only",
                status="PASS" if strict["status"] == live["status"] == "PASS" else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    root = capture.DIRECTORY / (NAME + ("-repeat" if args.second else ""))
    if args.action == "capture":
        capture.capture_observation(root, *plan(NAME, digest(capture.SHIM_DLL)),
                                    profile=capture.load_seeded_profile(SEED))
        print(observe(root)[0])
        return 0
    if args.second:
        parser.error("check compares both runs")
    report = check(root, args.native, args.dat)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
