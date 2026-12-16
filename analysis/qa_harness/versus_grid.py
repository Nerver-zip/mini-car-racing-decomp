"""Compare all seven Original Versus CPU decisions on a captured 8-car trace."""
from __future__ import annotations

import argparse
import hashlib
import json
import mmap
from pathlib import Path
import struct
import subprocess

from . import (capture_mcr14_max_roster as capture, fun_capture as fc,
               cpu_comparison as cpu, fun_grid, fun_shot_motion as motion,
               race_commands as rc, versus_replay as vr,
               versus_setup)
from .versus_late_grid import EFFECT_TICKS, Grid
from .drive_oracle import verify_dat
from .state_oracle import Field, Sample, compare
from .telemetry import VEHICLE_RESOURCE_IDS

SCHEMA = "mcr.versus-grid-cpu.v1"
ROOT = fc.REPO_ROOT
EVIDENCE = fc.REPO_ROOT / "analysis/raw/qa-harness/readiness"
RUN = EVIDENCE / capture.RUN_NAME
DATA = Path("/mnt/asphalt/datfile.dat")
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
GRID_EQUIPMENT = cpu.equipment_fields(8)
REPEAT_CHANNELS = ("commands.bin", "controller.bin", "fun_oracle.bin",
                   "fun_oracle_rng.bin", "telemetry.bin")


def grid_channels(grid):
    names = (*REPEAT_CHANNELS, "fun_collision_calls.bin")
    if grid and grid.effects:
        names += ("fun_cosmetic_full_calls.bin", "fun_rng_calls.bin",
                  *(f"scene_particles_{tick:06d}.bin" for tick in EFFECT_TICKS))
    return names


def unpack(state: bytes, offset: int, kind: str):
    return struct.unpack_from("<" + kind, state, offset)[0]


def collision_trace_summary(path: Path, dense_end=None):
    return collision_summaries(path, (dense_end,))[0]


def collision_summaries(path: Path, ends):
    body = 0x418
    row_size = 16 + 4 * body
    fc.require(path.stat().st_size and path.stat().st_size % row_size == 0, "truncated pair-call observation")
    with path.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        reports = []
        start = 0
        for end in ends:
            stop = len(data) if end is None else start + 28 * (end + 2) * row_size
            with memoryview(data)[start:stop] as chunk:
                reports.append(_collision_rows(chunk, row_size, body, end))
            start = stop
        fc.require(start == len(data), "trailing pair calls")
        return reports


def _collision_rows(data, row_size, body, dense_end):
    rows = len(data) // row_size
    if dense_end is not None:
        fc.require(rows == 28 * (dense_end + 2), "incomplete dense pair stream")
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
                                    blocked=0,  # a published cause/timer includes zero-damage hits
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
    return dict(rows=rows, declared_limit=1200 if dense_end is None else None,
                limit_reached=dense_end is None and rows >= 1200,
                complete_pair_passes=complete_groups, partial_pairs=partial_rows,
                last_tick=struct.unpack_from("<I", data, (rows - 1) * row_size)[0],
                complete_through_tick=complete_through_tick,
                partial_tick=partial_tick,
                ordered_damage_transitions=observed,
                ordered_damage_transition_count=len(observed),
                full_window_health_cause_changes=None)


