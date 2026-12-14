"""Compare an uninterrupted league, its save boundary and the next green light.

Each .keys file is a bounded keyboard stream. It is indexed by launch
number, including revisits to the same course. No state is loaded between
races. Keep promoted driver slots separate from local viewport numbers.
"""
import argparse
import contextlib
from dataclasses import dataclass, field
from hashlib import sha256
import json
import mmap
from pathlib import Path
import struct
import subprocess
import tempfile

from . import championship_finish as finish, championship_ledger as ledger
from . import championship_local as local, championship_moon, circuit_records as records, versus_capture as capture
from .circuit_launch import expand_keys
from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import digest, require

SCHEMA = "mcr.championship-league.v1"
SHORT_END = 24
# Pin the native journal, including seat bindings, all 20 ordered panels,
# elimination messages and steering through the following green light.
CASES = {
    "single-easy": (0, "easy", "36802dc7b4f55703a3064ceffcf12be625fbfd86d5fa61f7d3f0b48311238699"),
    "local-2-easy": (2, "easy", "45fdb8f0adf24931ddb6d0fc83a8e9fe8fd4fe118334ca5a0766eb32bc5ec874"),
    "local-4-hard": (4, "hard", "94057936793f32e2bb990b3aaf1a874abe48673aa74a4151ceb045334a3ddac5"),
}
# League H reuses the normal Load route. Both snapshots came from
# native seasons with keyboard input, with no changes to the roster.
FINALS = {
    "moon-win": ("winner", "efd2328eb3bc55a7b9f1bbed4bb43e9d578daeaaf865931d6b1d7392b77b82f6"),
    "moon-loss": ("out", "d00584f34909c460b9b417c91ff9c7426642bb019488590b4a0ba3694b8dabd9"),
}
CASES.update({
    "moon-win": (0, "easy", "8285b2f641a53c3ce2247f4f474179b9b7cfdbe057713632f60eaec05259e0ad"),
    "moon-loss": (0, "easy", "c93d11589cce9190f86c300157de185b099bf82d55d6e9f113ecad1ca0a7c7cc"),
})
# A separate input-only control ends each race via the normal Pause dialog.
# The ten cancellations must eliminate every human and never start race 11.
CANCEL_UPDATES = 1200
CANCEL_SHIM = "f3f56486e3ed4373db3d339f6eb57b1b60b5aa2d209941f33ba16ac0367725f8"
CANCELLATIONS = {
    "cancel-single": (0, "easy", "e90a57ac82e18f85a737e1fe0d4f0e504e79b8711a598849314f1cb41e69dccf"),
    "cancel-local-2": (2, "easy", "659ecf5b1104087b5567539d2d804dbe4ff0310fec1d5191689cbeb8a18080a3"),
}
CASES.update(CANCELLATIONS)
PAUSE = struct.Struct("<2I")
TERMINAL = struct.Struct("<5I")
CHANNELS = tuple(c for c in ledger.CHANNELS if c != "fun_finish_trace.bin")


@dataclass
class Race:
    course: int
    end: int
    streams: list
    owners: list
    panels: dict = field(default_factory=lambda: dict(R=[], P=[]))
    flags: list = field(default_factory=list)
    eliminated: list = field(default_factory=list)

    def channels(self):
        """Map active seats to their original physical keyboard channels."""
        require(len(self.streams) == len(self.owners) and all(self.streams), "missing local inputs")
        physical = [[] for _ in range(4)]
        for (row, slot), keys in zip(self.owners, self.streams, strict=True):
            require(0 <= row < 8 and 0 <= slot < 4 and not physical[slot], "invalid profile binding")
            require(keys[-1][1] <= self.end+1, "late circuit input")
            physical[slot] = keys
        return local.encode_streams(physical if physical[3] else physical[:3], self.end)

    def keys(self):
        return bytes(mask for row in expand_keys(self.end, self.channels(), 3) for mask in row)

    def panel(self, tag, fields):
        if tag == "Q":
            require(not self.flags and len(fields) == 8 and set(fields) <= {"0", "1"},
                    "invalid threshold flags")
            self.flags = list(map(int, fields))
        else:
            require(tag in self.panels and len(fields) == (7 if tag == "R" else 2), "invalid panel")
            self.panels[tag].append(tuple(map(int, fields)))


