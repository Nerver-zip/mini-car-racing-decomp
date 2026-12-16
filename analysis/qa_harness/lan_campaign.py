"""Two-window Championship scenarios. Only menu actions and local buttons drive the game."""
import time

from .lan_scenarios import (advance, buy, check, discover, exit_prompt, expect, notice,
                            observations, ready, resume)
from .lan_journal import check_circuit, verify


def options(players, models):
    host, *guests = players
    discover(host, guests)
    ready(host, guests)
    host.click(441, 448, "championship_options")
    for w in players:
        expect(w, "championship_options", mode=0)
    for guest in guests:
        guest.click(240, 297)
        expect(guest, "championship_options")
    host.click(311, 192)
    for w in players:
        expect(w, "championship_options", difficulty=0)
        w.shot("options")
    host.click(241, 297, "vehicle_selector")
    for w, model in zip(players, models, strict=True):
        expect(w, "vehicle_selector", credits=11500)
        buy(w, model, 11500, alternate=False)


def launch(players, *, again=False):
    order = players[::-1] if again else players
    for w in order:
        if again:
            for turn in range(1, w.seats):
                w.click(55, 440, "championship_menu")
                expect(w, "championship_menu", turn=turn)
        if w is order[-1]:
            w.screen("championship_menu")
            w.click(55, 440)
        else:
            w.click(55, 440, "network_status_panel")
            w.shot("waiting")


def accounting(w, number):
    from .lan_scenarios import observations
    receipts = [r for r in observations(w) if r["event"] == "settled" and r["round"] == number]
    check(len(receipts) == 1, f"missing or duplicate settlement, race {number}")
    w.check_saves()
    return receipts[0]["rows"]


def elimination(w, label, profile=None):
    from PIL import Image
    from .lan_original import matches
    profile = w.profile_id if profile is None else profile
    with Image.open(w.shot(label)) as image:
        check(matches(image, "game_over " + ("out_alpha" if profile == 0 else "out_echo")),
              f"wrong Game Over notice for {w.name}")


def loss(players, number, start):
    # The final agreed settlement closes the transport. Read the
    # terminal screen notifications from the ordinary frontend log.
    ledgers = []
    for w, marker in zip(players, start, strict=True):
        w.wait("race_results", marker, 60)
        w.shot("results")
        ledgers.append(accounting(w, number))
    check(ledgers[0] == ledgers[1] and all(not row[4] for row in ledgers[0]),
          "expected loss by every driver")
    for w in players[::-1]:
        w.click(315, 387, "overall_rating")
        w.shot("rating")
        w.click(315, 387, "not_qualified")
        elimination(w, "out")
        w.click(320, 455, "main_menu")
    return ledgers[0]


def replay(players, args):
    """A1 comparison, ten-race comparison or native loss with no original."""
    host, guest = players
    options(players, [w.profile_id for w in players])
    count = len(args.pause_at)
    check(count in (1, 10), "expected A1 or the first league")
    ledgers = []
    for number in range(1, count+1):
        print(f"Championship retirement race {number} of {count}", flush=True)
        start = [len(w.rows()) for w in players]
        launch(players)
        for w in players:
            expect(w, "network_race_panel", round=number, timeout=90)
            w.shot("pause")
        resume(host, [guest], retire=True)
        if number == 10:
            ledgers.append(loss(players, number, start))
        else:
            ledgers.append(advance(players, number))
    if count == 1:
        exit_prompt(host, 604, 441)
        notice(guest, 3)
    rows = verify([w.out / "race" for w in players], count)
    for i, row in enumerate(rows):
        check(row["mode"] == 0 and row["course"] == i%5 and
              row["cpus"] == list(range(2, 8)) and row["ticks"] == args.pause_at[i]+600 and
              all([pause[0] for pause in peer["pauses"]] == [args.pause_at[i]]
                  for peer in row["peers"]), f"wrong replay or runout, race {i+1}")
        if i:
            for place, award in enumerate(rows[i-1]["awards"]):
                check(row["slots"][award[0]] == place, f"wrong grid, race {i+1}")
    check_circuit(rows, ledgers, natural=False, budget=11500)
    return rows


# Pinned to the two-driver --lan-pilot journal, Easy, seed 10000.
# Both humans finish all 80 races. A tie for first on Moon qualifies both.
JOURNAL = "0b370ab162fe11a86daa49e73b73849c03c8798bbb28065f9d0d0dd8ceae1392"


