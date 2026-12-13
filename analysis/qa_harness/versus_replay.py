"""Replay only P0 keys and recorded P1 driving decisions on course 0, Easy."""
from __future__ import annotations

from dataclasses import replace
import hashlib
import json
from pathlib import Path
import subprocess

from . import fun_capture as fc, fun_grid, fun_repeat, versus_capture
from .drive_oracle import verify_dat
from .state_oracle import Field, Sample, compare

SCHEMA = "mcr.versus-driving.v1"
KEYS = tuple("""
x y z vx vy vz speed yaw forward_x forward_y pitch roll steer_target throttle_target steer throttle
grip grounded layer face surface active health health_limit cause damage_timer laps checkpoint
crossed_start finish_lock race_ticks lap_ticks remaining dt_scale crossing_flag required recovery
""".split())
SOURCES = dict(fun_grid.SOURCES, lap_ticks=("i32", 0xadc), remaining=("i32", 0xacc),
               dt_scale=("f32", 0x8a4), crossing_flag=("u8", 0xad0), required=("i32", 0xad8))
FIELDS = tuple(Field(f"p{i}.{key}", key, f"car+{offset:#x}", kind,
                     1e-6 if key in fun_grid.BOUNDED else 0., f"vehicle[{i}]")
               for i in range(2) for key in KEYS for kind, offset in [SOURCES[key]])
OBSERVATION = tuple(replace(f, entity="vehicle[1]") for f in (
               Field("fresh", "refresh", "coord+0x16d4 mod 4", "u8"),
               Field("active", "active", "car+0x795", "u8"),
               Field("forward", "forward_x", "car+0x750", "f64", 1e-6),
               Field("progress", "checkpoint", "car+0xad4", "i32")))
COMMAND = (Field("steering", "steering", "controller+0x164", "f32", entity="vehicle[1]"),
           Field("throttle", "throttle", "controller+0x168", "f32", entity="vehicle[1]"))
EVENT = tuple(Field(name, name, "FUN_0040d9b0", "i32") for name in
              ("actor", "subject", "amount", "blocked"))


def original(frames):
    for t, frame in enumerate(frames, -2):
        values = {f"p{i}.{k}": frame.car(i, offset, fc.FORMATS[kind])
                  for i in range(2) for k in KEYS for kind, offset in [SOURCES[k]]}
        # On this two-car, unshielded run, every cross-driver damage clock
        # reset is visible. Victims are visited in this order at 0x40e3ca.
        events = []
        for i in (1, 0):
            if values[f"p{i}.damage_timer"] == 40 and values[f"p{i}.cause"] == 1-i:
                amount = frames[t+1].car(i, 0x908) - values[f"p{i}.health"]
                events.append(dict(actor=1-i, subject=i, amount=amount, blocked=0))
        yield Sample(t, values, {"damage": events})


def export(text, end):
    rows = iter(text.splitlines())
    observations, commands, states = [], [], []
    for t in range(-2, end+1):
        events = []
        if t >= -1:
            line = next(rows, "").split(",")
            fc.require(len(line) == 10 and line[:3] == ["D", str(t), "1"], f"missing P1 decision at {t}")
            observations.append(Sample(t, dict(fresh=int(line[3]), active=int(line[4]),
                                               forward=float(line[5]), progress=int(line[6]))))
            commands.append(Sample(t, dict(steering=float(line[7]), throttle=float(line[8]))))
            count = int(line[9])
            fc.require(0 <= count <= 2, f"bad pair count at {t}")
            for _ in range(count):
                line = next(rows, "").split(",")
                fc.require(line[:2] == ["E", str(t)], f"missing damage request at {t}")
                events.append(dict(zip((f.name for f in EVENT), map(int, line[2:]), strict=True)))
        values = {}
        for i in range(2):
            line = next(rows, "").split(",")
            fc.require(line[:2] == [str(t), str(i)], f"missing state at {t}/{i}")
            for k, raw in zip(KEYS, line[2:], strict=True):
                values[f"p{i}.{k}"] = (float if SOURCES[k][0].startswith("f") else int)(raw)
        states.append(Sample(t, values, {"damage": events}))
    fc.require(next(rows, None) is None, "trailing race rows")
    return observations, commands, states


