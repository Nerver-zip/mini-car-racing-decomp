"""Semantic projection of canonical Time Trial captures and C++ replay."""
from __future__ import annotations

import csv
import dataclasses
import functools
import hashlib
import io
import json
from pathlib import Path
import subprocess

from .build_shim import REPO_ROOT, sha256_file
from .drive_events import observe
from .state_oracle import Field, Sample, compare
from .telemetry import (ORACLE_MAGIC, ROUTE_MAGIC, QaTelemetryRecord, load_telemetry_bin,
                        mask_to_original_input, names_to_mask)

EXE_SHA = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT_SHA = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
DEFAULT_DAT = REPO_ROOT / "extracted/asphalt-duell/datfile.dat"
DEFAULT_NATIVE = REPO_ROOT / "build/core/mcr_state_oracle"
COUNTDOWN = 360
SCHEMA = "mcr.time-trial.post-update.v1"

# Captured projection, original address, width and optional absolute tolerance.
# Only integration results have error budgets. See docs/QA-HARNESS.md.
DRIVE = (
    Field("countdown", "countdown_stage", "coord+0x41078", "i32", entity="race"),
    Field("race_ticks", "driver_race_ticks", "car+0xae8", "i32"),
    Field("laps", "completed_laps", "car+0xac4 (clamped)", "u8"),
    Field("crossed_start", "crossed_start", "car+0xad1", "u8"),
    Field("finish_lock", "finish_lock", "car+0xad3", "u8"),
    Field("active", "is_active_car", "car+0x795 != 0", "u8"),
    Field("health", "current_health", "car+0x908", "i32"),
    Field("max_health", "health_limit", "car+0x904", "i32"),
    Field("respawn_timer", "respawn_timer", "car+0x90c", "i32"),
    Field("hazard_cooldown", "hazard_cooldown", "car+0x7a8", "i32"),
    Field("barrier_cooldown", "barrier_cooldown", "car+0xab8", "i32"),
    Field("smoke_ticks", "smoke_ticks", "car+0xa08", "i32"),
    Field("push_ticks", "push_remaining", "car+0xa54", "i32"),
    Field("booster_timer", "mini_push_counter", "car+0x874", "i32"),
    Field("booster_accel", "mini_push_amp", "car+0x870", "f32"),
    Field("spin_timer", "spin_remaining", "car+0x890", "i32"),
    Field("spin_active", "oil_spin_active", "car+0x888", "u8"),
    Field("glue_active", "glue_active", "car+0x7a6", "u8"),
    Field("recovery_timer", "recovery_timer", "car+0x878", "i32"),
    Field("steer_target", "steer_target", "car+0x8a8", "f32"),
    Field("throttle_target", "throttle_target", "car+0xb78", "f32"),
    Field("steer", "steer_smoothed", "car+0x894", "f32"),
    Field("throttle", "throttle_smoothed", "car+0x898", "f32"),
    Field("grip", "grip_state", "car+0x8b4", "u8"),
    Field("grounded", "is_on_ground", "car+0x7a5 != 0", "u8"),
    Field("face_id", "face_id", "car+0xb60", "i32"),
    Field("layer", "surface_layer", "car+0x7b8", "i32"),
    Field("surface", "surface_index", "car+0x7c8", "i32"),
    Field("slope_magnitude", "slope_magnitude", "car+0x8ac", "f32", 1e-6),
    Field("slope_azimuth", "slope_azimuth", "car+0x8b0", "f32", 1e-6),
    Field("power", "drive_power", "car+0x848", "f64"),
    Field("drag", "drag", "car+0x850", "f64"),
    Field("rolling", "rolling", "car+0x858", "f64"),
    Field("base_accel", "base_accel_f", "car+0x868", "f32"),
    Field("steer_sensitivity", "steer_sens_f", "car+0x86c", "f32"),
    Field("nominal_speed", "nominal_f", "car+0xaa8", "f32"),
    Field("gravity", "gravity_factor", "car+0x8c0", "f32"),
    Field("mass", "mass_factor", "car+0x8bc", "f32"),
    Field("dt_scale", "dt_scale_f", "car+0x8a4", "f32"),
    Field("lateral_threshold", "lat_threshold", "car+0x860", "f64", 1e-6),
    Field("lateral_accel", "lat_accel_f", "car+0xb88", "f32", 1e-5),
    Field("slip", "slip_ratio_f", "car+0xa00", "f32", 1e-5),
    Field("speed", "speed_f64", "car+0x730", "f64", 1e-5),
    Field("vel_x", "planar_vx", "car+0x738", "f64", 1e-5),
    Field("vel_y", "planar_vy", "car+0x740", "f64", 1e-5),
    Field("vel_z", "vel_z", "car+0x748", "f64", 1e-5),
    Field("pos_x", "pos_x", "car+0x6f8", "f64", 1e-5),
    Field("pos_y", "pos_y", "car+0x700", "f64", 1e-5),
    Field("pos_z", "pos_z", "car+0x708", "f64", 1e-5),
    Field("ground_z", "ground_z", "car+0x7b0", "f64", 1e-5),
    Field("yaw", "yaw", "car+0x770", "f64", 1e-5),
    Field("pitch", "pitch", "car+0x780", "f64", 1e-6),
    Field("roll", "roll", "car+0x788", "f64", 1e-6),
    Field("forward_x", "fwd_x", "car+0x750", "f64", 1e-5),
    Field("forward_y", "fwd_y", "car+0x758", "f64", 1e-5),
    Field("forward_z", "fwd_z", "car+0x760", "f64", 1e-5),
    Field("visual_steer", "visual_steer", "car+0x778", "f32", 1e-6),
    Field("wheel_spin", "wheel_spin", "car+0x790", "f32", 1e-5),
)
ROUTE_SCHEMA = "mcr.time-trial.route.v1"
ROUTE = (
    Field("signed_lap", "signed_lap", "car+0xac4", "i32"),
    Field("checkpoint", "checkpoint", "car+0xad4", "i32"),
    Field("required", "required", "car+0xad8", "i32"),
    Field("lap_ticks", "lap_ticks", "car+0xadc", "i32"),
    Field("crossing_flag", "crossing_flag", "car+0xad0", "u8"),
    Field("segment_index", "segment_index", "[car+0xaf8]+0x24 (signed word)", "i32"),
    Field("segment_kind", "segment_kind", "[car+0xaf8]+0x26", "u8"),
)
# SkidMarkPool uses a private stream. It is not the Original's shared RNG.
REPEAT = DRIVE + (Field("shared_rng", "rng_state", "0x470c4c", "u32", entity="race"),)


