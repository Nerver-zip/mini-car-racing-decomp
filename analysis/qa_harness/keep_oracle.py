"""Continuous replay across a natural Keep goal, rating screens and a consecutive grid."""
from __future__ import annotations

import dataclasses
import hashlib
import io
import struct
import subprocess

from . import fun_grid as grid, fun_capture as fc, fun_repeat, keep_capture as capture
from .fun_capture import require
from .state_oracle import Field, Sample, compare
from .versus_capture import validate_observation

STATE = struct.Struct("<23I")
OBJECTIVE = (
    Field("carrier", "participant", "coord+0x41440", "i32"),
    Field("keep", "award counter", "coord+0x41458", "i32"),
    Field("points", "Keep score", "car+0xaf4", "i32"),
    Field("finished", "finished count", "coord+0x41058", "u32"),
)
EVENTS = tuple(Field(k, k, "coordinator transition", "i32")
               for k in ("phase", "sequence", "kind", "actor", "subject", "payload"))


def inputs(end):
    masks = [[0, 0, 0] for _ in range(end+1)]
    for start, stop, mask in capture.INPUTS:
        for tick in range(start, stop):
            masks[tick][0] |= mask
    return masks


def boundaries(states):
    starts = [i for i, row in enumerate(states) if row[0] == 0]
    require(starts == [0, capture.FIRST_END+1] and
            len(states)-starts[1] == capture.SECOND_END+1, "missing complete consecutive match")
    return starts[1]


def load(root):
    manifest, directory = validate_observation("keep", root, capture.plan, capture.CHANNELS)
    state = dict(s.split("=", 1) for s in (directory / "step_state.txt").read_text().splitlines() if "=" in s)
    require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 41 and
            int(state["CALL_SEQ"]) == capture.SECOND_END+1, "incomplete Keep session")
    require((directory/"shim.log").read_text().count("hook_init_step race entered") == 2,
            "expected exactly two race initializations")
    states = list(STATE.iter_unpack((directory/"fun_state.bin").read_bytes()))
    split = boundaries(states)
    # The normal telemetry writer reopens on the second grid. Only the
    # dedicated state, pool and RNG channels retain both matches.
    records = fc.load_telemetry_bin(directory/"telemetry.bin")
    controls = inputs(capture.SECOND_END)
    require(len(records) == len(controls) and all(
        r.oracle_magic == fc.ORACLE_MAGIC and r.game_tick == r.call_seq == r.sim_tick_index == t
        and r.inv_hz == 120 and r.course_id == 41 and r.race_type == 2
        and r.participant_count == 1 and r.input_mask == controls[t][0]
        for t, r in enumerate(records)), "invalid final Keep telemetry")
    raw = (directory/"fun_oracle.bin").read_bytes()
    pools = memoryview((directory/"fun_rear_objects.bin").read_bytes())
    require(len(pools) == len(states)*19216 and len(raw) == (len(states)+4)*(fc.HEADER.size+fc.CAR_SIZE),
            "incomplete Keep capture or unexpected shots")
    draws = list(fc.rng_rows((directory/"fun_oracle_rng.bin").read_bytes()))
    require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == capture.CLOCK
            and all(r[3] for r, _ in draws[1:]), "wrong Keep seed or unexpected reseed")
    rng = [row[4:9] for row, _ in draws if row[3] != 2]
    require(rng == list(struct.iter_unpack("<5I", (directory/"fun_rng_calls.bin").read_bytes())),
            "gameplay RNG trace mismatch")
    matches = []
    offset = previous = 0
    for start, stop in ((0, split), (split, len(states))):
        end = stop-start-1
        length = (end+3)*(fc.HEADER.size+fc.CAR_SIZE)
        plan = dict(world=41, roster=[[0, "none"]], end=end)
        frames = list(fc.frames(io.BytesIO(raw[offset:offset+length]), plan, inputs(end)))
        offset += length
        fc.verify_grid(frames[0], plan["roster"])
        last = frames[-1].draws
        local = [dataclasses.replace(f, draws=f.draws-previous) for f in frames]
        group = draws[previous:last]
        fc.verify_checkpoints(local, group)
        previous = last
        objects = pools[start*19216:stop*19216]
        for t, row in enumerate(states[start:stop]):
            f = frames[t+2]
            require(row[:7] == (t, 2, f.countdown, 41, 1, 2, 10) and
                    row[15] == f.car(0, 0xaf4) and row[17] == f.car(0, 0x908, "I") and
                    row[-2:] == (f.gameplay, f.counter) and struct.unpack_from("<I", objects, t*19216)[0] == t,
                    f"wrong Keep mode, state or pool at {start}/{t}")
        matches.append((fc.Capture(root, manifest, plan, local, group, objects), states[start:stop]))
    require(previous == len(draws), "trailing Keep draws")
    return matches


def objective_rows(states):
    for row in states:
        yield (-1 if row[9] == 0xffffffff else row[9], row[13], row[15], row[14])