def commands(decisions, controls):
    rows = [str(len(decisions)-2)]
    for d in decisions:
        steer, throttle, buttons = controls[d.tick] if d.tick >= 0 else (0., 0., 0)
        fc.require(not (buttons or d.command.buttons or d.command.clear_ack or d.command.clear_contact)
                   and d.draws_before == d.draws_after, f"unsupported decision effects at tick {d.tick}")
        rows.append(f"{steer} {throttle} {d.command.steering} {d.command.throttle}")
    return "\n".join(rows) + "\n"


def run_native(native, dat, request, *, script=False):
    args = [native.resolve(), dat.resolve()]
    if script:
        args.append("--script")
    run = subprocess.run(args, input=request, text=True, capture_output=True, timeout=90)
    fc.require(run.returncode == 0, f"Versus producer failed: {run.stderr[-500:]}")
    return run.stdout


def check(root, native, dat, *, name="versus-lap"):
    m, frames, decisions, controls = versus_capture.load(name, root)
    verify_dat(dat)
    end = len(frames)-3
    fc.require(all(f.shot_count == 0 and not any(f.car(i, 0xb8c, "B") for i in range(2))
                   for f in frames), "unexpected projectile or protection on driving course")
    progress = [r.car(1, 0xad4) for r in frames]
    changes = [(i-2, v) for i, v in enumerate(progress) if i and progress[i-1] != v]
    fc.require([v for _, v in changes] == [0, 1, 2, 3, 4, 0] and
               frames[-1].car(1, 0xac4) == 1 and frames[-1].car(1, 0xad3, "B") == 1,
               "missing P1 lap or finish lock")
    reference = list(original(frames))
    contacts = [r for r in reference if r.pools["damage"]]
    fc.require(contacts and any(e["amount"] > 0 for r in contacts for e in r.pools["damage"]),
               "no moving interaction")
    request = commands(decisions, controls)
    producer = fc.digest(native)
    text = run_native(native, dat, request)
    fc.require(fc.digest(native) == producer, "race producer changed")
    seen, accepted, states = export(text, end)
    observations = (Sample(d.tick, dict(fresh=int(d.refresh), active=d.active, forward=d.forward_x,
                                        progress=d.checkpoint)) for d in decisions)
    planned = (Sample(d.tick, dict(steering=d.command.steering, throttle=d.command.throttle))
               for d in decisions)
    observation = compare(OBSERVATION, observations, seen, start=-1, expected=end+2, strict=False)
    decision = compare(COMMAND, planned, accepted, start=-1, expected=end+2, strict=True)
    report = compare(FIELDS, reference, states, start=-2, expected=end+3, strict=False,
                     pools={"damage": EVENT})
    failures = [r["first_divergence"] for r in (observation, decision, report) if r["first_divergence"]]
    report["physics_first_divergence"] = report["first_divergence"]
    if failures:
        first = min(failures, key=lambda row: row["tick"])
        report.update(status="DIVERGED", first_divergence=first, matching_prefix=first["tick"]+2)
    report.update(schema=SCHEMA, evidence_class="original-command", mode="recorded-P1",
                  observation=observation, decision=decision, decision_draws=0, drivers=2,
                  first_tick=-2, last_tick=end, checkpoints=changes, first_contact=contacts[0].tick,
                  damage_requests=sum(len(r.pools["damage"]) for r in contacts),
                  manifest_sha256=fc.digest(root / "manifest.json"), plan_sha256=m["plan_sha256"],
                  run=Path(m["evidence_dir"]).name, producer_sha256=producer,
                  commands_sha256=hashlib.sha256(request.encode()).hexdigest(),
                  export_sha256=hashlib.sha256(text.encode()).hexdigest())
    return report


