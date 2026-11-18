"""Telemetry decoder and trace serializers matching shim/qa_telemetry.h."""

from __future__ import annotations

import csv
import dataclasses
import json
import struct
from pathlib import Path
from typing import Iterable

TELEMETRY_MAGIC = 0x3141514D  # 'MQA1' little-endian
TELEMETRY_VERSION = 1
RECORD_SIZE = 256

QA_FLAG_COUNTDOWN_FROZEN = 1 << 0
QA_FLAG_ON_GROUND = 1 << 1
QA_FLAG_ACTIVE_CAR = 1 << 2
QA_FLAG_FRAME_CAPTURED = 1 << 3
QA_FLAG_INTERACTIVE = 1 << 4
QA_FLAG_SLIDING = 1 << 5

KEY_BITS: dict[str, int] = {
    "up": 1 << 0,
    "down": 1 << 1,
    "left": 1 << 2,
    "right": 1 << 3,
    "space": 1 << 4,
    "r": 1 << 5,
}

# Exact packed layout of QaTelemetryRecord in analysis/qa_harness/shim/qa_telemetry.h.
RECORD_STRUCT = struct.Struct("<IHHIIiiIIIiii15d9fi4b2B4B2BiiII5I")
if RECORD_STRUCT.size != RECORD_SIZE:
    raise AssertionError(
        f"QaTelemetryRecord struct size mismatch: {RECORD_STRUCT.size} != {RECORD_SIZE}"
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

    @property
    def is_countdown_frozen(self) -> bool:
        return bool(self.flags & QA_FLAG_COUNTDOWN_FROZEN)

    @property
    def is_on_ground(self) -> bool:
        return bool(self.flags & QA_FLAG_ON_GROUND)

    @property
    def frame_captured(self) -> bool:
        return bool(self.flags & QA_FLAG_FRAME_CAPTURED)

    @classmethod
    def unpack(cls, chunk: bytes) -> "QaTelemetryRecord":
        if len(chunk) != RECORD_SIZE:
            raise ValueError(f"Expected {RECORD_SIZE} bytes, got {len(chunk)}")
        vals = RECORD_STRUCT.unpack(chunk)
        magic, version = vals[0], vals[1]
        if magic != TELEMETRY_MAGIC:
            raise ValueError(f"Invalid telemetry magic 0x{magic:08x}")
        if version != TELEMETRY_VERSION:
            raise ValueError(f"Unsupported telemetry version {version}")
        return cls(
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
        )

    def pack(self) -> bytes:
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
            0,
            0,
            0,
            0,
            0,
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


def mask_to_vehicle_input(mask: int) -> tuple[float, float, float]:
    """Convert QA_KEY_* bitmask into Native VehicleInput (throttle, brake, steering)."""
    throttle = 1.0 if (mask & KEY_BITS["up"]) else 0.0
    brake = 1.0 if (mask & KEY_BITS["down"]) else 0.0
    left = bool(mask & KEY_BITS["left"])
    right = bool(mask & KEY_BITS["right"])
    steering = 0.0 if left == right else (1.0 if left else -1.0)
    return throttle, brake, steering


def load_telemetry_bin(path: Path) -> list[QaTelemetryRecord]:
    data = path.read_bytes()
    if len(data) % RECORD_SIZE != 0:
        raise ValueError(
            f"Telemetry file {path} size {len(data)} is not a multiple of {RECORD_SIZE}"
        )
    records: list[QaTelemetryRecord] = []
    for offset in range(0, len(data), RECORD_SIZE):
        records.append(QaTelemetryRecord.unpack(data[offset : offset + RECORD_SIZE]))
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
    """Convert recorded Original sim records into an exact 120 Hz .mcrtrace script."""
    if not sim_records:
        return serialize_mcrtrace(0, [])
    step_count = len(sim_records)
    transitions: list[tuple[int, float, float, float]] = []
    resets: list[int] = []
    prev_input: tuple[float, float, float] | None = None
    for idx, rec in enumerate(sim_records):
        if rec.input_mask & KEY_BITS["r"]:
            resets.append(idx)
        cur = mask_to_vehicle_input(rec.input_mask)
        if prev_input is None or cur != prev_input:
            transitions.append((idx, cur[0], cur[1], cur[2]))
            prev_input = cur
    return serialize_mcrtrace(step_count, transitions, resets=resets)
