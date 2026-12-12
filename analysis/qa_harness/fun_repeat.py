"""Exact comparison at the three Fun capture phases, retaining global slot order."""
from __future__ import annotations

import struct

from .fun_capture import CAR, FORMATS, SCHEMA, load_capture, require
from .state_oracle import Field, Sample, compare

# Only compare named data in the private snapshot. Never compare pointer bytes
# or stale inactive records. A slot ID is part of each live object's identity.
GLOBAL = ("phase", "game_tick", "countdown", "draws", "gameplay", "counter", "cosmetic", "polls")
SHOT_NAMES = ("x", "y", "z", "dx", "dy", "dz", "speed", "ground", "weapon", "owner", "layer", "mask", "life")
OBJ_NAMES = ("slot", "x", "y", "z", "kind", "life", "owner")
RNG_NAMES = ("ordinal", "phase", "tick", "stream", "caller", "before", "counter", "after", "result")


def columns(names, kinds, source, offsets):
    return tuple(Field(name, name, f"{source}+{off:#x}" if off is not None else source, kind)
                 for name, kind, off in zip(names, kinds, offsets, strict=True))


POOLS = {
    "shots": columns(SHOT_NAMES, ["f32"]*8 + ["i32", "u8", "i32", "u8", "i32"], "shot",
                     [*range(0, 32, 4), 40, 41, 43, 45, 46]),
    "objects": columns(OBJ_NAMES, ["u32", "f32", "f32", "f32", "i32", "i32", "u8"],
                       "object", [None, 0, 4, 8, 12, 16, 20]),
    "rng": columns(RNG_NAMES, ["u32"]*9, "rng record", range(0, 36, 4)),
}


def fields(n):
    race = tuple(Field(key, key, "Fun header", "u32", entity="race") for key in GLOBAL)
    return race + tuple(
        Field(f"p{i}.{key}", key, f"car+{offset:#x}" if offset else "input plan", kind,
              entity=f"vehicle[{i}]")
        for i in range(n) for kind, key, offset in (*CAR, ("u32", "request", 0)))


def samples(capture):
    yield from ordered_samples(capture.checkpoints, capture.draws, capture.pool)


def ordered_samples(checkpoints, draws, pool=None):
    last = 0
    for f in checkpoints:
        values = {key: getattr(f, key) for key in GLOBAL}
        for i in range(f.players):
            values[f"p{i}.request"] = f.masks[i]
            for kind, key, offset in CAR:
                values[f"p{i}.{key}"] = f.car(i, offset, FORMATS[kind])
        shots = [dict(zip(SHOT_NAMES, row, strict=True))
                 for row in struct.iter_unpack("<8f8xbBxbxBh", f.shots)]
        objects = []
        if pool is not None and f.phase == 2:
            for slot, row in enumerate(struct.iter_unpack("<fffh2xiB11x", pool(f.tick))):
                if row[4] >= 0:
                    objects.append(dict(zip(OBJ_NAMES, (slot, *row), strict=True)))
        rng = [dict(zip(RNG_NAMES, row, strict=True)) for row, _ in draws[last:f.draws]]
        last = f.draws
        pools = dict(shots=shots, rng=rng)
        if pool is not None:
            pools["objects"] = objects
        yield Sample(f.tick + f.phase - 2, values, pools)


def check(reference, repeat):
    a, b = load_capture(reference), load_capture(repeat)
    require(a.identity != b.identity and a.manifest["run"] != b.manifest["run"],
            "independent runner identities required")
    require(a.plan == b.plan, "different Fun capture protocols or inputs")
    report = compare(fields(len(a.plan["roster"])), samples(a), samples(b),
                     start=-2, expected=a.plan["end"] + 3, strict=True, pools=POOLS)
    report.update(schema=SCHEMA, mode="original-repeat", evidence_class=a.plan["class"],
                  run=a.identity, repeat_run=b.identity, plan_sha256=a.manifest["plan_sha256"],
                  phases={"-2": "grid", "-1": "init", "0+": "post-update"},
                  world_pool_start=0, rng_records=len(a.draws))
    return report