def verify_strict_repeat(root: Path, manifest, plan, grid: Grid | None = None):
    primary = RUN if grid is None else EVIDENCE / grid.run_name()
    first_manifest = json.loads((primary / "manifest.json").read_text())
    first_plan = json.loads((primary / "plan.json").read_text())
    if grid is None:
        expected_first, first_config = capture.build_plan(first_plan["shim_sha256"])
        if first_plan.get("expected_money") in (10000, 11000):
            expected_first["expected_money"] = first_plan["expected_money"]
        repeat_name = capture.run_name(True)
        fc.require(plan["shim_sha256"] == capture.REPEAT_SHIM_SHA256, "unexpected repeat shim")
    else:
        expected_first, first_config = grid.build_plan(first_plan["shim_sha256"])
        repeat_name = grid.run_name(True)
    fc.require(first_manifest["status"] == "observed" and
               first_manifest["runner_exit"] == 0 and
               first_manifest["profile_restored"] is True and
               first_plan == expected_first and
               fc.digest(primary / "plan.json") == first_manifest["plan_sha256"] and
               (primary / "config.txt").read_bytes() == first_config.encode("ascii"),
               "invalid primary capture for strict repeat")
    fc.verify_runner(primary, first_manifest)
    expected_repeat = first_plan | {"independent_repeat": True}
    changes = ["independent_repeat false->true"]
    if grid is None:
        expected_repeat["captures"].update(
            race_delay_after_start_seconds=15,
            race_capture_second=first_plan["route"][-1][0] + 15,
        )
        changes.append("race screenshot delay 44s->15s after menu start")
    fc.require(root.resolve() == (EVIDENCE / repeat_name).resolve() and
               expected_repeat == plan and
               first_manifest["evidence_dir"] != manifest["evidence_dir"],
               "repeat plan or independent runner identity is invalid")
    first_io = primary / "qa-io"
    fc.require((first_io / "config.txt").read_bytes() == first_config.encode("ascii"), "wrong primary shim config")
    names = grid_channels(grid)
    fc.verify_channels(first_io, first_manifest["outputs"], channels=names)
    channels = {}
    for name in names:
        left, right = first_manifest["outputs"][name], manifest["outputs"][name]
        channels[name] = dict(status="PASS" if left == right else "DIVERGED",
                              bytes=left["bytes"], primary_sha256=left["sha256"],
                              repeat_sha256=right["sha256"])
    fc.require(all(row["status"] == "PASS" for row in channels.values()),
               "strict repeat streams differ from the primary capture")
    return dict(schema="mcr.versus-max-roster-repeat.v1", status="PASS",
                primary_run=Path(first_manifest["evidence_dir"]).name,
                repeat_run=Path(manifest["evidence_dir"]).name,
                primary_plan_sha256=first_manifest["plan_sha256"],
                repeat_plan_sha256=manifest["plan_sha256"],
                declared_plan_changes=changes,
                channels=channels)


def load_reference(root: Path = RUN, *, repeat: bool = False, grid: Grid | None = None):
    m = json.loads((root / "manifest.json").read_text())
    plan_path = root / "plan.json"
    plan = json.loads(plan_path.read_text())
    if grid is None:
        expected, config = capture.build_plan(plan["shim_sha256"], repeat)
        # The historical V8 plan labelled the $11k click as $10k.
        if plan.get("expected_money") in (10000, 11000):
            expected["expected_money"] = plan["expected_money"]
    else:
        expected, config = grid.build_plan(plan["shim_sha256"], repeat)
    fc.require(m["status"] == "observed" and m["runner_exit"] == 0 and
               m["profile_restored"] is True, "unfinished or un-restored Original run")
    fc.require(fc.digest(plan_path) == m["plan_sha256"] and plan == expected,
               "changed or mismatched capture plan")
    repeat_report = verify_strict_repeat(root, m, plan, grid) if repeat else None
    fc.require((root / "config.txt").read_bytes() == config.encode("ascii"), "changed controls/setup")
    fc.verify_runner(root, m)
    io = root / "qa-io"
    fc.verify_channels(io, m["outputs"], channels=grid_channels(grid))
    fc.require((io / "config.txt").read_bytes() == config.encode("ascii"), "wrong shim config")
    end = plan["end"]
    difficulty = ("easy", "medium", "hard").index(plan["difficulty"])
    state = dict(line.split("=", 1) for line in (io / "step_state.txt").read_text().splitlines()
                 if "=" in line)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == 0 and
               int(state["CALL_SEQ"]) == end + 10, "incomplete race trace")
    # The main telemetry stream counts local players. The coordinator
    # checkpoint below records all eight vehicles.
    records = fc.load_telemetry_bin(io / "telemetry.bin")
    fc.require(len(records) == end + 10 and all(
        r.oracle_magic == fc.ORACLE_MAGIC and r.game_tick == r.call_seq == r.sim_tick_index == t
        and r.inv_hz == 120 and r.course_id == r.race_type == r.input_mask == 0
        and r.participant_count == 1 for t, r in enumerate(records)), "invalid grid telemetry")
    masks = [[0, 0, 0] for _ in range(end + 1)]
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, {"end": end, "world": 0,
                                         "roster": list(range(8))}, masks, mode=0))
    fc.require(len(frames) == end + 3 and len(frames[-1].cars) == 8,
               "incomplete eight-driver checkpoints")
    fc.require(all(not any(frame.masks) for frame in frames), "human input was present")
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    fc.require(draws and draws[0][0][3:5] == (0, 0x4191a7) and
               draws[0][0][-1] == plan.get("seed", 10000) and
               all(r[3] != 0 for r, _ in draws[1:]), "unexpected grid seed or reseed")
    fc.verify_checkpoints(frames, draws, presentation_sites=(0x40bfda,))

    decisions = rc.decode_grid((io / "commands.bin").read_bytes(), end, frames, masks,
                               players=8, controller=(io / "controller.bin").read_bytes())
    snapshots, applied = controller_samples(decisions, difficulty)
    collision = collision_trace_summary(io / "fun_collision_calls.bin", end if grid is not None else None)
    return m, plan, frames, snapshots, applied, collision, repeat_report


