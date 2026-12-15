"""Check complete Championship seasons, with no save loads or fixed race outcomes.

The headless pilot exports the actual garage choices, keyboard spans and
observed results. Only the choices and keys are sent to the desktop.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field, replace
import gzip
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from . import championship_frames as frames, championship_league as league
from . import championship_finish as finish, circuit_records as records
from . import championship_ledger as ledger, versus_capture as capture
from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import digest, require
from .window_trace import verify_handoffs

SCHEMA = "mcr.championship-season.v1"
DESKTOP_V1 = "mcr.championship-season.desktop.v1"
DESKTOP_V2 = "mcr.championship-season.desktop.v2"
START = (55, 440)
SEASON_SHIM = "f97465d46a89d0be1cce2a9889b7ad9a17469574359e8e64fbbde860b2903197"
BATCH_SEASON_SHIM = "f250f8a11499ed46900d06babca7aa0aa9962e6e0c9e7a3c46437925432381a3"
SEASON_OBSERVERS = (SEASON_SHIM, BATCH_SEASON_SHIM)
GARAGE = {"motor": (203, 193), "tires": (184, 106), "armor": (330, 97)}


@dataclass(frozen=True)
class Scenario:
    players: int
    journal: str
    # The pilot can first press a key at these race ticks on selected starts.
    # All 80 results come from the live simulation.
    starts: tuple = ()
    notices: tuple = ()
    outcome: str = "winner"
    difficulty: str = "easy"
    promotions: tuple = ()
    variant: str = ""

    @property
    def name(self):
        suffix = "-loss" if self.outcome == "out" else ""
        revision = f"-{self.variant}" if self.variant else ""
        return f"championship-season-{self.players}-{self.difficulty}{suffix}{revision}"

    def eliminated(self, number):
        return self.notices if number == 80 else dict(self.promotions).get(number, ())

    def humans(self, number):
        eliminated = sum(len(names) for n, names in self.promotions if n < number)
        return max(1, self.players) - eliminated


THREE_PLAYER_MEDIUM_LOSS = Scenario(
    3, "c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99",
    starts=((71, 366),), notices=("Charlie",), outcome="out", difficulty="medium",
    promotions=((70, ("Alpha", "Bravo")),), variant="immunity",
)


SCENARIOS = (
    Scenario(0, "c06a61c2fddf84b98340c54b94f069da3d8bf1d0a38da35cf651ca0fd3ff4a24",
             ((73, 378), (76, 378), (77, 372), (78, 366))),
    Scenario(2, "907a5625c126d6e1b6cfea7ed77627ff4a21fc15ff943a9d6e1ce7d0af1f506b",
             ((73, 366), (74, 384), (75, 366), (77, 366), (78, 372), (79, 366), (80, 366)),
             ("Bravo",)),
    Scenario(2, "d236fdce8037c5e6ead9ba7671f4c0d98c0959f902bff91bb505b285f00b0b18",
             notices=("Alpha", "Bravo"), outcome="out"),
    THREE_PLAYER_MEDIUM_LOSS,
    replace(THREE_PLAYER_MEDIUM_LOSS,
            journal="7ba036e54c2eac78f5c509799b3ba4e8eb850c0edcc01058e1955ce41ee74b15",
            variant="partial"),
    # Preserve the earlier journal as a separately identified input protocol.
    Scenario(3, "64be467cd9563cef742205f2a08e2700d156aeb46f147ff358a63b6c124bfbba",
             starts=((71, 366),), notices=("Alpha", "Bravo", "Charlie"),
             outcome="out", difficulty="medium"),
    Scenario(4, "85c1cb4171c225ed18332c185ae3f4308469c7b4a58db61edefe5342c4dfdeda",
             notices=("Alpha", "Bravo", "Charlie", "Delta"), outcome="out"),
)


def scenario(players, outcome="winner", *, journal=None):
    for case in SCENARIOS:
        if (players, outcome) == (case.players, case.outcome) and journal in (None, case.journal):
            return case
    raise ValueError("unsupported season")


@dataclass
class Round(league.Race):
    upgrades: dict = field(default_factory=dict)
    accounts: list = field(default_factory=list)
    awards: list = field(default_factory=list)
    outcome: str = ""
    scenario: Scenario | None = None

    def results(self):
        """Results panel order, followed by this participant's settled ledger."""
        for row in self.panels["R"]:
            yield (*row, *self.accounts[8+row[0]][2:12])

    def write_input(self, path):
        with path.open("w") as stream:
            for a, b, mask in frames.pack_channels(self.channels()):
                stream.write(f"{a} {b} {mask}\n")
        return digest(path)

    def menu(self):
        """Click, next screen, expected driver slot. Start transfers control per seat."""
        for seat, (_, slot) in enumerate(self.owners):
            if seat in self.upgrades:
                yield (170, 441), "championship_garage", slot
                yield GARAGE[self.upgrades[seat]], None, slot
                yield (596, 456), "championship_menu", slot
            if seat + 1 < len(self.owners):
                yield START, "championship_menu", self.owners[seat+1][1]
            else:
                yield START, None, slot


