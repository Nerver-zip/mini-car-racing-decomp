"""Ordered motion and pair observations for unshielded drivers."""
from __future__ import annotations

import struct

from . import fun_capture as fc
from .state_oracle import Field, Sample

BODY = 0x418
ROW = 16 + 4*BODY
FLOATS = ("x", "y", "z", "vx", "vy", "vz", "yaw")
COLUMNS = (*FLOATS, "health", "cause", "damage_timer")
SOURCES = {name: (kind, offset) for kind, name, offset in fc.CAR}
PHASES = ("motion", "pairs")
EVENT_KEYS = ("phase", "sequence", "kind", "actor", "subject", "amount", "blocked")
EVENTS = tuple(Field(key, key, "coordinator transition", "u32") for key in EVENT_KEYS)


def fields(drivers):
    return tuple(Field(f"{phase}.p{i}.{key}", key, f"car+{offset:#x}", kind,
                       1e-6 if key in FLOATS else 0., f"vehicle[{i}]")
                 for phase in PHASES for i in range(drivers) for key in COLUMNS
                 for kind, offset in [SOURCES[key]])


FIELDS = fields(2)


def snapshot(data, index, body):
    base = index*ROW + 16 + body*BODY - fc.CAR_START
    return {key: struct.unpack_from("<"+fc.FORMATS[kind], data, base+off)[0]
            for key in COLUMNS for kind, off in [SOURCES[key]]}


def reference(data, end, drivers=2):
    # Each unordered pair runs once before the next ground pass. The first
    # set belongs to coordinator initialization. Older two-car probes can
    # include close pairs after the declared window, up to 1200 rows.
    pairs = [(i, j) for i in range(drivers) for j in range(i)]
    count = (end+2)*len(pairs)
    size, rest = divmod(len(data), ROW)
    fc.require(not rest and (size == count or drivers == 2 and count <= size <= 1200),
               "incomplete close-pair window")
    for step in range(end+2):
        tick = max(0, step-1)
        values, events, latest = {}, [], {}
        for ordinal, pair in enumerate(pairs):
            index = step * len(pairs) + ordinal
            fc.require(struct.unpack_from("<4I", data, index*ROW) == (tick, *pair, 0),
                       f"wrong pair header at {index}")
            if not step:
                continue
            for side, who in enumerate(pair):
                pre, post = snapshot(data, index, side), snapshot(data, index, side+2)
                if who not in latest:
                    values.update({f"motion.p{who}.{key}": v for key, v in pre.items()})
                else:
                    fc.require(latest[who] == pre, f"discontinuous pair chain at {tick}/P{who}")
                latest[who] = post
                # RVA 0xd9b0 updates the first victim then the second. At a
                # second hit in one tick the timer may already be 40.
                if all(pre[key] == post[key] for key in ("damage_timer", "health", "cause")):
                    continue
                actor = pair[1-side]
                amount = pre["health"] - post["health"]
                fc.require(post["damage_timer"] == 40 and post["cause"] == actor and amount >= 0,
                           "unrecognized pair damage transition")
                events.append(dict(phase=1, sequence=len(events), kind=1, actor=actor, subject=who,
                                   amount=amount, blocked=0))
        if step:
            for who, post in latest.items():
                values.update({f"pairs.p{who}.{key}": v for key, v in post.items()})
            yield Sample(tick, values, {"events": events})


def native(lines, end, drivers=2):
    rows = iter(lines)
    row = next(rows, None)
    for tick in range(end+1):
        values = {}
        for j, phase in enumerate(PHASES):
            for i in range(drivers):
                cols = (row or "").split(",")
                fc.require(len(cols) == 4+len(COLUMNS) and cols[:4] == ["P", str(tick), str(j), str(i)],
                           f"missing or unordered pair phase at {tick}/{phase}/P{i}")
                for key, raw in zip(COLUMNS, cols[4:], strict=True):
                    values[f"{phase}.p{i}.{key}"] = (float if key in FLOATS else int)(raw)
                row = next(rows, None)
        events = []
        while row and row.startswith("E,"):
            kind, update, *event = row.split(",")
            fc.require(int(update) == tick and len(events) < 128, f"misplaced grid event at {tick}")
            events.append(dict(zip(EVENT_KEYS, map(int, event), strict=True)))
            row = next(rows, None)
        yield Sample(tick, values, {"events": events})
    fc.require(row is None, "trailing pair data")


def attach(samples, contact):
    pairs = iter(contact)
    for row in samples:
        if row.tick < 0:
            # No motion or pair call exists at grid creation. Compare the
            # phase pools only on coordinator updates.
            phases, events = [], []
        else:
            pair = next(pairs, None)
            fc.require(pair is not None and pair.tick == row.tick, "missing pair update")
            phases, events = [pair.values], pair.pools["events"]
        yield Sample(row.tick, row.values, row.pools | {"contact": phases, "events": events})
    fc.require(next(pairs, None) is None, "trailing pair update")
