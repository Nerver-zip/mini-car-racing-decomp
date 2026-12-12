"""Ordered motion and pair observations for two unshielded cars in close range."""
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
FIELDS = tuple(Field(f"{phase}.p{i}.{key}", key, f"car+{offset:#x}", kind,
                     1e-6 if key in FLOATS else 0., f"vehicle[{i}]")
               for phase in PHASES for i in range(2) for key in COLUMNS
               for kind, offset in [SOURCES[key]])


def reference(data, end):
    # The first call belongs to coordinator initialization. The legacy probe
    # only records close pairs, up to 1200 rows. Never interpolate a gap.
    fc.require(len(data) % ROW == 0 and end+2 <= len(data)//ROW <= 1200,
               "incomplete close-pair window")
    for index in range(end+2):
        tick = max(0, index-1)
        fc.require(struct.unpack_from("<4I", data, index*ROW) == (tick, 1, 0, 0),
                   f"wrong pair header at {index}")
        if not index:
            continue
        values = {}
        for j, phase in enumerate(PHASES):
            for i in range(2):
                body = index*ROW + 16 + (2*j + 1-i)*BODY
                for key in COLUMNS:
                    kind, offset = SOURCES[key]
                    values[f"{phase}.p{i}.{key}"] = struct.unpack_from(
                        "<"+fc.FORMATS[kind], data, body+offset-fc.CAR_START)[0]
        yield Sample(tick, values, {"events": damage_requests(values)})


def damage_requests(values):
    # In these unprotected cases a reset is observable even for zero damage.
    # 0x40e3ad..0x40e3ca visits the first victim (this = P1), then P0.
    events = []
    for who in (1, 0):
        pre, post = f"motion.p{who}.", f"pairs.p{who}."
        if values[post+"damage_timer"] == values[pre+"damage_timer"]:
            continue
        actor = values[post+"cause"]
        amount = values[pre+"health"] - values[post+"health"]
        fc.require(values[post+"damage_timer"] == 40 and actor == 1-who and amount >= 0,
                   "unrecognized pair damage transition")
        events.append(dict(phase=1, sequence=len(events), kind=1, actor=actor, subject=who,
                           amount=amount, blocked=0))
    return events


def native(lines, end):
    rows = iter(lines)
    row = next(rows, None)
    for tick in range(end+1):
        values = {}
        for j, phase in enumerate(PHASES):
            for i in range(2):
                cols = (row or "").split(",")
                fc.require(len(cols) == 4+len(COLUMNS) and cols[:4] == ["P", str(tick), str(j), str(i)],
                           f"missing or unordered pair phase at {tick}/{phase}/P{i}")
                for key, raw in zip(COLUMNS, cols[4:], strict=True):
                    values[f"{phase}.p{i}.{key}"] = (float if key in FLOATS else int)(raw)
                row = next(rows, None)
        events = []
        while row and row.startswith("E,"):
            kind, update, *event = row.split(",")
            fc.require(int(update) == tick and len(events) < 8, f"misplaced grid event at {tick}")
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
