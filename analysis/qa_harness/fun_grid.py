"""Closed-loop Deathmatch from DAT slots, garage selections and independent commands."""
from __future__ import annotations

import hashlib
import subprocess

from . import fun_capture as fc, fun_grid_contact as contact, fun_repeat
from .drive_oracle import verify_dat
from .state_oracle import Field, Sample, compare

SCHEMA = "mcr.fun-grid.v2"
COLUMNS = tuple("""
x y z vx vy vz speed yaw forward_x forward_y pitch roll steer_target throttle_target steer throttle
grip grounded layer face surface active health health_limit cause damage_timer score respawn glue
recovery booster emp_mask emp0 emp1 emp2 emp3 emp4 emp5 front0_ammo front1_ammo front2_ammo
rear_ammo extra_ammo protection low_health
""".split())
# Same absolute budget as the prepared pose comparison. Sampled controls are exact.
BOUNDED = frozenset("x y z vx vy vz speed yaw forward_x forward_y pitch roll".split())
SOURCES = {name: (kind, offset) for kind, name, offset in fc.CAR}


def fields(drivers):
    return tuple(Field(f"p{i}.{key}", key, f"car+{offset:#x}", kind,
                       1e-6 if key in BOUNDED else 0., f"vehicle[{i}]")
                 for i in range(drivers) for key in COLUMNS
                 for kind, offset in [SOURCES[key]])


def commands(plan):
    fc.require(plan["class"] == "input-only" and not plan["setup"], "grid requires input-only data")
    drivers = len(plan["roster"])
    lines = [f"{plan['world']} {drivers} {plan['end']} {plan['seed']}"]
    for model, purchase in plan["roster"]:
        front, rear, special = fc.loadout(purchase)
        lines.append(f"{model} {front} {rear} {special}")
    lines.extend(" ".join(map(str, row[:drivers])) for row in fc.masks(plan))
    return "\n".join(lines) + "\n"


def reference(frames):
    for tick, frame in enumerate(frames, -2):
        yield Sample(tick, {f"p{i}.{key}": frame.car(i, offset, fc.FORMATS[kind])
                            for i in range(frame.players) for key in COLUMNS
                            for kind, offset in [SOURCES[key]]})


def native_rows(output, drivers, end):
    rows = iter(output.splitlines())
    for tick in range(-2, end + 1):
        values = {}
        for i in range(drivers):
            columns = next(rows, "").split(",")
            fc.require(columns[:2] == [str(tick), str(i)] and len(columns) == 2 + len(COLUMNS),
                       f"invalid grid row at {tick}/{i}")
            for key, raw in zip(COLUMNS, columns[2:], strict=True):
                cast = float if SOURCES[key][0].startswith("f") else int
                values[f"p{i}.{key}"] = cast(raw)
        yield Sample(tick, values)
    fc.require(next(rows, None) is None, "trailing grid rows")


GAME = (Field("gameplay", "word", "0x46f1ec", "u32", entity="race"),
        Field("counter", "counter", "0x46f1f0", "u32", entity="race"),
        Field("cosmetic", "word", "0x470c4c", "u32", entity="race"))
POOLS = {key: fun_repeat.POOLS[key] for key in ("objects", "rng")}
INITIAL = (0x421b78, 0x421b99, 0x421bb6, 0x421bd3)
REPLACEMENT = (0x422e56, 0x422e77, 0x422e94, 0x422eb1)
COSMETIC = (0x40f839, 0x409b50, 0x439919, 0x439962, 0x40b770,
            0x41048e, 0x4104c5, 0x4104dc, 0x4104f9, 0x410583, 0x4105a5, 0x4105c7)


def reference_world(capture):
    for row in fun_repeat.samples(capture):
        # The seed argument is part of the plan. Compare all consumers in
        # recorded order, retaining the original one-based draw ordinal.
        draws = [e for e in row.pools["rng"] if e["stream"] != 0]
        yield Sample(row.tick, {k: row.values[k] for k in ("gameplay", "counter", "cosmetic")},
                     dict(objects=row.pools["objects"], rng=draws))