def commands(races, seats):
    """Translate local pilot spans into four-tick per-machine transitions."""
    slots = [(machine, local) for machine, count in enumerate(seats) for local in range(count)]
    outputs = [[] for _ in seats]
    for number, race in enumerate(races, 1):
        for (_, slot), spans in zip(race.owners, race.streams, strict=True):
            check(0 <= slot < len(slots), "pilot owner out of range")
            machine, local = slots[slot]
            last = 0
            keys = {0: 0}
            for start, end, value in spans:
                check(last <= start < end <= race.end+1 and start % 4 == 0 and
                      (end % 4 == 0 or end == race.end+1) and 0 < value < 16,
                      f"invalid pilot transition {number} at {start}")
                keys[start] = value
                if end <= race.end:
                    keys[end] = 0
                last = end
            outputs[machine].extend(f"{number} {tick} {local} {buttons}\n" for tick, buttons in keys.items())
    return ["".join(lines) for lines in outputs]


def season_plan(args):
    from .championship_season import Scenario, digest, parse_journal
    sizes = list(map(int, args.seats))
    case = Scenario(2, JOURNAL)
    args.retire_row = None
    if args.case == "promotion":
        # 1+1: the guest's only seat retires and the host continues alone.
        # 2+1: the host keeps its second seat and both peers continue.
        if args.seats == "11" and getattr(args, "host_out", False):
            # 1+1: the host's only seat retires. Its Overall Rating ends
            # the game for both peers after race 10 (D-51).
            case = Scenario(2, "d0cc408fee5bcc5f5a97423e36e9a6b610cb88a9e684f38efde8dea1e9973450",
                            promotions=((10, ("Alpha",)),), notices=("Bravo",), outcome="out")
            args.retire_row = 0
        elif args.seats == "11":
            case = Scenario(2, "ac9259df9455bb514e8a78eff495db6b887861a823854d6530a4e9224f2c8acd",
                            promotions=((10, ("Bravo",)),), notices=("Alpha",), outcome="out")
            args.retire_row = 1
        else:
            case = Scenario(3, "d7f5a7029e35375f2cf935b7b59861ae1b4080fc73138e6167cd9097f2c04367",
                            promotions=((10, ("Alpha",)),), notices=("Bravo", "Charlie"), outcome="out")
            args.retire_row = 0
        args.pause_at = [760]*10
    check(args.reference and digest(args.reference) == case.journal and args.seed == 10000 and
          case.players == sum(sizes), "expected the pinned --lan-pilot journal and seed 10000")
    races = parse_journal(args.reference.read_text(), case.players, outcome=case.outcome, case=case)
    # Verify two more races after promotion so that a new upgrade and a
    # grid change are both exercised with the surviving seats.
    args.season = races[:10 if getattr(args, "host_out", False) else 12] \
        if args.case == "promotion" else races
    args.commands = commands(args.season, sizes)


def match_season(race, actual, ledger, retire_row=None):
    """Compare both roles to the separate, classified headless round."""
    number = actual["round"]
    owners = {row for row, slot in race.owners}
    check(actual["course"] == race.course and actual["mode"] == 0 and
          actual["cpus"] == sorted(set(range(8))-owners),
          f"wrong Championship roster, race {number}")
    check([a[1:] for a in race.accounts[:8]] == actual["accounts"],
          f"different driver, equipment, starting order or shopping balance, race {number}")
    check(actual["ticks"] == race.end+1,
          f"race {number} ran for {actual['ticks']} ticks, expected {race.end+1}")
    check([a[1:12] for a in race.accounts[8:]] == actual["settled"],
          f"post-award account mismatch, race {number}")
    check([(a[0], *a[2:8]) for a in actual["awards"]] == race.panels["R"],
          f"wrong earnings, race {number}")
    ratings = sorted(((a[0], a[8]) for a in actual["awards"]), key=lambda r: (-r[1], r[0]))
    check(ratings == race.panels["P"], f"wrong cumulative rating, race {number}")
    for place, award in enumerate(actual["awards"]):
        i, emblem, kills, crashes, extras, prize, amount, points, score = award
        before, after = actual["accounts"][i], actual["settled"][i]
        car = actual["final"][i]
        check(crashes == car[f"victim{i}"] and
              kills == sum(car[f"victim{j}"] for j in range(8) if j != i) and
              extras == 100*car["money"]+150*kills+500*car["lap_passes"] and
              prize == 1600-200*place and amount == extras+prize and
              points == (1000, 600, 400, 300, 200, 100, 0, 0)[place] and
              (before[1]+amount, before[2]+points) == (after[1], after[2]) and
              score == after[2] and emblem == before[14], f"wrong award, race {number} driver {i}")
        if i in owners:
            retiring = i == retire_row
            check(car["place"] == place and
                  (not car["active"] if retiring else car["laps"] == 4 and car["active"]),
                  f"wrong human finish, race {number} driver {i}")
            survives = not (retiring and race.outcome == "promotion")
            balance = after[1], 0 if survives and race.outcome == "promotion" else score
            check(ledger[i][4] == survives and tuple(ledger[i][6:8]) == balance,
                  f"wrong next human balance, race {number} driver {i}")


