"""Observe an input-only Championship finish, results, rating and second launch."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess

from . import championship_capture as campaign, versus_capture as capture, versus_rematch
from .drive_oracle import DEFAULT_DAT, verify_dat
from .circuit_launch import decode_motion, FIELDS, reference, verify_roster
from .state_oracle import compare
from .fun_capture import digest, require, load_telemetry_bin, ORACLE_MAGIC, race_frames

NAME = "championship-easy-finish"
SCRIPT_SHA = "ccadf6420ff0dcdc8d361c5c0f3a40b674b74797672dd79746b4b5463ffe3a10"
# First finish-trace publication of each successive count. The four-lap
# human finishes fourth and starts the 600-step runout.
FINISHES = (10615, 10708, 10714, 10768, 10772, 10807, 10829, 11009)
ENDS = (11366, 480)


def finish_config(config, *, limit=11999, steps=13000):
    return (config.replace("RENDER_STRIDE=20", "RENDER_STRIDE=1000000000")
            .replace("MAX_SIM_TICKS=490", f"MAX_SIM_TICKS={limit}")
            .replace("MAX_TOTAL_STEPS=9000", f"MAX_TOTAL_STEPS={steps}")
            .replace("FUN_COLLISION_TRACE=1\n", ""))


def plan(shim, script):
    require(sha256(script.encode("ascii")).hexdigest() == SCRIPT_SHA, "unexpected key sequence")
    contract, config = campaign.plan("easy", shim)
    config = finish_config(config)
    config += f"FUN_SECOND_END={ENDS[1]}\nFUN_FINISH_TRACE=1\n" + script
    # Reserve time for a cold Wine desktop before the picker. The first
    # attempt timed out waiting for a visible surface during a concurrent build.
    for step, when in zip(contract["route"], (85, 110, 185, 197, 209, 221, 232, 246, 261), strict=True):
        step[0] = when
    contract["route"] += [[680, 320, 389], [700, 320, 388], [720, 55, 440]]
    contract.update(schema="mcr.championship-finish.v1", menu_frames=[257, 670, 690, 710],
                    first_end=ENDS[0], second_end=ENDS[1], input_sha256=SCRIPT_SHA,
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


# Manual transcription from the pinned results and rating screens. IDs
# resolve from the pinned name table, not from finish position.
# Participant, kills, accidents, extras, rank credits, total, points.
AWARDS = (
    (7, 0, 0, 200, 1600, 1800, 1000),
    (6, 1, 0, 150, 1400, 1550, 600),
    (1, 0, 0, 0, 1200, 1200, 400),
    (0, 0, 0, 0, 1000, 1000, 300),
    (2, 1, 0, 250, 800, 1050, 200),
    (5, 1, 0, 150, 600, 750, 100),
    (3, 1, 0, 150, 400, 550, 0),
    (4, 3, 0, 550, 200, 750, 0),
)
GARAGE = (2700, 300, 4, 1)


def verify_panels(results, rating, garage):
    require(tuple(results) == AWARDS, f"wrong ordered race awards: {results}")
    require(tuple(rating) == tuple((r[0], r[-1]) for r in AWARDS),
            f"wrong rating order or points: {rating}")
    require(garage == [GARAGE], f"wrong next garage: {garage}")


KEY_STREAMS = ("KEY", "P1KEY", "P2KEY", "P3KEY")


def append_key(line, streams):
    key, values = line.split("=")
    require(key in KEY_STREAMS[:len(streams)], "unknown keyboard owner")
    spans = streams[KEY_STREAMS.index(key)]
    start, stop, mask = (int(v, 0) for v in values.split(":"))
    require(start >= (spans[-1][1] if spans else 0) and start < stop and 0 < mask < 16,
            "invalid input span")
    spans.append((start, stop, mask))


def parse_native(stdout, humans):
    prefixes = tuple(key + "=" for key in KEY_STREAMS[:humans])
    streams = [[] for _ in prefixes]
    lines = stdout.splitlines(keepends=True)
    script = "".join(s for s in lines if s.startswith(prefixes))
    roster = [s for s in lines if s.startswith("driver=")]
    groups = {key: [] for key in ("F", "R", "P", "G", "S")}
    for line in lines:
        if line.startswith(prefixes):
            append_key(line, streams)
        elif not line.startswith("driver="):
            key, *fields = line.split(",")
            require(key in groups, "unexpected finish output")
            groups[key].append(tuple(map(int, fields)))
    require(groups["S"] == [(1, ENDS[1])] and len(roster) == 8, "missing native second launch")
    require(all(streams) and len(groups["G"]) == humans, "missing human stream or garage")
    return script, streams, roster, groups


def replay(native, dat, *, players=0, difficulty="easy", ledger=None, seed=10000):
    verify_dat(dat)
    route = ("--local-season", str(players)) if players else ("--season",)
    output = ("--ledger", ledger) if ledger else ()
    result = subprocess.run([native, dat, *route, "--seed", str(seed), "--emit-input", "--difficulty", difficulty,
                             "--trace-finish", "--max-ticks", "40000", "--format", "shim", *output],
                            capture_output=True, text=True, check=True, timeout=240)
    script, streams, roster, groups = parse_native(result.stdout, max(1, players))
    samples = list(decode_motion(result.stderr, ENDS[1], streams[0], 1, additional=streams[1:]))
    return script, streams, groups, (roster, samples)


def native_trace(native, dat):
    script, _, groups, motion = replay(native, dat)
    verify_panels(groups["R"], groups["P"], groups["G"])
    return script, groups["F"], motion


def verify_last_launch(io, end, inputs, humans, *, course=1, races=2):
    state = dict(s.split("=", 1) for s in (io / "step_state.txt").read_text().splitlines() if "=" in s)
    require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == course
            and int(state["CALL_SEQ"]) == end + 1
            and (io / "shim.log").read_text().count("hook_init_step race entered") == races,
            "incomplete last Championship race")
    telemetry = load_telemetry_bin(io / "telemetry.bin")
    require(len(telemetry) == len(inputs) and all(
        row.oracle_magic == ORACLE_MAGIC and row.game_tick == row.call_seq == row.sim_tick_index == t
        and row.inv_hz == 120 and row.course_id == course and row.race_type == 0
        and row.participant_count == humans and row.input_mask == inputs[t][0]
        for t, row in enumerate(telemetry)), "invalid final launch telemetry")
    return telemetry


def check(root, script, rows, native_second):
    manifest, io = capture.validate_observation(
        NAME, root, lambda _, shim: plan(shim, script), versus_rematch.CHANNELS)
    inputs = versus_rematch.inputs(script, ENDS[1])
    telemetry = verify_last_launch(io, ENDS[1], inputs, 1)
    versus_rematch.verify_finish((io / "fun_finish_trace.bin").read_bytes(), rows,
                                ends=ENDS, finishes=FINISHES)
    # Each race publishes only its first 481 motion samples on this channel.
    with (io / "fun_oracle.bin").open("rb") as stream:
        for course in (0, 1):
            frames = list(race_frames(stream, dict(end=ENDS[1], world=course, roster=range(8)),
                                      inputs, mode=0))
        require(not stream.read(1), "unexpected trailing race data")
    roster, samples = native_second
    initial = frames[0]
    verify_roster(roster, dict(resources=[initial.car(i, 0xb00) for i in range(8)],
                               profiles=range(7), laps=[initial.car(i, 0xac8) for i in range(8)]))
    motion = compare(FIELDS, reference(frames), samples, expected=len(inputs), strict=False)
    return dict(schema="mcr.championship-finish.v1", status=motion["status"], evidence_class="input-only",
                second_motion=motion, second_setup_rng=frames[0].gameplay,
                run=Path(manifest["evidence_dir"]).name, samples=len(rows),
                finish_samples=FINISHES, second_course=1, second_samples=len(telemetry),
                awards=AWARDS, next_garage=GARAGE, panel_source="manual transcription")


def compare_pair(root, native, dat):
    script, rows, motion = native_trace(native, dat)
    second = root.with_name(root.name + "-repeat")
    primary = check(root, script, rows, motion)
    repeat = check(second, script, rows, motion)
    require(primary["run"] != repeat["run"], "expected independent original finish runs")
    for channel in ("fun_finish_trace.bin", "config.txt", "fun_oracle.bin"):
        require(digest(root / "qa-io" / channel) == digest(second / "qa-io" / channel),
                f"original repeat differs in {channel}")
    return dict(primary, repeat=repeat["run"], native_sha256=digest(native),
                input_sha256=SCRIPT_SHA, policy="exact finish stream and ordered panel values")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--second", action="store_true")
    args = parser.parse_args()
    root = capture.DIRECTORY / (NAME + ("-repeat" if args.second else ""))
    if args.action == "check" and not args.second:
        if args.local and (not args.dat.is_file() or not all((p / "manifest.json").is_file() for p in
                (root, root.with_name(root.name + "-repeat")))):
            print("SKIP missing Championship finish captures or DAT")
            return 77
        report = compare_pair(root, args.native, args.dat)
        print(json.dumps(report, indent=2))
        return 0 if report["status"] == "PASS" else 1
    script, rows, motion = native_trace(args.native, args.dat)
    if args.action == "capture":
        capture.capture_observation(root, *plan(digest(capture.SHIM_DLL), script),
                                    multiplayer=False, timeout=900)
    report = check(root, script, rows, motion)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
