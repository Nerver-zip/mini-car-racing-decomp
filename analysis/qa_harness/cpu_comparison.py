"""Versus. Compare recorded, offline and autonomous CPU decisions."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

from . import fun_capture as fc, versus_capture as capture, versus_replay as replay, versus_jump
from . import capture_mcr14_difficulty as variants, fun_grid, fun_repeat, fun_shot_motion as motion
from .state_oracle import Field, Sample, compare
from .versus_setup import compare_setup

SCHEMA = "mcr.cpu-driving.v3"
CAR = (("x", 0x6f8, "f64"), ("y", 0x700, "f64"), ("z", 0x708, "f64"),
       ("radius", 0x7e0, "f32"), ("active", 0x795, "u8"), ("contact", 0x7a5, "u8"),
       ("fx", 0x750, "f64"), ("fy", 0x758, "f64"), ("response", 0x7cc, "f32"),
       ("cause", 0xa0c, "i32"))
INPUT = (("vx", 0x738, "f64"),
         ("vy", 0x740, "f64"), ("speed", 0x730, "f64"), ("segment", 0xaf8, "i32"),
         ("checkpoint", 0xad4, "i32"), ("layer", 0x7b8, "i32"), ("green", None, "u8"),
         ("barrier_seconds", 0x8f8, "f32"), ("barrier_longitudinal", 0x8fc, "f32"),
         ("lateral", 0xb88, "f32"), ("threshold", 0x860, "f64"),
         ("up_x", 0x798, "f32"), ("up_y", 0x79c, "f32"), ("up_z", 0x7a0, "f32"),
         ("remaining", 0xacc, "i32"), ("rear_ammo", 0x964, "i32"), ("rear", 0x958, "i32"),
         ("ack", 0xa38, "u8"), ("lock", 0xad3, "u8"), ("extra", 0x970, "i32"),
         ("extra_ammo", 0x978, "i32"), ("contact_latch", 0xa39, "u8"),
         ("side", 0xa3c, "f32"), ("along", 0xa40, "f32"), ("mode", 0xa44, "i32"))
DESCRIPTOR = (("length", 0x1fc, "i32"), ("count", 0x15c, "i32"), ("pointer_low14", 0x150, "u32"),
              *((f"slot{j}_{flag}", 16*j + flag, "u8") for j in range(3) for flag in range(5)))
OBS = tuple(Field(f"p{i}.{k}", k, f"car+{off:#x}" if off else "controller+0x178", kind,
                  1e-6 if k in ("x", "y", "z", "fx", "fy", "vx", "vy", "speed", "up_x", "up_y", "up_z", "lateral")
                  else 0., f"vehicle[{i}]")
            for i in range(2) for k, off, kind in (CAR if not i else CAR+INPUT)) + tuple(
    Field(f"p1.{k}", k, f"controller+{off:#x}", kind, entity="vehicle[1]") for k, off, kind in DESCRIPTOR)

OUTPUT = (("current", 0x160, "i32"), *((f"path{i}", 0x18c+4*i, "i32") for i in range(6)),
          ("fork", 0x1b0, "i32"), ("backward", 0x214, "u8"),
          ("reversing", 0x1a4, "u8"), ("reverse_count", 0x1a8, "u32"),
          ("extra_timer", 0x1b4, "i32"), ("nearby", 0x1bc, "i32"), ("nearest", 0x1c0, "i32"),
          *((f"eligible{i}", 0x1e0+i, "u8") for i in range(3)),
          *((f"consecutive{i}", 0x1f0+4*i, "i32") for i in range(3)),
          *((f"cooldown{i}", 0x1e4+4*i, "i32") for i in range(3)),
          ("pulse", 0x200, "i32"), ("rear_timer", 0x204, "i32"),
          ("memory", 0x208, "f32"), ("hit_timer", 0x22c, "i32"),
          ("override", 0x230, "f32"), ("score", 0x234, "f32"), ("steering", 0x164, "f32"),
          ("throttle", 0x168, "f32"), ("buttons", 0x16c, "u32"))
DECISION = tuple(Field(k, k, f"controller+{off:#x}", kind, entity="vehicle[1]") for k, off, kind in OUTPUT) + (
    Field("clear_contact", "clear_contact", "car+0xa39", "u8", entity="vehicle[1]"),
    Field("clear_ack", "clear_ack", "car+0xa38", "u8", entity="vehicle[1]"))


LEVELS = ("easy", "medium", "hard")
OBJECT_SCENARIOS = ("gear", "jump")


def difficulty_for(level):
    if level == "jump":
        return "hard"
    return level if level in LEVELS else "easy"


def equipment_fields(drivers):
    return tuple(Field(f"p{i}.{key}", key, f"car+{off:#x}", kind, entity=f"vehicle[{i}]")
                  for i in range(drivers) for key, off, kind in [
                      *((f"front{j}_{key}", 0x910 + j*24 + delta, "i32") for j in range(3)
                        for key, delta in (("id", 0), ("level", 4), ("ammo", 12))),
                      ("rear", 0x958, "i32"), ("rear_level", 0x95c, "i32"), ("rear_ammo", 0x964, "i32"),
                      ("extra", 0x970, "i32"), ("extra_level", 0x974, "i32"), ("extra_ammo", 0x978, "i32"),
                      ("ram", 0xb08, "u8"), ("armor", 0xb09, "u8"), ("protection", 0xb8c, "u8"),
                      ("booster", 0x874, "i32"), ("ack", 0xa38, "u8"),
                      ("button_target", 0xb84, "u32"), ("buttons", 0x89c, "u32"),
                      ("previous_action", 0x8a0, "u32"),
                      *((f"{event}_{name}", base + delta, "i32")
                        for event, delta in (("event0", 0), ("repair", 16))
                        for name, base in (("count", 0x980), ("combo", 0x9a4), ("timer", 0x9c8)))])


EQUIPMENT = equipment_fields(2)


def equipment_samples(frames, fields=EQUIPMENT):
    for tick, frame in enumerate(frames, -2):
        yield Sample(tick, {f.name: frame.car(int(f.name[1]), int(f.address.split("+")[1], 16),
                                              fc.FORMATS[f.kind]) for f in fields})


def project(frame, d, level="easy", *, front_level=1):
    gear = level == "gear"
    difficulty = difficulty_for(level)
    state = d.controller
    fc.require(state is not None, "CPU1 trace required")
    def read(off, kind="i32"):
        return struct.unpack_from("<"+fc.FORMATS[kind], state, off)[0]
    profile = 8 if level == "jump" else 24
    fc.require((read(0x21c), read(0x224), read(0x228), read(0x114)) ==
               (LEVELS.index(difficulty), 1, profile, 2 + (difficulty == "hard")),
               f"wrong {level} P1 profile at {d.tick}")
    ids = tuple(frame.car(1, a) for a in (0x910, 0x928, 0x940, 0x958, 0x970))
    if level == "jump":
        fc.require(ids == (3, 1, -1, 4, 0) and frame.car(1, 0x974) == 5,
                   f"unexpected Jumpjet inventory at {d.tick}")
    else:
        fc.require(ids == ((2, 7, -1, 0, 1) if gear else (2, -1, -1, -1, -1))
                   and frame.car(1, 0x914) == (5 if gear else front_level) and frame.car(1, 0x918) == 1
                   and state[:5] == bytes([1, 0, 1, 0, 0]), f"unexpected P1 equipment at {d.tick}")
    obs = {f"p{i}.{k}": frame.car(i, off, fc.FORMATS[kind])
           for i in range(2) for k, off, kind in (CAR if not i else CAR+INPUT) if off is not None}
    obs.update({f"p1.{k}": read(off, kind) for k, off, kind in DESCRIPTOR})
    obs["p1.pointer_low14"] &= 0x3fff
    for j in range(3):
        obs[f"p1.slot{j}_0"] &= int(frame.car(1, 0x91c + 24*j) > 0)
    obs["p1.segment"] = d.segment
    obs["p1.green"] = state[0x178]
    values = {k: read(off, kind) for k, off, kind in OUTPUT}
    values.update(clear_contact=int(d.command.clear_contact), clear_ack=int(d.command.clear_ack))
    fc.require((read(0x148), read(0x150)-read(0x14c)) == (2, 0xbb8)
               and (level == "course4" or (read(0x15c), read(0x1fc)) == ((99, 5253) if level == "jump" else (73, 4189)))
               and read(0x218) == values["backward"],
               f"wrong driver or route binding at {d.tick}")
    if values["nearby"]:
        # +1c0 points to the first sorted candidate, +30 holds its car.
        fc.require(values["nearby"] == 1 and read(0x30) == read(0x14c) and
                   read(0x1c0) == read(0x14c) + 0x7e80, f"unexpected candidate at {d.tick}")
        values["nearest"] = 0
    else:
        values["nearest"] = -1
    return Sample(d.tick, obs), Sample(d.tick, values)


def parse(line, fields, tick, phase):
    raw = line.split(",")
    fc.require(raw[:2] == [phase, str(tick)], f"missing {phase} at {tick}")
    return Sample(tick, {f.name: (float if f.kind.startswith("f") else int)(v)
                        for f, v in zip(fields, raw[2:], strict=True)})


def load(level, directory):
    if level == "jump":
        return versus_jump.load(directory)
    if level == "course4":
        from . import capture_mcr14_course4 as course4
        repeat = directory.name.endswith("-repeat")
        fc.require(directory == capture.DIRECTORY / course4.run_name(repeat), "invalid holdout directory")
        return course4.load(repeat)
    if level in ("easy", "gear"):
        return capture.load("cpu-gear" if level == "gear" else "cpu-lap", directory)
    root, m, _, decisions, frames = variants.validate(level, 0, directory.name.endswith("-repeat"))
    fc.require(directory == root and fc.digest(root / "plan.json") == m["plan_sha256"],
               "wrong difficulty capture or changed plan")
    return m, frames, decisions, [capture.mask_to_original_input(f.masks[0]) for f in frames[2:]]


OBJECT_COUNT = (Field("active", "count", "active object slots", "u32"),)
OBJECT_FIELDS = (*fun_repeat.POOLS["objects"],
                 Field("frame", "pickup frame", "object+0x17", "u8"),
                 Field("remaining", "pickup countdown", "object+0x18", "u8"))


def original_objects(root, end):
    raw = fc.fixed_rows(root / "qa-io", "fun_rear_objects.bin", 19216, 0, end+1)
    for tick in range(end+1):
        data = raw[tick*19216+16:(tick+1)*19216]
        objects = [dict(zip(fun_repeat.OBJ_NAMES, (slot, *row[:6]), strict=True),
                        frame=row[6] if row[3] in (5, 9) else 0,
                        remaining=row[7] if row[3] in (5, 9) else 0)
                   for slot, row in enumerate(struct.iter_unpack("<fffh2xiB2xBB7x", data)) if row[4] >= 0]
        yield Sample(tick, {"active": len(objects)}, {"objects": objects})


def native_objects(lines, end):
    rows = iter(lines)
    for tick in range(end+1):
        sample = parse(next(rows, ""), OBJECT_COUNT, tick, "G")
        count = sample.values["active"]
        fc.require(0 <= count <= fc.OBJECTS, f"invalid active object count at {tick}")
        sample.pools["objects"] = [parse(next(rows, ""), OBJECT_FIELDS, tick, "W").values
                                   for _ in range(count)]
        yield sample
    fc.require(next(rows, None) is None, "trailing object rows")


def compare_objects(root, samples, end):
    return compare(OBJECT_COUNT, original_objects(root, end), samples,
                   expected=end+1, strict=True, pools={"objects": OBJECT_FIELDS})


def check(root, native, dat, *, live=False, level="easy"):
    m, frames, decisions, controls = load(level, root)
    replay.verify_dat(dat)
    reference, expected = zip(*(project(frames[d.tick+1], d, level) for d in decisions))
    combat = level != "easy"
    request = [str(len(decisions)-2)]
    for d, sample in zip(decisions, reference, strict=True):
        steer, throttle, buttons = controls[d.tick] if d.tick >= 0 else (0., 0., 0)
        fc.require(not buttons and (level in OBJECT_SCENARIOS or not d.command.clear_ack) and d.draws_before == d.draws_after,
                   f"unexpected decision effect at {d.tick}")
        row = f"{steer} {throttle}"
        if not live:
            row += f" {d.command.steering} {d.command.throttle}"
            if combat:
                row += f" {d.command.buttons} {int(d.command.clear_contact)}"
            row += " " + " ".join(str(sample.values[f.name]) for f in OBS)
        request.append(row)
    producer = fc.digest(native)
    stream = "\n".join(request)+"\n"
    args = [native, dat, "--live" if live else "--offline"]
    if combat:
        args.append(level)
    run = subprocess.run(args, input=stream, text=True,
                         capture_output=True, timeout=90)
    fc.require(run.returncode == 0 and producer == fc.digest(native), f"producer failed {run.stderr[-400:]}")
    rows = run.stdout.splitlines()
    traces = {tag: [] for tag in ("O", "R", "N")}
    race, slots, setup, equipment, objects = [], [], [], [], []
    for row in rows:
        key = row.partition(",")[0]
        if key == "P":
            equipment.append(parse(row, EQUIPMENT, len(equipment)-2, key))
        elif key == "I":
            setup.append(row)
        elif level in OBJECT_SCENARIOS and key in ("G", "W"):
            objects.append(row)
        elif key in ("T", "S"):
            slots.append(row)
        elif key in traces:
            traces[key].append(parse(row, OBS if key == "O" else DECISION, len(traces[key])-1, key))
        else:
            race.append(row)
    exported = "\n".join(race)+"\n"
    if not live and not combat:
        shadow = replay.run_native(native, dat, replay.commands(decisions, controls))
        fc.require(fc.digest(native) == producer and exported == shadow, "shadow decisions changed replay")
    seed = versus_jump.SEED if level == "jump" else 10000
    reports = {"setup": compare_setup(root, setup, seed),
               "equipment": compare(EQUIPMENT, equipment_samples(frames), equipment,
                                    start=-2, expected=len(frames), strict=True)}
    if level in OBJECT_SCENARIOS:
        end = len(frames) - 3
        reports["objects"] = compare_objects(root, native_objects(objects, end), end)
    for key, phase in (("O", "observation"), ("R", "original_input"), ("N", "native_input")):
        if live and key == "R":
            continue
        reports[phase] = compare(OBS if key == "O" else DECISION, reference if key == "O" else expected,
                                 traces[key], expected=len(decisions), start=-1, strict=key != "O")
        first = reports[phase]["first_divergence"]
        if first:
            first["phase"] = phase
            first["inputs"] = reference[first["tick"]+1].values
    progress = [f.car(1, 0xad4) for f in frames]
    changes = [(i-2, v) for i, v in enumerate(progress) if i and progress[i-1] != v]
    if level in LEVELS:
        fc.require([v for _, v in changes] == [0, 1, 2, 3, 4, 0] and
                   frames[-1].car(1, 0xac4) == 1 and frames[-1].car(1, 0xad3, "B") == 1,
                   "missing P1 lap or finish lock")
        fc.require(any(f.shot_count for f in frames) == combat, "unexpected weapon coverage")
    elif level == "course4":
        fc.require(len(decisions) == 4002 and changes == [(385, 0), (887, 1), (2938, 2), (3555, 0)]
                   and frames[-1].car(1, 0xad3, "B") == 1 and frames[546].car(1, 0x990) == 1
                   and frames[545].car(1, 0x908) == 39 and frames[546].car(1, 0x908) == 40
                   and frames[892].car(1, 0x980) == 2 and
                   [d.tick for d in decisions if d.command.clear_contact] ==
                   [1156, 1160, 1164, 1176, 1184, 1196, 1200, 2252, 2256],
                   "missing holdout lap, repair, pickups or contact response")
    elif level == "gear":
        fc.require([d.tick for d in decisions if d.command.clear_ack] == [796, 920]
                   and [d.tick for d in decisions if d.refresh and d.command.buttons & 8] == [480, 656, 808]
                   and [i-2 for i, f in enumerate(frames) if i and f.car(1, 0x978) < frames[i-1].car(1, 0x978)]
                   == [480, 656] and frames[-1].car(0, 0x980) == 1, "missing equipment interaction")
    observed, accepted, states = replay.export(exported, len(decisions)-2)
    reports["dispatch"] = compare(replay.OBSERVATION, (
        Sample(d.tick, dict(fresh=int(d.refresh), active=d.active, forward=d.forward_x,
                            progress=d.checkpoint)) for d in decisions),
        observed, start=-1, expected=len(decisions), strict=False)
    spent = [i-2 for i, f in enumerate(frames) if i and f.car(1, 0x91c) < frames[i-1].car(1, 0x91c)]
    active = [f.car(0, 0x795, "B") for f in frames]
    transitions = [(i-2, v) for i, v in enumerate(active) if i and v != active[i-1]]
    original = list(replay.original(frames))
    if level in LEVELS:
        fc.require(spent == {"easy": [], "medium": [1776], "hard": [1652, 2892]}[level]
                   and transitions == ([(2947, 0), (3067, 1)] if level == "hard" else []),
                   "missing launch or destruction/respawn transition")
        fc.require(any(e["amount"] > 0 for s in original for e in s.pools["damage"]),
                   "missing interaction")
    pools = {"damage": replay.EVENT}
    if combat:
        pools["shots"] = fun_grid.SHOT_FIELDS
        for s, f in zip(original, frames, strict=True):
            s.pools["shots"] = [dict(zip(motion.NAMES, row, strict=True))
                                for row in motion.SHOT.iter_unpack(f.shots)]
        for s, shots in zip(states, fun_grid.parse_shots(slots, 2, len(decisions)-2), strict=True):
            s.pools["shots"] = shots
    else:
        fc.require(not slots, "unexpected shot channel")
    reports["race"] = compare(replay.FIELDS, original, states, start=-2, expected=len(frames),
                              strict=False, pools=pools)
    reports["applied"] = compare(replay.COMMAND, (
        Sample(d.tick, dict(steering=d.command.steering, throttle=d.command.throttle)) for d in decisions),
        accepted, start=-1, expected=len(decisions), strict=True)
    return dict(schema=SCHEMA, seed=seed, difficulty=difficulty_for(level),
                scenario=level if level not in LEVELS else "lap", input_sha256=hashlib.sha256(stream.encode()).hexdigest(),
                checkpoints=changes, fired=spent, p0_activation=transitions,
                extra_consumed=[i-2 for i, f in enumerate(frames)
                                if i and f.car(1, 0x978) < frames[i-1].car(1, 0x978)],
                damage_requests=sum(len(s.pools["damage"]) for s in original),
                live_shot_ticks=sum(bool(f.shot_count) for f in frames),
                mode="live" if live else "offline", run=Path(m["evidence_dir"]).name, producer_sha256=producer,
                manifest_sha256=fc.digest(root/"manifest.json"), plan_sha256=m["plan_sha256"],
                export_sha256=hashlib.sha256(run.stdout.encode()).hexdigest(),
                status="PASS" if all(r["status"] == "PASS" for r in reports.values()) else "DIVERGED",
                **reports)


def repeat(root, second, level="easy"):
    result = replay.repeat(root, second, name=level, loader=load)
    def projected(directory):
        _, frames, decisions, _ = load(level, directory)
        for d in decisions:
            obs, expected = project(frames[d.tick+1], d, level)
            yield Sample(d.tick, {**obs.values, **expected.values})
    result["controller"] = compare((*OBS, *DECISION), projected(root), projected(second),
                                   start=-1, expected=962 if level == "gear" else 4002, strict=True)
    def inventory(directory):
        return equipment_samples(load(level, directory)[1])

    result["equipment"] = compare(EQUIPMENT, inventory(root), inventory(second), start=-2,
                                  expected=963 if level == "gear" else 4003, strict=True)
    if level in OBJECT_SCENARIOS:
        end = versus_jump.END if level == "jump" else 960
        result["objects"] = compare_objects(root, original_objects(second, end), end)
    if any(result[key]["status"] != "PASS" for key in ("controller", "equipment", "objects") if key in result):
        result["status"] = "DIVERGED"
    result["schema"] = SCHEMA
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_replay"))
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--phase", choices=("repeat", "replay", "offline", "live", "substitution"), default="offline")
    parser.add_argument("--level", choices=LEVELS, default="easy")
    parser.add_argument("--scenario", choices=("lap", "gear", "course4", "jump"), default="lap")
    args = parser.parse_args()
    if args.scenario != "lap":
        if args.level != "easy":
            parser.error("--scenario supplies its own difficulty")
        args.level = args.scenario
    if args.level != "easy" and args.phase in ("replay", "substitution"):
        parser.error("script substitution and driving-only replay require Easy")
    if args.level == "course4":
        from .capture_mcr14_course4 import RUN_NAME as name
    elif args.level == "jump":
        name = versus_jump.RUN_NAME
    elif args.level == "gear":
        name = "cpu-gear"
    else:
        name = "cpu-lap" if args.level == "easy" else variants.run_name(args.level, 0)
    root = capture.DIRECTORY / (name + ("-repeat" if args.second else ""))
    second = capture.DIRECTORY / (name + "-repeat")
    if args.local and (not capture.DAT.exists() or not root.exists() or
                       (args.phase == "repeat" and not second.exists())):
        print("SKIP missing local CPU lap evidence or DAT")
        return 77
    try:
        if args.phase == "repeat":
            result = repeat(root, second, args.level)
        elif args.phase in ("offline", "live"):
            result = check(root, args.native, capture.DAT, live=args.phase == "live", level=args.level)
        else:
            run = replay.check if args.phase == "replay" else replay.substitution
            result = run(root, args.native, capture.DAT, name="cpu-lap")
        print(json.dumps(result, indent=2, allow_nan=False))
        return int(result["status"] != "PASS")
    except (ValueError, OSError, KeyError, struct.error, subprocess.TimeoutExpired) as exc:
        print("INVALID", exc)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