def shop_round(players, race, number):
    from .championship_season import GARAGE
    base = 0
    for index, w in enumerate(players):
        local = [(seat, row) for seat, (row, slot) in enumerate(race.owners)
                 if base <= slot < base+w.seats]
        base += w.seats
        check(local, f"{w.name} has no seat but is still connected, race {number}")
        for turn, (seat, row) in enumerate(local):
            # Buy placed the driver's last seat in the first menu.
            if number == 1 and turn+1 < len(local):
                continue
            if seat in race.upgrades:
                w.click(170, 441, "championship_garage")
                w.click(*GARAGE[race.upgrades[seat]])
                expect(w, "championship_garage", credits=race.accounts[row][2], turn=turn)
                w.shot(f"upgrade-{number}")
                w.click(596, 456, "championship_menu")
            expect(w, "championship_menu", credits=race.accounts[row][2],
                   round=number-1, turn=turn)
            w.shot(f"menu-{number}")
            if turn+1 < len(local):
                w.click(55, 440, "championship_menu")
            elif index == 0 and len(players) > 1:
                w.click(55, 440, "network_status_panel")
            else:
                # The last machine to press Start, or a host whose guests
                # have left, launches the race directly.
                w.click(55, 440)


def retire(players, number, row):
    """The owner of panel row ROW surrenders it during the host's pause."""
    from .lan_scenarios import observations
    host, guest = players
    for w in players:
        expect(w, "network_race_panel", round=number, timeout=90)
    owner = host if row < host.seats else guest
    owner.click(120, 75+row*25)
    for w in players:
        w.until(lambda: observations(w)[-1]["rows"][row][5], f"row {row} surrender", 15)
        w.shot(f"retirement-{number}")
    resume(host, [guest])


