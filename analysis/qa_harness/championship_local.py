"""Check independent keyboard streams on local Championship opening grids."""
import argparse
from hashlib import sha256
from itertools import groupby
import json
import os
from pathlib import Path

from . import championship_capture as campaign, versus_capture as capture
from .circuit_launch import compare_launch, decode_launch, expand_keys
from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import digest, load_telemetry_bin, ORACLE_MAGIC, require
from .fun_duel_run import DRIVER2_BINDINGS, P1_ISOLATED_BINDINGS
from .versus_grid import unpack

NAME = "championship-local-2"
END = 480
LEVELS = ("easy", "medium", "hard")
# Discrete keyboard masks from the native pilot at 360, 366, ..., 480.
# The checker requires an exact replay. Retain the original Easy pair's
# longer last P0 span so that its existing configuration stays byte-identical.
KEYS = {
    ("easy", 1): ('111155511111191151911',),
    ("medium", 1): ('111155511111191591111',),
    ("hard", 1): ('111155915191595195951',),
    ("easy", 2): ('111155511111191151911', '111151111511995111111'),
    ("medium", 2): ('111155511111191151195', '111151115191111111111'),
    ("hard", 2): ('111155915191595951159', '111151111595959595959'),
    ("easy", 3): ('111155511111591111195', '111151111511911111111', '111191111911159111111'),
    ("medium", 3): ('111155511111591195195', '111151115191591111111', '111191119151915191519'),
    ("hard", 3): ('111155915191595951915', '111151111591595959591', '111191111111119911111'),
    ("easy", 4): ('111155511111591111111', '111151111511911111111', '111191111911511111111', '111199911111951111111'),
    ("medium", 4): ('111155511111591111195', '111151115191519111111', '111191119151915111111', '111199911111951111159'),
    ("hard", 4): ('111155915191595959115', '111151111591591111111', '111191111195951111111', '111199519151959519519'),

}
# MCR-17: Options profile dwords 0 (Car Graphics) and 1 (realistic shadow).
# Non-default values seed both the original and the native profile and keep
# their own run directories beside the default pairs.
CAR_GRAPHICS = int(os.environ.get("MCR_QA_CAR_GRAPHICS", "1"))
CAR_SHADOW = int(os.environ.get("MCR_QA_CAR_SHADOW", "1"))


def run_name(name):
    suffix = "" if CAR_GRAPHICS == 1 else f"-cg{CAR_GRAPHICS}"
    return name + suffix + ("" if CAR_SHADOW == 1 else f"-sh{CAR_SHADOW}")


CASES = {(NAME if (level, count) == ("easy", 2) else f"championship-local-{count}-{level}"):
         (level, count) for level, count in KEYS}


def compress(masks, end=END):
    start = 360
    for key, group in groupby(masks):
        stop = min(end + 1, start + 6 * sum(1 for _ in group))
        yield start, stop, int(key)
        start = stop


def streams(name):
    masks = KEYS[CASES[name]]
    result = tuple(tuple(compress(keys)) for keys in masks)
    if name == NAME:
        return (tuple(s for s in campaign.DRIVE if s[0] <= END), *result[1:])
    return result


def keyboard_channels(name):
    return encode_streams(streams(name), END)


def encode_streams(logical, end):
    if len(logical) != 4:
        return logical
    # Three mask channels still control four drivers. P3 uses Z/X for
    # throttle/brake and U/O for left/right. Those keys are unbound on
    # P1 and P2 and emitted by bits 6/7 of their DirectInput channels.
    masks = expand_keys(end, logical, 4)
    require(all(row == [0]*4 for row in masks[:360]) and
            all(row == masks[t-t%6] and all(0 <= key < 16 for key in row)
                for t, row in enumerate(masks)), "expected six-tick steering masks")
    p0, p1, p2, p3 = zip(*masks[360::6])

    def combine(keys, shift):
        return tuple(compress((k | (((v >> shift) & 3) << 6)
                               for k, v in zip(keys, p3, strict=True)), end))

    return tuple(compress(p0, end)), combine(p1, 0), combine(p2, 2)


def key_config(channels):
    lines = []
    for prefix, spans in zip(("KEY", "P1KEY", "P2KEY")[:len(channels)], channels, strict=True):
        require(0 < len(spans) <= 4096, "invalid shim channel length")
        lines.extend(f"{prefix}={a}:{b}:0x{m:02x}\n" for a, b, m in spans)
    return "".join(lines)


