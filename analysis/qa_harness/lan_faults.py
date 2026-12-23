"""What each player sees while the other computer, or the link, misbehaves.

Reads the MCR_LAN_TIMING files of both peers (src/app/drive/lan_probe.hpp).
Times come from one monotonic clock, so an interruption on one computer can be
laid over the pictures of the other. Nothing here takes part in the race.
"""
from bisect import bisect_left
from dataclasses import dataclass, field
import json
import math
from pathlib import Path
import sys

KINDS = ("window", "slow", "input", "service", "network", "freeze")
# One of each kind, with room to recover. The race on A1 takes about 3900 ticks
# and both pilots are under way at tick 600.
SCHEDULE = ("window@700:1000,slow@1100:3000:120,input@1700:1500,service@2100:1000,"
            "network@2450:1000,freeze@2800:1000,freeze@3200:3000")
TICK_MS = 1000 / 120
# Limits for the player whose own computer is healthy. A guest may guess for two
# seconds; the 3 s freeze exceeds that on purpose and may stand still for the rest.
LIMITS = dict(picture_ms=250, still_ms=250, input_ms=200, recovery_ms=2500)


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


@dataclass
class Peer:
    pictures: list = field(default_factory=list)     # ms, shown, confirmed, published
    inputs: list = field(default_factory=list)       # ms, tick
    corrections: list = field(default_factory=list)  # ms, shown, confirmed, own, others
    faults: list = field(default_factory=list)       # ms, kind

    @classmethod
    def read(cls, path):
        peer = cls()
        for line in Path(path).read_text().splitlines():
            code, *values = line.split()
            values = [float(v) for v in values]
            values[0] /= 1000
            {"F": peer.pictures, "I": peer.inputs, "X": peer.corrections,
             "Q": peer.faults}[code].append(tuple(values))
        need(peer.pictures, "no pictures")
        return peer


def percentile(values, n):
    values = sorted(values)
    return values[max(0, math.ceil(len(values) * n / 100) - 1)] if values else 0.0


def section(peer, start, end, after):
    """One player's view between two times. `after` is the end of the fault."""
    first = max(0, bisect_left(peer.pictures, (start,))-1)  # the picture standing at the start
    pictures = [p for p in peer.pictures[first:] if p[0] < end]
    need(len(pictures) > 2, "no pictures in this section")
    gaps = [b[0]-a[0] for a, b in zip(pictures, pictures[1:])]
    still, since = 0.0, pictures[0]
    for p in pictures[1:]:
        if p[1] > since[1]:
            still = max(still, p[0]-since[0])
            since = p
    still = max(still, pictures[-1][0]-since[0])
    # A command answers once the race on the screen has passed its first tick.
    delays = []
    times = [p[0] for p in peer.pictures]
    for at, tick in peer.inputs:
        for p in peer.pictures[bisect_left(times, at):]:
            if p[1] > tick:
                # Belongs to the section in which it was answered.
                if start <= p[0] < end:
                    delays.append(p[0]-at)
                break
    settled = next((p[0] for p in pictures
                    if p[0] >= after and p[1] == p[2] and p[3]-p[2] <= 12), None)
    fixes = [x for x in peer.corrections if start <= x[0] < end]
    seconds = (pictures[-1][0]-pictures[0][0]) / 1000
    return dict(fps=round(len(gaps)/seconds, 1), picture_p99_ms=round(percentile(gaps, 99), 1),
                picture_max_ms=round(max(gaps), 1), still_ms=round(still, 1),
                ticks_per_s=round((pictures[-1][1]-pictures[0][1])/seconds, 1),
                input_p95_ms=round(percentile(delays, 95), 1),
                input_max_ms=round(max(delays, default=0), 1),
                guess_ticks=int(max(p[1]-p[2] for p in pictures)),
                corrections=len(fixes),
                moved_own=round(max((x[3] for x in fixes), default=0), 4),
                moved_others=round(max((x[4] for x in fixes), default=0), 4),
                recovery_ms=None if settled is None else round(max(0.0, settled-after), 1))


def parse(schedule):
    faults = []
    for item in filter(None, schedule.split(",")):
        kind, rest = item.split("@")
        faults.append((kind, *map(int, rest.split(":"))))
        need(kind in KINDS, f"unknown fault {kind}")
    return sorted(faults, key=lambda f: f[1])


def report(paths, schedules):
    """Sections by fault, one row per peer. The first is undisturbed."""
    peers = [Peer.read(p) for p in paths]
    marks = []
    for owner, (peer, schedule) in enumerate(zip(peers, schedules, strict=True)):
        faults = parse(schedule)
        need(len(faults) == len(peer.faults), "the race ended before the last fault")
        marks += [(at, owner, *fault) for (at, _), fault in zip(peer.faults, faults, strict=True)]
    marks.sort()
    last = min(p.pictures[-1][0] for p in peers)
    first = max(next(f[0] for f in p.pictures if f[1] >= 420) for p in peers)
    rows = [dict(fault="none", owner=None, length_ms=0, peers=[
        section(p, first, marks[0][0] if marks else last, first) for p in peers])]
    for i, (at, owner, kind, _, length, *value) in enumerate(marks):
        end = marks[i+1][0] if i+1 < len(marks) else last
        rows.append(dict(fault=kind, owner=owner+1, length_ms=length, value=value,
                         peers=[section(p, at, end, at+length) for p in peers]))
    return rows


def judge(rows):
    """The healthy computer's limits. Returns the violations."""
    problems = []
    for row in rows:
        for number, peer in enumerate(row["peers"], 1):
            if number == row["owner"]:
                continue
            guessable = 0 if row["fault"] in ("window", "slow", "input") else 2000
            # Past the guessing limit the race stands still, and an unchanged
            # scene is not drawn again.
            allowance = max(0, row["length_ms"] - guessable) if guessable else 0
            for key, bound in (("picture_max_ms", LIMITS["picture_ms"]+allowance),
                               ("still_ms", LIMITS["still_ms"]+allowance),
                               ("input_max_ms", LIMITS["input_ms"]+allowance),
                               ("recovery_ms", LIMITS["recovery_ms"])):
                if peer[key] is None or peer[key] > bound:
                    problems.append(f"{row['fault']} on {row['owner']}: peer {number} "
                                    f"{key} {peer[key]} > {bound}")
    return problems


def table(rows):
    keys = ("fps", "picture_max_ms", "still_ms", "ticks_per_s", "input_p95_ms", "input_max_ms",
            "guess_ticks", "moved_own", "moved_others", "recovery_ms")
    lines = ["| Fault | On | Seen by | " + " | ".join(keys) + " |",
             "| --- | --- | --- |" + " ---: |"*len(keys)]
    for row in rows:
        for number, peer in enumerate(row["peers"], 1):
            length = f" {row['length_ms']} ms" if row["length_ms"] else ""
            lines.append(f"| {row['fault']}{length} | {row['owner'] or '-'} | {number} | " +
                         " | ".join(str(peer[k]) for k in keys) + " |")
    return "\n".join(lines)


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    spec = json.loads((folder / "manifest.json").read_text())
    result = report([folder / f"peer{n}/timing" for n in (1, 2)], spec["faults"])
    print(table(result))
    print("\n".join(judge(result)) or "within limits")
