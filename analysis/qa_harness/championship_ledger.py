"""Observe a stock first race, both panels, CPU shopping and a second race.

Use the opt-in --circuit-ledger build of the isolated QA shim. Every
original case requires a fresh repeat. Only the initial RNG seed, profile
and keyboard/mouse inputs are supplied. The ledger hooks are observers.
"""
import argparse
from dataclasses import dataclass, replace
from hashlib import sha256
from itertools import islice
import json
from pathlib import Path
import struct
import tempfile

from . import championship_capture as campaign, championship_finish as finish
from . import championship_local as local, fun_capture as fc, race_commands
from . import circuit_records as records, versus_capture as capture, versus_rematch
from .circuit_launch import expand_keys, FIELDS, reference, verify_roster
from .drive_oracle import DEFAULT_DAT
from .fun_capture import digest, require
from .state_oracle import compare
from .telemetry import mask_to_original_input
from .versus_grid import controller_samples, unpack

SCHEMA = "mcr.circuit-ledger.v1"
END = local.END
CHANNELS = (*versus_rematch.CHANNELS, "circuit_ledger.bin",
            "circuit_settlement.bin", "circuit_pickups.bin", "circuit_rating.bin",
            "fun_rng_calls.bin")
CASES = {f"championship-ledger-{players}-{level}": (level, players)
         for players in range(5) for level in local.LEVELS}
CONTENTION_SEED = 10041
HOLDOUT_SEED = 20000
CONTENTION = f"championship-ledger-0-easy-seed{CONTENTION_SEED}"
SEED_CONTROLS = {
    CONTENTION: (CONTENTION_SEED, 11168, "6cac3afc116ca72c857d9a55bdf419dd233feabfcac723dc49a05e0f54bffceb"),
    f"championship-ledger-0-easy-seed{HOLDOUT_SEED}": (
        HOLDOUT_SEED, 11244, "9be8b448c99a40ddb1803070c727f7809b497dbf5cf2e7f07819d6dbc711c2aa"),
}
CASES.update(dict.fromkeys(SEED_CONTROLS, ("easy", 0)))
EVENT_CONTROL = "championship-ledger-4-easy-events"
CASES[EVENT_CONTROL] = ("easy", 4)
# Frozen from the first four-seat Easy ledger, before recording this
# presentation control. Row numbers are zero-based. Check that the
# selected frames still bracket the events they are supposed to show.
EVENTS = (
    # tick, participant, field, previous value, published value
    (816, 2, "money.timer", -818, 180),
    (996, 2, "money.timer", 1, 0),
    (1278, 1, "repair.timer", -1280, 180),
    (1458, 1, "repair.timer", 1, 0),
    (1953, 4, "active", 1, 0),
    (2073, 4, "active", 0, 1),
    (2432, 1, "money.count", 1, 2),
    (5867, 3, "active", 1, 0),
    (5987, 3, "active", 0, 1),
)
CONTENTION_EVENTS = (
    (480, 0, "money.count", 0, 1),
    (480, 0, "money.timer", -482, 180),
    (480, 1, "money.count", 0, 0),
    (480, 1, "money.timer", -482, -483),
    (660, 0, "money.timer", 1, 0),
)
# Logical keyboard script and final tick, frozen before recording. The
# Single Player and one-seat Multiplayer pilots produced the same inputs.
INPUTS = {
    ("easy", 1): (11366, "ccadf6420ff0dcdc8d361c5c0f3a40b674b74797672dd79746b4b5463ffe3a10"),
    ("medium", 1): (11173, "1ea914007a12bba00d57473e636f987ad948e58ac2ea1dd3d8899570f09cd2ba"),
    ("hard", 1): (11193, "dcf8ceb0394879888ae738099f3eec1efef941c5b7017cfa06d35958009b0e19"),
    ("easy", 2): (11523, "6918dcb614b54a405d3be50e88b3103e38b28195738068d85bb51d4fda2ad1a9"),
    ("medium", 2): (11255, "7cec54e63df6f57da312e14a3d666c6abe1f87ec3a7c9b4536e2cce7afe80e1c"),
    ("hard", 2): (11102, "6933c337451ba64540c49bd8d65dd576c3d9bff613c35ee649a9e36b0c87aeb2"),
    ("easy", 3): (11406, "eb1f10648f9f86f6951f5909ea964437cb262ad41d3f61ab08c75fb3b477ce78"),
    ("medium", 3): (11197, "66d94bc707d6883be3449b1d043bff0002d2c5d35053989cad25f4d1fc2b6c6f"),
    ("hard", 3): (11216, "3235f7b023979e7275ba5c5472abcb2e8650be6d4e7801e94cddc52aa9640d4d"),
    ("easy", 4): (11506, "f6089bcb6f46edf7de89e3e6b63c9664fb3262bef9f36700ab9c510b395f1c92"),
    ("medium", 4): (11200, "b5cfd8859dada21580d0ee06c96dbd2dad7fbf2492acd043bdb6991daf571175"),
    ("hard", 4): (11069, "bb90f24c468003c9748da2cf01f5a7b80b5aa23dd9d945954f50a9fdc044200a"),
}


