"""Menu and circuit operations on private native application windows."""
import json
import time

from .gamepad_driver import pad_samples
from . import lan_journal
from .lan_windows import ui, write_line


def configure(path):
    global BROWSER, SCENARIO
    data = json.loads(path.read_text())
    SCENARIO = data["lan"]
    BROWSER = data["steps"][1:5]
    check([s["expect"] for s in BROWSER] == ["multiplayer_entry"]*3+["network_sessions"],
          "expected direct-to-list scenario")


def fnv(parts):
    value = 14695981039346656037
    for part in parts:
        data = part.encode()
        for b in len(data).to_bytes(4, "little")+data:
            value = ((value ^ b)*1099511628211) % (1 << 64)
    return value


FIELDS = ("generation peer round revision drivers games ready may_start mode difficulty cpus laps "
          "money limit minutes course turn credits model lines sent received backlog sockets "
          "reason seed").split()


def record(line):
    fields = line.split()
    if len(fields) < len(FIELDS)+6 or fields[0] != "lan1":
        raise ValueError("incomplete native session trace")
    row = dict(zip(FIELDS, map(int, fields[5:5+len(FIELDS)]), strict=True))
    drivers = [list(map(int, d.split(","))) for d in fields[5+len(FIELDS):-1]]
    if len(drivers) != row["drivers"] or any(len(d) != 9 for d in drivers):
        raise ValueError("wrong native driver count")
    return dict(row, ms=int(fields[1]), event=fields[2], screen=fields[3], phase=fields[4],
                rows=drivers, chat=int(fields[-1]))


def observations(window):
    if not window.trace.exists():
        return []
    # The writer might still be flushing its final record.
    return [record(line) for line in window.trace.read_text().splitlines(keepends=True)
            if line.endswith("\n")]


def expect(w, screen, *, after=0, timeout=35, **values):
    def matched():
        for row in reversed(observations(w)[after:]):
            if row["event"] == "present":
                if row["screen"] == screen and all(row[k] == v for k, v in values.items()):
                    return row
                break
    row = w.until(matched, f"{screen} {values}", timeout)
    write_line(w.out / "checks.jsonl", expected=values, observed=row)
    return row


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


NAMES = ("Alpha Bravo Charlie Delta", "Echo Foxtrot Golf Hotel", "India Juliet Kilo Lima")
LAYOUTS = ((0xcd, 0xc8, 0xcb, 0xd0, 0x02, 0x03, 0x04, 0x05, 0x06),
           (0x20, 0x11, 0x1e, 0x1f, 0x10, 0x12, 0x13, 0x2c, 0x2e),
           (0x26, 0x17, 0x24, 0x25, 0x16, 0x18, 0x19, 0x27, 0x32),
           (0x23, 0x14, 0x21, 0x22, 0x15, 0x31, 0x30, 0x2f, 0x2d))


def profile(index, seats, *, offset=0):
    # Keep unrelated solo-save bytes in all active driver records.
    check(len({k for row in LAYOUTS for k in row}) == 36, "shared test binding")
    seed = {"drivers": [[name, i+offset] for i, name in enumerate(NAMES[index].split()[:seats])],
            "players": list(range(seats)), "bindings": [
                [i, j, key] for i in range(seats) for j, key in enumerate(LAYOUTS[i])],
            "championships": {
                i: dict(league=2, difficulty=1, credits=12000+i,
                        car=[0, 0, 0, -1, 0, 0] + [-1, 0]*5)
                for i in range(seats)}}
    return ui.scenario.seeded_profile(seed)


def click(w, step):
    w.click(step["x"], step["y"], step["expect"])


def browse(w):
    w.screen("main_menu")
    for step in BROWSER:
        click(w, step)
    expect(w, "network_sessions", sockets=1)


