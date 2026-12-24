"""Drive production native games over private loopback or a virtual LAN."""

import argparse
from contextlib import ExitStack
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from .lan_network import isolated
from .lan_scenarios import (NAMES, check, circuit, configure, lobby, observations, offline,
                            profile, shop)
from .lan_windows import OUTPUT, ROOT, Window, ui


def source_digest():
    """Identify a development build's inputs even between milestone commits."""
    paths = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--",
         "CMakeLists.txt", "CMakePresets.json", "cmake", "include", "src"],
        cwd=ROOT).split(b"\0")
    digest = sha256()
    for path in sorted(filter(None, paths)):
        file = ROOT / os.fsdecode(path)
        if file.is_file():
            digest.update(path + b"\0" + sha256(file.read_bytes()).digest())
    return digest.hexdigest()


def run(args, endpoints):
    configure(args.scenario)
    out = OUTPUT / (datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")+"-"+args.case)
    out.mkdir(parents=True)
    print(out, flush=True)
    seats = [int(n) for n in args.seats]
    maximum = 9 if args.case == "admission" and args.seats == "441" else 8
    check(2 <= len(seats) <= 3 and min(seats)>0 and max(seats)<=4 and sum(seats)<=maximum,
          "expected two or three machines, one to four seats each, at most eight drivers")
    if args.case == "replay":
        from .lan_differential import plan
        check(args.reference and args.seats == "11" and not args.computers,
              "expected a paired reference and two drivers")
        args.route, args.seed, args.commands, args.swap, args.limit, args.pause_at = plan(args.reference)
    if args.case == "loss":
        args.pause_at = [760]*10
    if args.case in ("season", "promotion"):
        from .lan_campaign import season_plan
        season_plan(args)
    if args.network == "loopback":
        endpoints = endpoints[:1]*len(seats)
    elif args.swap:
        endpoints = endpoints[::-1]
    spec = dict(exe=str(args.exe.resolve()), dat=str(args.dat.resolve()),
                font8=str(args.font8.resolve()), seed=args.seed)
    meta = dict(schema="mcr.lan.application.v1", case=args.case, seats=seats, swap=args.swap,
                network=args.network, degraded=args.degraded, cpus=args.computers, seed=args.seed,
                offline=args.offline, screens=args.screens, fps=[args.host_fps, args.fps], fast=args.fast, tree=source_digest(),
                source=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                               text=True).strip(),
                sha256={k: ui.sha256_file(Path(v)) for k, v in spec.items() if k != "seed"})
    if args.guest_exe:
        meta["sha256"]["guest_exe"] = ui.sha256_file(args.guest_exe)
    if args.host_gamepad:
        meta["sha256"]["host_gamepad"] = ui.sha256_file(args.host_gamepad)
    def car_graphics(data, index):
        # MCR-17: MCR_QA_LAN_CAR_GRAPHICS="host,guest,..." sets profile dword 0
        # per peer; the setting is local and must not reach the session.
        levels = os.environ.get("MCR_QA_LAN_CAR_GRAPHICS")
        if not levels:
            return data
        data = bytearray(data)
        data[0:4] = int(levels.split(",")[index]).to_bytes(4, "little")
        return bytes(data)

    with ExitStack() as stack:
        def start_peer(index, *, replacement=False):
            count = seats[index]
            prefix, interface = endpoints[index]
            executable = args.guest_exe if index and args.guest_exe else args.exe
            swap_players = args.swap
            identity = 1-index if swap_players and index < 2 else index
            if args.case == "admission":
                identity = 0  # Identical profiles on different machines.
            folder = f"peer{index+1}" + ("-replacement" if replacement else "")
            delay = None
            if args.case == "recovery" and index == args.target and not replacement:
                delay = {"loading": "before_load", "settlement": "before_vote"}.get(args.at)
            w = Window(out / folder, prefix, dict(
                spec, delay=delay, exe=str(executable.resolve()), index=index, interface=interface, fast=args.fast,
                pause_at=getattr(args, "pause_at", None) if not index else None,
                ending=args.case == "season",
                timing=args.case == "faults",
                faults=(args.guest_faults if index else args.host_faults),
                inputs=args.commands[index] if args.case in ("replay", "season", "promotion") else "",
                gamepad=str(args.host_gamepad.resolve()) if args.host_gamepad and not index else "",
                analog=args.host_analog,
                statistics=args.statistics,
                fps=(args.fps if index else args.host_fps),
                screen=(args.screens.split(",")[index] if args.screens else None),
                wine=args.wine in ("both", "guest" if index else "host")),
                       car_graphics(profile(identity, count, offset=identity if swap_players else 0),
                                    index))
            w.name = NAMES[identity].split()[0]
            w.profile_id = identity
            stack.callback(w.close)
            w.seats = count
            return w

        check(len(endpoints) == len(seats), "network requires two machines")
        peers = [start_peer(i) for i in range(len(seats))]
        check(len({w.display for w in peers}) == len(peers), "shared display number")
        if args.case == "lobby":
            check(seats == [1, 1], "lobby fixture takes one seat per peer")
            lobby(*peers)
        elif args.case == "incompatible":
            from .lan_scenarios import incompatible
            check(args.guest_exe and args.seats == "11", "expected an incompatible guest build")
            incompatible(*peers)
        elif args.case == "release":
            from .lan_scenarios import release_mismatch
            check(args.guest_exe and args.seats == "11", "expected a guest of another release")
            release_mismatch(*peers)
        elif args.case == "admission":
            from .lan_scenarios import admission
            check(args.seats in ("441", "422"), "admission requires 441 or 422")
            admission(*peers)
        elif args.case == "recovery":
            from .lan_recovery import exercise
            meta["recovery"] = exercise(peers, args, start_peer)
        elif args.case == "championship":
            from .lan_campaign import live
            meta.update(route="championship", cpus=8-sum(seats))
            meta["races"] = live(peers, args)
        elif args.case in ("season", "promotion"):
            from .lan_campaign import season
            meta.update(route="championship", cpus=8-sum(seats), reference=ui.sha256_file(args.reference),
                        pause_at=getattr(args, "pause_at", []), host_out=args.host_out)
            meta["races"] = season(peers, args)
        elif args.case == "loss" or (args.case == "replay" and args.route in ("championship", "league")):
            from .lan_campaign import replay
            meta.update(route="championship", cpus=6, pause_at=args.pause_at)
            meta["races"] = replay(peers, args)
        elif args.case == "fun" or (args.case == "replay" and args.route != "finish"):
            from .lan_arena import play
            meta.update(route=args.route, limit=args.limit, handoff=args.handoff)
            meta["races"] = play(peers, args)
        elif args.case == "shop":
            shop(peers[0], peers[1:], args.computers)
        elif args.case == "faults":
            from .lan_scenarios import interrupted
            meta["faults"] = [args.host_faults, args.guest_faults]
            meta["races"], meta["sections"], meta["violations"] = interrupted(peers[0], peers[1], args)
        else:
            meta["races"] = circuit(peers[0], peers[1:], args)
        meta["transport"] = []
        for w in peers:
            rows = observations(w)
            meta["transport"].append({key: max(row[key] for row in rows)
                                      for key in ("sent", "received", "backlog", "sockets")})
            check(rows[-1]["sockets"] == 0, "live socket at teardown")
            if w.gamepad:
                w.check_lan_gamepad()
            if args.offline:
                offline(w)
        teardown = time.monotonic()
        for w in peers:
            w.quit()
            w.check_saves()
        if args.statistics:
            meta["statistics"] = [w.statistics() for w in peers]
            print(json.dumps(meta["statistics"]), flush=True)
        meta["quit_ms"] = round((time.monotonic() - teardown)*1000)
    check(meta["tree"] == source_digest(), "source changed during run")
    meta.update(status="PASS", traces={str(p.relative_to(out)): ui.sha256_file(p)
                for p in out.glob("peer*/*") if p.is_file() and p.suffix not in (".log", ".csv")
                or p.name in ("session.log", "ending.log")})
    (out / "manifest.json").write_text(json.dumps(meta, indent=2)+"\n")
    print("PASS", args.case, args.network, args.seats, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", type=Path, nargs="?",
                        default=ROOT / "analysis/qa_harness/scenarios/frontend-network.json")
    parser.add_argument("--exe", type=Path, default=ROOT / "build/release/mini-car-racing")
    parser.add_argument("--guest-exe", type=Path, help="use a second build on the clients")
    parser.add_argument("--host-gamepad", type=Path,
                        help="grid case: use the Linux virtual-gamepad.so for Enhanced host P1")
    parser.add_argument("--host-analog", choices=["on", "off"], default="on",
                        help="with --host-gamepad: the host player's analog steering and pedals")
    parser.add_argument("--wine", choices=["host", "guest", "both"],
                        help="these peers are Windows builds started through a Wine wrapper")
    parser.add_argument("--statistics", action="store_true",
                        help="run Enhanced and record what its Driver Statistics counted")
    parser.add_argument("--offline", action="store_true", help="play Time Trial after leaving")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path, default=ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    parser.add_argument("--network", choices=["loopback", "lan"], default="loopback")
    parser.add_argument("--degraded", action="store_true")
    parser.add_argument("--remote", metavar="SSH_HOST",
                        help="run one peer on this second computer, over the real network")
    parser.add_argument("--remote-peer", choices=["host", "guest"], default="guest")
    parser.add_argument("--cable", nargs=2, metavar=("HERE", "THERE"),
                        help="with --remote: a private LAN between these two addresses, see lan_cable.py")
    parser.add_argument("--swap", action="store_true")
    parser.add_argument("--screens", help="one WxH per peer, for example 1366x768,1600x1200: "
                        "the games then run borderless on screens of these sizes")
    parser.add_argument("--case", choices=["lobby", "admission", "incompatible", "release", "shop", "versus", "grid", "replay", "recovery", "fun", "season", "promotion", "championship", "loss", "faults"], default="lobby")
    parser.add_argument("--at", choices=["lobby", "garage", "loading", "race", "settlement"],
                        default="settlement")
    parser.add_argument("--actor", choices=["guest", "host"], default="guest")
    parser.add_argument("--host-faults", default="", help="faults case: see lan_probe.hpp, or 'all'")
    parser.add_argument("--guest-faults", default="", help="faults case: the same on the guest")
    parser.add_argument("--observe", action="store_true",
                        help="faults case: report limits that were exceeded without failing")
    parser.add_argument("--fault", choices=["leave", "kill", "hang", "kick"], default="leave")
    parser.add_argument("--route", choices=["death", "capture", "keep"], default="death")
    parser.add_argument("--handoff", action="store_true", help="retire the first Keep carrier")
    parser.add_argument("--limit", choices=["minutes", "score"], default="minutes")
    parser.add_argument("--seats", default="11")
    parser.add_argument("--host-out", action="store_true",
                        help="promotion 1+1 in which the host's seat fails league A")
    parser.add_argument("--computers", type=int, default=0)
    parser.add_argument("--seed", type=int, default=10000)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--course", type=int, default=0)
    parser.add_argument("--fps", type=int, default=31, help="guest frame cap")
    parser.add_argument("--host-fps", type=int, default=60, help="host frame cap")
    parser.add_argument("--fast", action="store_true")
    args = parser.parse_args()
    if args.host_gamepad and (args.case != "grid" or args.wine in ("host", "both") or
                              not args.host_gamepad.is_file()):
        parser.error("--host-gamepad needs a built virtual-gamepad.so and a native Linux grid host")
    from .lan_faults import SCHEDULE
    args.host_faults = args.host_faults.replace("all", SCHEDULE)
    args.guest_faults = args.guest_faults.replace("all", SCHEDULE)
    if args.case == "faults" and (args.seats != "11" or args.fast):
        parser.error("faults needs two live drivers")
    args.target = int(args.actor == "guest")
    if args.case == "recovery":
        if len(args.seats) != 2 or args.computers:
            parser.error("recovery uses two machines and no CPUs")
        if args.fault == "kick" and (args.at not in ("lobby", "race") or not args.target):
            parser.error("kick targets a guest at the lobby or race panel")
    if args.handoff and (args.case, args.route, args.limit) != ("fun", "keep", "minutes"):
        parser.error("carrier handoff requires a live timed Keep match")
    if args.case in ("fun", "replay") and (args.computers or args.course):
        parser.error("this scenario uses the opening course with no computers")
    if args.case in ("season", "promotion"):
        layouts = ("11", "21") if args.case == "promotion" else ("11",)
        if args.seats not in layouts or args.computers or args.course or args.swap:
            parser.error(f"the {args.case} pilot takes seats {layouts} in participant order")
    if args.host_out and (args.case != "promotion" or args.seats != "11"):
        parser.error("--host-out is a 1+1 promotion")
    if args.case in ("championship", "loss"):
        if args.computers or args.course or (args.case == "loss" and args.seats != "11"):
            parser.error("Championship starts on A1 with automatic CPU fill and loss takes seats 11")
    if not all(1 <= rate <= 1000 for rate in (args.fps, args.host_fps)):
        parser.error("frame caps must be between 1 and 1000")
    if args.fast and args.case in ("versus", "fun", "championship"):
        parser.error("live drivers require the real clock")
    if args.remote:
        from . import lan_remote
        if args.degraded or args.swap or args.wine or args.host_gamepad or len(args.seats) != 2:
            parser.error("--remote takes two plain peers")
        lan_remote.install(args.remote, args.exe, args.dat, args.font8)
        args.network = "computers"
        here, there = [], []
        if args.cable:
            cable = [sys.executable, "-m", "analysis.qa_harness.lan_cable"]
            here = [*cable, "192.0.2.1/30", *args.cable]
            there = [*cable, "192.0.2.2/30", *reversed(args.cable)]
        endpoints = [(here, ""), ([*lan_remote.prefix(args.remote), *there], "")]
        run(args, endpoints[::-1] if args.remote_peer == "host" else endpoints)
        return
    with isolated("analysis.qa_harness.lan_application", args.network, args.degraded) as endpoints:
        run(args, endpoints)


if __name__ == "__main__":
    main()
