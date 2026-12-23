"""Independent checks for complete MCRJ1..MCRJ3 native races. No simulation replay here.

MCRJ1 (LAN protocol 2) records one digital key mask per participant row in I
and W lines. MCRJ2 (protocol 3) records three integers per row: wire flags
(actions in bits 0..4, retain in bit 7), steering and throttle in
[-1024, 1024]. Both are read into one value per row: an int mask or a tuple.
MCRJ3 (protocol 4) adds the mask of rows whose own command missed the window to
W. A peer may then offer commands ahead of a guess, or none for some windows.
"""
from dataclasses import dataclass, field
from hashlib import sha256
from itertools import zip_longest
import math
from pathlib import Path
import struct
import sys

from .lan_ticks import CAR

# Milliseconds except rate. Applied only to uninterrupted live runs. A pause
# may legitimately outlive every bound here. All runs require exact state.
LIMITS = dict(normal=dict(p95_ms=130, p99_wait_ms=100, max_wait_ms=750, tick_hz=110),
              degraded=dict(p95_ms=180, p99_wait_ms=180, max_wait_ms=1500, tick_hz=96))


def need(ok, error):
    if not ok:
        raise ValueError(error)


def quantile(series, n):
    return sorted(series)[math.ceil(len(series)*n/100)-1]


AXIS = 1024
RETAIN_MASK = 0x200
GUESS_TICKS = 240  # Session::horizon


def delivered(offered, used):
    """The command itself, plus shots from an earlier one that came late."""
    if isinstance(offered, int):
        return offered == used
    return used[1:] == offered[1:] and used[0] & offered[0] == offered[0]


def valid_command(command):
    """A protocol 2 mask or a protocol 3 (flags, steering, throttle) triple."""
    if isinstance(command, int):
        return 0 <= command <= 0x1ff or command == RETAIN_MASK
    flags, steering, throttle = command
    if flags & 0x80:
        return flags == 0x80 and steering == throttle == 0
    return 0 <= flags <= 0x1f and -AXIS <= steering <= AXIS and -AXIS <= throttle <= AXIS


def empty(command):
    return command == 0 if isinstance(command, int) else not any(command)


def retained(command):
    return command == RETAIN_MASK if isinstance(command, int) else command[0] == 0x80


def from_mask(mask):
    """lan::command_from_mask: digital keys at the axis endpoints."""
    if mask == RETAIN_MASK:
        return (0x80, 0, 0)
    key = lambda bit: AXIS if mask >> bit & 1 else 0
    return ((mask >> 4) & 0x1f, key(3) - key(2), key(0) - key(1))


def window_commands(line):
    """Commands of one journal W line (MCRJ2 or MCRJ3), one triple per row."""
    values = tuple(map(int, line.split()[1:]))
    version = 2 if len(values) == 28 else 3
    return list(grouped("W", values, version)[-8:])


def grouped(code, values, version):
    """Fold MCRJ2 command triples so every row holds one command."""
    if version < 2 or code not in ("I", "W"):
        return values
    head = 2 if code == "I" else 4 if version < 3 else 5
    rows = values[head:]
    need(len(rows) == 24, f"bad {code} command width")
    return values[:head] + tuple(tuple(rows[i:i+3]) for i in range(0, 24, 3))


def rounds(path):
    current = None
    version = 1
    with path.open("rb") as stream:
        for line in stream:
            parts = line.split()
            need(line.endswith(b"\n") and parts, "truncated record")
            code = parts[0].decode("ascii")
            values = tuple(map(int, parts[1:]))
            if code in ("MCRJ1", "MCRJ2", "MCRJ3"):
                need(current is None and len(values) == 10, "missing previous receipt or bad header")
                version = int(code[-1])
                current = Journal(values, version)
            else:
                values = grouped(code, values, version)
                need(current is not None, "missing header or duplicate receipt")
                current.append(code, values)
                if code == "L":
                    yield current
                    current = None
    need(current is None, "unsettled round")