def native_world(lines, end):
    rows = iter(lines)
    draws = []
    totals = {"R": 0, "C": 0}
    tick = -2
    for line in rows:
        head, *cols = line.split(",")
        if head in totals:
            update, ordinal, tag, before, result, after = map(int, cols)
            game = head == "R"
            table = (INITIAL if tick == -2 else REPLACEMENT) if game else COSMETIC
            fc.require(update == tick and ordinal == totals[head] and 0 <= tag < len(table),
                       "misplaced draw or unknown consumer")
            totals[head] += 1
            draws.append(dict(ordinal=sum(totals.values()), phase=0 if tick == -2 else 2,
                              tick=max(0, tick), stream=1 if game else 2, caller=table[tag],
                              before=before, counter=ordinal if game else 0, result=result, after=after))
        elif head == "I":
            fc.require(tick == -2, "duplicate world setup")
            gameplay, counter, cosmetic = map(int, cols)
            values = dict(gameplay=gameplay, counter=counter, cosmetic=cosmetic)
            yield Sample(-2, values, dict(objects=[], rng=draws))
            yield Sample(-1, values, dict(objects=[], rng=[]))
            tick, draws = 0, []
        elif head == "G":
            update, gameplay, counter, cosmetic, count = map(int, cols)
            fc.require(0 <= tick <= end and update == tick and 0 <= count <= fc.OBJECTS,
                       f"wrong object count or update at {tick}")
            objects = []
            last = -1
            for _ in range(count):
                row = next(rows, "").split(",")
                fc.require(row[:2] == ["O", str(tick)] and len(row) == 9, f"incomplete objects at {tick}")
                slot = int(row[2])
                fc.require(last < slot < fc.OBJECTS, f"unordered object slot {slot} at {tick}")
                last = slot
                objects.append(dict(zip(fun_repeat.OBJ_NAMES, (slot, *map(float, row[3:6]),
                                                                *map(int, row[6:])), strict=True)))
            yield Sample(tick, dict(gameplay=gameplay, counter=counter, cosmetic=cosmetic),
                         dict(objects=objects, rng=draws))
            tick, draws = tick + 1, []
        else:
            raise ValueError("unknown world record")
    fc.require(tick == end + 1 and not draws, "incomplete or trailing world records")


def combined(cars, world):
    for a, b in zip(cars, world, strict=True):
        fc.require(a.tick == b.tick, "misaligned driver and world observations")
        yield Sample(a.tick, a.values | b.values, b.pools)


def export_rows(text, drivers, end):
    cars, world, phases = [], [], []
    for line in text.splitlines():
        if line.startswith(("P,", "E,")):
            phases.append(line)
        elif line.startswith(("C,", "R,", "I,", "G,", "O,")):
            world.append(line)
        else:
            cars.append(line)
    rows = combined(native_rows("\n".join(cars), drivers, end), native_world(world, end))
    return contact.attach(rows, contact.native(phases, end))


def transitions(rows, drivers, timeline):
    """Observe transitions in coordinator order on the unsaturated Deathmatch grid."""
    previous = None
    for row in rows:
        if row.tick >= 0:
            events = []

            def add(phase, kind, actor, subject, amount, blocked=0):
                events.append(dict(phase=phase, sequence=len(events), kind=kind,
                                   actor=actor, subject=subject, amount=amount, blocked=blocked))

            v, before = row.values, previous.values
            for i in range(drivers):
                if v[f"p{i}.active"] and not before[f"p{i}.active"]:
                    add(0, 3, i, i, v[f"p{i}.health"])
            for request in row.pools["events"]:
                add(1, 1, request["actor"], request["subject"], request["amount"])
            occupied = {o["slot"] for o in previous.pools["objects"]}
            for i in range(drivers):
                if v[f"p{i}.rear_ammo"] < before[f"p{i}.rear_ammo"]:
                    placed = sum(o["slot"] not in occupied and o["owner"] == i
                                 for o in row.pools["objects"])
                    add(2, 2, i, i, placed)
            for i in range(drivers):
                if not v[f"p{i}.active"] and before[f"p{i}.active"]:
                    actor = v[f"p{i}.cause"]
                    add(3, 4, actor if actor >= 0 else 255, i, int(actor >= 0))
            row.pools["events"] = events
            timeline.extend(dict(tick=row.tick, **event) for event in events)
        previous = row
        yield row