def attach(samples, objectives, timeline):
    objective = iter(objectives)
    previous = (-1, 0, 0, 0)
    for sample in samples:
        events = []
        if sample.tick < 0:
            row = previous
        else:
            row = next(objective, None)
            require(row is not None, "missing Keep state")
            for index, kind in ((0, 1), (2, 2), (3, 3)):
                if previous[index] != row[index]:
                    event = dict(phase=4, sequence=len(events), kind=kind, actor=0,
                                 subject=11 if index == 0 else 0, payload=row[index])
                    events.append(event)
                    timeline.append(dict(tick=sample.tick, **event))
            previous = row
        fields = dict(zip((f.name for f in OBJECTIVE), row, strict=True))
        yield Sample(sample.tick, sample.values | fields, sample.pools | {"events": events})
    require(next(objective, None) is None, "trailing Keep samples")


def native(text, end, totals, timeline):
    world, cars, objectives = [], [], []
    for line in text.splitlines():
        if line.startswith(("C,", "R,", "I,", "G,", "O,")):
            world.append(line)
        elif line.startswith("K,"):
            tick, actor, clock, score, runout, finished = map(int, line[2:].split(","))
            require(tick == len(objectives) and 0 <= runout <= 600, "misaligned objective clock")
            objectives.append((actor, clock, score, finished))
        elif line.startswith("P,"):
            continue
        elif line.startswith("T,"):
            require(line.endswith(",0"), "unexpected Keep projectiles")
        else:
            cars.append(line)
    rows = grid.combined(grid.native_rows("\n".join(cars), 1, end), grid.native_world(world, end, totals))
    return attach(rows, objectives, timeline)


def schedule(events):
    collected = [e["tick"] for e in events if e["kind"] == 1 and e["payload"] == 0]
    awarded = [(e["tick"], e["payload"]) for e in events if e["kind"] == 2]
    finished = [e["tick"] for e in events if e["kind"] == 3 and e["payload"] == 1]
    require(collected == [739] and awarded == [(739, 1)] + [(979+i*241, i+2) for i in range(9)]
            and finished == [2908] and len(events) == 12, "missing natural possession, awards or finish")
    return awarded


def check(root, producer, dat, repeat=None):
    matches = load(root)
    ends = [m.plan["end"] for m, _ in matches]
    first = matches[0][0]
    if repeat:
        other = load(repeat)
        require(first.identity != other[0][0].identity and first.manifest["plan_sha256"] ==
                other[0][0].manifest["plan_sha256"], "same run or different Keep protocol")
    else:
        grid.verify_dat(dat)
        identity = fc.digest(producer)
        commands = "".join(f"41 1 {end} {capture.CLOCK}\n0 -1 -1 0\n" +
                           "".join(f"{v[0]}\n" for v in inputs(end)) for end in ends)
        proc = subprocess.run([producer, dat, "--keep"], input=commands, capture_output=True, text=True, timeout=90)
        require(not proc.returncode and fc.digest(producer) == identity, "invalid Keep producer")
        outputs = proc.stdout.split("NEXT\n")
        require(len(outputs) == 2, "missing native consecutive match")
    totals = {"C": 0, "R": 0}
    comparisons = []
    timelines = []
    for i, (match, states) in enumerate(matches):
        timeline = []
        if repeat:
            a, b = other[i]
            left = fun_repeat.samples(match)
            right = attach(fun_repeat.samples(a), objective_rows(b), [])
            fields, pools = fun_repeat.fields(1), fun_repeat.POOLS
        else:
            left = grid.combined(grid.reference(match.checkpoints), grid.reference_world(match))
            right = native(outputs[i], ends[i], totals, [])
            fields, pools = grid.fields(1) + grid.GAME, grid.POOLS
        report = compare(fields+OBJECTIVE, attach(left, objective_rows(states), timeline), right,
                         pools=pools | {"events": EVENTS}, start=-2, expected=ends[i]+3, strict=bool(repeat))
        timelines.append(timeline)
        comparisons.append(report)
    divergence = next((dict(match=i+1, **r["first_divergence"]) for i, r in enumerate(comparisons)
                       if r["first_divergence"]), None)
    require(not timelines[1], "unexpected second-match score or possession")
    result = dict(status="DIVERGED" if divergence else "PASS", first_divergence=divergence,
                  schema=capture.SCHEMA, mode="original-repeat" if repeat else "native-grid",
                  policy=comparisons[0]["policy"], drivers=1, evidence_class="input-only", run=first.identity,
                  matches=comparisons, ends=ends, first_tick=-2, ticks=sum(t+3 for t in ends),
                  manifest_sha256=fc.digest(root/"manifest.json"), plan_sha256=first.manifest["plan_sha256"],
                  gameplay_counters=[m.checkpoints[-1].counter for m, _ in matches],
                  rng_records=[len(m.draws) for m, _ in matches], events=timelines,
                  awards=schedule(timelines[0]))
    if repeat:
        result.update(repeat_run=other[0][0].identity, repeat_manifest_sha256=fc.digest(repeat/"manifest.json"))
    else:
        result.update(producer_sha256=identity, commands_sha256=hashlib.sha256(commands.encode()).hexdigest(),
                      export_sha256=hashlib.sha256(proc.stdout.encode()).hexdigest())
    return result