def parse_journal(text, players, *, outcome="winner", case=None):
    """Keep surviving participants bound to their original physical input slots."""
    case = case or scenario(players, outcome)
    require((case.players, case.outcome) == (players, outcome), "wrong season protocol")
    names = [name for name, _ in league.local.profile(max(1, players))["drivers"]]
    require(text.startswith("C,"), "unsupported season")
    owners = [(i, i) for i in range(len(names))]
    races = []
    for block in text.split("C,")[1:]:
        header, *lines = block.splitlines()
        i = len(races)
        humans = len(owners)
        require(header == f"{i},{humans}" and i < 80, "wrong season sequence")
        race = Round(i//10*5 + i%5, 0, [[] for _ in owners], [], scenario=case)
        eliminated = case.eliminated(i+1)
        remaining = [(row, slot) for row, slot in owners if names[slot] not in eliminated]
        for line in lines:
            if "=" in line:
                require(race.end and not race.outcome, "unexpected input")
                finish.append_key(line, race.streams)
                continue
            tag, *fields = line.split(",")
            if tag == "U":
                seat, upgrade = fields
                require(not race.end and 0 <= int(seat) < humans and upgrade in GARAGE and
                        int(seat) not in race.upgrades, "unexpected upgrade")
                race.upgrades[int(seat)] = upgrade
            elif tag == "D":
                race.owners.append(tuple(map(int, fields)))
            elif tag == "B":
                require(len(fields) == 2+len(records.ACCOUNT), "truncated driver account")
                race.accounts.append(tuple(map(int, fields)))
            elif tag == "A":
                require(len(fields) == 9, "truncated award")
                race.awards.append(tuple(map(int, fields)))
            elif tag == "F":
                course, end = map(int, fields)
                require(not race.end and course == race.course and 600 < end < 60000,
                        f"wrong course or end, race {i+1}")
                race.end = end
            elif tag in ("R", "P", "Q"):
                race.panel(tag, fields)
            elif tag == "L":
                race.eliminated.extend(fields)
            elif tag == "T":
                require(i%10 == 9 and not race.outcome and
                        fields == [(outcome if i == 79 else "promotion"),
                                   str(humans if i == 79 else len(remaining))],
                        "wrong league outcome")
                race.outcome = fields[0]
            else:
                raise ValueError(f"unexpected journal tag {tag}")
        require(race.end and race.owners == owners and all(race.streams) and
                [a[:2] for a in race.accounts] == [(p, j) for p in range(2) for j in range(8)] and
                all(sorted(row[0] for row in rows) == list(range(8))
                    for rows in (*race.panels.values(), race.awards)) and
                len(race.flags) == 8 and bool(race.outcome) == (i%10 == 9) and
                tuple(race.eliminated) == eliminated,
                f"incomplete race {i+1}")
        race.channels()
        races.append(race)
        if i < 79:
            require(remaining, "no surviving season driver")
            owners = remaining
    require(len(races) == 80 and not races[0].upgrades, "expected 80 consecutive races")
    return races


def read_journal(path, players, *, outcome=None):
    sha = digest(path)
    for case in SCENARIOS:
        if (players, sha) == (case.players, case.journal) and outcome in (None, case.outcome):
            return parse_journal(path.read_text(), players, outcome=case.outcome, case=case)
    raise ValueError("changed season journal")


def local_promotion(journal, players, difficulty):
    """Compare ten desktop settlements to the original, then check the surviving seats."""
    case = f"local-{players}-{difficulty}"
    require(case in league.CASES and digest(journal) == league.CASES[case][2],
            "unknown local promotion journal")
    races = [Round(**vars(r)) for r in league.parse_journal(journal.read_text(), players)]
    races[9].outcome = "promotion"
    keys = [race.keys() for race in races]
    root = capture.DIRECTORY / f"championship-league-{case}"
    _, io = capture.validate_observation(
        case, root, lambda _, shim: league.plan(case, shim, races, keys), league.CHANNELS)
    launches = [(*divmod(i, 10), len(r.owners)) for i, r in enumerate(races)]
    owners = records.snapshots(io, 5, players, launches)
    for i, race in enumerate(races[:-1]):
        race.accounts = [(phase, row, *account) for phase in (0, 1)
                         for row, account in enumerate(records.accounts(owners[3*i+1+phase]))]
    return races, io / "frames_full/frame_full_000480.ppm"


class Desktop:
    def __init__(self, journal, players, out, *, promotion=False, difficulty="easy"):
        self.promoted = None
        if promotion:
            self.races, self.promoted = local_promotion(journal, players, difficulty)
        else:
            self.races = read_journal(journal, players)
            require(self.races[0].scenario.difficulty == difficulty,
                    "desktop difficulty does not match the pinned season")
        self.out = out
        self.script = out / "input.txt"
        self.saves = {} if players else {
            n: (journal.parent / f"promotions/league-{n}.ini").read_bytes() for n in range(1, 8)}
        schema = "mcr.championship-promotion.desktop.v1" if promotion else DESKTOP_V2
        self.report = dict(schema=schema, journal=digest(journal),
                           local_players=players, difficulty=difficulty, races=[])
        self.offset = 0
        self.playback = self.xid = None

    @staticmethod
    def menu_name(number, seat):
        return f"menu{number:02}-p{seat}"

    def start(self):
        self.input_sha = self.races[0].write_input(self.script)
        return self.environment()

    def environment(self):
        return dict(MCR_QA_VERSUS_SEED="10000", MCR_QA_INPUT_SCRIPT=str(self.script),
                    MCR_QA_CHAMPIONSHIP_LOG="1", MCR_QA_RENDER_ONLY_CAPTURE_TICKS="1",
                    MCR_QA_RACE_CAPTURE_TICKS="1:480", MCR_QA_RACE_CAPTURE_DIR=str(self.out),
                    MCR_FRONTEND_INTRO_LOG=str(self.out / "timing.log"))

    def verify(self, number, before):
        race = self.races[number-1]
        with (self.out / "process.log").open("rb") as log:
            log.seek(self.offset)
            rows = [tuple(map(int, line.split()[1].split(b","))) for line in log
                    if line.startswith(b"championship_result ")]
            self.offset = log.tell()
        records.table_equal(f"desktop race {number}", rows, race.results())
        frame = self.out / "race1_480.ppm"
        require(frame.stat().st_size > 640*480*3, f"truncated race {number} image")
        frame.rename(self.out / f"start{number:02}.ppm")
        n = min(7, number//10)
        save = league.verify_saves(before, (self.out / "profile.ini").read_bytes(),
                                   self.saves.get(n), league=n)
        self.report["races"].append(dict(race=number, course=race.course, upgrades=race.upgrades,
            input_sha256=self.input_sha, results=rows, save_sha256=save["first_save_sha256"],
            eliminated=race.eliminated, outcome=race.outcome))
        if number < len(self.races):
            self.input_sha = self.races[number].write_input(self.script)
        print(f"checked race {number}, course {race.course}, first row {rows[0][0]}", flush=True)

    def verify_promotion(self, before):
        start = self.races[-1]
        frame = self.out / "race1_480.ppm"
        regions = frames.frame_regions(self.promoted, frame, len(start.owners))
        frame.rename(self.out / "start11.ppm")
        self.report["promoted"] = dict(course=start.course, owners=start.owners, tick=480,
                                      input_sha256=self.input_sha, regions=regions)
        league.verify_saves(before, (self.out / "profile.ini").read_bytes(), None)

    def finish(self):
        if self.promoted:
            require(len(self.report["races"]) == 10 and self.report.get("promoted"),
                    "missing promotion or first start of league B")
        else:
            require(len(self.report["races"]) == 80 and self.playback, "missing season results or playback")
        require(self.xid, "missing desktop identity")
        identity = verify_handoffs((self.out / "process.log").read_text(), len(self.races), xid=self.xid)
        self.report.update(status="PASS", playback=self.playback, window=identity)
        if self.promoted and self.report["promoted"]["regions"]["screen"]["mismatch"]:
            self.report["status"] = "DIVERGENCE"
        (self.out / "season.json").write_text(json.dumps(self.report, indent=2) + "\n")
        require(self.report["status"] == "PASS", "promoted race image differs from original")


def paced_click(action, shim):
    # The batch observer can publish the final tick before the menu fade
    # finishes. Keep the original gates and targets, then wait for the UI.
    event, size, delay, x, y = action
    if shim == BATCH_SEASON_SHIM and delay >= 2500:
        delay = max(delay, 5500 if event == "menu" else 4000)
    return [event, size, delay, x, y]


def plan(players, shim, races, keys):
    """Drive each garage with the same choices as on the desktop. No slot writes."""
    case = races[0].scenario or scenario(players, races[-1].outcome)
    contract, base = ledger.entry_plan(case.difficulty, players, shim)
    # At most 80 finishes, with an explicit guard against an extra race.
    config = league.journal_config(base, 81) + "CAPTURE=480\n"
    actions = contract["qa_clicks"]
    for number, race in enumerate(races, 1):
        actions += ledger.panel_clicks(number, race.eliminated, promotion=race.outcome == "promotion")
        if race.outcome in ("winner", "out"):
            break
        actions += [["menu", 0, 2500, *xy] for xy, _, _ in races[number].menu()]
    contract["qa_clicks"] = [paced_click(action, shim) for action in actions]
    return league.journal_plan(SCHEMA, contract, config, case.journal, races, keys)


def pilot_args(players, outcome="winner"):
    route = ["--local-season", str(players)] if players else ["--season", "--pilot-profile", "32"]
    for race, tick in scenario(players, outcome).starts:
        route.extend(("--pilot-start-at", str(race), str(tick)))
    return route


@dataclass(frozen=True)
class CompressedLedger:
    """Reopen the temporary history for setup, motion and lunar checks."""
    path: Path

    def open(self, mode):
        return gzip.open(self.path, mode)


def run_pilot(command, trace):
    """Stream the dense CSV to private storage. Keep pilot stdout separate."""
    def run(*options, pass_fds=()):
        return subprocess.run([*command, *options], stdout=subprocess.DEVNULL,
                              pass_fds=pass_fds, timeout=5400)

    if trace is None:
        return run(), None
    if os.name != "posix" or not Path("/dev/fd").is_dir():
        return run("--ledger", trace), trace

    packed = CompressedLedger(trace.with_suffix(".csv.gz"))

    def compress(fd):
        # Close the reader on failure so the producer cannot block on a full pipe.
        with os.fdopen(fd, "rb") as src, gzip.open(packed.path, "xb", compresslevel=1) as dst:
            shutil.copyfileobj(src, dst, length=1 << 20)

    with ThreadPoolExecutor(max_workers=1) as pool:
        reader, writer = os.pipe()
        with os.fdopen(writer, "wb"):
            job = pool.submit(compress, reader)
            result = run("--ledger", f"/dev/fd/{writer}", pass_fds=(writer,))
        job.result()
    return result, packed


def replay(native, dat, players, temp, *, with_ledger, outcome="winner"):
    verify_dat(dat)
    path, trace, saves = temp/"season.txt", temp/"trace.csv", temp/"promotions"
    route = pilot_args(players, outcome)
    if not players:
        route.extend(("--record-promotions", saves))
    command = [native, dat, *route, "--difficulty", scenario(players, outcome).difficulty, "--max-ticks", "60000",
               "--record-season", path]
    result, trace = run_pilot(command, trace if with_ledger else None)
    # The pilot returns 1 on elimination. Only a whole, pinned loss is acceptable.
    require(result.returncode == (1 if outcome == "out" else 0), "unexpected pilot exit")
    races = read_journal(path, players, outcome=outcome)
    return races, trace, None if players else (saves/"league-7.ini").read_bytes()


def season_tables(path, races):
    tables = records.setup_tables(path)
    require(not tables["A"] and not tables["B"], "duplicate accounts in dense trace")
    for race in races:
        tables["A"].extend(race.awards)
        tables["B"].extend(race.accounts)
    return tables


def check(root, players, races, keys, trace, tables, save):
    case = races[0].scenario or scenario(players, races[-1].outcome)
    channels = (*league.CHANNELS, "circuit_terminal.bin", "circuit_moon.bin")
    require(json.loads((root / "plan.json").read_text())["shim_sha256"] in SEASON_OBSERVERS,
            "unknown Championship season observer")
    manifest, io = capture.validate_observation(
        root.name, root, lambda _, shim: plan(players, shim, races, keys), channels)
    result = league.compare_journal(io, races, keys, trace, tables, players=players,
                                   level=case.difficulty, terminal=case.outcome)
    result.update(schema=SCHEMA, case=case.name,
                  run=Path(manifest["evidence_dir"]).name, evidence_class="input-only",
                  input_sha256=case.journal)
    if result["status"] == "PASS":
        before = capture.load_seeded_profile(league.local.profile(players) if players else capture.SEED)
        after = root / "profile-after.ini"
        require(digest(after) == manifest.get("profile_after_sha256"), "changed final profile")
        result["save"] = league.verify_saves(before, after.read_bytes(), save, league=7)
        result["frames"] = [digest(frame_path(root, n)) for n in range(1, 81)]
    return result


def frame_path(root, number):
    return root / "qa-io/frames_full" / f"frame_full_{number}_000480.ppm"


def panel_schedule(actions, players, shim=SEASON_SHIM, *, outcome="winner", promotion_notices=None,
                   case=None):
    """Pair pre-click captures by race ordinal, including repeated course visits."""
    panels = {}
    promotion = promotion_notices is not None
    length = 10 if promotion else 80
    case = case or (None if promotion else scenario(players, outcome))
    number = 0
    for i, action in enumerate(actions):
        if action[0] != "circuit_settlement.bin":
            continue
        number += 1
        names = [f"results{number:02}", f"rating{number:02}"]
        eliminated = (promotion_notices if number == length else ()) if promotion else case.eliminated(number)
        next_league = number % 10 == 0 and (promotion or number < length)
        expected = ledger.panel_clicks(number, eliminated, promotion=next_league)
        names.extend(f"out{number:02}-{driver}" for driver in eliminated)
        if next_league:
            names.append(f"promotion{number:02}")
        expected = [paced_click(action, shim) for action in expected]
        require(i and actions[i:i+len(expected)] == expected, f"panel order at race {number}")
        for offset, name in enumerate(names):
            # The runner captures the whole screen before moving the pointer.
            panels[name] = (i+offset+1, tuple(actions[i+offset-1][-2:]))
    dialogs = [paced_click(a, shim) for a in (ledger.PROMOTION, ledger.ELIMINATION)]
    measured = sum(a[0] in ("circuit_settlement.bin", "circuit_rating.bin") or
                   a in dialogs for a in actions)
    require(number == length and len(panels) == measured, "missing or excess season panels")
    return panels


def menu_schedule(actions, players, *, case=None):
    """Index each driver's last menu after shopping, just before Start."""
    menus = {}
    number, seat = 1, 0
    seats = max(1, players)
    for i, action in enumerate(actions):
        if case is not None:
            seats = case.humans(number)
        if action[0] == "menu" and tuple(action[-2:]) == START:
            require(i and number <= 80 and seat < seats, f"unexpected Start at race {number}")
            seat += 1
            name = Desktop.menu_name(number, seat)
            menus[name] = (number, i+1, tuple(actions[i-1][-2:]))
        elif action[0] == "circuit_settlement.bin":
            require(seat == seats, f"missing Start at race {number}")
            number += 1
            seat = 0
    require(number == 81 and not seat, "incomplete menu schedule")
    return menus


def compare_panels(runs, desktop, panels, preview, dat, templates):
    keys = {name: (next(kind for kind in frames.TEMPLATES if name.startswith(kind)), xy)
            for name, (_, xy) in panels.items()}
    tiles, hashes = frames.pointer_templates(keys.values(), preview, dat, templates)
    results, failures = {}, []
    for name, (index, mouse) in panels.items():
        native = desktop / f"{name}.png"
        paths = [run / f"picker-qa-{index}.ppm" for run in runs] + [native]
        boxes = {"table": frames.TABLE} if name.startswith(("results", "rating")) else {}
        item = frames.panel_comparison(paths, boxes, pointer=(mouse, tiles[keys[name]]))
        item["template_sha256"] = hashes[keys[name]]
        if frames.panel_errors(item):
            failures.append(name)
        results[name] = item
    return results, failures


def compare_menus(runs, desktop, menus, preview, dat, templates, version):
    require(version in (DESKTOP_V1, DESKTOP_V2), "unsupported season desktop capture")
    full = version == DESKTOP_V2
    if full:
        keys = (("menu", xy) for _, _, xy in menus.values())
        tiles, hashes = frames.pointer_templates(keys, preview, dat, templates)
    results, failures = {}, []
    previous = None
    for name, (number, index, mouse) in menus.items():
        if number != previous:
            course = frames.course_phases(preview, dat, number)
            previous = number
        paths = [run / f"picker-qa-{index}.ppm" for run in runs]
        if full:
            key = ("menu", mouse)
            item = frames.panel_comparison([*paths, desktop / f"{name}.png"], frames.MENU_BOXES,
                                           pointer=(mouse, tiles[key]), course=course)
            item["template_sha256"] = hashes[key]
        else:
            # Legacy desktops never captured each driver's pre-Start menu.
            item = dict(regions={}, hashes=[digest(p) for p in paths], preview={
                key: frames.course_comparison(frames.rgb565(path, desktop=True), course)
                for key, path in zip(("primary", "repeat"), paths, strict=True)})
        if frames.panel_errors(item):
            failures.append(name)
        results[name] = item
    return dict(menu_scope="full" if full else "original-previews-only",
                menus=results, menu_failures=failures)


def compare_frames(root, desktop, players, *, preview=frames.PREVIEW, dat=DEFAULT_DAT, templates=None,
                   outcome="winner", league_journal=None):
    """Check both original launches before comparing unmasked RGB565 frames."""
    report = json.loads((desktop / "season.json").read_text())
    promotion = league_journal is not None
    if promotion:
        races, start = local_promotion(league_journal, players, report["difficulty"])
        journal = digest(league_journal)
        notices = races[9].eliminated
        require(report["races"][-1]["eliminated"] == notices and
                report["promoted"]["owners"] == [list(pair) for pair in races[10].owners],
                "wrong promotion notices or survivors")
    else:
        case = scenario(players, outcome, journal=report["journal"])
        require(report["difficulty"] == case.difficulty, "wrong desktop difficulty")
        journal = case.journal
        notices = None
    require(report["status"] == "PASS" and report["journal"] == journal and
            report["local_players"] == players and len(report["races"]) == (10 if promotion else 80)
            and report["races"][-1]["outcome"] == ("promotion" if promotion else outcome),
            "desktop journal does not match")
    repeat = root.with_name(root.name+"-repeat")
    (first, plan_a), (second, plan_b) = (capture.observation_metadata(p) for p in (root, repeat))
    runs = [Path(m["evidence_dir"]) for m in (first, second)]
    courses = [r["course"] for r in report["races"]]
    if promotion:
        courses.append(report["promoted"]["course"])
    schema = league.SCHEMA if promotion else SCHEMA
    require(runs[0].resolve() != runs[1].resolve() and plan_a == plan_b and
            (promotion or plan_a["shim_sha256"] in SEASON_OBSERVERS) and
            plan_a["schema"] == schema and plan_a["journal_sha256"] == journal and
            plan_a["courses"] == courses,
            "missing independent season or inconsistent inputs")
    panels = panel_schedule(plan_a["qa_clicks"], players, plan_a["shim_sha256"],
                            outcome=outcome, promotion_notices=notices,
                            case=None if promotion else case)
    samples = []
    # The league observer reuses its filename at each launch. Only the
    # first B frame survives. The season observer retains every launch.
    for number in range(11 if promotion else 1, len(courses)+1):
        original = start if promotion else frame_path(root, number)
        require(digest(original) == digest(repeat / original.relative_to(root)),
                f"changed original frame at race {number}")
        native = desktop / f"start{number:02}.ppm"
        count = len(races[10].owners) if promotion else case.humans(number)
        crops = frames.frame_regions(original, native, count)
        samples.append(dict(race=number, course=courses[number-1], tick=480,
                            original_sha256=digest(original), native_sha256=digest(native), regions=crops))
    failures = [s["race"] for s in samples if s["regions"]["screen"]["mismatch"]]
    templates = templates or capture.DIRECTORY.parent / "frontend-scenarios"
    comparisons, panel_failures = compare_panels(runs, desktop, panels, preview, dat, templates)
    menus = {} if promotion else compare_menus(
        runs, desktop, menu_schedule(plan_a["qa_clicks"], players, case=case), preview, dat, templates,
        report["schema"])
    diverged = failures or panel_failures or menus.get("menu_failures")
    return dict(schema=schema, status="DIVERGED" if diverged else "PASS",
                runs=[r.name for r in runs], failures=failures, samples=samples,
                panel_failures=panel_failures, panels=comparisons, **menus)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check", "frames"))
    parser.add_argument("--players", type=int, choices=(0, 2, 3, 4), required=True,
                        help="0 for Single Player, 2 or 4 for local Easy, 3 for local Medium")
    parser.add_argument("--league-journal", type=Path, help="compare the panels of a desktop promotion")
    parser.add_argument("--outcome", choices=("winner", "out"), default="winner",
                        help="out checks all local drivers losing at the last rating")
    parser.add_argument("--native", type=Path, default=Path("build/release/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--second", action="store_true", help="record a fresh repeat")
    parser.add_argument("--desktop", type=Path)
    parser.add_argument("--preview", type=Path, default=frames.PREVIEW,
                        help="native pointer compositor for the frames comparison")
    parser.add_argument("--templates", type=Path, help="completed frontend-scenarios directory")
    args = parser.parse_args()
    if args.second and args.action != "capture":
        parser.error("--second only selects a fresh repeat capture")
    if bool(args.desktop) != (args.action == "frames"):
        parser.error("--desktop is required for the frames action only")
    players = args.players
    if args.league_journal:
        if args.action != "frames" or players not in (2, 4) or args.outcome != "winner":
            parser.error("--league-journal requires frames with two or four local drivers")
        level = json.loads((args.desktop / "season.json").read_text())["difficulty"]
        if f"local-{players}-{level}" not in league.CASES:
            parser.error("unknown promotion roster or difficulty")
        root = capture.DIRECTORY / f"championship-league-local-{players}-{level}"
    else:
        try:
            journal = (json.loads((args.desktop / "season.json").read_text())["journal"]
                       if args.action == "frames" else None)
            case = scenario(players, args.outcome, journal=journal)
        except ValueError as exc:
            parser.error(str(exc))
        if args.action == "frames":
            root = capture.DIRECTORY / case.name
    if args.action == "frames":
        result = compare_frames(root, args.desktop, players, preview=args.preview, dat=args.dat,
                                templates=args.templates, outcome=args.outcome, league_journal=args.league_journal)
    else:
        with tempfile.TemporaryDirectory() as temp:
            races, trace, save = replay(args.native, args.dat, players, Path(temp),
                                        with_ledger=args.action == "check", outcome=case.outcome)
            # A supported older executable can produce a different pinned journal.
            root = capture.DIRECTORY / races[0].scenario.name
            repeat = root.with_name(root.name+"-repeat")
            keys = [race.keys() for race in races]
            if args.action == "capture":
                shim = digest(capture.SHIM_DLL)
                require(shim in SEASON_OBSERVERS, "build the pinned observer with --circuit-season")
                contract, config = plan(players, shim, races, keys)
                if args.second:
                    require(capture.observation_metadata(root)[1] == contract,
                            "repeat must use the first capture's observer and inputs")
                destination = repeat if args.second else root
                capture.capture_observation(destination, contract, config, timeout=28800,
                                            multiplayer=bool(players), circuit_keys=keys,
                                            profile=capture.load_seeded_profile(contract["seed_profile"]),
                                            preserve_profile=True)
                result = dict(status="observed", directory=str(destination))
            else:
                tables = season_tables(trace, races)
                first, second = (check(folder, players, races, keys, trace, tables, save)
                                 for folder in (root, repeat))
                result = ledger.verify_repeat(root, repeat, first, second, args.native)
    print(json.dumps(result, indent=2))
    return 0 if result["status"] in ("observed", "PASS") else 1


if __name__ == "__main__":
    raise SystemExit(main())
