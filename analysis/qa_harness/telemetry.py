"""Telemetry decoder and trace serializers matching shim/qa_telemetry.h."""

from __future__ import annotations

import csv
import dataclasses
import json
import math
import struct
from pathlib import Path
from typing import Iterable

TELEMETRY_MAGIC = 0x3141514D  # 'MQA1' little-endian
TELEMETRY_VERSION = 2
RECORD_SIZE = 256
RECORD_SIZE_V2 = 512

QA_FLAG_COUNTDOWN_FROZEN = 1 << 0
QA_FLAG_ON_GROUND = 1 << 1
QA_FLAG_ACTIVE_CAR = 1 << 2
QA_FLAG_FRAME_CAPTURED = 1 << 3
QA_FLAG_INTERACTIVE = 1 << 4
QA_FLAG_SLIDING = 1 << 5
QA_FLAG_FALSE_START = 1 << 6

ORIGINAL_TIMESTEP_SECONDS = 1.0 / 120.0
ORIGINAL_REPLAY_FORMAT_VERSION = 1
ORIGINAL_REPLAY_SIMULATION_VERSION = 1

# Observed DAT resource table at DAT_0046c9c4 (8 models x 13 variants).
VEHICLE_RESOURCE_IDS: tuple[tuple[int, ...], ...] = (
    (266, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278),
    (279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 290, 291),
    (253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265),
    (292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304),
    (305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317),
    (344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356),
    (318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330),
    (331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343),
)

# Observed 8-row vehicle attribute table at VA 0x0046c8b0:
# (drive_power_or_speed, raw_acceleration, drag_coefficient, rolling_resistance, steering_sensitivity)
ORIGINAL_VEHICLE_ATTRIBUTES: tuple[tuple[float, float, float, float, float], ...] = (
    (5.00, 9.00, 0.60, 0.14, 15.00),
    (1.97, 8.80, 0.18, 0.10, 15.00),
    (1.70, 8.00, 0.10, 0.08, 12.00),
    (3.30, 13.00, 0.28, 0.15, 20.00),
    (3.00, 12.00, 0.22, 0.10, 15.00),
    (3.50, 10.00, 0.16, 0.10, 15.00),
    (3.60, 11.00, 0.15, 0.10, 13.00),
    (3.80, 10.00, 0.12, 0.10, 11.00),
)
ORIGINAL_VEHICLE_ARMOR_UNITS: tuple[int, ...] = (3, 3, 4, 5, 5, 4, 4, 4)

KEY_BITS: dict[str, int] = {
    "up": 1 << 0,
    "down": 1 << 1,
    "left": 1 << 2,
    "right": 1 << 3,
    "space": 1 << 4,
    "r": 1 << 5,
    "front1": 1 << 6,
    "rear": 1 << 7,
}

# Exact packed layout of QaTelemetryRecord in analysis/qa_harness/shim/qa_telemetry.h.
RECORD_STRUCT = struct.Struct("<IHHIIiiIIIiii15d9fi4b2B4B2BiiIIii3Bb4h")
if RECORD_STRUCT.size != RECORD_SIZE:
    raise AssertionError(
        f"QaTelemetryRecord struct size mismatch: {RECORD_STRUCT.size} != {RECORD_SIZE}"
    )

# v2 (512-byte) diagnostic extension: 16 float channels + 4 int channels +
# ORC1 (zero before semantics 4) + padding. v1 prefix stays byte-identical.
ORACLE_MAGIC = 0x3143524F
ROUTE_MAGIC = 0x31455452
RECORD_STRUCT_V2 = struct.Struct(RECORD_STRUCT.format + "16f4iIi5d9iI7i60x")
if RECORD_STRUCT_V2.size != RECORD_SIZE_V2:
    raise AssertionError(
        f"QaTelemetryRecord v2 struct size mismatch: {RECORD_STRUCT_V2.size} != {RECORD_SIZE_V2}"
    )


