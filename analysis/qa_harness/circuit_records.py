"""Portable readers for the private mcr.circuit-ledger.v1 observation."""

from collections import Counter, defaultdict
from hashlib import sha256
from itertools import zip_longest
import math
import struct

from . import fun_capture as fc
from . import race_commands
from .fun_capture import require
from .state_oracle import Field, Sample, compare

# Coordinator DWORDs followed by eight fixed-size semantic car projections.
HEADER = struct.Struct("<17I")
DRIVER = struct.Struct("<34i7d")
STRIDE = HEADER.size + 8 * DRIVER.size
OWNER_SIZE = 0x3700 - 0x3034
SNAPSHOT = struct.Struct(f"<4I{OWNER_SIZE}s")
PICKUP = struct.Struct("<8I")
RATING = struct.Struct("<I8B8i")
ROW = (
    ("rank", "coord+0x41018"), ("place", "coord+0x41038"),
    ("hp", "0x908"), ("active", "0x795"), ("source", "0xa0c"),
    ("laps", "0xac4"), ("wrong_way", "0xa18"), ("fun_score", "0xaf4"),
    ("lap_passes", "0x988"), ("resource", "0xb00"), ("flags", "coord+0x2af9c"),
    *((f"{name}.{field}", hex(address + 4*event))
      for name, event in (("money", 0), ("attack", 1), ("repair", 4))
      for field, address in (("count", 0x980), ("combo", 0x9a4), ("timer", 0x9c8))),
    *((f"victim{i}", hex(0xb38 + i*4)) for i in range(8)),
    ("checkpoint", "0xad4"), ("remaining", "0xacc"), ("segment", "0xaf8"),
    ("crossing", "0xad0"), ("finish_lock", "0xad3"), ("sound_rank", "0xb98"),
    ("x", "0x6f8"), ("y", "0x700"), ("z", "0x708"), ("vx", "0x738"),
    ("vy", "0x740"), ("vz", "0x748"), ("yaw", "0x770"),
)
# Same 1e-6 budget as circuit_launch for continuous binary64 measurements.
# Every discrete field and the object coordinate bits must match exactly.
FIELDS = tuple(Field(f"p{i}.{key}", key, offset, "i32" if j < 34 else "f64",
                     0 if j < 34 else 1e-6, f"vehicle[{i}]")
               for i in range(8) for j, (key, offset) in enumerate(ROW))
NAMES = tuple(field.name for field in FIELDS)
MOON_DRIVER = struct.Struct("<8i3d")
MOON_ROW = (
    ("contact", "0x7a5"), ("layer", "0x7b8"), ("face", "0xb60"), ("surface", "0x7c8"),
    ("recovery", "0x878"), ("push", "0xa54"), ("mass_bits", "0x8bc"), ("gravity_bits", "0x8c0"),
    ("ground_z", "0x7b0"), ("pitch", "0x780"), ("roll", "0x788"),
)
MOON_FIELDS = tuple(Field(f"p{i}.{key}", key, offset, "i32" if j < 8 else "f64",
                          0 if j < 8 else 1e-6, f"vehicle[{i}]")
                    for i in range(8) for j, (key, offset) in enumerate(MOON_ROW))
MOON_NAMES = tuple(field.name for field in MOON_FIELDS)
ACCOUNT = ("credits", "points", *(f"cumulative{i}" for i in range(8)), "profile", "slot",
           "model", "emblem", "armor", "special", "tires", "motor",
           *(f"{item}.{field}" for item in ("front0", "front1", "front2", "rear", "extra")
             for field in ("id", "level")))


def table_equal(label, reference, native, names=()):
    for i, (a, b) in enumerate(zip_longest(reference, native)):
        if a != b:
            if names and a is not None and b is not None and len(a) == len(b) == len(names):
                j = next(j for j, value in enumerate(a) if value != b[j])
                raise ValueError(f"{label} row {i} {names[j]} original {a[j]} native {b[j]}")
            raise ValueError(f"{label} row {i} original {a} native {b}")