def controller_samples(decisions, difficulty):
    snapshots, applied = {}, {}
    for who, rows in decisions.items():
        for row in rows:
            key = (who, 1 if row.tick < 0 else 2, max(row.tick, 0))
            after = row.controller
            fc.require(unpack(after, 0x228, "I") < 64 and unpack(after, 0x21c, "I") == difficulty,
                       f"wrong profile/difficulty at {key}")
            fc.require(unpack(after, 0x148, "I") == 8 and
                       unpack(after, 0x150, "I") - unpack(after, 0x14c, "I") == who * 0xbb8,
                       f"wrong controller binding at {key}")
            fc.require(row.draws_before == row.draws_after, f"unexpected controller RNG at {key}")
            snapshots[key] = (row.controller_before, after)
            applied[key] = {"steering": row.command.steering, "throttle": row.command.throttle,
                            "buttons": row.command.buttons}
    return snapshots, applied


def _car_value(car: bytes, offset: int, kind: str):
    return struct.unpack_from("<" + kind, car, offset - fc.CAR_START)[0]


def cpu_rows(humans):
    """Opening grids place the local rows first, regardless of starting positions."""
    fc.require(1 <= humans <= 4, "expected one to four local rows")
    return range(humans, 8)


def cpu_fields(fields, computers):
    entities = {f"CPU{i}" for i in computers}
    return tuple(field for field in fields if field.entity in entities)


def build_shadow_input(frames, snapshots, *, humans=1):
    end = len(frames) - 3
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
        if who >= humans:
            key = (who, 1, 0)
            profiles[who] = unpack(snapshots[key][1], 0x228, "I")

    lines = [" ".join(str(v) for i in range(8)
                       for v in ((models[i], paints[i], steering_sensitivity[i], nominal_speed[i])
                                 if i < humans else
                                 (models[i], paints[i], profiles[i], steering_sensitivity[i],
                                  nominal_speed[i])))]
    for sample_tick in range(-1, end + 1):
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
        for who in cpu_rows(humans):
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


PROBE_OFFSETS = (0xafc, *range(0x710, 0x730, 4))
PROBE_FIELDS = tuple(Field(f"p{i}.{offset:#x}", "probe" if offset != 0xafc else "segment_fraction",
                           f"car+{offset:#x}", "f32", 0., f"vehicle[{i}]")
                     for i in range(8) for offset in PROBE_OFFSETS)


def compare_probes(frames, native):
    expected = (Sample(t, {f"p{i}.{off:#x}": frame.car(i, off, "f")
                          for i in range(8) for off in PROBE_OFFSETS})
                for t, frame in enumerate(frames[2:]))
    return compare(PROBE_FIELDS, expected, native, start=0, expected=len(frames)-2, strict=True)


MESSAGE_FIELDS = (("last_lap", 0x9e0), ("wrong_way", 0xa18), ("attack_timer", 0x9cc), ("attack_combo", 0x9a8))
EFFECT_FIELDS = (Field("cosmetic", "word", "0x470c4c", "u32", entity="race"),
                 *(Field(f"p{i}.spark_cooldown", "cooldown", "car+0x8f4", "i32", entity=f"vehicle[{i}]")
                   for i in range(8)),
                 *(Field(f"p{i}.anchor_{axis}", "position", f"car+{0xb68 + 4*k:#x}",
                         "f32", entity=f"vehicle[{i}]") for i in range(8) for k, axis in enumerate("xyz")),
                 *(Field(f"p{i}.{key}", "message", f"car+{offset:#x}", "i32", entity=f"vehicle[{i}]")
                   for i in range(8) for key, offset in MESSAGE_FIELDS))


DEBRIS_FIELDS = (Field("object", "handle", "particle+0", "u32"),
                 Field("layer", "byte", "particle+0x34", "u8"),
                 *(Field(k, "motion", f"particle+{4*i:#x}", "f32")
                   for i, k in enumerate(("x", "y", "z", "vx", "vy", "vz", "rx", "ry", "rz",
                                          "omega_x", "omega_y", "omega_z"), 1)))
PARTICLE = struct.Struct("<III12fBBxx")