def projection(records: list[QaTelemetryRecord], fields: tuple[Field, ...]):
    for r in records:
        yield Sample(r.call_seq, {f.name: +getattr(r, f.source) for f in fields})


def native_rows(native: Path, dat: Path, scenario: dict, masks: list[int], *, route=False):
    controls = [mask_to_original_input(mask) for mask in masks]
    inputs = f"{scenario['course']} {scenario['model']} {scenario['variant']} {len(masks)}\n"
    inputs += "".join(f"{s} {t}\n" for s, t, _ in controls)
    fields = DRIVE + ROUTE if route else DRIVE
    cmd = [native, dat, "--route"] if route else [native, dat]
    result = subprocess.run(cmd, input=inputs, text=True, capture_output=True,
                            timeout=60, check=False)
    if result.returncode:
        raise ValueError(f"native producer exited {result.returncode}: {result.stderr.strip()}")
    rows = csv.reader(io.StringIO(result.stdout))
    if next(rows, None) != ["step", *(f.name for f in fields)]:
        raise ValueError("native oracle header mismatch")
    for row in rows:
        if len(row) != len(fields) + 1:
            raise ValueError("incomplete native row")
        yield Sample(int(row[0]) - 1, {f.name: float(v) if f.kind.startswith("f") else int(v)
                                      for f, v in zip(fields, row[1:], strict=True)})


@dataclasses.dataclass
class Capture:
    manifest: dict
    records: list[QaTelemetryRecord]
    masks: list[int]
    run: str
    render_stride: int