def discover(host, guests):
    browse(host)
    for step in SCENARIO["host"]:
        click(host, step)
    generation = expect(host, "network_lobby", peer=1, may_start=1)["generation"]
    check(generation != 0, "missing host generation")
    total = host.seats
    for client in guests:
        browse(client)
        expect(client, "network_sessions", games=1)
        client.shot("discovered")
        for step in SCENARIO["client"]:
            click(client, step)
        total += client.seats
        current = expect(client, "network_lobby", generation=generation, drivers=total, ready=0)
        check(current["peer"] > 1, "client has host ID")
        client.id = current["peer"]
        server = expect(host, "network_lobby", generation=generation, drivers=total, may_start=0)
        check(current["rows"] == server["rows"], "join changed a driver")
        check(len({d[3] for d in server["rows"]}) == total, "conflicting emblems")
    for w in [host, *guests]:
        w.shot("lobby")
    return generation


def ready(host, guests):
    for guest in guests:
        click(guest, SCENARIO["ready"])
        expect(guest, "network_lobby", ready=1)
    expect(host, "network_lobby", may_start=1)


def exit_prompt(w, x, y):
    w.click(x, y, "exit_confirmation")
    w.click(231, 299, "main_menu")
    check(observations(w)[-1]["sockets"] == 0, "sockets remain after Leave")


def notice(w, reason):
    expect(w, "network_notice", reason=reason, sockets=0)
    w.shot("notice")
    w.click(320, 292, "main_menu")


def offline(w):
    """Use the same process, display, profile and monitored SDL window."""
    w.screen("main_menu")
    before = observations(w)
    check(before[-1]["sockets"] == 0, "still connected before Time Trial")
    log = w.out / "process.log"
    offset = log.stat().st_size

    def message(marker):
        def found():
            with log.open("rb") as handle:
                handle.seek(offset)
                return marker in handle.read()
        w.until(found, f"offline {marker!r}", 40)

    w.click(80, 110, "driver_picker")
    w.click(95, 398, "single_player_setup")
    w.click(530, 410, "single_player_setup")
    w.click(440, 449, "vehicle_selector")
    w.click(440, 431, "course_selector")
    w.click(443, 449)
    message(b"slot_selection=selector3-literal-descriptor")
    message(b"original_drive_controls=")
    if w.gamepad:
        # Replay the host's partial right turn and trigger after disconnect.
        # Do not count the digital LAN samples or the countdown as motion.
        def sample(predicate):
            with log.open("rb") as handle:
                handle.seek(offset)
                rows = pad_samples(handle.read().decode(errors="replace"))
                return next((s for s in rows if s.row == 0 and s.instance > 0 and predicate(s)), None)

        ready = w.until(lambda: sample(lambda s: s.tick > 480), "offline countdown", 40)
        w.send("keys", [9])
        moving = w.until(lambda: sample(lambda s: s.tick > ready.tick and s.speed > 0 and
                                        0 < s.steer < 1 and 0 < s.throttle < 1),
                         "proportional steering and throttle after LAN", 12)
        w.send("keys", [])
        print("Offline after LAN", moving, flush=True)
    else:
        w.key("Up", ms=4100)
    w.shot("offline")
    w.key("Escape")
    message(b"race_box_open")
    w.click(319, 261, "course_selector")
    w.key("Escape", "exit_confirmation")
    w.click(231, 299, "main_menu")
    check(all(row["sockets"] == 0 for row in observations(w)[len(before):]),
          "offline race opened a LAN endpoint")