def verify_terminal(raw, outcome, *, race_number=10):
    """GetTickCount is diagnostic. Only the event sequence is repeatable."""
    require(len(raw) % TERMINAL.size == 0, "truncated terminal event")
    events = list(TERMINAL.iter_unpack(raw))
    expected = [(1, 359), (2, 359)] if outcome == "winner" else []
    expected.append((3, 0))
    require(outcome in ("winner", "out") and
            [e[:4] for e in events] == [(0x31444e45, race_number, *pair) for pair in expected],
            "wrong ending or frontend return")
    return dict(outcome=outcome, film_calls=len(events)//2, frontend_dispatch=True)


def parse_journal(text, humans, *, outcome="promotion", cancelled=False):
    terminal_league = outcome != "promotion"
    moon = terminal_league and not cancelled
    races, terminal = [], None
    seats = None
    for line in text.splitlines():
        if "=" in line:
            require(races and seats is None, "keys before launch")
            finish.append_key(line, races[-1].streams)
            continue
        tag, *fields = line.split(",")
        if tag == "C":
            require(seats is None and terminal is None and len(races) < 10 and
                    list(map(int, fields)) == [(70 if moon else 0) + len(races), humans], "wrong league sequence")
            seats = list(zip(range(humans), range(humans)))
        elif tag in ("F", "X", "N"):
            course, end = map(int, fields)
            if tag != "N":
                require((tag == "X") == cancelled and (not cancelled or end+1 == CANCEL_UPDATES),
                        "unexpected cancellation boundary")
                require(seats is not None and 600 < end < 60000 and
                        course == (35 if moon else 0) + len(races) % 5, "invalid race boundary")
                active = humans
            else:
                require(not terminal_league and terminal and len(races) == 10 and course == 5 and end == ledger.END, "invalid next launch")
                active = terminal
            races.append(Race(course, end, [[] for _ in range(active)], seats or []))
            seats = None
        elif tag == "D":
            require(terminal and len(races) == 11, "unexpected driver map")
            races[-1].owners.append(tuple(map(int, fields)))
        elif tag in ("R", "P", "Q"):
            require(races and terminal is None, "unexpected panel")
            races[-1].panel(tag, fields)
        elif tag == "L":
            require(len(races) == 10 and len(fields) == 1 and not terminal, "unexpected elimination")
            races[-1].eliminated.append(fields[0])
        elif tag == "T":
            require(terminal is None and len(races) == 10 and len(fields) == 2 and
                    fields[0] == outcome, "wrong league outcome")
            terminal = int(fields[1])
        else:
            raise ValueError(f"unknown journal entry {tag}")
    require(len(races) == (10 if terminal_league else 11) and terminal and
            all(len(r.panels["R"]) == len(r.panels["P"]) == len(r.flags) == 8 for r in races[:10]),
            "incomplete league journal")
    if cancelled:
        names = [name for name, _ in local.profile(humans)["drivers"]]
        require(outcome == "out" and terminal == humans and races[9].eliminated == names,
                "wrong cancellation elimination order")
        return races
    if moon:
        require(humans == terminal == 1 and outcome in ("winner", "out") and
                len(races[9].eliminated) == int(outcome == "out"), "wrong final roster")
        return races
    names = local.profile(humans)["drivers"]
    remaining = [(i, i) for i, (name, _) in enumerate(names) if name not in races[-2].eliminated]
    require(terminal == len(remaining) and remaining == races[-1].owners
            and len(races[-2].eliminated) == humans-terminal, "wrong promotion binding")
    return races


def replay(case, native, dat, temp, *, with_ledger, promotion=None):
    players, level, frozen = CASES[case]
    verify_dat(dat)
    journal, path, saves = temp / "season.txt", temp / "trace.csv", temp / "saves"
    cancelled = case in CANCELLATIONS
    route = ("--local-season", str(players)) if players else ("--season",)
    if cancelled:
        route += ("--cancel-after", str(CANCEL_UPDATES))
    elif not players and case not in FINALS:
        route += ("--pilot-profile", "27", "--record-promotions", saves)
    if case in FINALS:
        require(promotion is not None and digest(promotion) == FINALS[case][1],
                "expected the pinned earned Moon checkpoint")
        route = ("--season", "--load-promotion", promotion)
        if case == "moon-loss":
            # The original late-start control leaves every key released
            # until tick 8400 on each track. All ten races still finish.
            route += ("--pilot-start", "8400")
    args = ["--ledger", path] if with_ledger else []
    subprocess.run([native, dat, *route, "--stock", "--difficulty", level, "--max-ticks", "60000",
                    "--record-league", journal, *args], stdout=subprocess.DEVNULL, check=True, timeout=1200)
    require(digest(journal) == frozen, "native league journal changed")
    outcome = "out" if cancelled else FINALS[case][0] if case in FINALS else "promotion"
    races = parse_journal(journal.read_text(), max(players, 1), outcome=outcome, cancelled=cancelled)
    save = (saves / "league-1.ini").read_bytes() if not players and outcome == "promotion" else None
    return races, path, save


def plan(case, shim, races, keys, *, profile=None):
    players, level, frozen = CASES[case]
    if case in FINALS:
        outcome, snapshot_sha = FINALS[case]
        contract, base = ledger.campaign.plan(level, shim, league=7, profile=profile,
                                              earned_final=snapshot_sha)
        contract.update(outcome=outcome)
    else:
        contract, base = ledger.entry_plan(level, players, shim)
    if case in CANCELLATIONS:
        require(shim == CANCEL_SHIM, "build the cancellation observer with --circuit-pause")
        contract.update(cancel_after=CANCEL_UPDATES, outcome="out")
    config = journal_config(base, 11)
    actions = contract["qa_clicks"]
    for i, race in enumerate(races[:10], 1):
        if case in CANCELLATIONS:
            actions.append(["circuit_pause.bin", i*PAUSE.size, 3000, 320, 260])
        terminal = case in FINALS or case in CANCELLATIONS
        actions += ledger.panel_clicks(i, race.eliminated, promotion=i == 10 and not terminal)
        if i == 10 and terminal:
            break  # No synthetic input between the last notice and frontend return.
        actions += [["menu", 0, 3500, 55, 440] for _ in races[i].owners]
    return journal_plan(SCHEMA, contract, config, frozen, races, keys)


def journal_config(base, limit):
    config = finish.finish_config(base, limit=60000, steps=61000)
    config = config.replace("FUN_ORACLE_END=480", f"FUN_ORACLE_END={SHORT_END}")
    return config + f"FUN_SECOND_END={ledger.END}\nCIRCUIT_LEDGER=1\nCIRCUIT_RACES={limit}\n"


def journal_plan(schema, contract, config, frozen, races, keys):
    require(len(keys) == len(races), "missing race inputs")
    contract.update(schema=schema, journal_sha256=frozen,
                    key_sha256=[sha256(data).hexdigest() for data in keys],
                    courses=[race.course for race in races], ends=[race.end for race in races],
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


def verify_saves(before, after, native, *, league=1):
    require(len(before) == len(after) == 0x1a54, "truncated profile")
    compared = []
    for i in range(8):
        start = 0x330 + i*0x2e4
        saved = slice(start + 0x7e, start + 0x2e4)
        expected = before
        if not i and native is not None:
            require(len(native) == len(after) and 1 <= league <= 7 and native[saved.start] == league
                    and before[saved.start] == 0, "expected earned promotion")
            expected = native
        if expected[saved] != after[saved]:
            j = next(j for j in range(saved.start, saved.stop) if expected[j] != after[j])
            raise ValueError(f"driver {i} profile offset {j:#x} original {after[j]} expected {expected[j]}")
        compared.append(sha256(after[saved]).hexdigest())
    return dict(wrote_promotion=native is not None, bytes_per_driver=0x266,
                drivers=len(compared), first_save_sha256=compared[0])


def chunks(data, races):
    offset = 0
    for race in races:
        stop = offset + (race.end+1) * records.STRIDE
        require(stop <= len(data), "short league ledger")
        yield data[offset:stop]
        offset = stop
    require(offset == len(data), "trailing league ledger")


def read_launches(io, races, keys, data, *, cancelled=False):
    for number, (race, raw, part) in enumerate(zip(races, keys, chunks(data, races), strict=True), 1):
        require((io / f"circuit{number}.keys").read_bytes() == raw, f"changed keys for race {number}")
        masks = [list(raw[t:t+3]) for t in range(0, len(raw), 3)]
        rows = tuple(i for i, _ in race.owners)
        opening = not race.panels["R"]
        checkpoints = records.read_race(part, number, race.course, len(rows), masks,
                                        runout=not opening and not cancelled)
        if opening:
            finish.verify_last_launch(io, race.end, masks, len(rows), course=race.course, races=number)
        yield ledger.Opening(race.course, race.end if opening else SHORT_END,
                             race.streams, rows, masks, checkpoints)


def verify_accounts(io, races, owners, tables, data):
    """The SP writer runs before next-season shopping. Compare that snapshot
    separately from the launch. RaceReturn preserves the accounts behind
    the tenth results panel even after a promotion replaces participants.
    """
    settled = len(races) - int(not races[-1].panels["R"])
    require(settled in (10, 80) and len(tables["B"]) == (settled+len(races))*8
            and len(tables["A"]) == settled*8,
            "missing or duplicate settlement")
    ratings = list(records.RATING.iter_unpack((io / "circuit_rating.bin").read_bytes()))
    require(len(ratings) == settled, "missing or duplicate rating")
    standings, profiles = [], []
    for i, (race, part) in enumerate(zip(races, chunks(data, races), strict=True)):
        start = list(records.accounts(owners[3*i]))
        profiles.append([row[10] for row in start if row[10] >= 0])
        require([j for j, row in enumerate(start) if row[10] < 0] == [r for r, _ in race.owners],
                f"wrong surviving race rows in race {i+1}")
        records.compare_accounts(f"race {i+1} launch", 2 if i == settled else 0,
                                 start, tables["B"][16*i:16*i+8])
        if i == settled:
            continue
        pre, post = owners[3*i+1:3*i+3]
        records.table_equal(f"race {i+1} pre-settlement", start, records.accounts(pre), records.ACCOUNT)
        records.compare_accounts(f"race {i+1} awards", 1, records.accounts(post),
                                 tables["B"][16*i+8:16*i+16])
        results, rating = records.compare_panels(post, tables["A"][8*i:8*i+8], race.panels,
                                                part, race.end, ratings[i], i+1, race.flags)
        standings.append(dict(results=results, rating=rating, flags=race.flags))
    return standings, profiles


def verify_cancellations(raw, ends):
    require(len(raw) == 10*PAUSE.size, "missing or duplicate pause request")
    require(ends == [CANCEL_UPDATES-1]*10 and
            list(PAUSE.iter_unpack(raw)) == [(i, CANCEL_UPDATES) for i in range(1, 11)],
            "wrong pause boundary or race")
    return dict(requests=10, after_updates=CANCEL_UPDATES)


def compare_journal(io, races, keys, native_path, tables, *, players, level, first_index=0,
                    terminal=None, cancelled=False):
    """The same accounts, controls, pickups and movement apply to a league or an entire season."""
    ends, courses = [r.end for r in races], [r.course for r in races]
    require((io / "circuit_ledger.bin").stat().st_size == (sum(ends) + len(ends))*records.STRIDE,
            "league length differs from native replay")
    records.table_equal("league sequence", enumerate(courses, first_index), tables["C"])
    result = dict(courses=courses, ends=ends)
    if terminal:
        result["terminal"] = verify_terminal((io / "circuit_terminal.bin").read_bytes(), terminal,
                                             race_number=len(races))
    if cancelled:
        require(terminal == "out" and first_index == 0, "expected first-league elimination")
        result["cancelled"] = verify_cancellations((io / "circuit_pause.bin").read_bytes(), ends)
    # Read the campaign directly from the file. Avoid allocating an entire
    # second copy of the vehicle data while checking the independent repeat.
    with (io / "circuit_ledger.bin").open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as raw:
        report = records.compare_ledger(raw, native_path, ends, courses, io=io)
        result.update(ledger=report, status=report["status"])
        if report["status"] != "PASS":
            return result
        if terminal and not cancelled:
            # Only the last ten races use the lunar contact channel.
            size = (sum(ends[-10:])+10) * records.STRIDE
            with memoryview(raw)[-size:] as moon:
                result["moon"] = championship_moon.check(io / "circuit_moon.bin", moon, native_path,
                                                         courses[-10:], ends[-10:])
            result["status"] = result["moon"]["status"]
            if result["status"] != "PASS":
                return result
        launches = [(*divmod(i, 10), len(r.owners)) for i, r in enumerate(races, first_index)]
        owners = records.snapshots(io, 5 if players else 1, max(1, players), launches, terminal=bool(terminal))
        result["pickups"] = records.compare_pickups(io, tables, raw, ends)
        ratings, profiles = verify_accounts(io, races, owners, tables, raw)
        inputs = read_launches(io, races, keys, raw, cancelled=cancelled)
        _, summary = ledger.verify_launches(io, level, inputs, tables, replacements=cancelled)
        records.table_equal("CPU identities", profiles, summary["profiles"])
    return dict(result, **summary, ratings=ratings)


def check(root, case, races, keys, native_path, native_save, *, profile=None):
    players, level, frozen = CASES[case]
    final = case in FINALS
    cancelled = case in CANCELLATIONS
    terminal = "out" if cancelled else FINALS[case][0] if final else None
    channels = CHANNELS
    if terminal:
        channels += ("circuit_terminal.bin", "circuit_pause.bin" if cancelled else "circuit_moon.bin")
    manifest, io = capture.validate_observation(
        case, root, lambda _, shim: plan(case, shim, races, keys, profile=profile), channels)
    result = compare_journal(io, races, keys, native_path, records.setup_tables(native_path),
                             players=players, level=level, first_index=70 if final else 0,
                             terminal=terminal, cancelled=cancelled)
    result.update(schema=SCHEMA, case=case, run=Path(manifest["evidence_dir"]).name,
                  evidence_class="earned-native-save-load" if final else "input-only", input_sha256=frozen)
    if result["status"] != "PASS":
        return result
    after = root / "profile-after.ini"
    require(manifest.get("profile_after_sha256") == digest(after), "missing or changed post-race profile")
    before = profile if final else capture.load_seeded_profile(local.profile(players) if players else capture.SEED)
    save = verify_saves(before, after.read_bytes(), native_save)
    return dict(result, eliminated=races[9].eliminated,
                survivors=[] if terminal == "out" else races[-1].owners, save=save)


def observe(case, root, native, dat, *, record=False, pair=True, promotion=None, ending_audio=False):
    require(not ending_audio or (record and case == "moon-win"),
            "record audio only on the original Moon victory route")
    if case in FINALS and not record and promotion is None:
        promotion = root / "promotion.ini"
    with tempfile.TemporaryDirectory() as temp:
        races, path, save = replay(case, native, dat, Path(temp), with_ledger=not record, promotion=promotion)
        profile = promotion.read_bytes() if case in FINALS else None
        keys = [r.keys() for r in races]
        if record:
            dll = capture.SHIM_DLL.read_bytes()
            require(b"CIRCUIT_RACES" in dll,
                    "rebuild the isolated QA shim with --circuit-ledger")
            require((b"circuit_terminal.bin" in dll) == (case in FINALS or case in CANCELLATIONS) and
                    (b"circuit_pause.bin" in dll) == (case in CANCELLATIONS) and
                    (b"circuit_moon.bin" in dll) == (case in FINALS),
                    "expected --circuit-pause for cancellations, --circuit-ending for Moon, --circuit-ledger for promotion")
            contract, config = plan(case, digest(capture.SHIM_DLL), races, keys, profile=profile)
            sink = contextlib.nullcontext()
            if ending_audio:
                from . import championship_soundtrack
                sink = championship_soundtrack.original_recording(root)
            with sink as runtime:
                capture.capture_observation(
                    root, contract, config, timeout=5400, audio_runtime=runtime,
                    multiplayer=bool(CASES[case][0]), circuit_keys=keys, preserve_profile=True,
                    profile=profile or capture.load_seeded_profile(contract["seed_profile"]))
            if profile is not None:
                (root / "promotion.ini").write_bytes(profile)
            return dict(status="observed", case=case, directory=str(root))
        primary = check(root, case, races, keys, path, save, profile=profile)
        if not pair:
            return primary
        repeat = root.with_name(root.name + "-repeat")
        secondary = check(repeat, case, races, keys, path, save, profile=profile)
        return ledger.verify_repeat(root, repeat, primary, secondary, native)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("case", choices=CASES)
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--promotion", type=Path, help="earned League H INI for Moon cases")
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--ending-audio", action="store_true",
                        help="record the Moon victory film through a private null sink")
    args = parser.parse_args()
    if args.ending_audio and (args.case != "moon-win" or args.action != "capture"):
        parser.error("--ending-audio requires capture moon-win")
    if args.promotion and args.case not in FINALS:
        parser.error("--promotion is only for a Moon case")
    if args.case in FINALS and args.action == "capture" and not args.promotion:
        parser.error("provide --promotion to capture a Moon case")
    name = "championship-league-" + args.case
    root = capture.DIRECTORY / (name + ("-repeat" if args.second else ""))
    if args.action == "check" and args.local and (not args.dat.is_file() or not all(
            (d / "manifest.json").is_file() for d in (root, root.with_name(name + "-repeat")))):
        print("SKIP missing Championship league observations or DAT")
        return 77
    report = observe(args.case, root, args.native, args.dat,
                     record=args.action == "capture", pair=not args.second, promotion=args.promotion,
                     ending_audio=args.ending_audio)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] in ("PASS", "observed") else 1


if __name__ == "__main__":
    raise SystemExit(main())