@dataclasses.dataclass(slots=True)
class QaTelemetryRecord:
    magic: int
    version: int
    flags: int
    game_tick: int
    virtual_ms: int
    race_type: int
    countdown_stage: int
    course_id: int
    participant_count: int
    rng_state: int
    ground_face_idx: int
    recovery_timer: int
    inv_hz: int
    pos_x: float
    pos_y: float
    pos_z: float
    vel_x: float
    vel_y: float
    vel_z: float
    planar_vx: float
    planar_vy: float
    fwd_x: float
    fwd_y: float
    fwd_z: float
    yaw: float
    pitch: float
    roll: float
    ground_z: float
    speed: float
    visual_steer: float
    wheel_spin: float
    steer_smoothed: float
    throttle_smoothed: float
    steer_target: float
    throttle_target: float
    camera_center: float
    half_extent: float
    driver_buttons: int
    driver_steer_i8: int
    driver_throt_i8: int
    surface_layer: int
    sliding: int
    grip_state: int
    grip_prev: int
    skid_phases: tuple[int, int, int, int]
    input_mask: int
    reserved0: int
    camera_x: int
    camera_y: int
    sim_tick_index: int
    call_seq: int
    current_health: int = 0
    driver_race_ticks: int = 0
    completed_laps: int = 0
    oil_spin_active: int = 0
    crossed_start: int = 0
    current_layer: int = 0
    booster_timer: int = 0
    max_health: int = 0
    oil_spin_timer: int = 0
    # Green/red arrow booster push counter (car+0xa54; formerly the
    # coordinator lap total, see qa_telemetry.h).
    push_ticks: int = 0
    # v2 diagnostic channels (512-byte records; 0 on v1 captures).
    slope_magnitude: float = 0.0
    slope_azimuth: float = 0.0
    gravity_factor: float = 0.0
    mass_factor: float = 0.0
    base_accel_f: float = 0.0
    lat_threshold_f: float = 0.0
    k_drag_f: float = 0.0
    k_roll_f: float = 0.0
    top_speed_f: float = 0.0
    steer_sens_f: float = 0.0
    nominal_f: float = 0.0
    dt_scale_f: float = 0.0
    mini_push_amp: float = 0.0
    slip_ratio_f: float = 0.0
    lat_accel_f: float = 0.0
    wall_drag_timer: float = 0.0
    surface_index: int = 0
    mini_push_counter: int = 0
    skid_mode: int = 0
    skid_counter: int = 0
    # ORC1, semantics 4 only. Never interpret zero padding as measurements.
    oracle_magic: int = 0
    hazard_cooldown: int = 0
    speed_f64: float = 0.0
    drive_power: float = 0.0
    drag: float = 0.0
    rolling: float = 0.0
    lat_threshold: float = 0.0
    smoke_ticks: int = 0
    barrier_cooldown: int = 0
    respawn_timer: int = 0
    finish_lock: int = 0
    glue_active: int = 0
    health_limit: int = 0
    push_remaining: int = 0
    spin_remaining: int = 0
    face_id: int = 0
    route_magic: int = 0
    signed_lap: int = 0
    checkpoint: int = 0
    required: int = 0
    lap_ticks: int = 0
    crossing_flag: int = 0
    segment_index: int = 0
    segment_kind: int = 0

    @property
    def is_countdown_frozen(self) -> bool:
        return bool(self.flags & QA_FLAG_COUNTDOWN_FROZEN)

    @property
    def is_on_ground(self) -> bool:
        return bool(self.flags & QA_FLAG_ON_GROUND)

    @property
    def frame_captured(self) -> bool:
        return bool(self.flags & QA_FLAG_FRAME_CAPTURED)

    @property
    def is_active_car(self) -> bool:
        return bool(self.flags & QA_FLAG_ACTIVE_CAR)

    @property
    def is_false_start(self) -> bool:
        return bool(self.flags & QA_FLAG_FALSE_START)

    @classmethod
    def unpack(cls, chunk: bytes) -> "QaTelemetryRecord":
        if len(chunk) not in (RECORD_SIZE, RECORD_SIZE_V2):
            raise ValueError(f"Expected {RECORD_SIZE} or {RECORD_SIZE_V2} bytes, got {len(chunk)}")
        use_v2 = len(chunk) == RECORD_SIZE_V2
        vals = (RECORD_STRUCT_V2 if use_v2 else RECORD_STRUCT).unpack(chunk)
        magic, version = vals[0], vals[1]
        if magic != TELEMETRY_MAGIC:
            raise ValueError(f"Invalid telemetry magic 0x{magic:08x}")
        if version != (2 if use_v2 else 1):
            raise ValueError(f"Unsupported telemetry version {version}")
        rec = cls(
            magic=vals[0],
            version=vals[1],
            flags=vals[2],
            game_tick=vals[3],
            virtual_ms=vals[4],
            race_type=vals[5],
            countdown_stage=vals[6],
            course_id=vals[7],
            participant_count=vals[8],
            rng_state=vals[9],
            ground_face_idx=vals[10],
            recovery_timer=vals[11],
            inv_hz=vals[12],
            pos_x=vals[13],
            pos_y=vals[14],
            pos_z=vals[15],
            vel_x=vals[16],
            vel_y=vals[17],
            vel_z=vals[18],
            planar_vx=vals[19],
            planar_vy=vals[20],
            fwd_x=vals[21],
            fwd_y=vals[22],
            fwd_z=vals[23],
            yaw=vals[24],
            pitch=vals[25],
            roll=vals[26],
            ground_z=vals[27],
            speed=vals[28],
            visual_steer=vals[29],
            wheel_spin=vals[30],
            steer_smoothed=vals[31],
            throttle_smoothed=vals[32],
            steer_target=vals[33],
            throttle_target=vals[34],
            camera_center=vals[35],
            half_extent=vals[36],
            driver_buttons=vals[37],
            driver_steer_i8=vals[38],
            driver_throt_i8=vals[39],
            surface_layer=vals[40],
            sliding=vals[41],
            grip_state=vals[42],
            grip_prev=vals[43],
            skid_phases=(vals[44], vals[45], vals[46], vals[47]),
            input_mask=vals[48],
            reserved0=vals[49],
            camera_x=vals[50],
            camera_y=vals[51],
            sim_tick_index=vals[52],
            call_seq=vals[53],
            current_health=vals[54],
            driver_race_ticks=vals[55],
            completed_laps=vals[56],
            oil_spin_active=vals[57],
            crossed_start=vals[58],
            current_layer=vals[59],
            booster_timer=vals[60],
            max_health=vals[61],
            oil_spin_timer=vals[62],
            push_ticks=vals[63],
        )
        if use_v2:
            return dataclasses.replace(
                rec,
                slope_magnitude=vals[64],
                slope_azimuth=vals[65],
                gravity_factor=vals[66],
                mass_factor=vals[67],
                base_accel_f=vals[68],
                lat_threshold_f=vals[69],
                k_drag_f=vals[70],
                k_roll_f=vals[71],
                top_speed_f=vals[72],
                steer_sens_f=vals[73],
                nominal_f=vals[74],
                dt_scale_f=vals[75],
                mini_push_amp=vals[76],
                slip_ratio_f=vals[77],
                lat_accel_f=vals[78],
                wall_drag_timer=vals[79],
                surface_index=vals[80],
                mini_push_counter=vals[81],
                skid_mode=vals[82],
                skid_counter=vals[83],
                oracle_magic=vals[84],
                hazard_cooldown=vals[85],
                speed_f64=vals[86],
                drive_power=vals[87],
                drag=vals[88],
                rolling=vals[89],
                lat_threshold=vals[90],
                smoke_ticks=vals[91],
                barrier_cooldown=vals[92],
                respawn_timer=vals[93],
                finish_lock=vals[94],
                glue_active=vals[95],
                health_limit=vals[96],
                push_remaining=vals[97],
                spin_remaining=vals[98],
                face_id=vals[99],
                route_magic=vals[100],
                signed_lap=vals[101],
                checkpoint=vals[102],
                required=vals[103],
                lap_ticks=vals[104],
                crossing_flag=vals[105],
                segment_index=vals[106],
                segment_kind=vals[107],
                version=2,
            )
        return rec

    def pack(self) -> bytes:
        if self.version >= 2:
            base = self._pack_v1()
            return RECORD_STRUCT_V2.pack(
                *RECORD_STRUCT.unpack(base),
                self.slope_magnitude,
                self.slope_azimuth,
                self.gravity_factor,
                self.mass_factor,
                self.base_accel_f,
                self.lat_threshold_f,
                self.k_drag_f,
                self.k_roll_f,
                self.top_speed_f,
                self.steer_sens_f,
                self.nominal_f,
                self.dt_scale_f,
                self.mini_push_amp,
                self.slip_ratio_f,
                self.lat_accel_f,
                self.wall_drag_timer,
                self.surface_index,
                self.mini_push_counter,
                self.skid_mode,
                self.skid_counter,
                self.oracle_magic,
                self.hazard_cooldown,
                self.speed_f64,
                self.drive_power,
                self.drag,
                self.rolling,
                self.lat_threshold,
                self.smoke_ticks,
                self.barrier_cooldown,
                self.respawn_timer,
                self.finish_lock,
                self.glue_active,
                self.health_limit,
                self.push_remaining,
                self.spin_remaining,
                self.face_id,
                self.route_magic,
                self.signed_lap,
                self.checkpoint,
                self.required,
                self.lap_ticks,
                self.crossing_flag,
                self.segment_index,
                self.segment_kind,
            )
        return self._pack_v1()

    def _pack_v1(self) -> bytes:
        return RECORD_STRUCT.pack(
            self.magic,
            self.version,
            self.flags,
            self.game_tick,
            self.virtual_ms,
            self.race_type,
            self.countdown_stage,
            self.course_id,
            self.participant_count,
            self.rng_state,
            self.ground_face_idx,
            self.recovery_timer,
            self.inv_hz,
            self.pos_x,
            self.pos_y,
            self.pos_z,
            self.vel_x,
            self.vel_y,
            self.vel_z,
            self.planar_vx,
            self.planar_vy,
            self.fwd_x,
            self.fwd_y,
            self.fwd_z,
            self.yaw,
            self.pitch,
            self.roll,
            self.ground_z,
            self.speed,
            self.visual_steer,
            self.wheel_spin,
            self.steer_smoothed,
            self.throttle_smoothed,
            self.steer_target,
            self.throttle_target,
            self.camera_center,
            self.half_extent,
            self.driver_buttons,
            self.driver_steer_i8,
            self.driver_throt_i8,
            self.surface_layer,
            self.sliding,
            self.grip_state,
            self.grip_prev,
            self.skid_phases[0],
            self.skid_phases[1],
            self.skid_phases[2],
            self.skid_phases[3],
            self.input_mask,
            self.reserved0,
            self.camera_x,
            self.camera_y,
            self.sim_tick_index,
            self.call_seq,
            self.current_health,
            self.driver_race_ticks,
            self.completed_laps,
            self.oil_spin_active,
            self.crossed_start,
            self.current_layer,
            self.booster_timer,
            self.max_health,
            self.oil_spin_timer,
            self.push_ticks,
        )

    def to_dict(self) -> dict:
        d = dataclasses.asdict(self)
        d["keys"] = mask_to_names(self.input_mask)
        d["skid_phases"] = list(self.skid_phases)
        return d


