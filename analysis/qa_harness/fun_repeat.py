"""Exact comparison at the three Fun capture phases, retaining global slot order."""
from __future__ import annotations

import struct

from . import fun_grid_contact as contact, fun_shot_motion as motion
from .fun_capture import CAR, FORMATS, SCHEMA, digest, load_capture, require
from .state_oracle import Field, Sample, compare

# Only compare named data in the private snapshot. Never compare pointer bytes
# or stale inactive records. A slot ID is part of each live object's identity.
GLOBAL = ("phase", "game_tick", "countdown", "draws", "gameplay", "counter", "cosmetic", "polls")
SHOT_NAMES = motion.NAMES
OBJ_NAMES = ("slot", "x", "y", "z", "kind", "life", "owner")
RNG_NAMES = ("ordinal", "phase", "tick", "stream", "caller", "before", "counter", "after", "result")


def columns(names, kinds, source, offsets):
    return tuple(Field(name, name, f"{source}+{off:#x}" if off is not None else source, kind)
                 for name, kind, off in zip(names, kinds, offsets, strict=True))


POOLS = {
    "shots": columns(SHOT_NAMES, motion.KINDS, "shot", motion.OFFSETS),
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


def ordered_pools(checkpoints, draws, pool=None):
    """Decode each shot, active object and RNG record once per checkpoint."""
    last = 0
    for f in checkpoints:
        shots = [dict(zip(SHOT_NAMES, row, strict=True))
                 for row in motion.SHOT.iter_unpack(f.shots)]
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
        yield f, pools


def ordered_samples(checkpoints, draws, pool=None):
    for f, pools in ordered_pools(checkpoints, draws, pool):
        values = {key: getattr(f, key) for key in GLOBAL}
        for i in range(f.players):
            values[f"p{i}.request"] = f.masks[i]
            for kind, key, offset in CAR:
                values[f"p{i}.{key}"] = f.car(i, offset, FORMATS[kind])
        yield Sample(f.tick + f.phase - 2, values, pools)


def dense_samples(capture):
    """Compare input-only grid diagnostics at the same calls as native replay."""
    drivers = len(capture.plan["roster"])
    directory = capture.root / "qa-io"
    pairs = "fun_collision_calls.bin"
    outputs = capture.manifest["outputs"]
    require(pairs in outputs, "missing pair calls")
    observed = contact.reference((directory/pairs).read_bytes(), capture.plan["end"], drivers)
    records = contact.attach(samples(capture), observed)
    if any(f.shot_count for f in capture.checkpoints):
        require(motion.CHANNEL in outputs, "missing motion evidence")
    data = (directory/motion.CHANNEL).read_bytes() if motion.CHANNEL in outputs else b""
    steps = motion.original(data, capture.checkpoints, drivers, diagnostic=True)
    rows = (Sample(row.tick, row.values, row.pools | {"motion": calls})
            for row, calls in zip(records, steps, strict=True))
    yield from motion.observed_contacts(rows, capture) if capture.manifest["contact_probe"] else rows


def check(reference, repeat):
    a, b = load_capture(reference), load_capture(repeat)
    require(a.identity != b.identity and a.manifest["run"] != b.manifest["run"],
            "independent runner identities required")
    require(a.plan == b.plan, "different Fun capture protocols or inputs")
    drivers = len(a.plan["roster"])
    pools = POOLS
    project = samples
    if a.plan["class"] == "input-only":
        pools = pools | {"motion": motion.diagnostic_fields(drivers),
                         "contact": contact.fields(drivers), "events": contact.EVENTS}
        require(a.manifest["contact_probe"] is b.manifest["contact_probe"], "different contact protocols")
        if a.manifest["contact_probe"]:
            pools.update(motion.CONTACT_POOLS)
        project = dense_samples
    if a.plan["world"] == 10:
        from .fun_terrain import CHANNELS
        for channel in CHANNELS:
            require(a.manifest.get("face_trace") and b.manifest.get("face_trace") and
                    a.manifest["outputs"][channel] == b.manifest["outputs"][channel],
                    f"missing or different terrain diagnostics {channel}")
    report = compare(fields(drivers), project(a), project(b),
                     start=-2, expected=a.plan["end"] + 3, strict=True, pools=pools)
    report.update(schema=SCHEMA, mode="original-repeat", evidence_class=a.plan["class"],
                  run=a.identity, repeat_run=b.identity, plan_sha256=a.manifest["plan_sha256"],
                  manifest_sha256=digest(reference / "manifest.json"),
                  repeat_manifest_sha256=digest(repeat / "manifest.json"),
                  capture_seconds=b.manifest["seconds"], first_tick=-2, last_tick=a.plan["end"],
                  phases={"-2": "grid", "-1": "init", "0+": "post-update"},
                  world_pool_start=0, rng_records=len(a.draws))
    return report