def substitution(root, native, dat, *, name="versus-lap"):
    m, frames, decisions, controls = versus_capture.load(name, root)
    verify_dat(dat)
    end = len(frames)-3
    request = commands(decisions, controls)
    producer = fc.digest(native)
    direct = run_native(native, dat, request, script=True)
    replay = run_native(native, dat, request)
    expected = export(direct, end)[2]
    observed = export(replay, end)[2]
    report = compare(FIELDS, expected, observed, start=-2, expected=len(frames),
                     strict=True, pools={"damage": EVENT})
    if report["status"] == "PASS":
        fc.require(direct == replay, "decision or observation differed on substitution")
    changed = 360
    original_command = decisions[changed+1]
    fc.require(original_command.tick == changed and original_command.refresh and
               original_command.command.throttle > 0, "no accepted command to perturb")
    decisions[changed+1] = replace(original_command, command=replace(original_command.command, throttle=0.))
    altered = run_native(native, dat, commands(decisions, controls))
    fc.require(fc.digest(native) == producer, "race producer changed")
    _, accepted, states = export(altered, end)
    diff = compare(FIELDS, observed, states, start=-2, expected=len(frames),
                   strict=True, pools={"damage": EVENT})
    first = diff["first_divergence"]
    fc.require(accepted[changed+1].values["throttle"] == 0 and first and
               (first["tick"], first["entity"]) == (changed, "vehicle[1]"),
               f"perturbation not detected at the right command: {first}")
    report.update(schema=SCHEMA, mode="P1-substitution", evidence_class="native-script",
                  drivers=2, first_tick=-2, last_tick=end, negative_control=first,
                  negative_matching_prefix=diff["matching_prefix"],
                  damage_requests=sum(len(s.pools["damage"]) for s in expected),
                  run=Path(m["evidence_dir"]).name, manifest_sha256=fc.digest(root / "manifest.json"),
                  plan_sha256=m["plan_sha256"], producer_sha256=producer,
                  commands_sha256=hashlib.sha256(request.encode()).hexdigest(),
                  export_sha256=hashlib.sha256(replay.encode()).hexdigest())
    return report


def independent_plan(name, first, second):
    # Course 4 declares the marker only on the second capture. Both loaders
    # separately verify the complete plan and hashes before this comparison.
    if name == "course4":
        if "independent_repeat" in first:
            return False
    elif first.get("independent_repeat") is not False:
        return False
    return (second.get("independent_repeat") is True and
            first | {"independent_repeat": True} == second)


def repeat(root, second, *, name="versus-lap", loader=versus_capture.load):
    def load(directory):
        m, frames, decisions, _ = loader(name, directory)
        draws = list(fc.rng_rows((directory / "qa-io/fun_oracle_rng.bin").read_bytes()))
        return m, frames, decisions, draws

    a, b = load(root), load(second)
    first_id, second_id = (Path(x[0]["evidence_dir"]).name for x in (a, b))
    fc.require(first_id != second_id, "independent Versus runners required")
    if a[0]["plan_sha256"] != b[0]["plan_sha256"]:
        # The variant recorder marks the repeat in metadata only. Require
        # everything else, including both validated config hashes, to agree.
        p, q = (json.loads((d/"plan.json").read_text()) for d in (root, second))
        fc.require(independent_plan(name, p, q), "different Versus plans")
    extra = tuple(field for field in FIELDS if field.name.split(".")[1] not in dict(
        (key, off) for _, key, off in fc.CAR))
    decision_fields = (*OBSERVATION, *COMMAND, *(Field(k, k, "decision trace", "u32", entity="vehicle[1]")
                      for k in ("buttons", "clear", "draws_before", "draws_after")))

    def samples(run):
        _, frames, decisions, draws = run
        for s in fun_repeat.ordered_samples(frames, draws):
            f = frames[s.tick+2]
            for field in extra:
                key = field.name.split(".")[1]
                s.values[field.name] = f.car(int(field.name[1]), SOURCES[key][1], fc.FORMATS[field.kind])
            events = []
            if s.tick >= -1:
                d = decisions[s.tick+1]
                events.append(dict(fresh=int(d.refresh), active=d.active, forward=d.forward_x,
                                   progress=d.checkpoint, steering=d.command.steering,
                                   throttle=d.command.throttle, buttons=d.command.buttons,
                                   clear=int(d.command.clear_ack), draws_before=d.draws_before,
                                   draws_after=d.draws_after))
            s.pools["decision"] = events
            yield s

    pools = {k: fun_repeat.POOLS[k] for k in ("rng", "shots")}
    report = compare((*fun_repeat.fields(2), *extra), samples(a), samples(b), start=-2,
                     expected=len(a[1]), strict=True, pools=dict(pools, decision=decision_fields))
    report.update(schema=SCHEMA, mode="original-repeat", evidence_class="original-command",
                  first_tick=-2, last_tick=len(a[1])-3, drivers=2, run=first_id,
                  repeat_run=second_id, plan_sha256=a[0]["plan_sha256"], rng_records=len(a[3]),
                  decisions=len(a[2]), manifest_sha256=fc.digest(root / "manifest.json"),
                  repeat_manifest_sha256=fc.digest(second / "manifest.json"),
                  repeat_plan_sha256=b[0]["plan_sha256"])
    return report