def scenario(name):
    level, players = CASES[name]
    if name in SEED_CONTROLS:
        return SEED_CONTROLS[name]
    return 10000, *INPUTS[level, max(1, players)]


def case_name(level, players, *, seed=10000, events=False):
    for name, entry in CASES.items():
        if entry == (level, players) and scenario(name)[0] == seed and (name == EVENT_CONTROL) == events:
            return name
    raise ValueError("alternate seeds require Single Player Easy, events require four-player Easy at seed 10000")


def frame_ticks(name, end):
    samples = (0, 360, END, 780, 1500, 3600, 7200, 10500, end-1)
    if name not in (CONTENTION, EVENT_CONTROL):
        return samples
    events, extra = (CONTENTION_EVENTS, ()) if name == CONTENTION else (EVENTS, (906, 2013, 5927))
    adjacent = (t + delta for t, *_ in events for delta in (-1, 0, 1))
    return tuple(sorted({*samples, *adjacent, *extra}))


def check_events(data, events=EVENTS):
    columns = {name: i for i, (name, _) in enumerate(records.ROW)}
    for tick, car, field, before, after in events:
        for t, expected in ((tick-1, before), (tick, after)):
            offset = t * records.STRIDE + records.HEADER.size + car * records.DRIVER.size
            value = records.DRIVER.unpack_from(data, offset)[columns[field]]
            require(value == expected, f"unexpected event at tick {t}, car {car}, {field}: {value}")


def check_contention(data, pickups):
    check_events(data, CONTENTION_EVENTS)
    cash = [event for event in pickups[0]["collections"]
            if event["tick"] == 480 and event["kind"] == "money"]
    require(cash == [dict(tick=480, kind="money", slots=[0], recipients=[0])],
            "expected a single release of cash slot 0 to row 0 at tick 480")


PROMOTION = ["menu", 0, 3500, 320, 455]
ELIMINATION = ["menu", 0, 3000, 320, 457]


def panel_clicks(race, eliminated=(), *, promotion=False):
    actions = [["circuit_settlement.bin", 3*race*records.SNAPSHOT.size, 3000, 320, 389],
               ["circuit_rating.bin", race*records.RATING.size, 3000, 320, 388]]
    actions.extend(ELIMINATION.copy() for _ in eliminated)
    if promotion:
        actions.append(PROMOTION.copy())
    return actions


def entry_plan(level, players, shim):
    contract, base = campaign.plan(level, shim)
    if players:
        opening = next(k for k, v in local.CASES.items() if v == (level, players))
        contract, _ = local.plan(opening, shim)
    campaign.circuit_entry(contract, multiplayer=bool(players))
    return contract, base