def setup_tables(path):
    """Read sparse events separately so motion can be streamed at check time."""
    tables = defaultdict(list)
    with path.open("rb") as stream:
        for line in stream:
            if line.startswith((b"E,", b"M,")):
                continue
            tag, *fields = line.split(b",")
            require(tag in {b"A", b"B", b"W", b"I", b"C"}, "unexpected ledger output")
            tables[tag.decode("ascii")].append(tuple(map(int, fields)))
    return tables


_IND = {b"+ind": bytes.fromhex("7ff8000000000000"), b"-ind": bytes.fromhex("fff8000000000000")}


def barrier_values(values, labels, tick, driver, *, moon, native):
    """Split signed x87 indefinites from the finite numerical channel.

    Only a complete XY/VXY pattern or the subsequent positive height is
    supported. The caller must compare the exact (tick, driver, sign) lists.
    Raw native NaNs, other payloads and unrelated fields remain invalid.
    """
    indexes = (0,) if moon else (0, 1, 3, 4)
    observed = tuple(values[k] if native else struct.pack(">d", values[k]) for k in indexes)
    for sign in ((b"+ind",) if moon else (b"-ind", b"+ind")):
        pattern = (sign,) if moon else (sign, sign, b"+ind", b"+ind")
        if observed == (pattern if native else tuple(_IND[v] for v in pattern)):
            labels.append((tick, driver, sign.decode()))
            return [0.0 if k in indexes else float(v) for k, v in enumerate(values)]
    raise ValueError(f"invalid barrier projection at tick {tick}, driver {driver}")


def check_barriers(report, original, native):
    table_equal("signed barrier state", original, native, ("tick", "driver", "sign"))
    if original:
        report["barrier_states"] = dict(samples=len(original), signs=dict(Counter(v[2] for v in original)),
                                        first=original[0], last=original[-1])


def native_samples(path, ends, courses=None, *, moon=False, barriers=None):
    prefix, layout, names, split = (b"M,", MOON_ROW, MOON_NAMES, 12) if moon else (b"E,", ROW, NAMES, 38)
    with path.open("rb") as stream:
        rows = (line for line in stream if line.startswith(prefix))
        step = 0
        for course, end in zip(range(len(ends)) if courses is None else courses, ends, strict=True):
            for t in range(end+1):
                values = []
                for i in range(8):
                    row = next(rows, b"").split(b",")
                    require(len(row) == 4 + len(layout) and tuple(map(int, row[1:4])) == (course, t, i),
                            f"invalid native ledger row at {course}/{t}/{i}")
                    values.extend(map(int, row[4:split]))
                    if barriers is not None and row[split] in _IND:
                        values.extend(barrier_values(row[split:], barriers, step, i, moon=moon, native=True))
                    else:
                        values.extend(map(float, row[split:]))
                yield Sample(step, dict(zip(names, values, strict=True)))
                step += 1
        require(next(rows, None) is None, "extra native ledger rows")


def route_tables(io):
    """One immutable route table per launch, shared by all controllers."""
    routes = []
    with (io / "controller.bin").open("rb") as stream:
        initializing = False
        while raw := stream.read(race_commands.CONTROLLER.size):
            tag, _, _, tick, phase, state = race_commands.CONTROLLER.unpack(raw)
            require(tag == b"CPU1" and phase in (1, 2), "unexpected CPU route sample")
            base, _, count = struct.unpack_from("<3I", state, 0x154)
            if phase == 1 and not initializing:
                require(tick == 0, "late controller initialization")
                routes.append((base, count))
            initializing = phase == 1
            require(routes and routes[-1] == (base, count), "route changed during a race")
    return routes