def scene_debris(data):
    # The snapshot is indexed by scene record. Other entries include cars
    # and projectiles. Discard process pointers, keep submission order.
    fc.require(len(data) == 256 * PARTICLE.size, "truncated scene particle snapshot")
    rows = []
    for index, (slot, ptr, handle, *motion, layer, active) in enumerate(PARTICLE.iter_unpack(data)):
        if not 12 <= handle <= 41 or active != 1:
            continue
        fc.require(index == slot and ptr != 0, "invalid debris submission")
        rows.append({field.name: value for field, value in
                     zip(DEBRIS_FIELDS, (handle, layer, *motion), strict=True)})
    return rows


def compare_effects(frames, native, snapshots):
    expected = (Sample(t, {"cosmetic": frame.cosmetic,
                           **{f"p{i}.spark_cooldown": frame.car(i, 0x8f4) for i in range(8)},
                           **{f"p{i}.anchor_{axis}": frame.car(i, 0xb68 + 4*k, "f")
                              for i in range(8) for k, axis in enumerate("xyz")},
                           **{f"p{i}.{key}": frame.car(i, offset)
                              for i in range(8) for key, offset in MESSAGE_FIELDS}},
                       {"debris": snapshots.get(t, [])})
                for t, frame in enumerate(frames[1:], -1))
    report = compare(EFFECT_FIELDS, expected, native, start=-1, expected=len(frames)-1,
                     strict=True, pools={"debris": DEBRIS_FIELDS})
    report.update(scene_ticks=sorted(snapshots), sampled_fragments=sum(map(len, snapshots.values())))
    return report


def parse_live(stdout: str, *, humans=1):
    computers = cpu_rows(humans)
    observations = {}
    states = {}
    decisions = []
    setup = []
    roster = {}
    damage = {}
    equipment, shots, probes, effects = [], [], [], []
    for line in stdout.splitlines():
        raw = line.split(",")
        tag = raw[0]
        if tag == "J":
            row = cpu.parse(line, EFFECT_FIELDS, len(effects)-1, tag)
            effects.append(Sample(row.tick, row.values, {"debris": []}))
        elif tag == "B":
            fc.require(effects, "unexpected debris before cosmetic state")
            particles = cpu.parse(line, DEBRIS_FIELDS, effects[-1].tick, tag)
            if particles.tick in EFFECT_TICKS:
                effects[-1].pools["debris"].append(particles.values)
        elif tag == "Q":
            probes.append(cpu.parse(line, PROBE_FIELDS, len(probes), tag))
        elif tag == "P":
            equipment.append(cpu.parse(line, GRID_EQUIPMENT, len(equipment)-2, tag))
        elif tag in ("T", "S"):
            shots.append(line)
        elif tag == "C":
            decisions.append(line)
        elif tag == "O":
            fc.require(len(raw) == 3 + len(LIVE_CAR_FIELDS) * 8 + len(LIVE_CPU_FIELDS),
                       f"malformed live observation: {line[:120]}")
            tick, who = int(raw[1]), int(raw[2])
            fc.require((tick + 1, who - humans) == divmod(len(observations), len(computers)),
                       "missing, duplicate or reordered live observation")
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
        elif tag == "V":
            fc.require(len(raw) == 3 + len(vr.KEYS), f"malformed live state: {line[:120]}")
            tick, who = int(raw[1]), int(raw[2])
            fc.require((tick + 2, who) == divmod(len(states), 8),
                       "missing, duplicate or reordered live state")
            values = {f"p{who}.{key}": _typed(value, vr.SOURCES[key][0])
                      for key, value in zip(vr.KEYS, raw[3:], strict=True)}
            states[(tick, who)] = values
        elif tag == "I":
            setup.append(line)
        elif tag == "K":
            values = raw[1:]
            fc.require(len(values) == 31, f"malformed roster row: {line[:120]}")
            slot = int(values[0])
            fc.require(slot == len(roster) < 8, "missing, duplicate or reordered roster slot")
            roster[slot] = tuple(_typed(v, kind) for v, kind in zip(values, (
                "i32", "i32", "i32", "i32",
                *(["i32", "u32", "u32"] * 3),
                "i32", "u32", "u32", "i32", "u32", "u8",
                "i32", "i32", "i32", "f64", "f64", "f64", "f64", "f32", "f32",
                "f32", "i32", "u8"), strict=True))
        elif tag == "D":
            fc.require(len(raw) == 8, f"malformed live damage event: {line[:120]}")
            tick, sequence, kind, source, victim, amount, blocked = map(int, raw[1:])
            fc.require(tick >= next(reversed(damage), -1), "out-of-order damage tick")
            events = damage.setdefault(tick, [])
            fc.require(sequence == len(events) and 0 <= source < 8 and 0 <= victim < 8
                       and kind in (1, 2) and amount >= 0 and blocked in (0, 1),
                       f"invalid ordered damage event at tick {tick}")
            events.append(dict(tick=tick, sequence=sequence, kind=kind, source=source,
                               victim=victim, amount=amount, blocked=blocked))
        else:
            raise ValueError(f"unexpected live output row {tag!r}")
    return observations, states, parse_shadow("\n".join(decisions), humans=humans), setup, roster, damage, equipment, shots, probes, effects