def lobby(host, guest):
    generation = discover(host, [guest])
    host.send("focus", False)
    chat = SCENARIO["chat"]
    click(guest, chat)
    for key in chat["keys"]:
        guest.key(key)
    expected = fnv([line.replace("Echo", guest.name) for line in chat["history"]])
    for w in (host, guest):
        expect(w, "network_lobby", lines=3, chat=expected)
        w.shot("chat")
    host.send("focus", True)
    host.click(30, 145, "exit_confirmation")
    host.click(403, 299, "network_lobby")
    before = expect(host, "network_lobby")
    guest.click(191, 146)
    updated = expect(host, "network_lobby", revision=before["revision"]+1)
    check(updated["rows"][1][3] != before["rows"][1][3], "emblem did not cycle")
    ready(host, [guest])
    host.click(319, 411)
    expect(guest, "network_lobby", mode=1, ready=0)
    expect(host, "network_lobby", mode=1, may_start=0)
    host.click(30, 145, "exit_confirmation")
    host.shot("kick")
    host.click(231, 299, "network_lobby")
    expect(host, "network_lobby", drivers=1, may_start=1)
    notice(guest, 2)
    browse(guest)
    expect(guest, "network_sessions", games=1)
    guest.click(220, 396, "network_lobby")
    second = expect(guest, "network_lobby", generation=generation, drivers=2)
    check(second["peer"] != guest.id, "recycled peer ID")
    ready(host, [guest])
    exit_prompt(host, 565, 448)
    notice(guest, 3)
    generation2 = discover(guest, [host])
    check(generation != generation2, "stale session after role switch")
    ready(guest, [host])
    exit_prompt(host, 565, 448)
    expect(guest, "network_lobby", drivers=1, may_start=1)
    exit_prompt(guest, 565, 448)


def incompatible(host, guest):
    generation = discover(host, [])
    browse(guest)
    expect(guest, "network_sessions", games=1)
    click(guest, SCENARIO["client"][0])
    guest.shot("incompatible")
    guest.click(220, 396)
    # Following Cancel must return directly to the multiplayer selector.
    # A successful or in-flight Join cannot take this edge.
    guest.click(65, 397, "multiplayer_entry")
    check(all(r["phase"] not in ("lobby", "connecting") for r in observations(guest)),
          "incompatible guest passed browser preflight")
    guest.click(42, 366, "main_menu")
    expect(host, "network_lobby", generation=generation, drivers=1)
    exit_prompt(host, 565, 448)


def release_mismatch(host, guest):
    """Same protocol, different game release: listed, then refused at Hello.

    Listings carry no release, so the browser offers the session. The host
    refuses Hello with Bye `version` before the lobby, and the guest returns
    to the browser with the reason as its error line (see the screenshot).
    """
    generation = discover(host, [])
    browse(guest)
    expect(guest, "network_sessions", games=1)
    click(guest, SCENARIO["client"][0])
    before = len(observations(guest))
    guest.click(220, 396)

    def returned():
        rows = observations(guest)[before:]
        tried = [i for i, r in enumerate(rows) if r["phase"] == "connecting"]
        return tried and any(r["phase"] == "browsing" and r["event"] == "present"
                             for r in rows[tried[0]:])
    guest.until(returned, "refused join back in the browser", 20)
    time.sleep(0.5)
    guest.shot("version-refused")
    check(all(r["phase"] != "lobby" for r in observations(guest)),
          "a different release reached the lobby")
    expect(host, "network_lobby", generation=generation, drivers=1)
    guest.click(65, 397, "multiplayer_entry")
    guest.click(42, 366, "main_menu")
    exit_prompt(host, 565, 448)


def admission(host, middle, last):
    overflow = middle.seats == 4
    generation = discover(host, [middle] if overflow else [middle, last])
    full = expect(host, "network_lobby", drivers=8)["rows"]
    if overflow:
        browse(last)
        expect(last, "network_sessions", games=1)
        click(last, SCENARIO["client"][0])
        last.click(220, 396)
        expect(last, "network_sessions", games=1, sockets=1)
        last.shot("full")
        check(full == expect(host, "network_lobby", drivers=8)["rows"],
              "full lobby admitted a ninth driver")
    else:
        ready(host, [middle, last])
    before = len(observations(last))
    exit_prompt(middle, 565, 448)
    keep = [d for d in full if d[1] != middle.id]
    state = expect(host, "network_lobby", drivers=len(keep))
    check(keep == state["rows"], "unrelated drivers changed during compaction")
    if overflow:
        # A listing refresh is observable as a new presentation after
        # the lobby shrinks. Wait for it before pressing Join again.
        expect(last, "network_sessions", games=1, after=before, timeout=8)
        last.click(220, 396, "network_lobby")
    row = expect(last, "network_lobby", drivers=4+last.seats, generation=generation, ready=0)
    check(row["rows"] == expect(host, "network_lobby", drivers=4+last.seats)["rows"],
          "different compacted rosters")
    check(all(d[1] == row["peer"] and d[2] == i for i, d in enumerate(row["rows"][4:])),
          "compact seat belongs to the wrong machine")
    for w in (host, last):
        w.shot("compacted")
    ready(host, [last])
    exit_prompt(host, 565, 448)
    notice(last, 3)