def names_to_mask(keys: Iterable[str] | str) -> int:
    if isinstance(keys, str):
        tokens = [t.strip().lower() for t in keys.split(",") if t.strip()]
    else:
        tokens = [str(t).strip().lower() for t in keys if str(t).strip()]
    mask = 0
    for token in tokens:
        if token in ("none", "idle"):
            continue
        if token not in KEY_BITS:
            raise ValueError(f"Unknown QA key '{token}'; expected one of {sorted(KEY_BITS)}")
        mask |= KEY_BITS[token]
    return mask


def mask_to_names(mask: int) -> list[str]:
    return [name for name, bit in KEY_BITS.items() if mask & bit]


def _clean_zero(value: float) -> float:
    return 0.0 if value == 0.0 else float(value)


def mask_to_vehicle_input(mask: int) -> tuple[float, float, float]:
    """Convert QA_KEY_* bitmask into MCR-09 VehicleInput (throttle, brake, steering: +1=left, -1=right)."""
    throttle = 1.0 if (mask & KEY_BITS["up"]) else 0.0
    brake = 1.0 if (mask & KEY_BITS["down"]) else 0.0
    left = bool(mask & KEY_BITS["left"])
    right = bool(mask & KEY_BITS["right"])
    steering = 0.0 if left == right else (1.0 if left else -1.0)
    return throttle, brake, steering


def mask_to_original_input(mask: int) -> tuple[float, float, int]:
    """Convert QA_KEY_* bitmask into MCR-10 OriginalVehicleInput (steering: -1=left, +1=right; throttle; buttons)."""
    left = bool(mask & KEY_BITS["left"])
    right = bool(mask & KEY_BITS["right"])
    steering = 0.0 if left == right else (-1.0 if left else 1.0)
    up = bool(mask & KEY_BITS["up"])
    down = bool(mask & KEY_BITS["down"])
    throttle = 0.0 if up == down else (1.0 if up else -1.0)
    return steering, throttle, 0


def load_telemetry_bin(path: Path) -> list[QaTelemetryRecord]:
    data = path.read_bytes()
    first_version = None
    if len(data) >= 6:
        first_version = struct.unpack_from("<H", data, 4)[0]
    stride = RECORD_SIZE_V2 if first_version == 2 else RECORD_SIZE
    if len(data) % stride != 0:
        raise ValueError(
            f"Telemetry file {path} size {len(data)} is not a multiple of {stride}"
        )
    records: list[QaTelemetryRecord] = []
    for offset in range(0, len(data), stride):
        records.append(QaTelemetryRecord.unpack(data[offset : offset + stride]))
    return records


def filter_sim_records(records: list[QaTelemetryRecord]) -> list[QaTelemetryRecord]:
    return [
        r for r in records
        if not r.is_countdown_frozen and r.sim_tick_index != 0xFFFFFFFF
    ]