def expected_live_observations(stream: str, end, *, humans=1):
    rows = iter(stream.splitlines())
    next(rows)  # model/paint/profile/controller parameter header
    result = []
    for sample_tick in range(-1, end + 1):
        fc.require(int(next(rows)) == sample_tick, "misaligned offline observation projection")
        participants = [next(rows).split() for _ in range(8)]
        expected = {}
        for who in cpu_rows(humans):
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


def compare_live_roster(roster, frames, snapshots, models, paints, *, humans=1):
    resources = {value: (model, paint)
                 for model, row in enumerate(VEHICLE_RESOURCE_IDS)
                 for paint, value in enumerate(row)}
    failures = []
    for slot in range(8):
        fc.require(slot in roster, f"missing native roster slot {slot}")
        row = roster[slot]
        car = frames[0].cars[slot]
        model, paint = resources.get(_car_value(car, 0xb00, "I"), (None, None))
        expected_profile = -1 if slot < humans else unpack(snapshots[(slot, 1, 0)][1], 0x228, "I")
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
            ("special.capacity", row[18], _car_value(car, 0xb09, "B")),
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


def live_state_comparison(frames, native_states, shot_lines):
    end = len(frames) - 3
    expected = []
    for tick, frame in enumerate(frames, -2):
        values = {f"p{slot}.{key}": frame.car(slot, offset, fc.FORMATS[kind])
                  for slot in range(8) for key in vr.KEYS
                  for kind, offset in [vr.SOURCES[key]]}
        shots = [dict(zip(motion.NAMES, row, strict=True)) for row in motion.SHOT.iter_unpack(frame.shots)]
        expected.append(Sample(tick, values, {"shots": shots}))
    fc.require(len(native_states) == 8 * len(frames), "missing live all-driver state rows")
    observed = []
    for tick, shots in enumerate(fun_grid.parse_shots(shot_lines, 8, end), -2):
        values = {}
        for slot in range(8):
            fc.require((tick, slot) in native_states, f"missing native state at {tick}/CPU{slot}")
            values.update(native_states[(tick, slot)])
        observed.append(Sample(tick, values, {"shots": shots}))
    return compare(GRID_STATE_FIELDS, expected, observed, expected=len(expected), start=-2,
                   strict=False, pools={"shots": fun_grid.SHOT_FIELDS})


def live_observation_comparison(stream, native_observations, end, *, humans=1):
    computers = cpu_rows(humans)
    expected = expected_live_observations(stream, end, humans=humans)
    fc.require(len(native_observations) == len(computers) * len(expected), "missing live CPU observations")
    observed = []
    for tick in range(-1, end + 1):
        values = {}
        for slot in computers:
            fc.require((tick, slot) in native_observations,
                       f"missing native CPU observation at {tick}/{slot}")
            values.update(native_observations[(tick, slot)])
        observed.append(Sample(tick, values))
    return compare(cpu_fields(LIVE_OBS_FIELDS, computers), expected, observed,
                   expected=len(expected), start=-1, strict=False)


def live_damage_comparison(frames, collision, native_damage):
    # Compare ordered collision events only while every participant pair is
    # covered. The historical V8 pair trace is capped. Health/cause checkpoints
    # cover the full race, but cannot recover blocked requests that leave state
    # unchanged or ordering among later events.
    fc.require(all(-1 <= tick < len(frames)-2 for tick in native_damage), "out-of-range damage tick")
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


def parse_shadow(stdout: str, *, humans=1):
    computers = cpu_rows(humans)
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
        fc.require((tick + 1, who - humans) == divmod(len(result), len(computers)),
                   f"missing, duplicate or reordered shadow sample CPU{who}/{tick}")
        result[(who, tick)] = values
    return result