def verify_transitions(case, timeline, frames):
    if case.deployments:
        actual = tuple((e["tick"], e["actor"], e["amount"]) for e in timeline if e["kind"] == 2)
        fc.require(actual == tuple((t, i, 1) for t, i in case.deployments),
                   "missing or reordered two-driver deployments")
    if case.recovery:
        death, revive, victim, source = case.recovery
        changes = [(e["tick"], e["kind"], e["subject"], e["actor"])
                   for e in timeline if e["kind"] in (3, 4)]
        # The grid and initialization samples precede tick zero.
        fc.require(changes == [(death, 4, victim, source), (revive, 3, victim, victim)]
                   and frames[death+2].car(source, 0xaf4) == 1
                   and frames[revive+2].car(victim, 0x898, "f") == 1
                   and frames[revive+2].car(victim, 0x738, "d") > 0,
                   "missing credit or first renewed control")


def check(source, native, dat, case, *, strict=False):
    capture = fc.load_capture(source)
    plan = capture.plan
    case.verify(plan)
    verify_dat(dat)
    request = commands(plan)
    identity = fc.digest(native)
    process = subprocess.run([native.resolve(), dat.resolve()], input=request, text=True,
                             capture_output=True, timeout=90)
    fc.require(process.returncode == 0, f"grid producer failed: {process.stderr[-500:]}")
    fc.require(identity == fc.digest(native), "grid producer changed")
    drivers = len(plan["roster"])
    channel = "fun_collision_calls.bin"
    fc.require(drivers == 2 and channel in capture.manifest["outputs"] and
               all(fc.loadout(buy)[2] != 2 for _, buy in plan["roster"]),
               "close-pair diagnostics require two unshielded drivers and a verified call trace")
    fc.require(all(not f.shot_count for f in capture.checkpoints), "unexpected grid projectile")
    pairs = contact.reference((source/"qa-io"/channel).read_bytes(), plan["end"])
    attached = contact.attach(combined(reference(capture.checkpoints), reference_world(capture)), pairs)
    timeline = []
    original = transitions(attached, drivers, timeline)
    pools = POOLS | {"contact": contact.FIELDS, "events": contact.EVENTS}
    report = compare(fields(drivers) + GAME, original,
                     export_rows(process.stdout, drivers, plan["end"]), pools=pools,
                     expected=plan["end"] + 3, start=-2, strict=strict)
    verify_transitions(case, timeline, capture.checkpoints)
    report.update(schema=SCHEMA, transitions=timeline, game_draws=capture.checkpoints[-1].counter, object_slots=fc.OBJECTS,
                  pair_damage_requests=sum(event["kind"] == 1 for event in timeline),
                  cosmetic_draws=sum(row[3] == 2 for row, _ in capture.draws),
                  active_object_observations=report["statistics"].get("objects.slot", {}).get("samples", 0),
                  mode="native-grid", evidence_class=plan["class"], run=capture.identity,
                  capture_schema=fc.SCHEMA, manifest_sha256=fc.digest(source / "manifest.json"),
                  plan_sha256=capture.manifest["plan_sha256"], producer_sha256=identity,
                  commands_sha256=hashlib.sha256(request.encode()).hexdigest(),
                  export_sha256=hashlib.sha256(process.stdout.encode()).hexdigest(), drivers=drivers,
                  first_tick=-2, last_tick=plan["end"], phases={"-2": "grid", "-1": "init", "0+": "post-update"})
    return report