def load_capture(root: Path) -> Capture:
    """Accept only a complete, instrumented, single-car batch from the pinned runner."""
    m = json.loads((root / "manifest.json").read_text())
    if m["telemetry_semantics"] != 4 or m["exe_sha256"] != EXE_SHA or m["dat_sha256"] != DAT_SHA:
        raise ValueError("expected canonical semantics-4 capture (rebuild shim and recapture)")
    scenario = m["scenario"]
    if any(type(scenario[key]) is not int for key in ("course", "model", "variant", "max_sim_ticks")):
        raise ValueError("invalid scenario identity or size")
    if not isinstance(m["shim_sha256"], str) or len(bytes.fromhex(m["shim_sha256"])) != 32:
        raise ValueError("missing shim identity")
    size = scenario["max_sim_ticks"]
    total = size + COUNTDOWN
    if (not 0 < size <= 120000 - COUNTDOWN or
            m["sim_records"] != size or m["total_records"] != total or
            m["countdown_records"] != COUNTDOWN or m["run_status"]["outcome"] != "valid_drive" or
            scenario["allow_false_start"] is not False or not 0 <= scenario["course"] <= 34 or
            not 0 <= scenario["model"] <= 7 or scenario["variant"] != 8):
        raise ValueError("expected a green Time Trial with a 360-update countdown")
    stream = root / "qa-io/telemetry.bin"
    config = root / "qa-io/config.txt"
    if (stream.stat().st_size != 512 * total or sha256_file(stream) != m["telemetry_sha256"] or
            sha256_file(config) != m["config_sha256"]):
        raise ValueError("truncated or stale reference stream/config")
    lines = config.read_text().splitlines()
    strides = [int(line.split("=", 1)[1]) for line in lines if line.startswith("RENDER_STRIDE=")]
    if (lines.count("MODE=batch") != 1 or lines.count(f"MAX_SIM_TICKS={size}") != 1 or
            len(strides) != 1 or strides[0] < 1):
        raise ValueError("invalid reference mode, duration or render stride")
    log = (root / "qa-io/shim.log").read_text()
    runner = (root / "runner_stdout.log").read_text().splitlines()
    runs = [line.removeprefix("Evidence directory: ") for line in runner
            if line.startswith("Evidence directory: ")]
    if ("verified QA hooks on canonical AsphaltDuell.exe" not in log or
            "QA session finished cleanly" not in log or "Wine entrypoint process exit status: 0" not in runner or
            f"{EXE_SHA}  mounted executable" not in runner or f"{DAT_SHA}  mounted DAT" not in runner or
            len(runs) != 1 or not runs[0]):
        raise ValueError("missing runner identity, canonical hooks or clean exit")
    # Reconstruct the inputs from the plan. A missing key injection must
    # invalidate the reference, even when both implementations stay idle.
    planned = []
    masks = [0] * total
    for span in scenario["spans"]:
        start, end = span["start_tick"], span["end_tick"]
        mask = names_to_mask(span["keys"])
        if (type(start) is not int or type(end) is not int or not 0 <= start < size or
                not start < end <= 0xffffffff or mask & ~15 or int(span["mask_hex"], 16) != mask):
            raise ValueError("unsupported span (only directional keys in v1)")
        planned.append(f"KEY={start}:{end}:0x{mask:02x}")
        # A held key can extend beyond the final sampled tick (lap C0).
        # Verify the full config line but consume exactly the planned window.
        for i in range(COUNTDOWN + start, COUNTDOWN + min(size, end)):
            masks[i] |= mask
    if planned != [line for line in lines if line.startswith("KEY=")]:
        raise ValueError("scenario and captured key plan disagree")
    records = load_telemetry_bin(stream)
    route = {r.route_magic for r in records}
    if route not in ({0}, {ROUTE_MAGIC}):
        raise ValueError("missing or unknown route checkpoint extension")
    for i, r in enumerate(records):
        frozen = i < COUNTDOWN
        if (r.version != 2 or r.oracle_magic != ORACLE_MAGIC or
                r.call_seq != i or r.game_tick != i or r.is_countdown_frozen != frozen or
                r.sim_tick_index != (0xffffffff if frozen else i - COUNTDOWN) or
                r.course_id != scenario["course"] or r.participant_count != 1 or
                r.race_type != 1 or r.inv_hz != 120 or r.is_false_start or
                r.input_mask != masks[i]):
            raise ValueError(f"invalid reference checkpoint or input at call_seq={i}")
    return Capture(m, records, masks, Path(runs[0]).name, strides[0])