def target_slots_in_order(state, who):
    """0x4045dc..601 writes a sorted pointer array into unsorted candidate storage."""
    count = unpack(state, 0x1bc, "i")
    fc.require(0 <= count <= 7, "invalid target count")
    base = unpack(state, 0x14c, "I")
    records = base + 0x2b0cc - 0x234b8 + who * 0x23c + 0x30
    # When count is zero the original returns without clearing old pointers.
    slots = []
    for i in range(count):
        delta = unpack(state, 0x1c0 + 4*i, "I") - records
        fc.require(0 <= delta < count * 0x1c and delta % 0x1c == 0,
                   "invalid controller target pointer")
        car = unpack(state, 0x30 + delta, "I") - base
        slot, remainder = divmod(car, 0xbb8)
        fc.require(0 <= slot < 8 and not remainder and slot != who and slot not in slots,
                   "invalid target identity pointer")
        slots.append(slot)
    return slots


def frontend_commands(log):
    with log.open(errors="replace") as stream:
        for line in stream:
            if line.startswith("versus_command "):
                yield tuple(map(int, line.split()[1:]))


def compare_frontend_row(rows, tick, who, state, frame):
    row = next(rows, ())
    targets = target_slots_in_order(state, who)
    expected = (tick, who, *struct.unpack_from("<3I", state, 0x164),
                targets[0] if targets else -1, frame.car(who, 0x908),
                frame.car(who, 0x795, "B"))
    fc.require(len(row) == 10 and row[:8] == expected,
               f"frontend CPU mismatch at {tick}/{who}: {row[:8]} vs {expected}")
    maximum = 0.
    for bits, offset in zip(row[8:], (0x6f8, 0x700), strict=True):
        value, = struct.unpack("<d", struct.pack("<Q", bits))
        error = abs(value - frame.car(who, offset, "d"))
        fc.require(error <= 1e-6, f"frontend +{offset:#x} at {tick}/{who}: {error}")
        maximum = max(maximum, error)
    return maximum


def compare_effect_frame(tick: int, original: bytes, native: bytes):
    """The shim zero-fills low RGB bits. SDL expands the same RGB565 words."""
    header = b"P6\n640 480\n255\n"
    for side, ppm in (("original", original), ("native", native)):
        fc.require(ppm.startswith(header) and len(ppm) == len(header) + 640 * 480 * 3,
                   f"invalid {side} effect frame at tick {tick}")

    def words(ppm):
        for r, g, b in struct.iter_unpack("BBB", memoryview(ppm)[len(header):]):
            yield ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

    for i, (expected, got) in enumerate(zip(words(original), words(native), strict=True)):
        if got != expected:
            raise ValueError(f"RGB565 at tick {tick}, ({i % 640}, {i // 640}): "
                             f"original {expected:#06x}, native {got:#06x}")


def check_frontend(log: Path, dat: Path, grid: Grid | None = None):
    """Audit the first launch through the actual SDL frontend, including pause/resume."""
    verify_dat(dat)
    root = EVIDENCE / (capture.run_name(True) if grid is None else
                       grid.run_name(True))
    manifest, plan, frames, snapshots, _, _, _ = load_reference(root, repeat=True, grid=grid)
    maximum = 0.
    rows = frontend_commands(log)
    for tick in range(-1, plan["end"] + 1):
        frame = frames[tick + 2]
        for who in range(1, 8):
            state = snapshots[(who, 1 if tick < 0 else 2, max(tick, 0))][1]
            maximum = max(maximum, compare_frontend_row(rows, tick, who, state, frame))
    if grid and grid.effects:
        primary = EVIDENCE / grid.run_name()
        for tick in EFFECT_TICKS:
            frame = Path("qa-io/frames_full") / f"frame_full_{tick:06d}.ppm"
            expected = (primary / frame).read_bytes()
            fc.require(expected == (root / frame).read_bytes(),
                       f"original effect frame differs on repeat at tick {tick}")
            compare_effect_frame(tick, expected, (log.parent / f"race1_{tick}.ppm").read_bytes())
        print("PASS full RGB565 frames", len(EFFECT_TICKS))
    print("PASS frontend", Path(manifest["evidence_dir"]).name, "commands",
          7 * (plan["end"] + 2), "max XY error", maximum)


