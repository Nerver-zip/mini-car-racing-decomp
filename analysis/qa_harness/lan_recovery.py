"""Private application failures, survivor policy and immediate rehost."""
import time

from .lan_scenarios import (buy, check, discover, exit_prompt, expect, launch, notice,
                            observations, pause, ready, resume, start, versus)


def event(w, name, timeout=35):
    def find():
        return next((row for row in reversed(observations(w)) if row["event"] == name), None)
    return w.until(find, name, timeout)


def prepare(peers, args):
    host, guest = peers
    target, survivor = peers[args.target], peers[1-args.target]
    if args.at == "lobby":
        return discover(host, [guest])
    generation = versus(host, [guest], 0)
    for w in peers:
        buy(w, w.profile_id)
    if args.at == "garage":
        return generation
    start(host, [guest])
    if args.at == "loading":
        host.click(441, 448)
        event(target, "before_load")
        event(survivor, "loading")
        return generation
    launch(host, [guest], 1, 410)
    if args.at == "settlement":
        pause(guest, peers, 1)
        resume(host, [guest], retire=True)
        event(target, "before_vote")
        event(survivor, "settlement")
    elif args.fault in ("leave", "kick"):
        pause(target, peers, 1)
    return generation


def interrupt(peers, args):
    target = peers[args.target]
    if args.fault == "kill":
        target.kill()
    elif args.fault == "hang":
        target.send("freeze")
    elif args.fault == "kick":
        host = peers[0]
        x, y = (30, 112+34*host.seats) if args.at == "lobby" else (148, 75+25*host.seats)
        host.click(x, y, "exit_confirmation")
        host.click(231, 299)
        notice(target, 2)
    elif args.at in ("loading", "settlement"):
        # No menu while the driver is holding at the launch or vote barrier.
        target.window_close()
    else:
        x, y = {"lobby": (565, 448), "garage": (604, 441), "race": (455, 405)}[args.at]
        exit_prompt(target, x, y)


def has_receipt(w):
    path = w.out / "race"
    if not path.exists():
        return False
    with path.open("rb") as stream:
        return any(line.startswith((b"A ", b"L ")) for line in stream)


def survive(survivor, args):
    if args.actor == "host" or args.at in ("loading", "settlement"):
        # The host cannot commit a half-loaded game or a one-sided vote.
        reason = 5 if args.fault == "hang" else (
            3 if args.actor == "host" and args.fault == "leave" else 4)
        r = expect(survivor, "network_notice", reason=reason, sockets=0, timeout=60)
        notice(survivor, reason)
        return r
    if args.at == "lobby":
        r = expect(survivor, "network_lobby", drivers=survivor.seats, may_start=1)
        exit_prompt(survivor, 565, 448)
        return r
    screen = "network_race_panel" if args.at == "race" else "championship_menu"

    def lost():
        row = observations(survivor)[-1]
        if (row["screen"] == screen and row["event"] == "present" and
                all(d[5] for d in row["rows"][survivor.seats:])):
            return row
    r = survivor.until(lost, "dropped remote seats", 35)
    check(r["sockets"] == 0 and r["drivers"] == sum(map(int, args.seats)),
          "disconnected seat or stream still active")
    survivor.shot("dropped")
    if args.at == "race":
        # An interrupted live round can finish after confirmation. Every
        # departed row remains on the ledger under the Dropped caption.
        resume(survivor, [], retire=True)
        expect(survivor, "race_results", round=1)
        survivor.shot("solo_results")
        survivor.click(315, 387, "overall_rating")
        survivor.click(315, 387, "championship_menu")
        check(has_receipt(survivor), "resumed race failed to settle")
    exit_prompt(survivor, 604, 441)
    return r


def exercise(peers, args, start_peer):
    target, survivor = peers[args.target], peers[1-args.target]
    original = prepare(peers, args)
    started = time.monotonic_ns() // 1000000
    interrupt(peers, args)
    row = survive(survivor, args)
    elapsed = row["ms"] - started
    if args.fault == "hang":
        # Preserve the survivor's first decision before ending the process.
        minimum = 43000 if args.at == "loading" else 8500
        check(minimum <= elapsed <= minimum+12000, f"timeout outside bounds: {elapsed}ms")
        target.kill()
    check(not has_receipt(target), "departing machine applied results")
    if args.at != "race" or args.actor == "host":
        check(not has_receipt(survivor), "unexpected award after cancellation")
    target.check_saves()
    survivor.check_saves()
    if target.finished:
        peers[args.target] = target = start_peer(args.target, replacement=True)
    check(survivor.display != target.display, "reused survivor display")
    fresh = discover(survivor, [target])
    check(fresh and fresh != original, "stale generation on rehost")
    ready(survivor, [target])
    exit_prompt(survivor, 565, 448)
    notice(target, 3)
    return dict(phase=args.at, fault=args.fault, actor=args.actor, survivor=row,
                detection_ms=elapsed, generation=original, next_generation=fresh)