CSV_FIELDS = (
    "call_seq",
    "sim_tick_index",
    "game_tick",
    "virtual_ms",
    "flags",
    "course_id",
    "countdown_stage",
    "input_mask",
    "keys",
    "driver_steer_i8",
    "driver_throt_i8",
    "pos_x",
    "pos_y",
    "pos_z",
    "vel_x",
    "vel_y",
    "vel_z",
    "planar_vx",
    "planar_vy",
    "speed",
    "yaw",
    "pitch",
    "roll",
    "steer_target",
    "steer_smoothed",
    "throttle_target",
    "throttle_smoothed",
    "visual_steer",
    "wheel_spin",
    "ground_z",
    "ground_face_idx",
    "surface_layer",
    "sliding",
    "grip_state",
    "camera_x",
    "camera_y",
    "rng_state",
    "current_health",
    "max_health",
    "driver_race_ticks",
    "completed_laps",
    "oil_spin_active",
    "crossed_start",
    "current_layer",
    "booster_timer",
    "oil_spin_timer",
    "push_ticks",
    # v2 diagnostic channels (absent/0 on v1 captures).
    "slope_magnitude",
    "slope_azimuth",
    "gravity_factor",
    "mass_factor",
    "base_accel_f",
    "lat_threshold_f",
    "k_drag_f",
    "k_roll_f",
    "top_speed_f",
    "steer_sens_f",
    "nominal_f",
    "dt_scale_f",
    "mini_push_amp",
    "slip_ratio_f",
    "lat_accel_f",
    "wall_drag_timer",
    "surface_index",
    "mini_push_counter",
    "skid_mode",
    "skid_counter",
    "oracle_magic", "hazard_cooldown", "speed_f64", "drive_power",
    "drag", "rolling", "lat_threshold", "smoke_ticks", "barrier_cooldown",
    "respawn_timer", "finish_lock", "glue_active", "health_limit",
    "push_remaining", "spin_remaining", "face_id",
    "route_magic", "signed_lap", "checkpoint", "required", "lap_ticks",
    "crossing_flag", "segment_index", "segment_kind",
)


def export_csv(records: list[QaTelemetryRecord], out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=CSV_FIELDS)
        writer.writeheader()
        for r in records:
            row = {field: getattr(r, field) for field in CSV_FIELDS if field != "keys"}
            row["keys"] = "+".join(mask_to_names(r.input_mask)) or "none"
            writer.writerow(row)