@dataclass
class Journal:
    header: tuple
    version: int = 1
    substituted: dict = field(default_factory=dict)
    shared: list = field(default_factory=list)
    commands: dict = field(default_factory=dict)
    windows: dict = field(default_factory=dict)
    stamps: list = field(default_factory=list)
    pauses: list = field(default_factory=list)
    objectives: list = field(default_factory=list)
    arena_tick: int = -2
    awards: list = field(default_factory=list)
    accounts: list = field(default_factory=list)
    settled: list = field(default_factory=list)
    frames: int = 0
    count: int = 0
    contacts: int = 0
    pickups: int = 0
    cpu: set = field(default_factory=set)
    initial: list = field(default_factory=list)
    last: list = field(default_factory=list)
    ledger: int | None = None
    peaks: tuple = ()
    grid_tick: int = -2
    slots: tuple = ()
    extents: list = field(default_factory=list)
    origins: list = field(default_factory=list)

    @property
    def local(self):
        return [x for x in self.header[6:] if x != 255]

    def append(self, code, v):
        shape = dict(S=8, B=5, E=2, R=1, I=10, W=12 + (self.version >= 3), T=8, G=7, U=10, C=2+len(CAR), D=7, H=5, O=3, P=2, F=3, A=9, L=5, Y=29, Z=11)
        need(code in shape and len(v) == shape[code], f"bad {code} shape {len(v)}")
        tick = v[0]
        if code in ("Y", "Z"):
            setup = code == "Y"
            rows = self.accounts if setup else self.settled
            need(self.header[4] == 0 and tick == len(rows) < 8 and
                 (self.grid_tick == -2 if setup else self.frames and not self.awards),
                 "invalid Championship account order")
            rows.append(v)
            self.shared.append((code, *v))
        elif code == "I":
            if self.version < 3:
                need(tick == 4*len(self.commands) and tick <= len(self.stamps)+4,
                     "missing or excessive local input")
            need(tick % 4 == 0 and len(self.stamps) <= tick <= len(self.stamps)+GUESS_TICKS+4,
                 "input for a played or distant window")
            need(all(valid_command(c) and (i in self.local or empty(c))
                     for i, c in enumerate(v[2:])), "input on unowned seat")
            self.commands[tick] = v[1:]
        elif code == "W":
            filled = 0
            if self.version >= 3:
                filled = v[4]
                v = v[:4]+v[5:]
            self.substituted[tick] = filled
            need(tick == 4*len(self.windows) == len(self.stamps) and not filled & v[3],
                 "nonconsecutive window")
            self.windows[tick] = v[1:]
            for i in self.local:
                if v[3] & (1 << i):
                    need(empty(v[4+i]), f"retired input at {tick} for participant {i}")
                elif not filled & (1 << i):
                    need(tick in self.commands, "unoffered window")
                    need(delivered(self.commands[tick][i+1], v[4+i]),
                         f"crossed input at {tick} for participant {i}")
            self.shared.append((code, tick, *v[3:], *([filled] if self.version >= 3 else [])))
        elif code == "P":
            need(tick == len(self.stamps) and tick % 4 == 0, "pause outside command boundary")
            self.pauses.append(v)
        elif code == "F":
            need(not self.frames and tick == len(self.stamps) > 0 and v[1] > 0,
                 "incomplete race or double finish")
            self.frames = v[1]
        elif code == "L":
            need(tick == self.header[0] and v[1] == 4*len(self.windows) and self.frames,
                 "unverified receipt")
            need(self.count and len(self.awards) == self.count and
                 sorted(row[0] for row in self.awards) == list(range(self.count)), "wrong ledger")
            if self.header[4] == 0:
                need(len(self.accounts) == len(self.settled) == self.count == 8,
                     "missing Championship ledger")
            self.ledger, self.peaks = v[2], v[3:]
        elif code == "A":
            need(self.frames, "award before finish")
            self.awards.append(v)
        else:
            need(not self.frames, "state after finish")
            if code == "S":
                need(not self.slots and self.grid_tick == -2 and all(0 <= i < 8 for i in v),
                     "wrong starting slots")
                self.slots = v
            elif code == "B":
                need(self.grid_tick == -2 and v[0] == len(self.origins), "wrong spawn order")
                self.origins.append(v[1:])
            elif code == "E":
                need(self.grid_tick == -1 and v[0] == len(self.extents), "misplaced model extent")
                self.extents.append(struct.unpack("<f", struct.pack("<I", v[1]))[0])
            elif code == "G":
                need(tick == self.grid_tick+1, "gap in grid rows")
                if tick == 0:
                    self.initial = self.last
                    self.count = len(self.last)
                    need(1 <= self.count <= 8, "missing grid")
                    if self.header[4] >= 2:
                        need(self.arena_tick == -1 and self.objectives and
                             (self.objectives[0][1] == 255 or self.objectives[0][1] < self.count),
                             "missing setup or invalid initial carrier")
                self.last = []
                self.grid_tick = tick
                self.contacts += v[4]
                self.pickups += v[5]
            elif code == "U":
                need(self.header[4] in (2, 3, 4) and tick == self.grid_tick == self.arena_tick+1,
                     "missing, repeated or misplaced objective")
                self.arena_tick = tick
                need(v[4] == 255 or (0 <= v[4] < (self.count or 8) and
                                         self.header[4] != 2 and not v[6]),
                     "invalid carrier or duplicated flag")
                need(v[6] in (0, 1) and (self.header[4] != 2 or not any(v[6:])),
                     "invalid ground flag")
                if not self.objectives or v[4] != self.objectives[-1][1]:
                    self.objectives.append((tick, v[4]))
            elif code == "C":
                need(tick == self.grid_tick and v[1] == len(self.last), "wrong row order")
                self.last.append(v[2:])
            elif code == "D":
                self.cpu.add(v[1])
            elif code == "T":
                need(tick == self.grid_tick == len(self.stamps) and
                     len(self.last) == self.count and (tick//4)*4 in self.windows,
                     "missing tick, vehicle, or command")
                need(self.header[4] < 2 or tick == self.arena_tick, "missing objective state")
                self.stamps.append(v[-1])
                v = v[:-1]
            self.shared.append((code, *v))

    def grid(self):
        # MCR-14-SETUP. The vehicle origin trails the course slot by
        # +0x80c in the heading direction. Slot coordinates are float32.
        def double(value):
            return struct.unpack("<d", struct.pack("<Q", value))[0]

        if not self.slots and not self.extents and not self.origins:
            return []  # Historical MCRJ1 recordings predate slot checks.
        need(self.slots and len(self.extents) == len(self.origins) == self.count,
             "incomplete starting grid")
        result = []
        for row, extent in zip(self.origins, self.extents, strict=True):
            x, y, dx, dy = map(double, row)
            need(all(map(math.isfinite, (x, y, dx, dy, extent))) and extent > 0, "invalid spawn")
            result.append((x + extent*dx, y + extent*dy))
        need(len(set(result)) == self.count, "duplicate physical starting position")
        return result

    def metrics(self, bounds=None, *, opening=False):
        # A split-screen run includes two deliberate pauses. Time the
        # uninterrupted prefix, including all seats' live steering.
        stop = len(self.stamps)
        if opening:
            need(self.pauses and self.pauses[0][0] >= 580, "short live grid sample")
            stop = self.pauses[0][0]
        latency, waiting = [], []
        own = sum(1 << i for i in self.local)
        for tick, (used, wait, *_) in self.windows.items():
            if tick >= stop: break
            need(wait >= 0, "nonmonotonic wait")
            waiting.append(wait/1000)
            if self.substituted[tick] & own or tick not in self.commands:
                continue
            delay = used-self.commands[tick][0]
            need(delay >= 0, "nonmonotonic input time")
            latency.append(delay/1000)
        elapsed = self.stamps[stop-1]-self.stamps[0]
        need(elapsed > 0, "empty time sample")
        stats = dict(peer=self.header[1], seats=self.local, frames=self.frames,
                     sample_ticks=stop, tick_hz=round((stop-1)*1e6/elapsed, 2),
                     p50_ms=quantile(latency, 50), p95_ms=quantile(latency, 95),
                     max_ms=max(latency), p99_wait_ms=quantile(waiting, 99),
                     max_wait_ms=max(waiting), blocked_ms=round(sum(waiting), 3),
                     queue_windows=self.peaks[0], queue_messages=self.peaks[1],
                     filled_windows=sum(1 for t, m in self.substituted.items() if t < stop and m),
                     pauses=self.pauses)
        if bounds:
            need(opening or not self.pauses, "cannot time a paused replay")
            stats["limits"] = LIMITS[bounds]
            for key, value in LIMITS[bounds].items():
                need(stats[key] >= value if key == "tick_hz" else stats[key] <= value,
                     f"{bounds} limit failed for {key}: {stats}")
        return stats


def compare(journals, bounds=None, *, solo=False):
    """Peer agreement for one round. A solo round is a host whose guests
    left after their last seats failed to qualify (0x419d97)."""
    ref = journals[0]
    need((len(journals) == 1 if solo else len(journals) >= 2) and ref.header[1] == 1 and
         len({j.header[1] for j in journals}) == len(journals), "missing or duplicate peer")
    seats = [seat for j in journals for seat in j.local]
    need(sorted(seats + list(ref.cpu)) == list(range(ref.count)), "missing or crossed ownership")
    for other in journals[1:]:
        need(ref.header[2:6] == other.header[2:6] and ref.header[0] == other.header[0],
             "different setup or round")
        for index, (a, b) in enumerate(zip_longest(ref.shared, other.shared)):
            if a != b:
                raise ValueError(f"first difference at record {index}: {a} != {b}")
        need([p[0] for p in ref.pauses] == [p[0] for p in other.pauses], "different pause ticks")
        need(ref.awards == other.awards and ref.ledger == other.ledger, "different settlement")
    digest = sha256()
    for row in ref.shared:
        digest.update((" ".join(map(str, row))+"\n").encode())
    return dict(round=ref.header[0], seed=ref.header[2], course=ref.header[3], mode=ref.header[4],
                setup=ref.header[5], ticks=len(ref.stamps), digest=digest.hexdigest(),
                objectives=ref.objectives, contacts=ref.contacts, pickups=ref.pickups, cpus=sorted(ref.cpu),
                final=[dict(zip(CAR, row, strict=True)) for row in ref.last],
                start=[row[:2] for row in ref.initial], grid=ref.grid(), slots=ref.slots[:ref.count],
                accounts=ref.accounts, settled=ref.settled,
                awards=ref.awards, receipt=ref.ledger,
                peers=[journal.metrics(bounds) for journal in journals])


def verify(paths, count, *, timed=None, opening=None, first_check=None):
    rows = []
    for group in zip_longest(*(rounds(p) for p in paths)):
        need(None not in group, "missing peer round")
        current = compare(group, timed if not rows else None)
        if first_check and not rows:
            current.update(first_check(group[0]))
        if opening and not rows:
            current["opening"] = [j.metrics(opening, opening=True) for j in group]
        need(current["round"] == len(rows)+1, "nonconsecutive session")
        rows.append(current)
    need(len(rows) == count, f"expected {count} rounds, found {len(rows)}")
    return rows


def check_rematch(first, second):
    count = len(first["awards"])
    need(list(first["slots"]) == list(range(count)), "reordered initial grid")
    need(len(first["grid"]) == len(second["grid"]) == count and
         len(second["slots"]) == count, "missing grid evidence")
    for place, award in enumerate(first["awards"]):
        driver = award[0]
        need(second["slots"][driver] == place, f"participant {driver} assigned wrong place")
        if first["course"] == second["course"]:
            need(second["grid"][driver] == first["grid"][place],
                 f"participant {driver} did not inherit grid position {place}")


def check_versus(rows, ledgers, *, natural):
    check_circuit(rows, ledgers, natural=natural, budget=55000)


def check_circuit(rows, ledgers, *, natural, budget):
    """Recompute rewards from the final per-driver counters and compare both menus."""
    points = [0]*8
    balances = {}
    for r, humans in zip(rows, ledgers, strict=True):
        for place, award in enumerate(r["awards"]):
            driver, emblem = award[:2]
            car = r["final"][driver]
            accidents = car[f"victim{driver}"]
            kills = sum(car[f"victim{i}"] for i in range(8)) - accidents
            extras = 100*car["money"] + 150*kills + 500*car["lap_passes"]
            prize = 1600 - 200*place
            earned = (1000, 600, 400, 300, 200, 100, 0, 0)[place]
            points[driver] += earned
            expected = (kills, accidents, extras, prize, extras+prize, earned, points[driver])
            need(tuple(award[2:]) == expected,
                 f"wrong award in race {r['round']} for driver {driver}: {award} vs {expected}")
            if driver in r["cpus"]:
                continue
            need(car["place"] == place, "human award disagrees with finish order")
            if natural and r["round"] == 1:
                need(car["laps"] == (4 if r["mode"] == 0 else 1) and car["active"],
                     "missing natural human finish")
            d = humans[driver]
            balances.setdefault(driver, budget-(9800, 10000)[d[8]])
            balances[driver] += extras + prize
            need((d[3], d[6], d[7]) == (emblem, balances[driver], points[driver]),
                 f"wrong human account for driver {driver}")


def shared_records(path):
    """What every peer must record alike, also from a race that broke off."""
    race = 0
    with Path(path).open("rb") as stream:
        for line in stream:
            code, *v = line.decode("ascii").split()
            if not line.endswith(b"\n"):
                return  # the process ended while writing
            if code.startswith("MCRJ"):
                race = int(v[0])
                yield race, code, (*v[:1], *v[2:6])
            elif code == "W":
                yield race, code, (v[0], *v[3:])  # without time and wait
            elif code == "T":
                yield race, code, tuple(v[:-1])
            elif code not in ("I", "P", "F", "L"):
                yield race, code, tuple(v)


LANES = ("state", "cars", "route", "controllers", "objects", "contacts")


def first_difference(first, second):
    """None, or a description. Journals of unequal length agree so far."""
    ticks = 0
    for a, b in zip(shared_records(first), shared_records(second)):
        if a == b:
            ticks += a[1] == "T"
            continue
        (race, code, x), (_, other, y) = a, b
        where = f"race {race}, record {code} {x[0] if x else ''}, {ticks} equal ticks before"
        if code != other or len(x) != len(y):
            return f"{where}: {code} {' '.join(x)} != {other} {' '.join(y)}"
        fields = [i for i, (m, n) in enumerate(zip(x, y)) if m != n]
        names = {"C": ("tick", "row", *CAR), "T": ("tick", *LANES)}.get(code)
        return where + ": " + ", ".join(
            f"{names[i] if names and i < len(names) else f'field {i}'} {x[i]} != {y[i]}"
            for i in fields)
    return None


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: python3 -m analysis.qa_harness.lan_journal HOST_JOURNAL GUEST_JOURNAL")
    difference = first_difference(*sys.argv[1:])
    if difference:
        sys.exit("first difference: " + difference)
    counts = [sum(code == "T" for _, code, _ in shared_records(p)) for p in sys.argv[1:]]
    print(f"no difference in {min(counts)} common ticks (recorded: {counts[0]} and {counts[1]})")


if __name__ == "__main__":
    main()
