"""Compare all seven Original Versus CPU decisions on a captured 8-car trace."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

from . import (capture_mcr14_max_roster as capture, fun_capture as fc,
               fun_grid, race_commands as rc, versus_replay as vr,
               versus_setup)
from .state_oracle import Field, Sample, compare
from .telemetry import VEHICLE_RESOURCE_IDS

SCHEMA = "mcr.versus-grid-cpu.v1"
ROOT = fc.REPO_ROOT
EVIDENCE = fc.REPO_ROOT / "analysis/raw/qa-harness/readiness"
RUN = EVIDENCE / capture.RUN_NAME
DATA = Path("/mnt/asphalt/datfile.dat")
OBS_FIELDS = (
    ("x", 0x6f8, "d", 1e-6), ("y", 0x700, "d", 1e-6), ("z", 0x708, "d", 1e-6),
    ("radius", 0x7e0, "f", 0.), ("active", 0x795, "B", 0.),
    ("contact", 0x7a5, "B", 0.), ("fx", 0x750, "d", 1e-6),
    ("fy", 0x758, "d", 1e-6), ("vx", 0x738, "d", 1e-6),
    ("vy", 0x740, "d", 1e-6), ("speed", 0x730, "d", 1e-6),
    ("segment_ptr", 0xaf8, "I", 0.), ("checkpoint", 0xad4, "i", 0.),
    ("layer", 0x7b8, "i", 0.), ("up_x", 0x798, "f", 1e-6),
    ("up_y", 0x79c, "f", 1e-6), ("up_z", 0x7a0, "f", 1e-6),
    ("barrier_seconds", 0x8f8, "f", 0.), ("barrier_longitudinal", 0x8fc, "f", 0.),
    ("lateral_accel", 0xb88, "f", 1e-6), ("threshold", 0x860, "d", 0.),
    ("route_remaining", 0xacc, "i", 0.), ("rear_id", 0x958, "i", 0.),
    ("rear_ammo", 0x964, "i", 0.), ("extra_id", 0x970, "i", 0.),
    ("extra_ammo", 0x978, "i", 0.), ("ack", 0xa38, "B", 0.),
    ("locked", 0xad3, "B", 0.), ("contact_latch", 0xa39, "B", 0.),
    ("contact_side", 0xa3c, "f", 0.), ("contact_along", 0xa40, "f", 0.),
    ("contact_mode", 0xa44, "i", 0.),
)
OUTPUT = (
    ("segment", 0x160, "i"), *((f"path{i}", 0x18c + 4*i, "i") for i in range(6)),
    ("fork", 0x1b0, "i"), ("backward", 0x214, "B"), ("reversing", 0x1a4, "B"),
    ("reverse_count", 0x1a8, "I"), ("extra_timer", 0x1b4, "i"),
    ("candidate_count", 0x1bc, "i"), *((f"eligible{i}", 0x1e0+i, "B") for i in range(3)),
    *((f"consecutive{i}", 0x1f0 + 4*i, "i") for i in range(3)),
    *((f"cooldown{i}", 0x1e4 + 4*i, "i") for i in range(3)),
    ("pulse", 0x200, "i"), ("pulse_wait", 0x204, "i"), ("memory", 0x208, "f"),
    ("hit_timer", 0x22c, "i"), ("override", 0x230, "f"), ("score", 0x234, "f"),
    ("steering", 0x164, "f"), ("throttle", 0x168, "f"), ("buttons", 0x16c, "I"),
)
FIELD_KINDS = {"i": "i32", "I": "u32", "B": "u8", "f": "f32"}
OUT_FIELDS = tuple(Field(f"cpu{who}.{name}", name, f"controller+{offset:#x}",
                         FIELD_KINDS[kind], 0., f"CPU{who}")
                   for who in range(1, 8) for name, offset, kind in OUTPUT)
APPLIED_FIELDS = tuple(
    Field(f"cpu{who}.{name}", name, f"vehicle-input+{offset:#x}", kind, 0., f"CPU{who}")
    for who in range(1, 8) for name, offset, kind in
    (("steering", 0x164, "f32"), ("throttle", 0x168, "f32"), ("buttons", 0x16c, "u32")))
LIVE_CAR_FIELDS = (("x", "f64", 1e-6), ("y", "f64", 1e-6), ("z", "f64", 1e-6),
                   ("radius", "f32", 0.), ("active", "u8", 0.),
                   ("contact", "u8", 0.), ("forward_x", "f64", 1e-6),
                   ("forward_y", "f64", 1e-6), ("response_field_7cc", "f32", 0.),
                   ("last_damage_source", "i32", 0.))
LIVE_CPU_FIELDS = (
    ("forward_x", "f64", 1e-6), ("forward_y", "f64", 1e-6), ("vx", "f64", 1e-6),
    ("vy", "f64", 1e-6), ("speed", "f64", 1e-6), ("segment", "i32", 0.),
    ("checkpoint", "i32", 0.), ("layer", "i32", 0.), ("started", "u8", 0.),
    ("up_x", "f32", 1e-6), ("up_y", "f32", 1e-6), ("up_z", "f32", 1e-6),
    ("barrier_seconds", "f32", 0.), ("barrier_longitudinal", "f32", 0.),
    ("lateral_acceleration", "f32", 1e-6), ("lateral_threshold", "f64", 0.),
    ("course_field_3f68", "i32", 0.), ("course_route_count_3f50", "i32", 0.),
    ("vehicle_pointer_low14", "u32", 0.), ("vehicle_field_acc", "i32", 0.),
    ("vehicle_field_964", "i32", 0.), ("vehicle_rear_id", "i32", 0.),
    ("vehicle_field_a38", "u8", 0.), ("vehicle_field_ad3", "u8", 0.),
    ("vehicle_extra_id", "i32", 0.), ("vehicle_extra_charges", "i32", 0.),
    ("positive_contact_latched", "u8", 0.), ("contact_side", "f32", 0.),
    ("contact_along", "f32", 0.), ("contact_mode", "i32", 0.),
    *((f"front{slot}.{name}", "u8", 0.) for slot in range(3)
      for name in ("available", "flag_1", "flag_2", "flag_3", "automatic")),
)
LIVE_OBS_FIELDS = tuple(
    Field(f"cpu{who}.participant{participant}.{name}", name,
          f"car+{offset:#x}" if offset is not None else "decision observation",
          kind, tolerance, f"CPU{who}")
    for who in range(1, 8)
    for participant in range(8)
    for name, kind, tolerance, offset in (
        (name, kind, tolerance, {"x": 0x6f8, "y": 0x700, "z": 0x708,
         "radius": 0x7e0, "active": 0x795, "contact": 0x7a5,
         "forward_x": 0x750, "forward_y": 0x758, "response_field_7cc": 0x7cc,
         "last_damage_source": 0xa0c}[name])
        for name, kind, tolerance in LIVE_CAR_FIELDS)
    ) + tuple(Field(f"cpu{who}.{name}", name, "CPU observation", kind, tolerance, f"CPU{who}")
              for who in range(1, 8) for name, kind, tolerance in LIVE_CPU_FIELDS)
GRID_STATE_FIELDS = tuple(
    Field(f"p{slot}.{key}", key, f"car+{offset:#x}", kind,
          1e-6 if key in fun_grid.BOUNDED else 0., f"CPU{slot}")
    for slot in range(8) for key in vr.KEYS
    for kind, offset in [vr.SOURCES[key]])
GRID_DAMAGE_FIELDS = tuple(Field(name, name, "ordered damage event", "u32")
                           for name in ("tick", "sequence", "kind", "source", "victim",
                                        "amount", "blocked"))
REPEAT_CHANNELS = ("commands.bin", "controller.bin", "fun_oracle.bin",
                   "fun_oracle_rng.bin", "telemetry.bin")


def unpack(state: bytes, offset: int, kind: str):
    return struct.unpack_from("<" + kind, state, offset)[0]


def collision_trace_summary(path: Path):
    body = 0x418
    row_size = 16 + 4 * body
    data = path.read_bytes()
    fc.require(data and len(data) % row_size == 0, "truncated pair-call observation")
    rows = len(data) // row_size
    pairs = [(i, j) for i in range(1, 8) for j in range(i)]
    observed = []
    damage_sequence = {}
    for index in range(rows):
        offset = index * row_size
        tick, first, second, reserved = struct.unpack_from("<4I", data, offset)
        group, within = divmod(index, len(pairs))
        fc.require(reserved == 0 and within < len(pairs) and
                   (first, second) == pairs[within], f"wrong pair-call order at row {index}")
        expected_tick = 0 if group < 2 else group - 1
        fc.require(tick == expected_tick, f"wrong pair-call tick at row {index}")
        changed = []
        for side, (slot, other) in enumerate(((first, second), (second, first))):
            before_off = offset + 16 + side * body
            after_off = offset + 16 + (side + 2) * body
            base = fc.CAR_START
            before = (struct.unpack_from("<i", data, before_off + 0x908 - base)[0],
                      struct.unpack_from("<i", data, before_off + 0xa0c - base)[0],
                      struct.unpack_from("<i", data, before_off + 0xb0c - base)[0])
            after = (struct.unpack_from("<i", data, after_off + 0x908 - base)[0],
                     struct.unpack_from("<i", data, after_off + 0xa0c - base)[0],
                     struct.unpack_from("<i", data, after_off + 0xb0c - base)[0])
            if before != after:
                damage_tick = -1 if group == 0 else tick
                sequence = damage_sequence.get(damage_tick, 0)
                damage_sequence[damage_tick] = sequence + 1
                amount = max(0, before[0] - after[0])
                changed.append(dict(tick=-1 if group == 0 else tick, group=group,
                                    sequence=sequence, kind=1, pair_sequence=within,
                                    source=other, victim=slot, amount=amount,
                                    blocked=int(amount == 0),
                                    health_before=before[0], health_after=after[0],
                                    cause_before=before[1], cause_after=after[1],
                                    timer_before=before[2], timer_after=after[2]))
        observed.extend(changed)
    complete_groups, partial_rows = divmod(rows, len(pairs))
    # Group 0 is the pre-step pair pass (reported as tick -1), group 1 is tick
    # 0, and group N>=2 is tick N-1. Do not claim event coverage for a partial
    # pair pass, even when its captured prefix contains no event.
    complete_through_tick = complete_groups - 2
    partial_tick = complete_groups - 1 if partial_rows else None
    return dict(rows=rows, declared_limit=1200, limit_reached=rows >= 1200,
                complete_pair_passes=complete_groups, partial_pairs=partial_rows,
                last_tick=struct.unpack_from("<I", data, (rows - 1) * row_size)[0],
                complete_through_tick=complete_through_tick,
                partial_tick=partial_tick,
                ordered_damage_transitions=observed,
                ordered_damage_transition_count=len(observed),
                full_window_health_cause_changes=None)


def verify_strict_repeat(root: Path, manifest, plan):
    primary = RUN
    first_manifest = json.loads((primary / "manifest.json").read_text())
    first_plan = json.loads((primary / "plan.json").read_text())
    expected_first, first_config = capture.build_plan(first_plan["shim_sha256"])
    if first_plan.get("expected_money") in (10000, 11000):
        expected_first["expected_money"] = first_plan["expected_money"]
    fc.require(first_manifest["status"] == "observed" and
               first_manifest["runner_exit"] == 0 and
               first_manifest["profile_restored"] is True and
               first_plan == expected_first and
               fc.digest(primary / "plan.json") == first_manifest["plan_sha256"] and
               (primary / "config.txt").read_bytes() == first_config.encode("ascii"),
               "invalid primary capture for strict repeat")
    fc.verify_runner(primary, first_manifest)
    expected_repeat = first_plan | {"independent_repeat": True}
    expected_repeat["captures"].update(
        race_delay_after_start_seconds=15,
        race_capture_second=first_plan["route"][-1][0] + 15,
    )
    fc.require(root.resolve() == (EVIDENCE / capture.run_name(True)).resolve() and
               plan["shim_sha256"] == capture.REPEAT_SHIM_SHA256 and
               expected_repeat == plan and
               first_manifest["evidence_dir"] != manifest["evidence_dir"],
               "repeat plan or independent runner identity is invalid")
    first_io, repeat_io = primary / "qa-io", root / "qa-io"
    fc.verify_channels(first_io, first_manifest["outputs"], channels=REPEAT_CHANNELS)
    fc.verify_channels(repeat_io, manifest["outputs"], channels=REPEAT_CHANNELS)
    channels = {}
    for name in REPEAT_CHANNELS:
        left, right = (first_io / name).read_bytes(), (repeat_io / name).read_bytes()
        channels[name] = dict(status="PASS" if left == right else "DIVERGED",
                              bytes=len(left), primary_sha256=hashlib.sha256(left).hexdigest(),
                              repeat_sha256=hashlib.sha256(right).hexdigest())
    fc.require(all(row["status"] == "PASS" for row in channels.values()),
               "strict repeat streams differ from the primary capture")
    return dict(schema="mcr.versus-max-roster-repeat.v1", status="PASS",
                primary_run=Path(first_manifest["evidence_dir"]).name,
                repeat_run=Path(manifest["evidence_dir"]).name,
                primary_plan_sha256=first_manifest["plan_sha256"],
                repeat_plan_sha256=manifest["plan_sha256"],
                declared_plan_changes=["independent_repeat false->true",
                                       "race screenshot delay 44s->15s after menu start"],
                channels=channels)


def load_reference(root: Path = RUN, *, repeat: bool = False):
    m = json.loads((root / "manifest.json").read_text())
    plan_path = root / "plan.json"
    plan = json.loads(plan_path.read_text())
    expected, config = capture.build_plan(plan["shim_sha256"], repeat)
    # The retained capture plan declared the x=386 slider as $10k. The later
    # setup/RNG work established the actual menu value is $11k. Preserve the
    # recorded plan bytes as the primary provenance and admit either metadata
    # value while still validating every other field and the declared click.
    if plan.get("expected_money") in (10000, 11000):
        expected["expected_money"] = plan["expected_money"]
    fc.require(m["status"] == "observed" and m["runner_exit"] == 0 and
               m["profile_restored"] is True, "unfinished or un-restored Original run")
    fc.require(fc.digest(plan_path) == m["plan_sha256"] and plan == expected,
               "changed or mismatched capture plan")
    repeat_report = verify_strict_repeat(root, m, plan) if repeat else None
    fc.require((root / "config.txt").read_bytes() == config.encode("ascii"), "changed controls/setup")
    fc.verify_runner(root, m)
    io = root / "qa-io"
    fc.verify_channels(io, m["outputs"], channels=("commands.bin", "controller.bin",
                       "fun_oracle.bin", "fun_oracle_rng.bin", "telemetry.bin",
                       "fun_collision_calls.bin"))
    state = dict(line.split("=", 1) for line in (io / "step_state.txt").read_text().splitlines()
                 if "=" in line)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 0 and
               int(state["CALL_SEQ"]) == capture.END_TICK + 10, "incomplete race trace")
    masks = [[0, 0, 0] for _ in range(capture.END_TICK + 1)]
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, {"end": capture.END_TICK, "world": 0,
                                         "roster": list(range(8))}, masks, mode=0))
    fc.require(len(frames) == capture.END_TICK + 3 and len(frames[-1].cars) == 8,
               "incomplete eight-driver checkpoints")
    fc.require(all(not any(frame.masks) for frame in frames), "human input was present")
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    fc.verify_checkpoints(frames, draws, presentation_sites=(0x40bfda,))

    command_rows = list(rc.ROW.iter_unpack((io / "commands.bin").read_bytes()))
    fc.require(all(row[0] == i for i, row in enumerate(command_rows)), "command sequence gap")
    snapshot_rows = list(rc.CONTROLLER.iter_unpack((io / "controller.bin").read_bytes()))
    snapshots = {}
    calls = {}
    latches = {}
    for row in command_rows:
        seq, phase, call_tick, game_tick, players, flags, who, participant_flags, site, after = row[:10]
        if site == rc.DECIDE:
            fc.require(1 <= who < 8 and players == 8 and flags == 1 and participant_flags == 2,
                       f"wrong CPU dispatch row {seq}")
            key = (who, phase, game_tick)
            calls.setdefault(key, {})[after] = row
        elif site in (rc.REFRESH, rc.HOLD):
            fc.require(1 <= who < 8 and players == 8 and flags == 1 and participant_flags == 2,
                       f"wrong CPU latch row {seq}")
            key = (who, phase, game_tick)
            latches.setdefault(key, {}).setdefault(site, {})[after] = row
    for row in snapshot_rows:
        tag, seq, after, tick, phase, state_bytes = row
        fc.require(tag == b"CPU1" and seq < len(command_rows), "bad CPU snapshot tag/sequence")
        command = command_rows[seq]
        fc.require(command[8] == rc.DECIDE and command[9] == after and
                   command[1] == phase and command[3] == tick,
                   f"snapshot/command join failure at sequence {seq}")
        key = (command[6], phase, tick)
        fc.require(key not in snapshots or after not in snapshots[key], "duplicate CPU snapshot")
        snapshots.setdefault(key, {})[after] = state_bytes
    expected_keys = {(who, phase, tick) for who in range(1, 8)
                     for phase, ticks in ((1, (0,)), (2, range(capture.END_TICK + 1)))
                     for tick in ticks}
    fc.require(set(calls) == expected_keys and set(snapshots) == expected_keys and
               set(latches) == expected_keys,
               "missing or extra CPU decision samples")
    applied = {}
    for key in expected_keys:
        fc.require(set(calls[key]) == {0, 1} and set(snapshots[key]) == {0, 1},
                   f"incomplete before/after pair {key}")
        before_row, after_row = calls[key][0], calls[key][1]
        before, after = snapshots[key][0], snapshots[key][1]
        who, phase, tick = key
        refresh = phase == 1 or tick % 4 == 0
        latch_site = rc.REFRESH if refresh else rc.HOLD
        fc.require(set(latches[key]) == {latch_site} and
                   set(latches[key][latch_site]) == {0, 1},
                   f"missing or wrong control latch at {key}")
        latch_before, latch_after = (latches[key][latch_site][side] for side in (0, 1))
        fc.require((before_row[0] + 1, before_row[0] + 2, before_row[0] + 3) ==
                   (latch_before[0], latch_after[0], after_row[0]),
                   f"decision/latch order changed at {key}")
        fc.require(latch_before[10:15] == latch_after[10:15] and
                   latch_before[10:13] == after_row[10:13],
                   f"latch did not apply the controller command at {key}")
        expected_car = bytearray(latch_before[-1])
        for offset in rc.LATCH_WORDS:
            i = offset - fc.CAR_START
            expected_car[i:i+4] = latch_after[-1][i:i+4]
        fc.require(latch_after[-1] == expected_car,
                   f"unexpected vehicle writes in applied control latch at {key}")
        applied[key] = {
            "steering": struct.unpack("<f", struct.pack("<I", latch_before[10]))[0],
            "throttle": struct.unpack("<f", struct.pack("<I", latch_before[11]))[0],
            "buttons": latch_before[12],
        }
        fc.require(before_row[10:13] == (unpack(before, 0x164, "I"),
                                          unpack(before, 0x168, "I"),
                                          unpack(before, 0x16c, "I")) and
                   after_row[10:13] == (unpack(after, 0x164, "I"),
                                        unpack(after, 0x168, "I"),
                                        unpack(after, 0x16c, "I")) and
                   before_row[14] == after_row[14] and
                   before_row[13] == after_row[13] == int(refresh),
                   f"decision arguments changed at {key}")
        if not refresh:
            fc.require(before == after and before_row[10:13] ==
                       (unpack(before, 0x164, "I"), unpack(before, 0x168, "I"),
                        unpack(before, 0x16c, "I")), f"hold mutated state at {key}")
        fc.require(unpack(after, 0x228, "I") < 64 and unpack(after, 0x21c, "I") == 0,
                   f"wrong profile/difficulty at {key}")
        expected_tick = -1 if phase == 1 else tick
        car = before_row[-1]
        original_car = frames[expected_tick + 1].cars[who]
        for offset, size in ((0x6f8, 24), (0x730, 24), (0x750, 16), (0x795, 1),
                             (0x798, 12), (0x7a5, 1), (0x7b8, 4), (0x7cc, 4),
                             (0x7e0, 4), (0x860, 8), (0x8f8, 8), (0x910, 108),
                             (0x958, 16), (0xa0c, 4), (0xa38, 16), (0xacc, 8),
                             (0xb88, 4)):
            start = offset - fc.CAR_START
            fc.require(car[start:start+size] == original_car[start:start+size],
                       f"stale driver {who} observation +{offset:#x} at {expected_tick}")
    fc.require(all(len({(phase, tick) for who2, phase, tick in snapshots if who2 == who}) == 402
                   for who in range(1, 8)), "wrong per-CPU decision count")
    collision = collision_trace_summary(io / "fun_collision_calls.bin")
    return m, plan, frames, command_rows, snapshots, applied, collision, repeat_report


def _car_value(car: bytes, offset: int, kind: str):
    return struct.unpack_from("<" + kind, car, offset - fc.CAR_START)[0]


def build_shadow_input(frames, command_rows, snapshots):
    resources = {value: (model, paint)
                 for model, row in enumerate(VEHICLE_RESOURCE_IDS)
                 for paint, value in enumerate(row)}
    models, paints, profiles = [], [], [0] * 8
    steering_sensitivity, nominal_speed = [], []
    for who, car in enumerate(frames[0].cars):
        model, paint = resources.get(_car_value(car, 0xb00, "I"), (None, None))
        fc.require(model is not None and paint is not None, f"unknown vehicle at slot {who}")
        models.append(model)
        paints.append(paint)
        steering_sensitivity.append(_car_value(car, 0x86c, "f"))
        nominal_speed.append(_car_value(car, 0xaa8, "f"))
        if who:
            key = (who, 1, 0)
            profiles[who] = unpack(snapshots[key][1], 0x228, "I")

    lines = [" ".join(str(v) for i in range(8)
                       for v in ((models[i], paints[i], steering_sensitivity[i], nominal_speed[i])
                                 if i == 0 else
                                 (models[i], paints[i], profiles[i], steering_sensitivity[i],
                                  nominal_speed[i])))]
    for sample_tick in range(-1, capture.END_TICK + 1):
        frame = frames[sample_tick + 1]
        lines.append(str(sample_tick))
        for who, car in enumerate(frame.cars):
            values = (
                _car_value(car, 0x6f8, "d"), _car_value(car, 0x700, "d"),
                _car_value(car, 0x708, "d"), _car_value(car, 0x7e0, "f"),
                _car_value(car, 0x795, "B"), _car_value(car, 0x7a5, "B"),
                _car_value(car, 0x750, "d"), _car_value(car, 0x758, "d"),
                _car_value(car, 0x7cc, "f"), _car_value(car, 0xa0c, "i"),
            )
            lines.append(" ".join(map(str, values)))
        phase = 1 if sample_tick == -1 else 2
        game_tick = 0 if sample_tick == -1 else sample_tick
        for who in range(1, 8):
            before, after = snapshots[(who, phase, game_tick)][0], snapshots[(who, phase, game_tick)][1]
            car = frame.cars[who]
            route_base = unpack(before, 0x154, "I")
            pointer = unpack(before, 0x150, "I")
            segment_ptr = _car_value(car, 0xaf8, "I")
            fc.require(segment_ptr == 0 or (segment_ptr >= route_base and
                       (segment_ptr-route_base) % 60 == 0),
                       f"invalid route pointer CPU{who} tick {sample_tick}")
            segment = -1 if segment_ptr == 0 else (segment_ptr-route_base)//60
            fields = [
                *(_car_value(car, off, typ) for off, typ in (
                    (0x750, "d"), (0x758, "d"), (0x738, "d"), (0x740, "d"),
                    (0x730, "d"))),
                segment, _car_value(car, 0xad4, "i"), _car_value(car, 0x7b8, "i"),
                unpack(before, 0x178, "B"),
                *(_car_value(car, off, "f") for off in (0x798, 0x79c, 0x7a0, 0x8f8,
                                                           0x8fc, 0xb88)),
                _car_value(car, 0x860, "d"), unpack(before, 0x1fc, "i"),
                unpack(before, 0x15c, "i"), pointer & 0x3fff,
                _car_value(car, 0xacc, "i"), _car_value(car, 0x964, "i"),
                unpack(before, 0x208, "f"), _car_value(car, 0x958, "i"),
                _car_value(car, 0xa38, "B"), _car_value(car, 0xad3, "B"),
                _car_value(car, 0x970, "i"), _car_value(car, 0x978, "i"),
                _car_value(car, 0xa39, "B"), _car_value(car, 0xa3c, "f"),
                _car_value(car, 0xa40, "f"), _car_value(car, 0xa44, "i"),
            ]
            # The CPU receives the three initialized weapon descriptor rows from
            # its own controller. They are copied by FUN_00403530 at 0x403645.
            for j, base in enumerate((0x00, 0x10, 0x20)):
                fields.extend((int(before[base] != 0 and
                                   _car_value(car, 0x91c + 24*j, "i") > 0),
                               *(int(v != 0) for v in before[base+1:base+5])))
            lines.append(" ".join(map(str, fields)))
    return "\n".join(lines) + "\n", models, paints, profiles


def _typed(value: str, kind: str):
    return float(value) if kind.startswith("f") else int(value)


def parse_live(stdout: str):
    observations = {}
    states = {}
    decisions = []
    setup = []
    roster = {}
    damage = {}
    for line in stdout.splitlines():
        raw = line.split(",")
        tag = raw[0]
        if tag == "C":
            decisions.append(line)
        elif tag == "O":
            fc.require(len(raw) == 3 + len(LIVE_CAR_FIELDS) * 8 + len(LIVE_CPU_FIELDS),
                       f"malformed live observation: {line[:120]}")
            tick, who = int(raw[1]), int(raw[2])
            fc.require(1 <= who < 8 and (tick, who) not in observations,
                       "duplicate or invalid live observation key")
            pos = 3
            values = {}
            for participant in range(8):
                for name, kind, _ in LIVE_CAR_FIELDS:
                    values[f"cpu{who}.participant{participant}.{name}"] = _typed(raw[pos], kind)
                    pos += 1
            for name, kind, _ in LIVE_CPU_FIELDS:
                values[f"cpu{who}.{name}"] = _typed(raw[pos], kind)
                pos += 1
            observations[(tick, who)] = values
        elif tag == "S":
            fc.require(len(raw) == 3 + len(vr.KEYS), f"malformed live state: {line[:120]}")
            tick, who = int(raw[1]), int(raw[2])
            fc.require(0 <= who < 8 and (tick, who) not in states,
                       "duplicate or invalid live state key")
            values = {f"p{who}.{key}": _typed(value, vr.SOURCES[key][0])
                      for key, value in zip(vr.KEYS, raw[3:], strict=True)}
            states[(tick, who)] = values
        elif tag == "I":
            setup.append(line)
        elif tag == "K":
            values = raw[1:]
            fc.require(len(values) == 31, f"malformed roster row: {line[:120]}")
            slot = int(values[0])
            fc.require(slot not in roster and 0 <= slot < 8, "duplicate or invalid roster slot")
            roster[slot] = tuple(_typed(v, kind) for v, kind in zip(values, (
                "i32", "i32", "i32", "i32",
                *(["i32", "u32", "u32"] * 3),
                "i32", "u32", "u32", "i32", "u32", "u8",
                "i32", "i32", "i32", "f64", "f64", "f64", "f64", "f32", "f32",
                "f32", "i32", "u8"), strict=True))
        elif tag == "D":
            fc.require(len(raw) == 8, f"malformed live damage event: {line[:120]}")
            tick, sequence, kind, source, victim, amount, blocked = map(int, raw[1:])
            events = damage.setdefault(tick, [])
            fc.require(sequence == len(events) and 0 <= source < 8 and 0 <= victim < 8,
                       f"invalid ordered damage event at tick {tick}")
            events.append(dict(tick=tick, sequence=sequence, kind=kind, source=source,
                               victim=victim, amount=amount, blocked=blocked))
        else:
            raise ValueError(f"unexpected live output row {tag!r}")
    return observations, states, parse_shadow("\n".join(decisions)), setup, roster, damage


def expected_live_observations(stream: str):
    rows = iter(stream.splitlines())
    next(rows)  # model/paint/profile/controller parameter header
    result = []
    for sample_tick in range(-1, capture.END_TICK + 1):
        fc.require(int(next(rows)) == sample_tick, "misaligned offline observation projection")
        participants = [next(rows).split() for _ in range(8)]
        expected = {}
        for who in range(1, 8):
            for participant, tokens in enumerate(participants):
                fc.require(len(tokens) == len(LIVE_CAR_FIELDS), "bad participant observation row")
                for (name, kind, _), token in zip(LIVE_CAR_FIELDS, tokens, strict=True):
                    expected[f"cpu{who}.participant{participant}.{name}"] = _typed(token, kind)
            tokens = next(rows).split()
            fc.require(len(tokens) == len(LIVE_CPU_FIELDS) + 1,
                       f"bad CPU observation row at {sample_tick}/{who}")
            # The extra value at index 21 is controller memory fallback. The
            # live controller owns this state and compares it in its output;
            # the route-record path does not read this caller fallback.
            tokens = tokens[:21] + tokens[22:]
            for (name, kind, _), token in zip(LIVE_CPU_FIELDS, tokens, strict=True):
                expected[f"cpu{who}.{name}"] = _typed(token, kind)
        result.append(Sample(sample_tick, expected))
    fc.require(next(rows, None) is None, "trailing observation projection")
    return result


def compare_live_roster(roster, frames, snapshots, models, paints):
    resources = {value: (model, paint)
                 for model, row in enumerate(VEHICLE_RESOURCE_IDS)
                 for paint, value in enumerate(row)}
    failures = []
    for slot in range(8):
        fc.require(slot in roster, f"missing native roster slot {slot}")
        row = roster[slot]
        car = frames[0].cars[slot]
        model, paint = resources.get(_car_value(car, 0xb00, "I"), (None, None))
        expected_profile = -1 if slot == 0 else unpack(snapshots[(slot, 1, 0)][1], 0x228, "I")
        checks = [("model", row[1], model), ("paint", row[2], paint),
                  ("profile", row[3], expected_profile)]
        cursor = 4
        for index, offset in enumerate((0x910, 0x928, 0x940)):
            checks.extend(((f"front{index}.id", row[cursor], _car_value(car, offset, "i")),
                           (f"front{index}.level", row[cursor+1], _car_value(car, offset+4, "i")),
                           (f"front{index}.capacity", row[cursor+2], _car_value(car, offset+8, "i"))))
            cursor += 3
        checks.extend((
            ("rear.id", row[13], _car_value(car, 0x958, "i")),
            ("rear.factor", row[14], _car_value(car, 0x95c, "I")),
            ("rear.multiplier", row[15], _car_value(car, 0x960, "I")),
            ("extra.id", row[16], _car_value(car, 0x970, "i")),
            ("extra.capacity", row[17], _car_value(car, 0x974, "I")),
            ("special.capacity", row[18], _car_value(car, 0xb8c, "B")),
            ("top_speed", row[22], _car_value(car, 0x848, "d")),
            ("drag", row[23], _car_value(car, 0x850, "d")),
            ("rolling", row[24], _car_value(car, 0x858, "d")),
            ("lateral_threshold", row[25], _car_value(car, 0x860, "d")),
            ("base_acceleration", row[26], _car_value(car, 0x868, "f")),
            ("steering_sensitivity", row[27], _car_value(car, 0x86c, "f")),
            ("nominal_speed", row[28], _car_value(car, 0xaa8, "f")),
            ("max_health", row[29], _car_value(car, 0x904, "i")),
            ("ram_source", row[30], _car_value(car, 0xb08, "B")),
        ))
        for name, actual, expected in checks:
            if type(expected) is float:
                equal = abs(actual - expected) <= 1e-6
            else:
                equal = actual == expected
            if not equal:
                failures.append(dict(slot=slot, field=name, expected=expected, actual=actual))
    return dict(status="PASS" if not failures else "DIVERGED", slots=len(roster),
                failures=failures[:40], failure_count=len(failures),
                models=models, paints=paints)


def compact_comparison(report, *, include_details=False):
    stats = report["statistics"]
    differing = [dict(field=name, **row) for name, row in stats.items() if row["bit_differences"]]
    differing.sort(key=lambda row: (-row["failures"], -row["max_abs"], row["field"]))
    result = dict(status=report["status"], ticks=report["ticks"], fields=report["fields"],
                  policy=report["policy"], first_divergence=report["first_divergence"],
                  first_bit_difference=report["first_bit_difference"],
                  matching_prefix=report["matching_prefix"], differing_fields=differing[:40],
                  differing_field_count=len(differing),
                  max_abs=max((row["max_abs"] for row in stats.values()), default=0.))
    if include_details:
        result.update({key: value for key, value in report.items()
                       if key not in {"status", "ticks", "fields", "policy", "first_divergence",
                                      "first_bit_difference", "matching_prefix", "statistics"}})
    return result


def live_state_comparison(frames, native_states):
    expected = []
    for tick, frame in enumerate(frames, -2):
        values = {f"p{slot}.{key}": frame.car(slot, offset, fc.FORMATS[kind])
                  for slot in range(8) for key in vr.KEYS
                  for kind, offset in [vr.SOURCES[key]]}
        expected.append(Sample(tick, values))
    fc.require(len(native_states) == 8 * len(frames), "missing live all-driver state rows")
    observed = []
    for tick in range(-2, capture.END_TICK + 1):
        values = {}
        for slot in range(8):
            fc.require((tick, slot) in native_states, f"missing native state at {tick}/CPU{slot}")
            values.update(native_states[(tick, slot)])
        observed.append(Sample(tick, values))
    return compare(GRID_STATE_FIELDS, expected, observed, expected=len(expected), start=-2,
                   strict=False)


def live_observation_comparison(stream, native_observations):
    expected = expected_live_observations(stream)
    fc.require(len(native_observations) == 7 * len(expected), "missing live CPU observations")
    observed = []
    for tick in range(-1, capture.END_TICK + 1):
        values = {}
        for slot in range(1, 8):
            fc.require((tick, slot) in native_observations,
                       f"missing native CPU observation at {tick}/{slot}")
            values.update(native_observations[(tick, slot)])
        observed.append(Sample(tick, values))
    return compare(LIVE_OBS_FIELDS, expected, observed, expected=len(expected), start=-1,
                   strict=False)


def live_damage_comparison(frames, collision, native_damage):
    # Compare ordered collision events only while every participant pair is
    # covered. The setup/race pair trace is capped; health/cause checkpoints
    # cover the full race, but cannot recover blocked requests that leave state
    # unchanged or ordering among later events.
    oracle_changes = []
    for index, (before, after) in enumerate(zip(frames, frames[1:]), 1):
        for slot in range(8):
            old = (before.car(slot, 0x908), before.car(slot, 0xa0c))
            new = (after.car(slot, 0x908), after.car(slot, 0xa0c))
            if old != new:
                oracle_changes.append(dict(tick=index - 2, slot=slot,
                                           health_before=old[0], health_after=new[0],
                                           cause_before=old[1], cause_after=new[1]))
    covered_through = collision["complete_through_tick"]
    expected = [row for row in collision["ordered_damage_transitions"]
                if -1 <= row["tick"] <= covered_through]
    expected_by_tick = {tick: [] for tick in range(-1, covered_through + 1)}
    for row in expected:
        expected_by_tick[row["tick"]].append({
            key: row[key] for key in ("kind", "source", "victim", "amount", "blocked")})
    native_by_tick = {
        tick: [{key: row[key] for key in ("kind", "source", "victim", "amount", "blocked")}
               for row in native_damage.get(tick, ()) if row["kind"] == 1]
        for tick in range(-1, covered_through + 1)
    }
    fields = (Field("zero", "zero", "ordered damage sequence", "u32"),)
    event_fields = tuple(Field(key, key, "ordered damage request", "u32") for key in
                          ("kind", "source", "victim", "amount", "blocked"))
    expected_samples = [Sample(tick, {"zero": 0}, {"damage": expected_by_tick[tick]})
                        for tick in range(-1, covered_through + 1)]
    observed_samples = [Sample(tick, {"zero": 0}, {"damage": native_by_tick.get(tick, [])})
                        for tick in range(-1, covered_through + 1)]
    report = compare(fields, expected_samples, observed_samples,
                     expected=covered_through + 2, start=-1, strict=True,
                     pools={"damage": event_fields})
    native_covered_count = sum(map(len, native_by_tick.values()))
    native_uncovered_collisions = [row for tick, rows in native_damage.items()
                                   if tick > covered_through for row in rows
                                   if row["kind"] == 1]
    native_projectile_events = [row for rows in native_damage.values() for row in rows
                                if row["kind"] == 2]
    report.update(status=("NOT_EXERCISED" if report["status"] == "PASS" and not expected and
                          native_covered_count == 0 and not oracle_changes else report["status"]),
                  original_ordered_events=len(expected),
                  original_trace_events_total=len(collision["ordered_damage_transitions"]),
                  original_uncovered_trace_events=(
                      len(collision["ordered_damage_transitions"]) - len(expected)),
                  native_ordered_events=native_covered_count,
                  native_uncovered_collision_events=len(native_uncovered_collisions),
                  native_projectile_events=len(native_projectile_events),
                  oracle_health_cause_transitions=len(oracle_changes),
                  original_event_details=expected[:20], oracle_changes=oracle_changes[:20],
                  original_call_trace={k: collision[k] for k in
                      ("rows", "declared_limit", "limit_reached", "complete_pair_passes",
                       "partial_pairs", "last_tick", "complete_through_tick", "partial_tick")},
                  scope="ordered collision requests through the last complete pair pass; "
                        "later state only, no blocked-request parity claim")
    return report


def parse_shadow(stdout: str):
    result = {}
    for line in stdout.splitlines():
        raw = line.split(",")
        fc.require(len(raw) == 35,
                   f"malformed shadow output: {line[:120]}")
        fc.require(raw[0] == "C", "unexpected shadow output")
        tick, who = int(raw[1]), int(raw[2])
        names = ("segment", *(f"path{i}" for i in range(6)), "fork", "backward", "reversing",
                 "reverse_count", "extra_timer", "candidate_count", "nearest",
                 *(f"eligible{i}" for i in range(3)),
                 *(f"consecutive{i}" for i in range(3)), *(f"cooldown{i}" for i in range(3)),
                 "pulse", "pulse_wait", "memory", "hit_timer", "override", "score",
                 "steering", "throttle", "buttons")
        values = {}
        for name, value in zip(names, raw[3:], strict=True):
            values[name] = float(value) if name in {"memory", "override", "score", "steering", "throttle"} else int(value)
        fc.require((who, tick) not in result, f"duplicate shadow sample CPU{who}/{tick}")
        result[(who, tick)] = values
    return result


def compare_shadow(shadow, snapshots, applied):
    expected, observed = [], []
    expected_applied, observed_applied = [], []
    targets = []
    for sample_tick in range(-1, capture.END_TICK + 1):
        want_row, got_row = {}, {}
        expected_applied_row, observed_applied_row = {}, {}
        for who in range(1, 8):
            phase, tick = (1, 0) if sample_tick == -1 else (2, sample_tick)
            state = snapshots[(who, phase, tick)][1]
            for name, offset, kind in OUTPUT:
                value = unpack(state, offset, kind)
                want_row[f"cpu{who}.{name}"] = value
            got = shadow[(who, sample_tick)]
            # The Original stores the nearest-target pointer at +0x1c0. Its
            # candidate records are in the same controller at +0x30, stride 0x1c.
            count = unpack(state, 0x1bc, "i")
            base = unpack(state, 0x14c, "I")
            controller_va = base + 0x2b0cc - 0x234b8 + who * 0x23c
            list_ptr = unpack(state, 0x1c0, "I")
            target_slots = []
            if count:
                fc.require(0 < count <= 7 and list_ptr == controller_va + 0x30,
                           f"unexpected Original target list CPU{who}/{sample_tick}")
                for i in range(count):
                    ptr = unpack(state, 0x30 + 0x1c*i, "I")
                    fc.require(ptr >= base and (ptr-base) % 0xbb8 == 0 and
                               (ptr-base)//0xbb8 < 8, "invalid target identity pointer")
                    target_slots.append((ptr-base)//0xbb8)
            else:
                fc.require(list_ptr == 0, "target pointer without candidates")
            got_row.update({f"cpu{who}.{name}": got[name] for name, _, _ in OUTPUT})
            target_pointer = (base + target_slots[0] * 0xbb8) if target_slots else 0
            fc.require(target_pointer == (unpack(state, 0x30, "I") if target_slots else 0),
                       f"target list head does not resolve for CPU{who}/{sample_tick}")
            targets.append({"tick": sample_tick, "cpu": who, "candidate_order": target_slots,
                            "nearest_original": target_slots[0] if target_slots else -1,
                            "nearest_native": got["nearest"],
                            "candidate_count_native": got["candidate_count"]})
            key = (who, phase, tick)
            want = applied[key]
            expected_applied_row.update({f"cpu{who}.{name}": want[name]
                                         for name in ("steering", "throttle", "buttons")})
            observed_applied_row.update({f"cpu{who}.{name}": got[name]
                                         for name in ("steering", "throttle", "buttons")})
        expected.append(Sample(sample_tick, want_row))
        observed.append(Sample(sample_tick, got_row))
        expected_applied.append(Sample(sample_tick, expected_applied_row))
        observed_applied.append(Sample(sample_tick, observed_applied_row))
    report = compare(OUT_FIELDS, expected, observed, expected=len(expected), start=-1, strict=True)
    applied_report = compare(APPLIED_FIELDS, expected_applied, observed_applied,
                              expected=len(expected_applied), start=-1, strict=True)
    target_failures = [r for r in targets if r["nearest_original"] != r["nearest_native"]]
    # Count and nearest are also part of the exact controller projection above.
    target_report = dict(status="PASS" if not target_failures else "DIVERGED",
                         samples=len(targets), failures=len(target_failures),
                         first_divergence=target_failures[0] if target_failures else None,
                         policy="exact participant slot identity")
    return report, applied_report, target_report, targets, target_failures


def run(shadow_exe: Path, dat: Path = DATA, root: Path = RUN, *, repeat: bool = False):
    m, plan, frames, commands, snapshots, applied, collision, repeat_report = load_reference(
        root, repeat=repeat)
    stream, models, paints, profiles = build_shadow_input(frames, commands, snapshots)
    producer = fc.digest(shadow_exe)
    result = subprocess.run([str(shadow_exe.resolve()), str(dat.resolve())], input=stream,
                            text=True, capture_output=True, timeout=90)
    fc.require(result.returncode == 0 and producer == fc.digest(shadow_exe),
               f"shadow execution failed: {result.stderr[-600:]}")
    shadow = parse_shadow(result.stdout)
    fc.require(len(shadow) == 7 * (capture.END_TICK + 2), "missing shadow decisions")
    report, applied_report, target_report, targets, target_failures = compare_shadow(
        shadow, snapshots, applied)
    report.update(schema=SCHEMA, status="PASS" if report["status"] == "PASS" and
                  applied_report["status"] == "PASS" and target_report["status"] == "PASS" else "DIVERGED",
                  evidence_class="original-observation-offline-decision",
                  original_run=Path(m["evidence_dir"]).name,
                  plan_sha256=fc.digest(root / "plan.json"),
                  original_controller_sha256=m["outputs"]["controller.bin"]["sha256"],
                  original_commands_sha256=m["outputs"]["commands.bin"]["sha256"],
                  original_rng_sha256=m["outputs"]["fun_oracle_rng.bin"]["sha256"],
                  original_collision_sha256=m["outputs"]["fun_collision_calls.bin"]["sha256"],
                  shadow_sha256=producer, input_sha256=hashlib.sha256(stream.encode()).hexdigest(),
                  original_profiles=profiles, vehicle_models=models, paints=paints,
                  original_money_plan_value=plan.get("expected_money"),
                  strict_repeat=repeat_report,
                  decisions_per_cpu=capture.END_TICK + 2,
                  collision_trace=collision,
                  applied=applied_report, target_identity=target_report,
                  nearest_target_failures=target_failures[:40],
                  target_sample_digest=hashlib.sha256(json.dumps(targets, separators=(",", ":")).encode()).hexdigest(),
                  target_sample_count=len(targets))
    return report


def run_live(live_exe: Path, dat: Path = DATA, root: Path = RUN, *, repeat: bool = False):
    m, plan, frames, commands, snapshots, applied, collision, repeat_report = load_reference(
        root, repeat=repeat)
    stream, models, paints, profiles = build_shadow_input(frames, commands, snapshots)
    controls = f"{capture.END_TICK}\n" + "0 0\n" * (capture.END_TICK + 2)
    producer = fc.digest(live_exe)
    result = subprocess.run([str(live_exe.resolve()), str(dat.resolve()), "--live"],
                            input=controls, text=True, capture_output=True, timeout=180)
    fc.require(result.returncode == 0 and producer == fc.digest(live_exe),
               f"live grid execution failed: {result.stderr[-800:]}")
    observations, states, shadow, setup, native_roster, damage = parse_live(result.stdout)
    decision_report, applied_report, target_report, targets, target_failures = compare_shadow(
        shadow, snapshots, applied)
    observation_report = live_observation_comparison(stream, observations)
    state_report = live_state_comparison(frames, states)
    setup_report = versus_setup.compare_setup(root, setup)
    roster_report = compare_live_roster(native_roster, frames, snapshots, models, paints)
    damage_report = live_damage_comparison(frames, collision, damage)
    reports = dict(setup_rng=setup_report, roster=roster_report,
                   decision=decision_report, applied=applied_report,
                   target_identity=target_report, observation=observation_report,
                   state=state_report, ordered_damage=damage_report)
    compared = (setup_report["status"] == "PASS" and roster_report["status"] == "PASS" and
                decision_report["status"] == "PASS" and applied_report["status"] == "PASS" and
                target_report["status"] == "PASS" and observation_report["status"] == "PASS" and
                state_report["status"] == "PASS" and damage_report["status"] != "DIVERGED")
    return dict(schema=SCHEMA, mode="live", status="PASS" if compared else "DIVERGED",
                coverage="partial-no-original-damage-event" if
                    damage_report["status"] == "NOT_EXERCISED" else "captured-event-window",
                evidence_class="native-autonomous-max-roster",
                original_run=Path(m["evidence_dir"]).name,
                plan_sha256=fc.digest(root / "plan.json"),
                original_command_sha256=m["outputs"]["commands.bin"]["sha256"],
                original_controller_sha256=m["outputs"]["controller.bin"]["sha256"],
                original_rng_sha256=m["outputs"]["fun_oracle_rng.bin"]["sha256"],
                original_collision_sha256=m["outputs"]["fun_collision_calls.bin"]["sha256"],
                live_sha256=producer, input_sha256=hashlib.sha256(controls.encode()).hexdigest(),
                export_sha256=hashlib.sha256(result.stdout.encode()).hexdigest(),
                original_money_plan_value=plan.get("expected_money"),
                strict_repeat=repeat_report,
                original_profiles=profiles, vehicle_models=models, paints=paints,
                decisions_per_cpu=capture.END_TICK + 2,
                target_sample_count=len(targets),
                nearest_target_failures=target_failures[:40],
                target_sample_digest=hashlib.sha256(
                    json.dumps(targets, separators=(",", ":")).encode()).hexdigest(),
                reports={name: (compact_comparison(value, include_details=name == "ordered_damage")
                                if "statistics" in value else value)
                         for name, value in reports.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shadow", type=Path, default=ROOT / "build/core/mcr_versus_grid_shadow")
    parser.add_argument("--dat", type=Path, default=DATA)
    parser.add_argument("--capture", type=Path, default=RUN)
    parser.add_argument("--phase", choices=("offline", "live"), default="offline")
    parser.add_argument("--repeat", action="store_true",
                        help="validate against the independently captured strict repeat")
    parser.add_argument("--local", action="store_true",
                        help="return SKIP when the canonical local capture or DAT is absent")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    capture_root = args.capture
    if args.repeat and capture_root.resolve() == RUN.resolve():
        capture_root = EVIDENCE / capture.run_name(True)
    if args.local and (not args.dat.is_file() or not capture_root.is_dir() or
                       not (capture_root / "manifest.json").is_file()):
        print("SKIP missing local DAT or max-roster capture")
        return 77
    try:
        report = (run_live(args.shadow, args.dat, capture_root, repeat=args.repeat)
                  if args.phase == "live" else
                  run(args.shadow, args.dat, capture_root, repeat=args.repeat))
        payload = json.dumps(report, indent=2, allow_nan=False)
        if args.json:
            args.json.write_text(payload + "\n")
        print(payload)
        return int(report["status"] != "PASS")
    except (ValueError, OSError, KeyError, struct.error, subprocess.TimeoutExpired) as exc:
        print("INVALID", exc)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