def check_drive(path: Path, native: Path, dat: Path, strict: bool, repeat: Path | None,
                *, maneuver: str | None = None) -> dict:
    original = load_capture(path)
    events = observe(maneuver, original.records[COUNTDOWN:]) if maneuver else {}
    manifest = original.manifest
    scenario = manifest["scenario"]
    provenance = {key: manifest[key] for key in ("exe_sha256", "dat_sha256", "telemetry_sha256",
                                                "config_sha256", "shim_sha256")}
    provenance["run"] = original.run
    route = original.records[0].route_magic == ROUTE_MAGIC
    if repeat is not None:
        other = load_capture(repeat)
        if (original.run == other.run or scenario != other.manifest["scenario"] or
                any(manifest[key] != other.manifest[key] for key in ("config_sha256", "shim_sha256"))):
            raise ValueError("repeat requires distinct runs with identical scenario, config and shim")
        if original.records[0].route_magic != other.records[0].route_magic:
            raise ValueError("repeat route schema mismatch")
        fields = REPEAT + ROUTE if route else REPEAT
        strict = True
        candidate = projection(other.records, fields)
        provenance["repeat_run"] = other.run
        provenance["repeat_sha256"] = other.manifest["telemetry_sha256"]
    else:
        fields = DRIVE + ROUTE if route else DRIVE
        candidate = native_rows(native, dat, scenario, original.masks, route=route)
        provenance["native_sha256"] = sha256_file(native)
    report = compare(fields, projection(original.records, fields), candidate,
                     expected=len(original.records), strict=strict)
    for key in ("first_divergence", "first_bit_difference"):
        if detail := report[key]:
            tick = detail["tick"]
            detail.update(sim_tick=tick - COUNTDOWN if tick >= COUNTDOWN else None,
                          input_mask=original.masks[tick], native_step=tick + 1 if not repeat else None)
    if events:
        report.update(driving_events=events, event_count=len(events))
    report.update(schema=ROUTE_SCHEMA if route else SCHEMA, mode="original-repeat" if repeat else "closed-loop",
                  scenario=scenario["name"], course=scenario["course"], model=scenario["model"],
                  variant=scenario["variant"], driving_ticks=scenario["max_sim_ticks"],
                  render_stride=original.render_stride,
                  provenance=provenance)
    return report


def dat_identity(dat):
    stat = dat.stat()
    return stat.st_dev, stat.st_ino, stat.st_size, stat.st_ctime_ns, stat.st_mtime_ns


def verify_dat(dat: Path):
    dat = dat.resolve()
    _verify_dat(dat, dat_identity(dat))


@functools.lru_cache(maxsize=1)
def _verify_dat(dat, identity):
    """Cache only inside this process, keyed by file identity and both timestamps."""
    digest = hashlib.sha256()
    with dat.open("rb") as stream:
        while block := stream.read(1024 * 1024):
            digest.update(block)
    if digest.hexdigest() != DAT_SHA or dat_identity(dat) != identity:
        raise ValueError("native replay requires canonical DAT")


def run(args) -> int:
    if args.schema:
        if args.repeat_run or args.strict:
            raise ValueError("schema output does not perform a comparison")
        print(json.dumps(dict(schema=SCHEMA, fields=[dataclasses.asdict(f) for f in REPEAT],
                              repeat_only=["shared_rng"], route_schema=ROUTE_SCHEMA,
                              route_extension=[dataclasses.asdict(f) for f in ROUTE]), indent=2))
        return 0
    if not args.original_run or (args.repeat_run and len(args.original_run) != 1):
        raise ValueError("supply --original-run DIR [DIR ...], one reference for --repeat-run")
    if not args.repeat_run:
        verify_dat(args.dat)
    reports = []
    for path in args.original_run:
        report = check_drive(path, args.native, args.dat, args.strict, args.repeat_run)
        reports.append(report)
        if not args.json:
            print(f"{report['status']} {report['scenario']} {report['mode']} {report['policy']} "
                  f"{report['ticks']} checkpoints x {report['fields']} fields")
            if first := report["first_divergence"]:
                print(json.dumps(first))
            elif first := report["first_bit_difference"]:
                print("First in-budget bit difference", json.dumps(first))
    if args.json:
        print(json.dumps(reports, indent=2, allow_nan=False))
    return int(any(report["status"] != "PASS" for report in reports))