def profile(count):
    bindings = P1_ISOLATED_BINDINGS if count >= 2 else []
    if count >= 3:
        bindings = bindings + DRIVER2_BINDINGS
    if count == 4:
        bindings = [row for row in bindings if row[1] < 4]
        bindings += [[3, 0, 0x18], [3, 1, 0x2c], [3, 2, 0x16], [3, 3, 0x2d]]
    names = ("Alpha", "Bravo", "Charlie", "Delta")
    seed = dict(drivers=[[names[i], i] for i in range(count)],
                players=list(range(count)) + [-1]*(4-count), bindings=bindings)
    if CAR_GRAPHICS != 1:
        seed["car_graphics"] = CAR_GRAPHICS
    if CAR_SHADOW != 1:
        seed["shadow"] = CAR_SHADOW
    return seed


def plan(name, shim):
    level, count = CASES[name]
    seed = profile(count)
    contract, config = campaign.plan(level, shim)
    if name != NAME:
        config += "CAPTURE=0\nCAPTURE=360\nCAPTURE=480\n"
    config += key_config(keyboard_channels(name))
    # The original Easy pair waits longer at entry than subsequent launches.
    offset = 0 if name == NAME else -30
    route = [[35, 320, 240], [48, 82, 155], [110+offset, 78, 399], [143+offset, 90, 410],
             [150+offset, 444, 449], [158+offset, 320, 190 + 30*LEVELS.index(level)],
             [164+offset, 245, 300]]
    menus = [138+offset]
    for player in range(count):
        buy = 175 + 21*player + offset
        route.extend([[buy, 440, 432], [buy+10, 55, 440]])
        menus.append(buy+7)
    contract.update(schema="mcr.championship-local.v1", route=route, menu_frames=menus,
                    seed_profile=seed, profile_sha256=sha256(capture.load_seeded_profile(seed)).hexdigest(),
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


def observe(root, name=NAME):
    level, count = CASES[name]
    keys = streams(name)
    manifest, io = capture.validate_observation(name, root, plan, (*capture.CHANNELS, "controller.bin"))
    frames, trace = decode_launch(io, END, keys[0], LEVELS.index(level),
                                      additional=keys[1:], channels=keyboard_channels(name))
    profiles = [unpack(trace.snapshots[i, 1, 0][1], 0x228, "I") for i in range(count, 8)]
    telemetry = load_telemetry_bin(io / "telemetry.bin")
    # Batch telemetry continues to MAX_SIM_TICKS. The grid projection
    # stops at the inclusive FUN_ORACLE_END, nine ticks earlier.
    require(len(telemetry) == END + 10 and all(
        row.oracle_magic == ORACLE_MAGIC and row.game_tick == row.call_seq == row.sim_tick_index == t
        and row.inv_hz == 120 and row.course_id == 0 and row.race_type == 0
        and row.participant_count == count and row.input_mask == next((m for a, b, m in keys[0] if a <= t < b), 0)
        for t, row in enumerate(telemetry)), "invalid local telemetry")
    return Path(manifest["evidence_dir"]).name, frames, profiles, trace


def check(root, native, dat, name=NAME):
    level, count = CASES[name]
    verify_dat(dat)
    run, first, profiles, original = observe(root, name)
    repeat, second, repeated, other = observe(root.with_name(root.name + "-repeat"), name)
    require(profiles == repeated, "repeat profile mismatch")
    require(run != repeat, "expected independent original launches")
    for i in range(8):
        for offset in (0xb00, 0xac8):
            require(first[0].car(i, offset) == second[0].car(i, offset), "repeat roster mismatch")
    initial = first[0]
    setup = dict(resources=[initial.car(i, 0xb00) for i in range(8)], profiles=profiles,
                 laps=[initial.car(i, 0xac8) for i in range(8)])
    reports, _ = compare_launch(root, native, dat, ["--local-season", str(count), "--difficulty", level],
                                0, streams(name), setup, first, second, original, other)
    return dict(schema="mcr.championship-local.v1", projection="mcr.championship-grid.v4",
                run=run, repeat=repeat, native_sha256=digest(native), case=name, profiles=profiles,
                evidence_class="input-only", **reports,
                status="PASS" if all(r["status"] == "PASS" for r in reports.values()) else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("--players", type=int, choices=range(1, 5), default=2)
    parser.add_argument("--difficulty", choices=LEVELS, default="easy")
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    name = next(k for k, v in CASES.items() if v == (args.difficulty, args.players))
    root = capture.DIRECTORY / (run_name(name) + ("-repeat" if args.second else ""))
    if args.action == "capture":
        capture.capture_observation(root, *plan(name, digest(capture.SHIM_DLL)),
                                    profile=capture.load_seeded_profile(profile(args.players)))
        print(observe(root, name)[0])
        return 0
    if args.second:
        parser.error("check compares both runs")
    report = check(root, args.native, args.dat, name)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
