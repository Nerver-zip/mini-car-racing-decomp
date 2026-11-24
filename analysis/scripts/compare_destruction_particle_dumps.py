#!/usr/bin/env python3
"""Check sampled original type-0 destruction-particle state trajectories.

The input is the ignored qa-io directory emitted by SCENE_DUMP=1. This tool
validates capture integrity, object/type mapping, and the recovered integrator
between adjacent samples. It does not inspect or publish original art.
"""

from __future__ import annotations

import argparse
import math
import re
import struct
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path


RECORD_STRIDE = 0x2C
PARTICLE_ENTRY_STRIDE = 0x40
PARTICLE_BYTES = 0x38
RECORD_POOL_SIZE = 256
UPDATES_PER_SECOND = 120.0
GRAVITY = 1.5
PARTICLE_TYPES = set(range(7, 14))
# FUN_004106e0 uses these exact binary32 constants from the pinned executable
# (VA 0x45c5e4 and 0x45c5e8) before FUN_00451f30 truncates the x87 value.
ANGLE_UNITS_PER_RADIAN = 10430.3623046875
ANGLE_X_OFFSET = 1.5707963705062866
STATE_NAMES = (
    "x", "y", "z", "vx", "vy", "vz", "angle_x", "angle_y",
    "angle_z", "omega_x", "omega_y", "omega_z",
)


@dataclass(frozen=True)
class Particle:
    pointer: int
    particle_type: int
    object_index: int
    state: tuple[float, ...]


def f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def signed_word(value: int) -> int:
    return ((value + 0x8000) & 0xFFFF) - 0x8000


def parse_snapshot(
    objects_path: Path,
) -> tuple[int, int, dict[int, Particle], int, int]:
    text = objects_path.read_text(encoding="ascii", errors="strict")
    header = text.splitlines()[0]
    tick_match = re.search(r"\btick=(\d+)", header)
    count_match = re.search(r"\brecords=(\d+)", header)
    if not tick_match or not count_match:
        raise ValueError(f"{objects_path}: missing tick/records header fields")
    tick, record_count = int(tick_match.group(1)), int(count_match.group(1))
    if record_count > RECORD_POOL_SIZE:
        raise ValueError(f"{objects_path}: record count exceeds captured pool")

    object_indices = {
        int(pointer, 16): int(index)
        for index, pointer in re.findall(
            r"^obj(\d+) ptr=(0x[0-9a-fA-F]+)$", text, flags=re.MULTILINE
        )
    }
    records_path = objects_path.with_name(f"scene_records_{tick:06}.bin")
    particles_path = objects_path.with_name(f"scene_particles_{tick:06}.bin")
    nodes_path = objects_path.with_name(f"scene_nodes_{tick:06}.txt")
    records = records_path.read_bytes()
    particle_entries = particles_path.read_bytes()
    expected_records_size = RECORD_POOL_SIZE * RECORD_STRIDE
    expected_particles_size = RECORD_POOL_SIZE * PARTICLE_ENTRY_STRIDE
    if len(records) != expected_records_size:
        raise ValueError(f"{records_path}: expected {expected_records_size} bytes")
    if len(particle_entries) != expected_particles_size:
        raise ValueError(
            f"{particles_path}: expected {expected_particles_size} bytes"
        )

    found: dict[int, Particle] = {}
    type_counts: Counter[int] = Counter()
    angle_comparisons = 0
    for index in range(record_count):
        record_offset = index * RECORD_STRIDE
        if records[record_offset + 0x0E] == 0:
            continue
        source_pointer = struct.unpack_from("<I", records, record_offset)[0]
        object_pointer = struct.unpack_from("<I", records, record_offset + 0x14)[0]
        object_index = object_indices.get(object_pointer)
        entry_offset = index * PARTICLE_ENTRY_STRIDE
        entry = particle_entries[entry_offset:entry_offset + PARTICLE_ENTRY_STRIDE]
        dumped_index, dumped_pointer = struct.unpack_from("<II", entry)
        if dumped_index != index or dumped_pointer != source_pointer:
            raise ValueError(
                f"tick {tick}: sparse particle entry {index} does not match its record"
            )
        state_bytes = entry[8:8 + PARTICLE_BYTES]
        particle_type = struct.unpack_from("<I", state_bytes)[0]
        if particle_type not in PARTICLE_TYPES:
            continue
        if object_index != particle_type:
            raise ValueError(
                f"tick {tick}: type {particle_type} points at object {object_index}"
            )
        values = struct.unpack_from("<12f", state_bytes, 4)
        expected_angles = (
            signed_word(math.trunc((float(values[6]) - ANGLE_X_OFFSET) *
                                   ANGLE_UNITS_PER_RADIAN)),
            signed_word(math.trunc(float(values[7]) * ANGLE_UNITS_PER_RADIAN)),
            signed_word(math.trunc(float(values[8]) * ANGLE_UNITS_PER_RADIAN)),
        )
        record_angles = struct.unpack_from("<3h", records, record_offset + 0x18)
        if record_angles != expected_angles:
            raise ValueError(
                f"tick {tick} record {index}: angle words {record_angles} do not "
                f"match FUN_004106e0 conversion {expected_angles}"
            )
        angle_comparisons += 3
        found[source_pointer] = Particle(
            source_pointer, particle_type, object_index, values
        )
        type_counts[particle_type] += 1

    if not nodes_path.is_file():
        raise ValueError(f"{nodes_path}: missing sorted-node dump")
    node_particle_counts: Counter[int] = Counter()
    for line in nodes_path.read_text(encoding="ascii", errors="strict").splitlines():
        match = re.search(
            r"\blist=(\d+)\b.*?\btype=(\d+)\b.*?"
            r"\bobject_index=(\d+)\b",
            line,
        )
        if not match:
            continue
        list_index, record_type, object_index = map(int, match.groups())
        if list_index == 0 and record_type == 0 and object_index in PARTICLE_TYPES:
            node_particle_counts[object_index] += 1
    if node_particle_counts != type_counts:
        raise ValueError(
            f"tick {tick}: sorted type-0 particle nodes {dict(node_particle_counts)} "
            f"do not match submitted records {dict(type_counts)}"
        )
    return tick, record_count, found, sum(type_counts.values()), angle_comparisons


