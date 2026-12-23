"""Drive LAN Fun matches from their menus and verify the human scoreboard."""

import json

from .lan_journal import verify
from .lan_scenarios import (advance, buy, check, discover, exit_prompt, expect, launch, notice,
                            observations, pause, ready, resume, start, steer)
from .lan_ticks import CAR


MODES = {"death": 2, "capture": 3, "keep": 4}
UNSCORED = "unscored live arena"


def equip_first(w, turn):
    if turn == 0:
        w.click(170, 441, "championship_garage")
        for level in range(1, 6):
            w.click(54, 402)
            expect(w, "championship_garage", credits=45200-750*level)
        w.shot("installed")
        w.click(599, 452, "championship_menu")


def options(players, args):
    host, *guests = players
    discover(host, guests)
    host.click(532, 412)
    for w in players:
        expect(w, "network_lobby", mode=2)
    ready(host, guests)
    host.click(441, 448, "fun_options")
    for w in players:
        expect(w, "fun_options", mode=2, cpus=0, money=0, minutes=0, limit=10)
    guests[0].click(292, 157)
    guests[0].click(241, 299)
    expect(guests[0], "fun_options", mode=2)
    mode = MODES[args.route]
    if mode != 2:
        host.click(292, 127 if mode == 3 else 157)
    if args.limit == "minutes":
        host.click(180, 224)
    host.click(431, 215)
    if args.equipment:
        host.click(497, 257)
    for w in players:
        expect(w, "fun_options", mode=mode, cpus=0, money=45 if args.equipment else 0,
               minutes=int(args.limit == "minutes"), limit=1)
        w.shot("options")
    host.click(241, 299, "vehicle_selector")
    budget = 55000 if args.equipment else 10000
    for w in players:
        expect(w, "vehicle_selector", credits=budget)
        install = equip_first if args.equipment and w.profile_id == 0 else None
        buy(w, w.profile_id, budget, after_purchase=install)
    start(host, guests)


def first_match(journal, minutes):
    """Check the actual scoring and runout timeline before trusting Results."""
    from .lan_ticks import CAR
    mode, count = journal.header[4], journal.count
    scores = [0]*count
    changes = []
    holder, counter, expiry = 255, None, None
    score, lock = CAR.index("score"), CAR.index("finish_lock")
    victim = CAR.index("victim0")
    rank, place = CAR.index("rank"), CAR.index("place")
    order = list(range(count))
    cap = 0 if minutes else (10 if mode == 4 else 1)
    for code, tick, *values in journal.shared:
        if code == "G":
            prior = scores.copy()
            ranks = [None]*count
            runout = 600 if expiry is None else 600-(tick-expiry)
            check(values[1] == runout, f"runout at {tick}")
        elif code == "U":
            _, remaining, limit, owner, clock, present, *_ = values
            expected = max(-1, 7200-max(0, tick-358)) if minutes else 0
            check((remaining, limit) == (expected, cap), f"limit at {tick}")
            check(mode == 2 or present + (owner != 255) == 1, f"lost flag at {tick}")
            if expiry is not None:
                check(owner == holder, f"late change of carrier at {tick}")
            keeper = None
            if mode == 4:
                if owner != 255 and owner != holder:
                    check(holder == 255, f"missing flag replacement at {tick}")
                    counter, keeper = 240, owner
                # The last periodic point can precede a drop on this tick.
                if tick >= 0 and expiry is None and (owner != 255 or holder != 255):
                    if not counter:
                        keeper, counter = holder, 240
                    else:
                        counter -= 1
                if owner != 255:
                    check(clock == counter, f"wrong Keep clock at {tick}")
            if tick == -1:
                holder = owner  # initialization has no T record
        elif code == "C":
            row, *car = values
            check(car[lock] == int(expiry is not None), f"lock for {row} at {tick}")
            ranks[row] = car[rank]
            expected_place = order.index(row) if expiry is not None else 0xffffffff
            check(car[place] == expected_place, f"wrong prior rank for {row} at {tick}")
            delta = car[score]-scores[row]
            if mode == 4:
                check(delta == int(row == keeper), f"wrong Keep award at {tick} for {row}")
            if delta:
                check(expiry is None and abs(delta) == 1, f"late or skipped score at {tick}")
                if mode == 2:
                    check(car[victim+row] if delta < 0 else
                          sum(car[victim:victim+count])-car[victim+row] >= car[score],
                          f"Deathmatch attribution at {tick}")
                elif mode == 3:
                    check(delta == 1 and row == holder and owner == 255,
                          f"capture by non-carrier at {tick}")
                else:
                    check(delta == 1 and (row == owner or (owner == 255 and row == holder)),
                          f"Keep point for non-carrier at {tick}")
                changes.append((tick, row, car[score]))
                scores[row] = car[score]
        elif code == "T":
            # The original exchanges strictly better pairs in previous
            # rank order, after eliminations but before flag awards.
            keys = scores if mode == 2 else prior
            for i in range(count):
                for j in range(i+1, count):
                    if keys[order[j]] > keys[order[i]]:
                        order[i], order[j] = order[j], order[i]
            check([ranks[i] for i in order] == list(range(count)), f"wrong rank at {tick}")
            holder = owner
            if expiry is None and (remaining < 0 or (cap and cap in scores)):
                expiry = tick
    check(expiry is not None and len(journal.stamps) == expiry+600, "missing runout")
    return dict(score_changes=changes, expiry=expiry)