def season(players, args):
    from .championship_smoke import verify_ending
    from .lan_journal import compare, rounds
    options(players, [0, 0])
    readers = [rounds(w.out / "race") for w in players]
    before_movie = [(w.out / "ending.log").read_bytes() if (w.out / "ending.log").exists()
                    else None for w in players]
    rows = []
    length = len(args.season)
    promotion = args.case == "promotion"
    host_out = promotion and getattr(args, "host_out", False)
    row = args.retire_row
    # A peer leaves when its last seat fails to qualify (0x419d97).
    leaving = players[1] if promotion and players[1].seats == 1 and row == players[0].seats else None
    active = list(players)
    for number, race in enumerate(args.season, 1):
        print(f"Championship race {number} of {length}, course {race.course}", flush=True)
        start = [len(w.rows()) for w in active]
        shop_round(active, race, number)
        if promotion and number <= 10:
            retire(active, number, row)
        ledgers = []
        for w, marker in zip(active, start, strict=True):
            w.wait("race_results", marker, 360)
            w.shot(f"results-{number}")
            ledgers.append(accounting(w, number))
        check(all(ledger == ledgers[0] for ledger in ledgers), f"disagreeing ledgers, race {number}")
        solo = len(active) == 1
        actual = compare([next(readers[players.index(w)]) for w in active], solo=solo)
        check(actual["round"] == number, "nonconsecutive Championship launch")
        match_season(race, actual, ledgers[0], row if promotion else None)
        owners, base = [], 0
        for w in players:
            owners.append(list(range(base, base+w.seats)))
            base += w.seats
        if promotion and number > 10:
            for seats in owners:
                if row in seats:
                    seats.remove(row)
        owners = [seats for seats in owners if seats]
        for index, peer in enumerate(actual["peers"]):
            check(peer["seats"] == owners[index] and
                  [v[0] for v in peer["pauses"]] == ([760] if promotion and number <= 10 else []),
                  f"wrong ownership or pause, race {number} peer {index+1}")
        rows.append(actual)
        if host_out and number == 10:
            # D-51: the original host closes before Results and leaves a
            # qualified guest in barrier 3 (pair 20261216T135803Z-2985770).
            # Native peers both see their ratings; the host's OK puts both
            # on Game Over naming the host's driver, and each peer's own OK
            # returns it to Main with no notice. The guest leaves first.
            host, guest = players
            for w in (guest, host):
                w.click(315, 387, "overall_rating")
                w.shot(f"rating-{number}")
            marker = len(guest.rows())
            host.click(315, 387, "not_qualified")
            elimination(host, f"eliminated-{number}")
            guest.wait("not_qualified", marker, 30)
            elimination(guest, f"host-eliminated-{number}", profile=host.profile_id)
            marker = len(guest.rows())
            guest.click(320, 455, "main_menu")
            guest.shot(f"main-{number}")
            check(all(r.split()[0] != "network_notice" for r in guest.rows()[marker:] if r.split()),
                  "the guest saw a departure notice")
            time.sleep(1.5)
            check(host.rows()[-1].split()[0] == "not_qualified",
                  "the host left Game Over with the guest")
            marker = len(host.rows())
            host.click(320, 455, "main_menu")
            check(all(r.split()[0] != "network_notice" for r in host.rows()[marker:] if r.split()),
                  "the host saw a departure notice")
            for w in (guest, host):
                w.until(lambda: observations(w)[-1]["sockets"] == 0, "closed sockets", 15)
            break
        for w in active[::-1]:
            w.click(315, 387, "overall_rating")
            w.shot(f"rating-{number}")
            if race.outcome == "promotion":
                if w is leaving:
                    # Its session closed after the agreed settlement. The
                    # notice and Main stay local; the host was not told.
                    w.click(315, 387, "not_qualified")
                    elimination(w, f"eliminated-{number}")
                    w.click(320, 455, "main_menu")
                    check(observations(w)[-1]["sockets"] == 0, "sockets remain after elimination")
                    continue
                if promotion and row < w.seats and w is players[0]:
                    w.click(315, 387, "not_qualified")
                    elimination(w, f"eliminated-{number}")
                    w.click(320, 455, "new_league")
                else:
                    w.click(315, 387, "new_league")
                w.shot(f"promotion-{number}")
                w.click(320, 455, "championship_menu")
            elif race.outcome == "winner":
                w.click(315, 387)
            else:
                w.click(315, 387, "championship_menu")
        if leaving and number == 10:
            active.remove(leaving)
        if number == 80:
            for w, old, marker in zip(active, before_movie, start, strict=True):
                w.wait("main_menu", marker, 240)
                w.shot("returned")
                movie = w.out / "ending.log"
                check(movie.read_bytes() != old, "no Championship ending")
                actual.setdefault("endings", []).append(verify_ending(movie))
    check(len(rows) == (10 if host_out else 12 if promotion else 80) and
          all(next(reader, None) is None for reader in readers), "unexpected campaign length")
    if promotion and not host_out:
        exit_prompt(players[0], 604, 441)
        if not leaving:
            notice(players[1], 3)
    return rows


def live(players, args):
    """A1 and A2. Use live steering from every active keyboard layout."""
    import json
    from .lan_scenarios import pause, running, steer
    from .lan_pilot import a1_reference
    host, *guests = players
    humans = sum(w.seats for w in players)
    natural = humans == 2
    path = a1_reference(4) if natural else None
    options(players, [w.profile_id % 2 for w in players])
    ledgers = []
    for number in (1, 2):
        finish = natural and number == 1
        if finish:
            for w in players:
                (w.out / "path.json").write_text(json.dumps(path))
                w.send("drive", number)
        launch(players, again=number == 2)
        for w in players:
            running(w, number, 1200 if finish else 395)
            w.shot("driving")
        if not finish:
            steer(players, number)
            pause(guests[0], players, number)
            resume(host, guests, retire=True)
        ledgers.append(advance(players, number, timeout=300 if finish else 150))
        if finish:
            for w in players:
                w.send("release")
    exit_prompt(host, 604, 441)
    for w in guests:
        notice(w, 3)
    limits = "degraded" if args.degraded else "normal"
    races = verify([w.out / "race" for w in players], 2,
                   timed=limits if natural else None, opening=None if natural else limits)
    check_circuit(races, ledgers, natural=natural, budget=11500)
    for index, race in enumerate(races):
        check(race["course"] == index and race["mode"] == 0 and
              race["cpus"] == list(range(humans, 8)), "wrong Championship race")
    for place, row in enumerate(races[0]["awards"]):
        check(races[1]["slots"][row[0]] == place, "wrong A2 starting grid")
    return races