def export_jsonl(records: list[QaTelemetryRecord], out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8") as f:
        for r in records:
            f.write(json.dumps(r.to_dict(), sort_keys=True) + "\n")


DEFAULT_MCR_PARAMS = (
    "PARAMS,5.0,2.5,10.0,0.35,0.025,22.0,6.0,0.35,3.5,8.7593,1.0094,0.25"
)


def serialize_mcrtrace(
    step_count: int,
    transitions: list[tuple[int, float, float, float]],
    resets: list[int] | None = None,
) -> str:
    lines = [
        "MCRTRACE,2,1",
        f"STEP,{1.0 / 120.0:.17g},{step_count}",
        "INITIAL,0,0,0,0,0,0,0",
        DEFAULT_MCR_PARAMS,
    ]
    for tick in resets or []:
        lines.append(f"RESET,{tick}")
    for tick, throttle, brake, steering in transitions:
        lines.append(f"INPUT,{tick},{throttle:g},{brake:g},{steering:g}")
    return "\n".join(lines) + "\n"


def telemetry_to_mcrtrace(sim_records: list[QaTelemetryRecord]) -> str:
    """Convert recorded Original sim records into an exact 120 Hz MCRTRACE v2 script."""
    if not sim_records:
        return serialize_mcrtrace(0, [])
    step_count = len(sim_records)
    transitions: list[tuple[int, float, float, float]] = []
    resets: list[int] = []
    prev_input: tuple[float, float, float] | None = None
    for idx, rec in enumerate(sim_records):
        if rec.input_mask & KEY_BITS["r"]:
            if not resets or resets[-1] != idx:
                resets.append(idx)
        cur = mask_to_vehicle_input(rec.input_mask)
        if prev_input is None or cur != prev_input:
            transitions.append((idx, cur[0], cur[1], cur[2]))
            prev_input = cur
    return serialize_mcrtrace(step_count, transitions, resets=resets)


def _f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", float(value)))[0]


def _wrap_i32(value: int) -> int:
    wrapped = value & 0xFFFFFFFF
    return wrapped - 0x100000000 if (wrapped & 0x80000000) else wrapped


def _c_idiv(num: int, den: int) -> int:
    q = abs(num) // abs(den)
    return -q if (num < 0) ^ (den < 0) else q


def resolve_vehicle_resource_id(model: int, variant: int = 8) -> int:
    """Resolve DAT resource ID from DAT_0046c9c4 (matching asphalt_duell_vehicle_model_resource_id)."""
    if not (0 <= model < len(VEHICLE_RESOURCE_IDS)):
        raise ValueError(f"model index out of range 0..7: {model}")
    if variant < -1 or variant >= 13:
        raise ValueError(f"variant out of range -1..12: {variant}")
    variant_index = 0 if variant == -1 else variant
    return VEHICLE_RESOURCE_IDS[model][variant_index]


def compute_original_vehicle_parameters(
    model: int,
    engine_upgrade_level: int = 2,
    tire_upgrade_level: int = 2,
    armor_upgrade_level: int = 0,
    collision: tuple[float, float, float] | None = None,
) -> dict[str, float]:
    """Compute exact OriginalVehicleParameters matching C++ OriginalVehicleParameters::from_model_index."""
    _ = armor_upgrade_level  # Health lives in max_health; v1 replay params stay 16 scalars.
    if not (0 <= model < len(ORIGINAL_VEHICLE_ATTRIBUTES)):
        attr = ORIGINAL_VEHICLE_ATTRIBUTES[2]
    else:
        attr = ORIGINAL_VEHICLE_ATTRIBUTES[model]
    top_speed = float(_f32(attr[0]))
    base_accel = _f32(attr[1])
    k_drag = float(_f32(attr[2]))
    k_roll = float(_f32(attr[3]))
    steer_sensitivity = _f32(attr[4])

    eng_scale_speed = 1.1699999570846558
    eng_scale_accel = _f32(0.8500000238418579)
    tire_scale_accel = _f32(1.2300000190734863)
    for _ in range(engine_upgrade_level):
        top_speed *= eng_scale_speed
        base_accel = _f32(base_accel * eng_scale_accel)
    for _ in range(tire_upgrade_level):
        base_accel = _f32(base_accel * tire_scale_accel)

    mass_scale = _f32(0.6)
    gravity_scale = _f32(5.0)
    slope_sin = 0.34202015403399137
    accel_term = (slope_sin * float(mass_scale) * float(gravity_scale) + top_speed) / 120.0
    v = 0.0
    for _ in range(400):
        drag_term = (k_drag * v * v * v + k_roll) / 120.0
        v = v - drag_term + accel_term
    nominal_speed = _f32(_f32(v) * _f32(1.05))

    return {
        "top_speed": top_speed,
        "k_drag": k_drag,
        "k_roll": k_roll,
        "max_lat_accel": float(base_accel),
        "base_accel": base_accel,
        "steer_sensitivity": steer_sensitivity,
        "rear_axle_offset": _f32(-0.2),
        "front_axle_offset": _f32(0.2),
        "mass_scale": mass_scale,
        "gravity_scale": gravity_scale,
        "dt_scale": _f32(1.0),
        "wheel_radius": _f32(collision[2] if collision else 0.03),
        "bounding_radius": _f32(collision[0] if collision else 0.135),
        "aspect_scale": _f32(collision[1] if collision else 1.5),
        "barrier_restitution": _f32(0.35),
        "nominal_speed": nominal_speed,
    }


def _read_dat_entries(dat_source: Path | bytes | bytearray | memoryview, indices: Iterable[int]) -> dict[int, bytes]:
    index_size = 425 * 8
    want = sorted(set(int(i) for i in indices))
    if any(i < 0 or i >= 425 for i in want):
        raise ValueError(f"DAT entry index out of range 0..424: {want}")
    out: dict[int, bytes] = {}
    if isinstance(dat_source, Path):
        with dat_source.open("rb") as f:
            header = f.read(index_size)
            if len(header) < index_size:
                raise ValueError(f"DAT index too small in {dat_source}")
            f.seek(0, 2)
            file_size = f.tell()
            for idx in want:
                off, length = struct.unpack_from("<II", header, idx * 8)
                if off < index_size or off + length > file_size:
                    raise ValueError(f"DAT entry {idx} out of bounds in {dat_source}")
                f.seek(off)
                out[idx] = f.read(length)
        return out

    raw = memoryview(dat_source)
    if len(raw) < index_size:
        raise ValueError("DAT index bytes too small")
    for idx in want:
        off, length = struct.unpack_from("<II", raw, idx * 8)
        if off < index_size or off + length > len(raw):
            raise ValueError(f"DAT entry {idx} out of bounds")
        out[idx] = bytes(raw[off : off + length])
    return out


def _decode_course_slot1(course_payload: bytes) -> tuple[float, float, float, float]:
    """Decode start slot 1 (Time Trial) from a DAT course payload."""
    if len(course_payload) < 11 * 4:
        raise ValueError("Course payload header truncated")
    ptr_table_off, ptr_count = struct.unpack_from("<II", course_payload, 5 * 4)
    table_end = ptr_table_off + ptr_count * 4
    if table_end + 8 > len(course_payload) or table_end < 0xF8:
        raise ValueError("Course payload pointer table invalid")
    rel = struct.unpack_from("<i", course_payload, table_end + 4)[0]
    geom_base = (table_end - 0xF8) + rel
    if geom_base < 0 or geom_base + 0x104 > len(course_payload):
        raise ValueError("Course payload start grid out of bounds")
    sx, sy, sz = struct.unpack_from("<fff", course_payload, geom_base + 1 * 12)
    syaw = struct.unpack_from("<f", course_payload, geom_base + 0xC0 + 1 * 4)[0]
    for val in (sx, sy, sz, syaw):
        if not math.isfinite(val):
            raise ValueError("Course slot 1 contains non-finite coordinate")
    return float(sx), float(sy), float(sz), float(syaw)


def _decode_model_half_extent(mesh_payload: bytes) -> float:
    """Compute original_model_start_half_extent matching C++ FUN_004176d0/00408110."""
    if len(mesh_payload) < 4:
        raise ValueError("Vehicle mesh payload truncated")
    mode = struct.unpack_from("<I", mesh_payload, 0)[0]
    if mode > 1:
        raise ValueError(f"Unsupported mesh mode {mode}")
    header_words = 10 if mode == 1 else 9
    header_bytes = header_words * 4
    if len(mesh_payload) < header_bytes:
        raise ValueError("Vehicle mesh header truncated")
    h2, h3 = struct.unpack_from("<ff", mesh_payload, 2 * 4)
    vertex_count = struct.unpack_from("<I", mesh_payload, (header_words - 1) * 4)[0]
    if vertex_count == 0 or header_bytes + vertex_count * 12 > len(mesh_payload):
        raise ValueError("Vehicle mesh vertices invalid or truncated")

    tenth = _f32(0.1)
    coord_scale_up = _f32(2560.0)
    round_bias = _f32(0.5)
    off1 = int(math.trunc(h2 * tenth * coord_scale_up + round_bias))
    off2 = int(math.trunc(h3 * tenth * coord_scale_up + round_bias))
    recenter = _wrap_i32(_c_idiv(_wrap_i32(off1 + off2), 2) + _c_idiv(_wrap_i32(off2 - off1), 3))

    min_second = None
    max_second = None
    for idx in range(vertex_count):
        vy = struct.unpack_from("<i", mesh_payload, header_bytes + idx * 12 + 4)[0]
        rec_y = _wrap_i32(vy - recenter)
        min_second = rec_y if min_second is None else min(min_second, rec_y)
        max_second = rec_y if max_second is None else max(max_second, rec_y)
    assert min_second is not None and max_second is not None

    coord_scale_down = _f32(0.000390625)
    bmin = _f32(float(min_second) * coord_scale_down)
    bmax = _f32(float(max_second) * coord_scale_down)
    update_scale = _f32(_f32(17.6) / _f32(25.6) * _f32(0.88))
    midpoint = _f32(((bmax + bmin) / 2.0) * update_scale)
    return _f32(update_scale * bmax - midpoint)


def _decode_model_collision_ellipse(mesh_payload: bytes) -> tuple[float, float, float]:
    """Barrier radius (+0x7e0), stretch (+0x7e4) and wheel radius (+0x7e8).

    FUN_00408110 0x408168..0x4081b7; FUN_00417950 0x4179a7 and 0x408193..0x40819b.
    """
    mode = struct.unpack_from("<I", mesh_payload, 0)[0]
    header_words = 10 if mode == 1 else 9
    header_bytes = header_words * 4
    h2, h3 = struct.unpack_from("<ff", mesh_payload, 2 * 4)
    vertex_count = struct.unpack_from("<I", mesh_payload, (header_words - 1) * 4)[0]
    tenth = _f32(0.1)
    coord_scale_up = _f32(2560.0)
    round_bias = _f32(0.5)
    off1 = int(math.trunc(h2 * tenth * coord_scale_up + round_bias))
    off2 = int(math.trunc(h3 * tenth * coord_scale_up + round_bias))
    recenter = _wrap_i32(_c_idiv(_wrap_i32(off1 + off2), 2) + _c_idiv(_wrap_i32(off2 - off1), 3))
    xs = []
    ys = []
    for idx in range(vertex_count):
        vx, vy = struct.unpack_from("<ii", mesh_payload, header_bytes + idx * 12)
        xs.append(vx)
        ys.append(_wrap_i32(vy - recenter))
    down = _f32(0.000390625)
    update_scale = _f32(_f32(17.6) / _f32(25.6) * _f32(0.88))
    min_x, max_x = _f32(min(xs) * down), _f32(max(xs) * down)
    min_y, max_y = _f32(min(ys) * down), _f32(max(ys) * down)
    radius = _f32((max_x - min_x) / 2.0 * update_scale)
    half_length = (max_y - min_y) / 2.0 * update_scale
    size_a, size_b = struct.unpack_from("<ff", mesh_payload, 6 * 4)
    wheel_radius = _f32(update_scale * _f32((size_a + size_b) * _f32(0.05)))
    return radius, _f32(radius / half_length), wheel_radius


def original_vehicle_state_digest(
    *,
    pos_x: float,
    pos_y: float,
    pos_z: float,
    yaw: float,
    forward_x: float,
    forward_y: float,
    forward_z: float = 0.0,
    ground_z: float | None = None,
    prev_ground_z: float | None = None,
    contact_state: int = 2,
    grip_state: int = 1,
    max_health: int = 80,
    current_health: int = 80,
    current_layer: int = 0,
    car_active: bool = True,
    tick: int = 0,
) -> int:
    """Compute FNV-1a 64-bit digest matching C++ original_vehicle_state_digest."""
    fnv_val = 14695981039346656037
    fnv_prime = 1099511628211
    gz = pos_z if ground_z is None else ground_z
    pgz = gz if prev_ground_z is None else prev_ground_z

    def add_bytes(data: bytes) -> None:
        nonlocal fnv_val
        for b in data:
            fnv_val = ((fnv_val ^ b) * fnv_prime) & 0xFFFFFFFFFFFFFFFF

    def add_u8(v: int) -> None:
        add_bytes(bytes((v & 0xFF,)))

    def add_u32(v: int) -> None:
        add_bytes(struct.pack("<I", v & 0xFFFFFFFF))

    def add_i32(v: int) -> None:
        add_bytes(struct.pack("<i", v))

    def add_u64(v: int) -> None:
        add_bytes(struct.pack("<Q", v & 0xFFFFFFFFFFFFFFFF))

    def add_f32(v: float) -> None:
        add_bytes(struct.pack("<f", v))

    def add_f64(v: float) -> None:
        add_bytes(struct.pack("<d", v))

    for d in (
        pos_x, pos_y, pos_z,
        0.0, 0.0, 0.0,
        0.0,
        forward_x, forward_y, forward_z,
        yaw, 0.0, 0.0, gz,
    ):
        add_f64(d)
    for _ in range(8):
        add_f32(0.0)
    for b in (contact_state, 0, grip_state, 0, 0, 0, 1, 1, 1, 1):
        add_u8(b)
    for _ in range(5):
        add_f32(0.0)
    add_i32(0)   # surface_material
    add_i32(0)   # surface_index
    add_i32(-1)  # face_id
    add_u8(0)    # face_flags
    add_f64(pgz) # prev_ground_z
    add_i32(current_layer)
    add_i32(max_health)
    add_i32(current_health)
    add_u8(1 if car_active else 0)
    add_i32(0)   # respawn_timer
    add_i32(0)   # booster_timer
    add_f32(0.0) # booster_accel
    add_u8(0)    # oil_spin_active
    add_f32(0.0) # oil_spin_dir
    add_i32(0)   # oil_spin_timer
    add_i32(0)   # recovery_timer
    add_f64(0.0) # recovery_alpha
    for _ in range(8 * 3):
        add_f64(0.0)
    add_u8(0)    # barrier_collided_this_tick
    add_u64(tick)
    return fnv_val


def compute_original_initial_state_and_digest(
    dat_source: Path | bytes | bytearray | memoryview,
    course: int,
    model: int,
    variant: int = 8,
) -> tuple[dict[str, float], int]:
    """Compute Time Trial initial OriginalVehicleState pose & digest from DAT."""
    if not (0 <= course < 35):
        raise ValueError(f"course out of range 0..34: {course}")
    veh_res = resolve_vehicle_resource_id(model, variant)
    entries = _read_dat_entries(dat_source, (course, veh_res))
    sx, sy, sz, yaw = _decode_course_slot1(entries[course])
    half_extent = _decode_model_half_extent(entries[veh_res])
    collision = _decode_model_collision_ellipse(entries[veh_res])

    pos_x = sx - float(half_extent) * math.cos(yaw)
    pos_y = sy - float(half_extent) * math.sin(yaw)
    pos_z = sz
    fwd_x = math.cos(yaw)
    fwd_y = math.sin(yaw)
    armor = (
        ORIGINAL_VEHICLE_ARMOR_UNITS[model]
        if 0 <= model < len(ORIGINAL_VEHICLE_ARMOR_UNITS)
        else ORIGINAL_VEHICLE_ARMOR_UNITS[2]
    )
    max_hp = armor * 20
    digest = original_vehicle_state_digest(
        pos_x=pos_x,
        pos_y=pos_y,
        pos_z=pos_z,
        yaw=yaw,
        forward_x=fwd_x,
        forward_y=fwd_y,
        forward_z=0.0,
        ground_z=pos_z,
        prev_ground_z=pos_z,
        max_health=max_hp,
        current_health=max_hp,
    )
    state = {
        "pos_x": pos_x,
        "pos_y": pos_y,
        "pos_z": pos_z,
        "yaw": yaw,
        "half_extent": half_extent,
        "collision_radius": collision[0],
        "collision_aspect": collision[1],
        "wheel_radius": collision[2],
        "vehicle_resource_id": veh_res,
    }
    return state, digest


def serialize_original_replay(
    *,
    course: int,
    vehicle_resource_id: int,
    model: int,
    variant: int,
    params: dict[str, float],
    initial_state_digest: int,
    step_count: int,
    transitions: list[tuple[int, float, float, int]],
    resets: list[int] | None = None,
    finish_lock_tick: int | None = None,
) -> str:
    """Serialize MCR-ORIGINAL-REPLAY 1 1 matching C++ serialize_original_vehicle_replay."""
    variant_index = 0 if variant == -1 else variant
    lines = [
        f"MCR-ORIGINAL-REPLAY {ORIGINAL_REPLAY_FORMAT_VERSION} {ORIGINAL_REPLAY_SIMULATION_VERSION}",
        f"context {course} {vehicle_resource_id} {model} {variant_index}",
        (
            f"params {params['top_speed']:.17g} {params['k_drag']:.17g} "
            f"{params['k_roll']:.17g} {params['max_lat_accel']:.17g} "
            f"{params['base_accel']:.9g} {params['steer_sensitivity']:.9g} "
            f"{params['rear_axle_offset']:.9g} {params['front_axle_offset']:.9g} "
            f"{params['mass_scale']:.9g} {params['gravity_scale']:.9g} "
            f"{params['dt_scale']:.9g} {params['wheel_radius']:.9g} "
            f"{params['bounding_radius']:.9g} {params['aspect_scale']:.9g} "
            f"{params['barrier_restitution']:.9g} {params['nominal_speed']:.9g}"
        ),
        f"start {ORIGINAL_TIMESTEP_SECONDS:.17g} {initial_state_digest:x} {step_count}",
    ]
    prev_tick = -1
    for tick, steering, throttle, buttons in transitions:
        if tick < 0 or tick >= step_count:
            raise ValueError(f"Original replay input tick {tick} out of range 0..{step_count - 1}")
        if tick <= prev_tick:
            raise ValueError(f"Original replay input ticks must strictly increase ({tick} <= {prev_tick})")
        prev_tick = tick
        s_val = _clean_zero(steering)
        t_val = _clean_zero(throttle)
        lines.append(f"input {tick} {s_val:.9g} {t_val:.9g} {int(buttons)}")

    prev_reset = -1
    for rtick in resets or ():
        if rtick < 0 or rtick > step_count:
            raise ValueError(f"Original replay reset tick {rtick} out of range 0..{step_count}")
        if rtick <= prev_reset:
            raise ValueError(f"Original replay reset ticks must strictly increase ({rtick} <= {prev_reset})")
        prev_reset = rtick
        lines.append(f"reset {rtick}")

    if finish_lock_tick is not None:
        lines.append(f"finish_lock {int(finish_lock_tick)}")

    return "\n".join(lines) + "\n"


def detect_replay_format(text: str) -> str:
    """Return 'original_replay', 'mcrtrace_v2', or 'unknown'."""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("MCR-ORIGINAL-REPLAY "):
            return "original_replay"
        if line.startswith("MCRTRACE,"):
            return "mcrtrace_v2"
        break
    return "unknown"


def parse_original_replay_header(text: str) -> dict:
    """Parse context, start digest/step_count, input transitions, and resets from MCR-ORIGINAL-REPLAY."""
    context: tuple[int, int, int, int] | None = None
    step_count: int | None = None
    digest_hex: str | None = None
    fixed_dt: float | None = None
    transitions: list[tuple[int, float, float, int]] = []
    resets: list[int] = []
    finish_lock_tick: int | None = None
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        tag = fields[0]
        if tag == "finish_lock" and len(fields) == 2:
            finish_lock_tick = int(fields[1])
        if tag == "context" and len(fields) == 5:
            context = tuple(int(x) for x in fields[1:5])  # type: ignore[assignment]
        elif tag == "start" and len(fields) == 4:
            fixed_dt = float(fields[1])
            digest_hex = fields[2]
            step_count = int(fields[3])
        elif tag == "input" and len(fields) == 5:
            transitions.append((int(fields[1]), float(fields[2]), float(fields[3]), int(fields[4])))
        elif tag == "reset" and len(fields) == 2:
            resets.append(int(fields[1]))
    return {
        "context": context,
        "fixed_step_seconds": fixed_dt,
        "initial_state_digest_hex": digest_hex,
        "step_count": step_count,
        "transitions": transitions,
        "resets": resets,
        "finish_lock_tick": finish_lock_tick,
    }


def _recontext_original_replay(
    replay_text: str,
    *,
    dat_source: Path | bytes | bytearray | memoryview,
    course: int,
    model: int,
    variant: int = 8,
) -> str:
    parsed = parse_original_replay_header(replay_text)
    step_count = parsed["step_count"]
    if step_count is None:
        raise ValueError("MCR-ORIGINAL-REPLAY missing start record")
    state_info, digest = compute_original_initial_state_and_digest(
        dat_source, course, model, variant
    )
    params = compute_original_vehicle_parameters(
        model, collision=(state_info["collision_radius"], state_info["collision_aspect"],
                          state_info["wheel_radius"]))
    return serialize_original_replay(
        course=course,
        vehicle_resource_id=int(state_info["vehicle_resource_id"]),
        model=model,
        variant=variant,
        params=params,
        initial_state_digest=digest,
        step_count=step_count,
        transitions=parsed["transitions"],
        resets=parsed["resets"],
        finish_lock_tick=parsed["finish_lock_tick"],
    )


def telemetry_to_original_replay(
    sim_records: list[QaTelemetryRecord],
    *,
    dat_source: Path | bytes | bytearray | memoryview,
    course: int,
    model: int,
    variant: int = 8,
) -> str:
    """Convert recorded Original sim records into an exact MCR-ORIGINAL-REPLAY 1 1 trace."""
    state_info, digest = compute_original_initial_state_and_digest(
        dat_source, course, model, variant
    )
    params = compute_original_vehicle_parameters(
        model, collision=(state_info["collision_radius"], state_info["collision_aspect"],
                          state_info["wheel_radius"]))
    step_count = len(sim_records)
    transitions: list[tuple[int, float, float, int]] = []
    resets: list[int] = []
    prev_input: tuple[float, float, int] | None = None
    for idx, rec in enumerate(sim_records):
        if rec.input_mask & KEY_BITS["r"]:
            if not resets or resets[-1] != idx:
                resets.append(idx)
        cur = mask_to_original_input(rec.input_mask)
        if prev_input is None or cur != prev_input:
            transitions.append((idx, cur[0], cur[1], cur[2]))
            prev_input = cur
    return serialize_original_replay(
        course=course,
        vehicle_resource_id=int(state_info["vehicle_resource_id"]),
        model=model,
        variant=variant,
        params=params,
        initial_state_digest=digest,
        step_count=step_count,
        transitions=transitions,
        resets=resets,
        finish_lock_tick=_derive_finish_lock_tick(sim_records),
    )


def _derive_finish_lock_tick(sim_records: list[QaTelemetryRecord]) -> int | None:
    """Time Trial finish lock tick: the lap total is reached at record F, `+0xad3` is set
    62 records later (lap_ticks > 60 at the next pre-step; MCR-10-RACE-LIFECYCLE.md)."""
    laps_total = 1
    for idx, rec in enumerate(sim_records):
        if rec.completed_laps >= laps_total:
            lock = idx + 62
            return lock if lock < len(sim_records) else None
    return None


def mcrtrace_to_original_replay(
    mcrtrace_text: str,
    *,
    dat_source: Path | bytes | bytearray | memoryview,
    course: int,
    model: int,
    variant: int = 8,
) -> str:
    """Convert MCRTRACE,2,1 (+1 left steering) into MCR-ORIGINAL-REPLAY 1 1 (-1 left steering)."""
    step_count: int | None = None
    resets: list[int] = []
    raw_transitions: list[tuple[int, float, float, int]] = []
    for raw in mcrtrace_text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split(",")]
        tag = parts[0]
        if tag == "STEP" and len(parts) >= 3:
            step_count = int(parts[2])
        elif tag == "RESET" and len(parts) >= 2:
            resets.append(int(parts[1]))
        elif tag == "INPUT" and len(parts) >= 5:
            tick = int(parts[1])
            throttle = float(parts[2])
            brake = float(parts[3])
            v2_steer = float(parts[4])
            # MCR-09 (+1=left, -1=right) -> MCR-10 (-1=left, +1=right).
            orig_steer = _clean_zero(max(-1.0, min(1.0, -v2_steer)))
            orig_throttle = _clean_zero(max(-1.0, min(1.0, throttle - brake)))
            raw_transitions.append((tick, orig_steer, orig_throttle, 0))

    if step_count is None:
        raise ValueError("MCRTRACE script is missing STEP header")

    raw_transitions.sort(key=lambda item: item[0])
    transitions: list[tuple[int, float, float, int]] = []
    for tick, s, th, btns in raw_transitions:
        if tick < 0 or tick >= step_count:
            continue
        if transitions and transitions[-1][0] == tick:
            transitions[-1] = (tick, s, th, btns)
        elif not transitions or (s, th, btns) != transitions[-1][1:]:
            transitions.append((tick, s, th, btns))

    resets_clean: list[int] = [
        rtick for rtick in sorted(set(t for t in resets if 0 <= t <= step_count))
    ]

    state_info, digest = compute_original_initial_state_and_digest(
        dat_source, course, model, variant
    )
    params = compute_original_vehicle_parameters(
        model, collision=(state_info["collision_radius"], state_info["collision_aspect"],
                          state_info["wheel_radius"]))
    return serialize_original_replay(
        course=course,
        vehicle_resource_id=int(state_info["vehicle_resource_id"]),
        model=model,
        variant=variant,
        params=params,
        initial_state_digest=digest,
        step_count=step_count,
        transitions=transitions,
        resets=resets_clean,
    )