def compare_shadow(shadow, snapshots, applied, end, *, humans=1):
    computers = cpu_rows(humans)
    fc.require(len(shadow) == len(computers) * (end + 2), "wrong number of controller decisions")
    expected, observed = [], []
    expected_applied, observed_applied = [], []
    targets = []
    for sample_tick in range(-1, end + 1):
        want_row, got_row = {}, {}
        expected_applied_row, observed_applied_row = {}, {}
        for who in computers:
            phase, tick = (1, 0) if sample_tick == -1 else (2, sample_tick)
            state = snapshots[(who, phase, tick)][1]
            for name, offset, kind in OUTPUT:
                value = unpack(state, offset, kind)
                want_row[f"cpu{who}.{name}"] = value
            got = shadow[(who, sample_tick)]
            target_slots = target_slots_in_order(state, who)
            got_row.update({f"cpu{who}.{name}": got[name] for name, _, _ in OUTPUT})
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
    report = compare(cpu_fields(OUT_FIELDS, computers), expected, observed,
                     expected=len(expected), start=-1, strict=True)
    applied_report = compare(cpu_fields(APPLIED_FIELDS, computers), expected_applied, observed_applied,
                              expected=len(expected_applied), start=-1, strict=True)
    target_failures = [r for r in targets if r["nearest_original"] != r["nearest_native"]]
    # Count is a controller field. Compare the resolved identity separately.
    target_report = dict(status="PASS" if not target_failures else "DIVERGED",
                         samples=len(targets), failures=len(target_failures),
                         first_divergence=target_failures[0] if target_failures else None,
                         policy="exact participant slot identity")
    return report, applied_report, target_report, targets, target_failures


def run(shadow_exe: Path, dat: Path = DATA, root: Path = RUN, *, repeat: bool = False, grid: Grid | None = None):
    m, plan, frames, snapshots, applied, collision, repeat_report = load_reference(
        root, repeat=repeat, grid=grid)
    verify_dat(dat)
    end = plan["end"]
    difficulty = ("easy", "medium", "hard").index(plan["difficulty"])
    stream, models, paints, profiles = build_shadow_input(frames, snapshots)
    stream = f"{difficulty}\n" + stream
    producer = fc.digest(shadow_exe)
    result = subprocess.run([str(shadow_exe.resolve()), str(dat.resolve())], input=stream,
                            text=True, capture_output=True, timeout=90)
    fc.require(result.returncode == 0 and producer == fc.digest(shadow_exe),
               f"shadow execution failed: {result.stderr[-600:]}")
    shadow = parse_shadow(result.stdout)
    report, applied_report, target_report, targets, target_failures = compare_shadow(
        shadow, snapshots, applied, end)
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
                  seed=plan.get("seed", 10000), difficulty=plan["difficulty"],
                  strict_repeat=repeat_report,
                  decisions_per_cpu=end + 2,
                  collision_trace=collision,
                  applied=applied_report, target_identity=target_report,
                  nearest_target_failures=target_failures[:40],
                  target_sample_digest=hashlib.sha256(json.dumps(targets, separators=(",", ":")).encode()).hexdigest(),
                  target_sample_count=len(targets))
    return report


def compare_live_race(stdout, frames, snapshots, applied, collision, stream, models, paints):
    end = len(frames) - 3
    (observations, states, shadow, setup, native_roster, damage,
     equipment, shots, probes, cosmetic) = parse_live(stdout)
    decision_report, applied_report, target_report, targets, target_failures = compare_shadow(
        shadow, snapshots, applied, end)
    observation_report = live_observation_comparison(stream, observations, end)
    state_report = live_state_comparison(frames, states, shots)
    equipment_report = compare(GRID_EQUIPMENT, cpu.equipment_samples(frames, GRID_EQUIPMENT),
                               equipment, start=-2, expected=len(frames), strict=True)
    roster_report = compare_live_roster(native_roster, frames, snapshots, models, paints)
    damage_report = live_damage_comparison(frames, collision, damage)
    reports = dict(roster=roster_report,
                   decision=decision_report, applied=applied_report,
                   target_identity=target_report, observation=observation_report,
                   state=state_report, equipment=equipment_report, ordered_damage=damage_report)
    return reports, setup, probes, cosmetic, targets, target_failures