def integrate(state: tuple[float, ...], updates: int) -> tuple[float, ...]:
    x, y, z, vx, vy, vz, angle_x, angle_y, angle_z, omega_x, omega_y, omega_z = state
    for _ in range(updates):
        # FUN_00410620 stores the gravity-adjusted velocity before consuming
        # it in the Z position update. Each result is written back as float.
        vz = f32(vz - GRAVITY / UPDATES_PER_SECOND)
        x = f32(x + vx / UPDATES_PER_SECOND)
        y = f32(y + vy / UPDATES_PER_SECOND)
        z = f32(z + vz / UPDATES_PER_SECOND)
        angle_x = f32(angle_x + omega_x)
        angle_y = f32(angle_y + omega_y)
        angle_z = f32(angle_z + omega_z)
    return (x, y, z, vx, vy, vz, angle_x, angle_y, angle_z, omega_x, omega_y, omega_z)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qa_io", type=Path, help="ignored original run qa-io directory")
    parser.add_argument("--tolerance", type=float, default=1.0e-6)
    args = parser.parse_args()
    if args.tolerance < 0 or not math.isfinite(args.tolerance):
        parser.error("--tolerance must be a finite nonnegative number")
    paths = sorted(args.qa_io.glob("scene_objects_*.txt"))
    if not paths:
        parser.error(f"no scene_objects_*.txt files under {args.qa_io}")

    snapshots = [parse_snapshot(path) for path in paths]
    ticks = [snapshot[0] for snapshot in snapshots]
    if len(set(ticks)) != len(ticks):
        raise ValueError("duplicate simulation ticks in scene dumps")
    if ticks != sorted(ticks):
        raise ValueError("scene dump filenames are not in tick order")

    particles_by_pointer: dict[int, list[tuple[int, Particle]]] = {}
    type_totals: Counter[int] = Counter()
    max_errors = [0.0] * len(STATE_NAMES)
    comparisons = 0
    matched_tracks = 0
    for tick, record_count, particles, submitted, _ in snapshots:
        type_totals.update(p.particle_type for p in particles.values())
        for pointer, particle in particles.items():
            particles_by_pointer.setdefault(pointer, []).append((tick, particle))
    for pointer, track in particles_by_pointer.items():
        track.sort(key=lambda item: item[0])
        if len(track) < 2:
            continue
        matched_tracks += 1
        for (tick0, first), (tick1, second) in zip(track, track[1:]):
            if first.particle_type != second.particle_type:
                raise ValueError(f"particle {pointer:#x} changes type")
            predicted = integrate(first.state, tick1 - tick0)
            errors = [abs(actual - expected)
                      for actual, expected in zip(second.state, predicted)]
            for index, error in enumerate(errors):
                max_errors[index] = max(max_errors[index], error)
                comparisons += 1
            if max(errors, default=0.0) > args.tolerance:
                worst = max(range(len(errors)), key=errors.__getitem__)
                raise ValueError(
                    f"particle {pointer:#x}, ticks {tick0}->{tick1}: "
                    f"{STATE_NAMES[worst]} error {errors[worst]:.9g} exceeds "
                    f"{args.tolerance:.9g}"
                )

    active_ticks = [tick for tick, _, particles, _, _ in snapshots if particles]
    initial_active = next(
        (len(particles) for _, _, particles, _, _ in snapshots if particles), 0
    )
    if len(snapshots) < 30 or initial_active < 8 or matched_tracks < 8:
        raise ValueError(
            "sample is too small for a multi-particle trajectory check "
            f"(captures={len(snapshots)}, initial_active={initial_active}, "
            f"tracked_particles={matched_tracks})"
        )

    print(f"captures={len(snapshots)} ticks={ticks[0]}..{ticks[-1]}")
    print(
        f"particle_window={active_ticks[0]}..{active_ticks[-1]} "
        f"initial_active={initial_active} tracked_particles={matched_tracks} "
        f"particle_frame_samples={sum(len(particles) for _, _, particles, _, _ in snapshots)}"
    )
    print(f"particle_types={dict(sorted(type_totals.items()))}")
    print(f"state_value_comparisons={comparisons} tolerance={args.tolerance:g}")
    print(f"record_angle_word_comparisons={sum(s[4] for s in snapshots)}")
    print("max_abs_error=" + ", ".join(
        f"{name}={error:.9g}" for name, error in zip(STATE_NAMES, max_errors)
    ))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, struct.error) as exc:
        print(f"compare_destruction_particle_dumps: {exc}", file=sys.stderr)
        raise SystemExit(2)