def plan(name, shim, replay):
    level, players = CASES[name]
    humans = max(players, 1)
    seed, end, frozen = scenario(name)
    script, streams, groups, _ = replay
    require(sha256(script.encode("ascii")).hexdigest() == frozen, "changed ledger input")
    require(groups["F"][-1] == (end, 8, 1), "changed native finish boundary")
    contract, base = entry_plan(level, players, shim)
    config = finish.finish_config(base).replace("FUN_ORACLE_SEED=10000", f"FUN_ORACLE_SEED={seed}")
    config += f"FUN_SECOND_END={END}\nFUN_FINISH_TRACE=1\nCIRCUIT_LEDGER=1\n"
    config += "AUDIO_TRACE=1\nFRONTEND_AUDIO_TRACE=1\n"
    config += "".join(f"CAPTURE={t}\n" for t in frame_ticks(name, end))
    config += local.key_config(local.encode_streams(streams, end))
    require(len(config) < 131072, "configuration exceeds reader capacity")
    # Absolute delays are fragile under Wine. Reuse the normal menu route
    # and relative X11 clicks. Observe panel publications before advancing.
    actions = contract["qa_clicks"]
    actions += panel_clicks(1)
    actions += [["menu", 0, 3500, 55, 440] for _ in range(humans)]
    if name == CONTENTION:
        # Leave the shop fade time to finish under concurrent season runs.
        for click in actions:
            click[2] = 8000
    contract.update(schema=SCHEMA, first_end=end, second_end=END, input_sha256=frozen,
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


@dataclass
class Opening:
    course: int
    end: int
    streams: list
    human_rows: tuple
    masks: list
    checkpoints: list


def verify_gameplay_rng(draws, channel, native, seed):
    require(draws and draws[0][0][0] == 0 and draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == seed
            and all(row[3] for row, _ in draws[1:]), "unexpected seed or reseed")
    # write_fun_rng_row stores the seed and at most 511 calls. The full
    # oracle stream below still has to match every native gameplay draw.
    bounded = islice((r[4:9] for r, _ in draws if r[3] != 2), 512)
    records.table_equal("independent gameplay RNG channel", bounded, struct.iter_unpack("<5I", channel))
    gameplay = [(event[4], event[5], event[8], event[7])
                for event, _ in draws if event[3] == 1]
    records.table_equal("gameplay RNG", gameplay, native, ("site", "before", "value", "after"))
    return len(gameplay)


def postrace_draws(draws, tick, *, replacements):
    """Return the CPU setup calls after the last tick for the exact native comparison."""
    setup = []
    count = 0
    for row, state in draws:
        count += 1
        if not setup and row[1:5] == (3, tick, 2, 0x40bfda):
            continue  # the last render can precede the results screen
        # 0x41a119 still creates replacements before the no-humans
        # test at 0x41a1da. They belong to setup even without a next grid.
        require(replacements and row[1:4] == (0, 0, 1),
                f"unexpected trailing RNG call {row[0]} at {row[4]:#x}")
        setup.append((row, state))
    return count, setup


def verify_launches(io, level, launches, tables, *, seed=10000, replacements=False):
    """Correlate the complete ledger with the bounded command and RAM samples."""
    # Each race can contain tens of thousands of cosmetic draws. Check
    # their order in one continuous stream but retain only one race at a
    # time, plus the much smaller input to the gameplay RNG comparison.
    draws = fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes())
    gameplay_draws = []
    previous = sequence = 0
    profiles, setup, rows = [], [], []
    with ((io / "fun_oracle.bin").open("rb") as oracle,
          (io / "commands.bin").open("rb") as commands,
          (io / "controller.bin").open("rb") as controllers):
        for launch in launches:
            end, humans = launch.end, len(launch.human_rows)
            require(humans == len(launch.streams), "missing keyboard stream")
            raw = expand_keys(end, launch.streams, humans)
            controls = [[mask_to_original_input(row[i]) for row in raw] for i in range(humans)]
            calls = (8-humans) * (end + 2)
            size = 4*calls + 2*humans*(end//6+1)
            spec = dict(end=end, world=launch.course, roster=range(8))
            frames = list(fc.race_frames(oracle, spec, launch.masks, mode=0))
            checkpoints = launch.checkpoints
            for frame, ledger in zip(frames[2:], checkpoints[:end+1], strict=True):
                require(replace(frame, shot_count=0, cars=(), shots=b"") == ledger,
                        f"coordinator disagrees with ledger at {launch.course}/{frame.tick}")
            last = checkpoints[-1].draws
            require(last >= previous, "RNG counter decreased across races")
            batch = list(islice(draws, last-previous))
            require(len(batch) == last-previous, "short RNG stream")
            gameplay_draws.extend(pair for pair in batch if pair[0][3] != 2)
            complete = [*frames, *checkpoints[end+1:]]
            fc.verify_checkpoints([replace(f, draws=f.draws-previous) for f in complete],
                                  batch, presentation_sites=(0x40bfda,))
            previous = last
            decisions = race_commands.decode_grid(
                commands.read(size * race_commands.ROW.size), end, frames, controls[0],
                players=8, additional_controls=controls[1:], sequence_start=sequence,
                human_rows=launch.human_rows,
                controller=controllers.read(2*calls*race_commands.CONTROLLER.size))
            sequence += size
            snapshots, _ = controller_samples(decisions, local.LEVELS.index(level))
            profiles.append([unpack(snapshots[i, 1, 0][1], 0x228, "I") for i in decisions])
            setup.append(frames[0].gameplay)
            rows.append(size)
        require(not any(s.read(1) for s in (oracle, commands, controllers)), "trailing launch data")
    # The command samples can stop at tick 24 for a completed race.
    # The ledger continues to the actual final tick.
    trailing, setup_draws = postrace_draws(draws, checkpoints[-1].tick, replacements=replacements)
    gameplay_draws.extend(setup_draws)
    gameplay = verify_gameplay_rng(gameplay_draws, (io / "fun_rng_calls.bin").read_bytes(), tables["I"], seed)
    return frames, dict(profiles=profiles, setup_rng=setup, launch_command_rows=rows,
                        total_draws=previous+trailing, gameplay_draws=gameplay,
                        postrace_setup_draws=len(setup_draws))


def verify_openings(io, level, streams, masks, motion, races, tables, seed):
    humans = len(streams)
    finish.verify_last_launch(io, END, masks[:END+1], humans)
    launches = (Opening(course, END, streams, tuple(range(humans)), masks, race)
                for course, race in enumerate(races))
    frames, summary = verify_launches(io, level, launches, tables, seed=seed)
    profiles = summary["profiles"]
    require(profiles[0] == profiles[1], "driver identity changed across launches")
    roster, samples = motion
    verify_roster(roster, dict(resources=[frames[0].car(i, 0xb00) for i in range(8)],
                               profiles=profiles[1], laps=[frames[0].car(i, 0xac8) for i in range(8)]),
                  humans=humans)
    report = compare(FIELDS, reference(frames), samples, expected=END+1, strict=False)
    return dict(summary, second_motion=report)


def finish_times(rows):
    count = 0
    result = []
    for tick, current, _ in rows:
        require(count <= current <= 8, "invalid finish count")
        result.extend([tick] * (current-count))
        count = current
    return result


def finish_digest(raw):
    """Hash six meaningful DWORDs of every legacy finish sample.

    At 0x42132e only mode 2 branches to 0x42142b and reads the Fun
    score limit (+0x41438) at 0x421450. Its unused startup value varies
    in mode 0. A write during the race would still be unexpected.
    """
    signature = sha256()
    unused = None
    for tick, count, timer, limit, remaining, score, active in struct.iter_unpack("<7I", raw):
        if unused is None:
            unused = limit
        require(limit == unused, f"Fun limit changed during circuit at {tick}")
        signature.update(struct.pack("<6I", tick, count, timer, remaining, score, active))
    require(unused is not None, "empty finish stream")
    return signature.hexdigest()


def check(root, name, replay, native_path):
    level, players = CASES[name]
    humans = max(1, players)
    _, streams, groups, motion = replay
    manifest, io = capture.validate_observation(
        name, root, lambda _, shim: plan(name, shim, replay), CHANNELS)
    seed, end, input_sha = scenario(name)
    ends = (end, END)
    masks = expand_keys(end, local.encode_streams(streams, end), 3)
    data, races = records.read_ledger(io, ends, humans, masks)
    tables = records.setup_tables(native_path)
    report = records.compare_ledger(data, native_path, ends, io=io)
    result = dict(schema=SCHEMA, case=name, status=report["status"],
                  run=Path(manifest["evidence_dir"]).name, input_sha256=input_sha,
                  evidence_class="input-only", seed=seed, first_end=end, second_end=END, ledger=report)
    if report["status"] != "PASS":
        return result
    if name in (EVENT_CONTROL, CONTENTION):
        # The second launch replaces ticks 0 through END, inclusive.
        result["event_frames"] = {
            str(t): digest(io / "frames_full" / f"frame_full_{t:06d}.ppm")
            for t in frame_ticks(name, end)
        }
    finishes = finish_times(groups["F"])
    raw = (io / "fun_finish_trace.bin").read_bytes()
    versus_rematch.verify_finish(raw, groups["F"], ends=ends, finishes=finishes)
    result["finish_sha256"] = finish_digest(raw)
    owners = records.snapshots(io, 5 if players else 1, humans)
    result["finish_samples"] = finishes
    result["settlement"] = records.compare_settlement(io, tables, groups, owners, data, end, humans)
    result["pickups"] = records.compare_pickups(io, tables, data, ends)
    if name == EVENT_CONTROL:
        check_events(data)
    if name == CONTENTION:
        check_contention(data, result["pickups"])
    result.update(verify_openings(io, level, streams, masks, motion, races, tables, seed))
    result["status"] = result["second_motion"]["status"]
    return result


def verify_repeat(root, repeat, primary, secondary, native):
    require(primary["run"] != secondary["run"], "expected an independent original repeat")
    # Both plans have already been validated against their own manifests.
    # Pin the observer as well as the inputs across the two launches.
    require(digest(root / "plan.json") == digest(repeat / "plan.json"),
            "repeat used a different observation plan or shim")
    # The ledger's semantic digest hashes every byte with the one pointer
    # per car replaced by its verified route index. ASLR can vary per run.
    for channel in ("config.txt", "circuit_rating.bin", "circuit_pickups.bin",
                    "fun_oracle_rng.bin", "fun_rng_calls.bin"):
        require(digest(root / "qa-io" / channel) == digest(repeat / "qa-io" / channel),
                f"strict original repeat differs in {channel}")
    require(primary["status"] == secondary["status"], "repeat comparison status differs")
    require({k: v for k, v in primary.items() if k != "run"} ==
            {k: v for k, v in secondary.items() if k != "run"}, "different semantic repeat")
    return dict(primary, repeat=secondary["run"], native_sha256=digest(native),
                policy="strict original repeat, exact discrete fields, motion 1e-6")


def replay_case(name, native, dat, path):
    level, players = CASES[name]
    return finish.replay(native, dat, players=players, difficulty=level,
                         ledger=path, seed=scenario(name)[0])


def compare_pair(root, native, dat, name):
    repeat = root.with_name(root.name + "-repeat")
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp) / "ledger.csv"
        output = replay_case(name, native, dat, path)
        primary = check(root, name, output, path)
        secondary = check(repeat, name, output, path)
    return verify_repeat(root, repeat, primary, secondary, native)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--players", type=int, choices=range(5), default=0,
                        help="0 for Single Player, 1 to 4 for local Multiplayer")
    parser.add_argument("--difficulty", choices=local.LEVELS, default="easy")
    parser.add_argument("--seed", type=int, choices=(10000, *(row[0] for row in SEED_CONTROLS.values())),
                        default=10000)
    parser.add_argument("--events", action="store_true",
                        help="sample pickups, destruction and respawn on four-player Easy")
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    args = parser.parse_args()
    try:
        name = case_name(args.difficulty, args.players, seed=args.seed, events=args.events)
    except ValueError as error:
        parser.error(str(error))
    root = capture.DIRECTORY / (name + ("-repeat" if args.second else ""))
    if args.action == "check" and not args.second:
        if args.local and (not args.dat.is_file() or not all((p / "manifest.json").is_file() for p in
                (root, root.with_name(name + "-repeat")))):
            print("SKIP missing Championship ledger observations or DAT")
            return 77
        report = compare_pair(root, args.native, args.dat, name)
    else:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "ledger.csv"
            output = replay_case(name, args.native, args.dat, path)
            if args.action == "capture":
                require(b"CIRCUIT_LEDGER" in capture.SHIM_DLL.read_bytes(),
                        "rebuild the QA shim with --circuit-ledger before capture")
                contract, config = plan(name, digest(capture.SHIM_DLL), output)
                capture.capture_observation(root, contract, config, timeout=900,
                                            multiplayer=bool(args.players),
                                            profile=capture.load_seeded_profile(contract["seed_profile"]))
            report = check(root, name, output, path)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