def run_live(live_exe: Path, dat: Path = DATA, root: Path = RUN, *, repeat: bool = False, grid: Grid | None = None):
    m, plan, frames, snapshots, applied, collision, repeat_report = load_reference(
        root, repeat=repeat, grid=grid)
    verify_dat(dat)
    end = plan["end"]
    difficulty = ("easy", "medium", "hard").index(plan["difficulty"])
    stream, models, paints, profiles = build_shadow_input(frames, snapshots)
    controls = f"{difficulty} {plan.get('seed', 10000)} {end}\n" + "0 0\n" * (end + 2)
    producer = fc.digest(live_exe)
    defaults = grid is not None and grid.defaults
    effects = grid is not None and grid.effects
    mode = "--live-effects" if effects else "--live-defaults" if defaults else "--live"
    result = subprocess.run([str(live_exe.resolve()), str(dat.resolve()), mode],
                            input=controls, text=True, capture_output=True, timeout=180)
    fc.require(result.returncode == 0 and producer == fc.digest(live_exe),
               f"live grid execution failed: {result.stderr[-800:]}")
    reports, setup, probes, cosmetic, targets, target_failures = compare_live_race(
        result.stdout, frames, snapshots, applied, collision, stream, models, paints)
    reports["setup_rng"] = versus_setup.compare_setup(root, setup, plan.get("seed", 10000))
    damage_report = reports["ordered_damage"]
    schema = SCHEMA
    if effects:
        fc.require(set(models) <= {0, 1}, "unsupported model for debris projection")
        snapshots_by_tick = {t: scene_debris((root / "qa-io" / f"scene_particles_{t:06d}.bin").read_bytes())
                             for t in EFFECT_TICKS}
        reports["effects"] = compare_effects(frames, cosmetic, snapshots_by_tick)
        schema = "mcr.versus-grid-cpu.v3"
    else:
        fc.require(not cosmetic, "unexpected cosmetic rows")
    if defaults:
        schema = "mcr.versus-grid-cpu.v2"
    if defaults or effects:
        reports["probes"] = compare_probes(frames, probes)
    else:
        fc.require(not probes, "unexpected probe rows for version 1")
    compared = all(r["status"] == "PASS" or
                   (name == "ordered_damage" and r["status"] == "NOT_EXERCISED")
                   for name, r in reports.items())
    return dict(schema=schema, mode="live",
                laps=plan.get("laps", 1), status="PASS" if compared else "DIVERGED",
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
                seed=plan.get("seed", 10000), difficulty=plan["difficulty"],
                strict_repeat=repeat_report,
                original_profiles=profiles, vehicle_models=models, paints=paints,
                decisions_per_cpu=end + 2,
                live_shot_ticks=sum(bool(f.shot_count) for f in frames),
                target_sample_count=len(targets),
                nearest_target_failures=target_failures[:40],
                target_sample_digest=hashlib.sha256(
                    json.dumps(targets, separators=(",", ":")).encode()).hexdigest(),
                reports={name: (compact_comparison(value, include_details=name in ("ordered_damage", "effects"))
                                if "statistics" in value else value)
                         for name, value in reports.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shadow", type=Path, default=ROOT / "build/core/mcr_versus_grid_shadow")
    parser.add_argument("--dat", type=Path, default=DATA)
    parser.add_argument("--capture", type=Path, default=RUN)
    parser.add_argument("--late-seed", type=int, help="compare the 4000-tick grid at this common seed")
    variant = parser.add_mutually_exclusive_group()
    variant.add_argument("--defaults", action="store_true", help="compare default Medium settings")
    variant.add_argument("--effects", action="store_true", help="compare Hard cosmetic RNG and spark cooldowns")
    parser.add_argument("--car-graphics", type=int, choices=(0, 1, 2), default=1,
                        help="compare the effects capture taken at this Car Graphics level")
    parser.add_argument("--phase", choices=("offline", "live"), default="offline")
    parser.add_argument("--repeat", action="store_true",
                        help="validate against the independently captured strict repeat")
    parser.add_argument("--local", action="store_true",
                        help="return SKIP when the canonical local capture or DAT is absent")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    if args.late_seed is not None and not 0 <= args.late_seed < 2**32:
        parser.error("--late-seed must fit in an unsigned 32-bit integer")
    if args.defaults and args.late_seed is None:
        parser.error("--defaults requires --late-seed")
    if args.effects and (args.late_seed is None or args.phase != "live"):
        parser.error("--effects requires --late-seed and --phase live")
    grid = None if args.late_seed is None else Grid(args.late_seed, args.defaults, args.effects,
                                                    args.car_graphics)
    capture_root = args.capture
    if grid is not None and capture_root.resolve() == RUN.resolve():
        capture_root = EVIDENCE / grid.run_name(args.repeat)
    elif args.repeat and capture_root.resolve() == RUN.resolve():
        capture_root = EVIDENCE / capture.run_name(True)
    if args.local and (not args.dat.is_file() or not capture_root.is_dir() or
                       not (capture_root / "manifest.json").is_file()):
        print("SKIP missing local DAT or max-roster capture")
        return 77
    try:
        report = (run_live(args.shadow, args.dat, capture_root, repeat=args.repeat, grid=grid)
                  if args.phase == "live" else
                  run(args.shadow, args.dat, capture_root, repeat=args.repeat, grid=grid))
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