def versus(host, guests, computers):
    first = discover(host, guests)
    players = [host, *guests]
    host.click(319, 411)
    for w in players:
        expect(w, "network_lobby", mode=1)
    ready(host, guests)
    host.click(441, 448, "versus_options")
    maximum = 8-sum(w.seats for w in players)
    check(0 <= computers <= maximum, "invalid CPU count")
    for w in players:
        expect(w, "versus_options", cpus=maximum, laps=4, money=0)
    guests[0].click(380, 234)
    guests[0].click(240, 300)
    expect(guests[0], "versus_options", cpus=maximum)
    host.click(385, 201)
    if maximum > computers:
        host.click(385+(100*computers+maximum-1)//maximum, 234)
    host.click(430, 267)
    for w in players:
        expect(w, "versus_options", cpus=computers, laps=1, money=45)
        w.shot("options")
    host.click(240, 300, "vehicle_selector")
    for w in players:
        expect(w, "vehicle_selector", credits=55000)
    return first


def buy(w, model, budget=55000, *, after_purchase=None, alternate=True):
    for turn in range(w.seats):
        expect(w, "vehicle_selector", turn=turn)
        choice = (model+turn) % 2 if alternate else model
        if choice:
            selected = w.click(530, 373, "vehicle_selector")
            if int(selected[2]) != choice:
                w.until(lambda: int(w.rows()[-1].split()[2]) == choice, "car selection", 8)
        w.click(439, 432, "championship_menu")
        expect(w, "championship_menu", turn=turn, model=choice,
               credits=budget-(10000 if choice else 9800))
        w.shot("purchase")
        if after_purchase:
            after_purchase(w, turn)
        if turn+1 < w.seats:
            w.click(55, 440, "vehicle_selector")


def start(host, guests, again=False):
    players = [host, *guests]
    if again:
        players.reverse()
        for w in players:
            for turn in range(1, w.seats):
                w.click(55, 440, "championship_menu")
                expect(w, "championship_menu", turn=turn)
    for w in players[:-1]:
        w.click(55, 440, "network_status_panel")
        w.shot("waiting")
    players[-1].click(55, 440, "course_selector")
    for w in players:
        expect(w, "course_selector")
        w.shot("course")
    guests[0].click(510, 240)
    guests[0].click(443, 447)
    expect(guests[0], "course_selector", course=0)
    host.click(510, 240)
    for w in players:
        expect(w, "course_selector", course=1)
    host.click(450, 240)
    for w in players:
        expect(w, "course_selector", course=0)


def shop(host, guests, computers):
    versus(host, guests, computers)
    for i, w in enumerate([host, *guests]):
        buy(w, i)
    start(host, guests)
    exit_prompt(host, 567, 448)
    for guest in guests:
        notice(guest, 3)



def running(w, number, tick=0, timeout=45):
    def ready():
        rows = observations(w)
        if rows and rows[-1]["screen"] == "network_notice":
            raise RuntimeError(f"{w.out.name} failed during race {number}: {rows[-1]}")
        journal = w.out / "race"
        if not journal.exists():
            return False
        with journal.open("rb") as source:
            source.seek(max(0, journal.stat().st_size-32768))
            for line in reversed(source.read().splitlines()):
                if line.startswith(b"W "):
                    return int(line.split()[1]) >= tick and any(
                        r["round"] == number and r["phase"] == "racing" for r in rows)
        return False
    return w.until(ready, f"race {number} tick {tick}", timeout)


def launch(host, guests, number, tick=10):
    host.click(441, 448)
    for w in [host, *guests]:
        running(w, number, tick)
        w.shot("drive")


def steer(players, number):
    # Distinct physical layouts on every local seat. Read the host's
    # journal to check attribution after it collects all the inputs.
    for w in players:
        w.send("keys", [1]*w.seats)
    running(players[0], number, 510)
    expected = []  # (command, proportional) per participant row
    for peer, w in enumerate(players):
        masks = ([5, 9, 6, 10] if peer % 2 else [9, 5, 10, 6])[:w.seats]
        # Exercise the three front channels, rear and special as distinct
        # bindings. Even an empty slot has a delivered game-command bit.
        masks = [mask | (16 << ((seat+peer) % 5)) for seat, mask in enumerate(masks)]
        # A controller on seat 1 with analog features sends partial axes
        # (lan_windows.virtual_driver); everything else is digital.
        expected.extend((lan_journal.from_mask(mask),
                         seat == 0 and w.gamepad and w.analog != "off")
                        for seat, mask in enumerate(masks))
        w.send("keys", masks)

    def matches(command, want):
        target, proportional = want
        if not proportional:
            return command == target
        sign = lambda v: (v > 0) - (v < 0)
        return (command[0] == target[0] and
                all(sign(a) == sign(b) and 0 < abs(a) < lan_journal.AXIS
                    for a, b in zip(command[1:], target[1:])))

    def applied():
        path = players[0].out / "race"
        with path.open("rb") as log:
            log.seek(max(0, path.stat().st_size - 65536))
            for line in reversed(log.read().splitlines(keepends=True)):
                if line.startswith(b"W ") and line.endswith(b"\n"):
                    row = lan_journal.window_commands(line)
                    if all(matches(c, e) for c, e in zip(row, expected)):
                        return int(line.split()[1])
        return None
    start = players[0].until(applied, f"per-seat steering {expected}", 10)
    for w in players:
        running(w, number, start+72)
        w.shot("steering")
    for w in players:
        w.send("keys", [])


def pause(who, players, number):
    if who.gamepad:
        who.controller_button("pause", "network_race_panel")
    else:
        who.key("Escape", "network_race_panel")
    for w in players:
        expect(w, "network_race_panel", round=number)
        w.shot("pause")


def resume(host, guests, retire=False):
    if retire:
        for w in [host, *guests]:
            info = expect(w, "network_race_panel")
            for index, row in enumerate(info["rows"]):
                if row[1] == info["peer"] and row[4] and not row[5]:
                    w.click(120, 75+index*25)
                    w.until(lambda: observations(w)[-1]["rows"][index][5],
                            "surrender", 15)
        for w in [host, *guests]:
            w.shot("retire")
    for w in guests:
        w.click(177, 405)
        expect(w, "network_race_panel", ready=1)
    expect(host, "network_race_panel", may_start=1)
    if host.gamepad and not retire:
        host.controller_button("confirm")
    else:
        host.click(177, 405)


def advance(players, number, *, fun=False, timeout=150):
    rows = []
    for w in players:
        info = expect(w, "race_results", round=number, timeout=timeout)
        rows.append(info["rows"])
        w.shot("results")
    check(all(r == rows[0] for r in rows), "different human ledgers")
    # Resolve each panel independently. The early client can leave
    # statistics before the host.
    for i, w in enumerate(players[::-1]):
        w.click(315, 387, "overall_rating")
        w.shot("rating")
        screen = ("course_selector" if i == len(players)-1 else "network_status_panel") \
            if fun else "championship_menu"
        w.click(315, 387, screen)
        expect(w, screen, round=number)
        if i == 0:
            expect(players[0], "race_results", round=number)
    return rows[0]


def interrupted(host, guest, args):
    """One live race on A1 with interruptions on either computer."""
    from .lan_faults import judge, report, table
    from .lan_journal import check_versus, verify
    from .lan_pilot import a1_reference
    versus(host, [guest], args.computers)
    path = a1_reference()
    for w in (host, guest):
        buy(w, w.profile_id)
        (w.out / "path.json").write_text(json.dumps(path))
    start(host, [guest])
    for w in (host, guest):
        w.send("drive", 1)
    launch(host, [guest], 1, 10)
    ledgers = [advance([host, guest], 1)]
    exit_prompt(host, 604, 441)
    notice(guest, 3)
    # Every confirmed tick, contact, award and account agrees.
    rows = verify([w.out / "race" for w in (host, guest)], 1)
    if not args.computers:
        check_versus(rows, ledgers, natural=True)
    timing = [w.out / "timing" for w in (host, guest)]
    if args.remote:
        from .lan_remote import aligned
        there = 0 if args.remote_peer == "host" else 1
        timing[there] = aligned(timing[there], args.remote)
    sections = report(timing,
                      [args.host_faults, args.guest_faults])
    problems = judge(sections)
    print(table(sections))
    check(args.observe or not problems, "; ".join(problems))
    return rows, sections, problems


def circuit(host, guests, args):
    from .lan_journal import check_rematch, check_versus, verify
    from .lan_pilot import a1_reference
    players = [host, *guests]
    versus(host, guests, args.computers)
    for w in players:
        buy(w, w.profile_id)
    start(host, guests)
    ledgers = []
    if args.case == "replay":
        launch(host, guests, 1)
        ledgers.append(advance(players, 1))
        exit_prompt(host, 604, 441)
        for w in guests:
            notice(w, 3)
        rows = verify([w.out / "race" for w in players], 1)
        check_versus(rows, ledgers, natural=True)
        return rows
    natural = args.case == "versus"
    if natural:
        path = a1_reference()
        for w in players:
            (w.out / "path.json").write_text(json.dumps(path))
            w.send("drive", 1)
        launch(host, guests, 1, 430)
        running(host, 1, 1040)
        for w in players:
            w.shot("motion")
        ledgers.append(advance(players, 1))
        for w in players:
            w.send("release")
        start(host, guests, True)
    number = 2 if natural else 1
    if args.course:
        for i in range(args.course):
            host.click(510, 240)
            expect(host, "course_selector", course=i+1)
        for w in guests:
            expect(w, "course_selector", course=args.course)
    launch(host, guests, number, 395)
    steer(players, number)
    pause(guests[0], players, number)
    guests[0].click(220, 374)
    for key in ("a", "z", "Return"):
        guests[0].key(key)
    prefix = guests[0].name + "> "
    for w in players:
        expect(w, "network_race_panel", chat=fnv([prefix, prefix + "az"]))
    resume(host, guests)
    for w in players:
        w.until(lambda: observations(w)[-1]["phase"] == "racing", "resumed", 20)
    # A background window still consumes all committed commands. Neither
    # worker sends any keys while that window is out of focus.
    guest = guests[0]
    guest.send("focus", False)
    def progress():
        with (guest.out / "race").open("rb") as source:
            source.seek(max(0, source.seek(0, 2)-65536))
            return next((int(row.split()[1]) for row in reversed(source.read().splitlines())
                         if row.startswith(b"W ") and len(row.split()) == 30), None)
    before = guest.until(progress, "race before focus loss", 10)
    guest.until(lambda: (progress() or 0) >= before+72, "background simulation", 10)
    guest.send("focus", True)
    pause(host, players, number)
    resume(host, guests, retire=True)
    ledgers.append(advance(players, number))
    exit_prompt(host, 604, 441)
    for w in guests:
        notice(w, 3)
    policy = "degraded" if args.degraded else "normal"
    rows = verify([w.out / "race" for w in players], number, timed=policy if natural else None,
                  opening=policy if not natural and not args.fast else None)
    check_versus(rows, ledgers, natural=natural)
    if natural:
        check(rows[0]["start"] != rows[1]["start"], "unchanged grid on rematch")
        check_rematch(*rows)
    return rows