def scoring(rows, ledgers, args):
    points = [0]*8
    for race, humans in zip(rows, ledgers, strict=True):
        mode = MODES[args.route]
        check(race["mode"] == mode and not race["cpus"] and len(race["final"]) == len(humans),
              "wrong arena type or participant count")
        table = race["final"]
        scores = [car["score"] for car in table]
        order = sorted(range(len(table)), key=lambda i: table[i]["rank"])
        check([scores[i] for i in order] == sorted(scores, reverse=True), "wrong final score order")
        for place, award in enumerate(race["awards"]):
            i, emblem = award[:2]
            car = table[i]
            check(i == order[place] and car["place"] == place and car["finish_lock"],
                  "results disagree with arena ranking")
            points[i] += scores[i]
            deaths = car[f"victim{i}"]
            kills = sum(car[f"victim{v}"] for v in range(8)) - deaths
            check(tuple(award[2:]) == (kills, deaths, 0, place+1, kills-deaths, scores[i], points[i]),
                  f"wrong result for arena participant {i}")
            d = humans[i]
            credits = (45200, 45000)[d[8]] if args.equipment else (200, 0)[d[8]]
            if args.equipment and i == args.alpha:
                credits -= 5*750
            check((d[3], d[6], d[7]) == (emblem, credits, points[i]),
                  f"wrong human arena account {i}")
        if race["round"] == 1:
            if args.case != "replay":
                check(max(scores) > 0, UNSCORED)
            if args.limit == "minutes":
                check(race["ticks"] == 8159, "minute ended on wrong tick")
            else:
                check(max(scores) == (10 if mode == 4 else 1), "wrong winning score")


def retire_carrier(players):
    host, *guests = players

    def current():
        path = host.out / "race"
        with path.open("rb") as src:
            src.seek(max(0, path.stat().st_size-8192))
            for line in reversed(src.read().splitlines(keepends=True)):
                if line.startswith(b"U ") and line.endswith(b"\n"):
                    tick, _, _, _, owner, *_ = map(int, line.split()[1:])
                    return (tick, owner) if tick >= 600 and owner != 255 else None
        return None

    _, index = host.until(current, "first flag acquisition", 46)
    for w in players:
        w.shot("carrier")
    info = observations(host)[-1]
    who = next(w for w in players if observations(w)[-1]["peer"] == info["rows"][index][1])
    pause(who, players, 1)
    check(current()[1] == index, "carrier changed before pause")
    who.click(120, 75+index*25)
    for w in players:
        w.until(lambda: observations(w)[-1]["rows"][index][5], "carrier retires", 5)
    resume(host, guests)
    return index


def scoreless(journal, minimum=12000):
    """Whether a match has run at full speed for long without any point."""
    tick, points = 0, {}
    for line in journal.read_bytes().split(b"\n")[:-1]:
        row = line.split()
        if row[0] == b"C":
            tick = int(row[1])
            points[row[2]] = int(row[3+CAR.index("score")])
    return tick >= minimum and not any(points.values())


def play(players, args):
    host, *guests = players
    replay = args.case == "replay"
    args.alpha = host.seats if args.swap else 0
    args.equipment = args.route == "death" and (not replay or args.limit == "score")
    options(players, args)
    if not replay:
        from .lan_objectives import course_graph
        for w in players:
            graph = w.out / "course.txt"
            if args.route != "death":
                tool = args.exe.resolve().parent / "mcr_course_graph"
                if not tool.is_file():
                    from .lan_windows import ROOT
                    tool = ROOT / "build/core/mcr_course_graph"
                course_graph(args.dat, tool, graph)
            path = dict(arena=args.route, leader=args.alpha, graph=str(graph))
            (w.out / "path.json").write_text(json.dumps(path))
            w.send("drive", 1)
    launch(host, guests, 1)
    retired = retire_carrier(players) if args.handoff else None
    try:
        ledgers = [advance(players, 1, fun=True)]
    except TimeoutError:
        # A match for a score goes on until somebody has it.
        if args.limit == "score" and scoreless(host.out / "race"):
            raise RuntimeError(UNSCORED) from None
        raise
    if not replay:
        for w in players:
            w.send("release")
        launch(host, guests, 2, 390)
        steer(players, 2)
        pause(guests[0], players, 2)
        resume(host, guests, retire=True)
        ledgers.append(advance(players, 2, fun=True))
    exit_prompt(host, 567, 448)
    for w in guests:
        notice(w, 3)
    policy = "degraded" if args.degraded else "normal"
    rows = verify([w.out / "race" for w in players], len(ledgers),
                  first_check=lambda j: first_match(j, args.limit == "minutes"),
                  timed=None if args.fast or args.handoff else policy,
                  opening=policy if args.handoff else None)
    if args.handoff:
        carriers = [row for _, row in rows[0]["objectives"]]
        check(carriers[:3] == [255, retired, 255] and len(carriers) > 3 and
              carriers[3] != retired and all(rows[0]["final"][i]["score"] > 0
                                              for i in (retired, carriers[3])),
              f"flag did not pass to another scorer: {carriers}")
    scoring(rows, ledgers, args)
    return rows