def original_replay_to_mcrtrace(original_replay_text: str) -> str:
    """Convert MCR-ORIGINAL-REPLAY 1 1 (-1 left) back to MCRTRACE,2,1 (+1 left)."""
    parsed = parse_original_replay_header(original_replay_text)
    if parsed["step_count"] is None:
        raise ValueError("MCR-ORIGINAL-REPLAY is missing start record")
    step_count = int(parsed["step_count"])
    transitions: list[tuple[int, float, float, float]] = []
    for tick, steer, throttle, _buttons in parsed["transitions"]:
        if tick < 0 or tick >= step_count:
            continue
        t_pos = _clean_zero(max(0.0, throttle))
        b_pos = _clean_zero(max(0.0, -throttle))
        v2_steer = _clean_zero(max(-1.0, min(1.0, -steer)))
        transitions.append((tick, t_pos, b_pos, v2_steer))
    return serialize_mcrtrace(step_count, transitions, resets=parsed["resets"])


def classify_original_run(records: list[QaTelemetryRecord]) -> dict:
    """Classify an Original telemetry run into valid_drive, false_start, inactive_car, or empty."""
    if not records:
        return {
            "outcome": "empty",
            "false_start_detected": False,
            "false_start_sim_tick": None,
            "false_start_call_seq": None,
            "pre_green_sim_ticks": 0,
            "green_light_sim_ticks": 0,
            "max_speed": 0.0,
        }

    sim_recs = filter_sim_records(records)
    false_rec: QaTelemetryRecord | None = None
    for r in records:
        if r.is_false_start:
            false_rec = r
            break
    if false_rec is None:
        for r in sim_recs:
            if 0 <= r.countdown_stage <= 2 and (not r.is_active_car or r.input_mask != 0):
                false_rec = r
                break

    pre_green_sim = sum(1 for r in sim_recs if 0 <= r.countdown_stage <= 2)
    green_sim = sum(1 for r in sim_recs if r.countdown_stage >= 3 or r.countdown_stage < 0)
    max_speed = max((float(r.speed) for r in sim_recs), default=0.0)
    all_inactive = bool(sim_recs) and all(not r.is_active_car for r in sim_recs)

    if false_rec is not None:
        outcome = "false_start"
        fs_sim = None if false_rec.sim_tick_index == 0xFFFFFFFF else int(false_rec.sim_tick_index)
        fs_seq = int(false_rec.call_seq)
    elif all_inactive:
        outcome = "inactive_car"
        fs_sim = None
        fs_seq = None
    elif not sim_recs:
        outcome = "empty"
        fs_sim = None
        fs_seq = None
    else:
        outcome = "valid_drive"
        fs_sim = None
        fs_seq = None

    return {
        "outcome": outcome,
        "false_start_detected": false_rec is not None,
        "false_start_sim_tick": fs_sim,
        "false_start_call_seq": fs_seq,
        "pre_green_sim_ticks": pre_green_sim,
        "green_light_sim_ticks": green_sim,
        "max_speed": max_speed,
    }