def original_samples(data, routes, signature, *, barriers=None):
    for step in range(len(data)//STRIDE):
        row = bytearray(data[step*STRIDE:(step+1)*STRIDE])
        if routes:
            race = HEADER.unpack_from(row)[1]
            require(1 <= race <= len(routes), "missing route table")
            for car in range(8):
                offset = HEADER.size + car*DRIVER.size + 4*30
                pointer, = struct.unpack_from("<I", row, offset)
                index = race_commands.route_index(pointer, *routes[race-1])
                struct.pack_into("<i", row, offset, index)
        signature.update(row)
        values = []
        for car in range(8):
            driver = DRIVER.unpack_from(row, HEADER.size + car*DRIVER.size)
            if barriers is not None and math.isnan(driver[34]):
                values.extend(driver[:34])
                values.extend(barrier_values(driver[34:], barriers, step, car, moon=False, native=False))
            else:
                values.extend(driver)
        yield Sample(step, dict(zip(NAMES, values, strict=True)))


def read_race(data, race, course, humans, masks, *, runout=True):
    require(len(data) == STRIDE * len(masks), f"incomplete ledger for race {race}")
    frames = []
    for tick, keys in enumerate(masks):
        row = HEADER.unpack_from(data, tick * STRIDE)
        require(row[:6] == (0x31474c43, race, tick, tick, course, humans)
                and row[8:11] == tuple(keys), f"ledger checkpoint or keys at {race}/{tick}")
        require(row[7] == (min(600, len(masks)-tick) if runout else 600),
                f"runout timer {row[7]} at {race}/{tick}")
        require(row[6] == sum(DRIVER.unpack_from(
            data, tick*STRIDE + HEADER.size + i*DRIVER.size)[1] >= 0 for i in range(8)),
            f"inconsistent finish count at {race}/{tick}")
        frames.append(fc.Frame(2, tick, tick, 0, course, row[11], 8, 0, row[12],
                               row[14], row[15], row[16], row[13], row[8:11], (), b""))
    return frames


def read_ledger(io, ends, humans, masks):
    data = memoryview((io / "circuit_ledger.bin").read_bytes())
    cut = (ends[0]+1)*STRIDE
    return data, [read_race(data[:cut], 1, 0, humans, masks),
                  read_race(data[cut:], 2, 1, humans, masks[:ends[1]+1], runout=False)]


def compare_ledger(data, path, ends, courses=None, *, io=None):
    routes = route_tables(io) if io else None
    require(io is None or len(routes) == len(ends), "wrong number of controller launches")
    signature = sha256()
    original, native = [], []
    report = compare(FIELDS, original_samples(data, routes, signature, barriers=original),
                     native_samples(path, ends, courses, barriers=native),
                     expected=sum(t+1 for t in ends), strict=False)
    check_barriers(report, original, native)
    report["semantic_sha256"] = signature.hexdigest()
    report["second_start"] = ends[0]+1
    return report


def snapshots(io, selector, humans, launches=None, *, terminal=False):
    if launches is None:
        launches = [(0, 0, humans), (0, 1, humans)]
    raw = (io / "circuit_settlement.bin").read_bytes()
    expected = [(race, phase) for race in range(1, len(launches)+1)
                for phase in ((2, 0, 1) if terminal or race < len(launches) else (2,))]
    require(len(raw) == len(expected) * SNAPSHOT.size, "incomplete or duplicate settlement")
    result = []
    for (race, phase), row in zip(expected, SNAPSHOT.iter_unpack(raw), strict=True):
        require(row[:4] == (0x31534c43, race, phase, OWNER_SIZE), "misordered settlement")
        owner = row[-1]
        mode = struct.unpack_from("<10i", owner)
        league, index, count = launches[race-1]
        require(mode[0] == selector and mode[6:8] == (count, 8-count)
                and mode[8:10] == (league, index), f"wrong selector state {mode} at {race}/{phase}")
        result.append(owner)
    return result


def words(owner, offset, n=8):
    return struct.unpack_from(f"<{n}i", owner, offset-0x3034)


def accounts(owner):
    slots = words(owner, 0x337c)
    for i in range(8):
        participant = 0x33a0 + 0x6c*i
        yield (*words(owner, participant+0x4c, 2), *words(owner, 0x315c + i*32),
               words(owner, participant+8, 1)[0], slots[i], *words(owner, participant+12, 16))


def compare_panels(owner, table, groups, data, end, rating_row, number, flags):
    order = words(owner, 0x335c)
    require(sorted(order) == list(range(8)), "invalid place map")
    awards = [words(owner, 0x305c + i*32) for i in range(8)]
    matrix = [words(owner, 0x325c + i*32) for i in range(8)]
    table_equal("ordered result fields", [(i, *awards[i]) for i in order], table)
    results = []
    for i in order:
        car = DRIVER.unpack_from(data, end*STRIDE + HEADER.size + i*DRIVER.size)
        expected = tuple(-x if i == j else x for j, x in enumerate(car[20:28]))
        require(matrix[i] == expected, f"destruction matrix changed for {i}")
        row = awards[i]
        results.append((i, row[0]+row[1], -matrix[i][i], sum(row[4:7]), row[7], sum(row[4:]), row[3]))
    table_equal("Results", results, groups["R"])
    race, *rating = rating_row
    require(race == number and rating[:8] == flags,
            f"unexpected rating markers {rating[:8]} at race {number}")
    rows = list(accounts(owner))
    require(sorted(rating[8:]) == list(range(8)), "invalid rating order")
    rating = [(i, rows[i][1]) for i in rating[8:]]
    table_equal("Overall Rating", rating, groups["P"])
    return results, rating


def compare_accounts(label, phase, original, rows):
    require([r[:2] for r in rows] == [(phase, i) for i in range(8)], "wrong account order")
    table_equal(label, original, [r[2:] for r in rows], ACCOUNT)


def compare_settlement(io, tables, groups, owners, data, end, humans):
    before, unsettled, after, following = [list(accounts(owner)) for owner in owners]
    table_equal("race account changed before settlement", before, unsettled, ACCOUNT)
    require(len(tables["B"]) == 24, "missing account or extra settlement")
    for phase, original in enumerate((before, after, following)):
        compare_accounts(("launch", "settled", "shop")[phase], phase, original,
                         tables["B"][8*phase:8*(phase+1)])
    rating_row = RATING.unpack((io / "circuit_rating.bin").read_bytes())
    results, rating = compare_panels(owners[2], tables["A"], groups, data, end, rating_row, 1, [0]*8)
    garages = [(following[i][0], following[i][1], 1 + sum(
        points > following[i][1] for _, points in rating), 1) for i in range(humans)]
    table_equal("next garage", garages, groups["G"])
    return dict(ordered_results=results, rating=rating, garages=garages,
                credits=[[row[0] for row in ledger] for ledger in (before, after, following)],
                purchases=[i for i in range(humans, 8) if after[i][12:] != following[i][12:]],
                next_slots=[row[11] for row in following], account_fields=3*8*len(ACCOUNT))


def pickup_recipients(events, data, ends):
    """Link released slots to per-driver increments without guessing tie order."""
    live = {}
    released = defaultdict(list)
    starts = []
    offset = 0
    for end in ends:
        starts.append(offset)
        offset += (end + 1) * STRIDE
    require(len(data) == offset, "wrong pickup ledger length")
    for race, tick, slot, kind, *_ in events:
        require(1 <= race <= len(ends) and tick <= ends[race-1], "pickup outside race")
        key = (race, slot)
        if kind:
            require(kind in (5, 9), "unexpected circuit pickup")
            live[key] = kind
        else:
            require(key in live, f"unknown pickup slot {slot}")
            released[race, tick, live.pop(key)].append(slot)
    groups = [[] for _ in ends]
    for (race, tick, kind), slots in released.items():
        name = "money" if kind == 5 else "repair"
        offset = starts[race-1] + tick * STRIDE + HEADER.size + 4 * NAMES.index(f"p0.{name}.count")
        recipients = []
        for driver in range(8):
            pos = offset + driver * DRIVER.size
            before = struct.unpack_from("<i", data, pos-STRIDE)[0] if tick else 0
            delta = struct.unpack_from("<i", data, pos)[0] - before
            require(0 <= delta <= len(slots), f"invalid {name} change at {race}/{tick}")
            recipients.extend([driver] * delta)
        require(len(recipients) == len(slots), f"unattributed {name} release at {race}/{tick}")
        # Two same-kind releases on one tick identify the sets of slots
        # and recipients. Their individual assignment is not observable here.
        groups[race-1].append(dict(tick=tick, kind=name, slots=slots, recipients=recipients))
    return groups


def compare_pickups(io, tables, data, ends):
    events = list(PICKUP.iter_unpack((io / "circuit_pickups.bin").read_bytes()))
    table_equal("pickup slots", events, tables["W"])
    counts = Counter((race, kind) for race, _, _, kind, *_ in events)
    return [dict(money=counts[race, 5], repair=counts[race, 9],
                 releases=counts[race, 0], collections=groups)
            for race, groups in enumerate(pickup_recipients(events, data, ends), 1)]
