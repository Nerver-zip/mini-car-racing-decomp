#!/usr/bin/env python3
"""Audit saved original start poses against pinned DAT start slots.

This is an offline analysis of already-retained runtime JSON. It does not
launch Asphalt Duell or the native viewer. A positional match is only numeric
corroboration for that captured course and sample; it does not prove the
all-course player-slot rule.
"""
from __future__ import annotations

import argparse
from fractions import Fraction
import hashlib
import json
import math
import re
import struct
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[2]
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
DAT_ENTRY_COUNT = 425
COURSE_RESOURCE_COUNT = 35
DRIVER_ARRAY_OFFSET = 0x234B8
DRIVER_STRIDE = 3000
IMAGE_BASE = 0x400000
RESOURCE_TABLE_VA = 0x46C9C4
MODEL_COUNT = 8
VARIANT_COUNT = 13
MODEL_EXTENT_RE = re.compile(r"model_half_extent=(?P<value>[-+0-9.eE]+)")
NATIVE_RESOURCE_SLOT_RE = re.compile(r"model_resource=(?P<resource>\d+)\s+slot=(?P<slot>\d+)")
NATIVE_A1_MODEL_RESOURCES = {0: 266, 1: 279, 2: 253}


def observed_active_sample(capture: dict[str, Any]) -> dict[str, Any]:
    """Read the current capture schema or its prior local schema."""
    sample = capture.get("first_observed_active_sample")
    if sample is None:
        sample = capture.get("active_start")
    if not isinstance(sample, dict):
        raise ValueError("capture has no first-observed active sample")
    return sample


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def course_start_slots(archive: bytes, resource_id: int) -> list[dict[str, Any]]:
    if not 0 <= resource_id < DAT_ENTRY_COUNT:
        raise ValueError(f"invalid DAT resource id {resource_id}")
    offset, length = struct.unpack_from("<II", archive, resource_id * 8)
    if offset < DAT_ENTRY_COUNT * 8 or offset + length > len(archive):
        raise ValueError(f"resource {resource_id} has an invalid DAT extent")
    payload = archive[offset : offset + length]
    if len(payload) < 0x104:
        raise ValueError(f"resource {resource_id} is too short for a course header")
    words = struct.unpack_from("<8I", payload, 0)
    table_end = words[5] + words[6] * 4
    if table_end + 8 > len(payload) or table_end < 0xF8:
        raise ValueError(f"resource {resource_id} has an invalid pointer table")
    relative = struct.unpack_from("<i", payload, table_end + 4)[0]
    geometry_base = table_end - 0xF8 + relative
    if geometry_base < 0 or geometry_base + 0xE0 > len(payload):
        raise ValueError(f"resource {resource_id} has an invalid geometry base")

    result = []
    for slot in range(8):
        xyz = struct.unpack_from("<3f", payload, geometry_base + slot * 12)
        yaw = struct.unpack_from("<f", payload, geometry_base + 0xC0 + slot * 4)[0]
        result.append({"slot": slot, "xyz": list(xyz), "yaw": yaw})
    return result


def capture_slots(active: dict[str, Any]) -> list[dict[str, Any]]:
    raw = active.get("slots")
    if not isinstance(raw, list) or len(raw) != 8:
        raise ValueError("capture does not contain eight course start-slot records")
    slots = []
    for index, row in enumerate(raw):
        xyz = row.get("xyz")
        yaw = row.get("yaw")
        if row.get("slot", row.get("driver_index")) != index:
            raise ValueError("captured course start slots are not in index order")
        if not isinstance(xyz, list) or len(xyz) != 3 or yaw is None:
            raise ValueError(f"captured slot {index} is incomplete")
        slots.append({"slot": index, "xyz": xyz, "yaw": yaw})
    return slots


def matching_resources(
    archive: bytes, captured: list[dict[str, Any]]
) -> list[int]:
    matches = []
    for resource_id in range(COURSE_RESOURCE_COUNT):
        if course_start_slots(archive, resource_id) == captured:
            matches.append(resource_id)
    return matches


def wrap_angle(value: float) -> float:
    return math.atan2(math.sin(value), math.cos(value))


def candidate_predictions(
    slots: list[dict[str, Any]],
    position: list[float],
    heading: float,
    correction: float,
) -> list[dict[str, Any]]:
    predictions = []
    for item in slots:
        slot_heading = float(item["yaw"])
        corrected = [
            float(item["xyz"][0]) - correction * math.cos(slot_heading),
            float(item["xyz"][1]) - correction * math.sin(slot_heading),
            float(item["xyz"][2]),
        ]
        error = [corrected[i] - float(position[i]) for i in range(3)]
        predictions.append({
            "slot": item["slot"],
            "corrected_xyz": corrected,
            "position_error_xyz": error,
            "position_error_norm": math.sqrt(sum(component * component for component in error)),
            "yaw_error_rad": wrap_angle(slot_heading - heading),
        })
    return sorted(
        predictions,
        key=lambda item: (item["position_error_norm"], abs(item["yaw_error_rad"])),
    )


def native_candidate_corrections(report_path: Path) -> dict[int, float]:
    report = json.loads(report_path.read_text(encoding="utf-8"))
    reference = report.get("reference", {})
    if (reference.get("exe_sha256") != EXPECTED_EXE_SHA256
            or reference.get("dat_sha256") != EXPECTED_DAT_SHA256):
        raise ValueError("native A1 report does not match the pinned EXE and DAT")
    if report.get("scenario") != "A1/resource-0 idle tick-0; native slot 1, variant 0":
        raise ValueError("native A1 report is not the expected idle A1 scenario")
    corrections = {}
    for row in report.get("results", []):
        model_row = int(row.get("model_row", -1))
        expected_resource = NATIVE_A1_MODEL_RESOURCES.get(model_row)
        if expected_resource is None:
            raise ValueError(f"native A1 report contains unexpected model row {model_row}")
        if (row.get("native_vehicle_variant") != 0
                or row.get("native_model_resource") != expected_resource
                or row.get("native_slot") != 1
                or row.get("status") != "PASS"):
            raise ValueError(
                f"native A1 report row {model_row} is not the expected pinned "
                "variant-0, slot-1 candidate"
            )
        native_line = row.get("native_start_line", "")
        resource_slot = NATIVE_RESOURCE_SLOT_RE.search(native_line)
        match = MODEL_EXTENT_RE.search(native_line)
        if (not match or not resource_slot
                or int(resource_slot.group("resource")) != expected_resource
                or int(resource_slot.group("slot")) != 1
                or "course_resource=0" not in native_line):
            raise ValueError(
                f"native A1 report line does not match pinned A1 resource/slot "
                f"for model row {model_row}"
            )
        if model_row in corrections:
            raise ValueError(f"native A1 report repeats model row {model_row}")
        corrections[model_row] = float(match.group("value"))
    if set(corrections) != set(NATIVE_A1_MODEL_RESOURCES):
        raise ValueError("native A1 report does not contain all three expected model rows")
    return corrections


def binary_vehicle_resource_rows(executable: bytes) -> list[list[int]]:
    """Read the pinned PE resource table without trusting the native source map."""
    if len(executable) < 0x40 or executable[:2] != b"MZ":
        raise ValueError("pinned reference is not a PE image")
    pe_offset = struct.unpack_from("<I", executable, 0x3C)[0]
    if pe_offset + 24 > len(executable) or executable[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ValueError("pinned reference has no bounded PE header")
    machine, section_count = struct.unpack_from("<HH", executable, pe_offset + 4)
    optional_size = struct.unpack_from("<H", executable, pe_offset + 20)[0]
    optional_offset = pe_offset + 24
    if optional_offset + optional_size > len(executable):
        raise ValueError("pinned reference has a truncated optional header")
    if struct.unpack_from("<H", executable, optional_offset)[0] != 0x10B:
        raise ValueError("pinned reference is not PE32")
    image_base = struct.unpack_from("<I", executable, optional_offset + 28)[0]
    if machine != 0x14C or image_base != IMAGE_BASE:
        raise ValueError("pinned reference machine or image base changed")

    table_rva = RESOURCE_TABLE_VA - image_base
    section_table = optional_offset + optional_size
    matches = []
    for index in range(section_count):
        entry = section_table + index * 40
        if entry + 40 > len(executable):
            raise ValueError("pinned reference has a truncated section table")
        virtual_address = struct.unpack_from("<I", executable, entry + 12)[0]
        raw_size = struct.unpack_from("<I", executable, entry + 16)[0]
        raw_offset = struct.unpack_from("<I", executable, entry + 20)[0]
        table_size = MODEL_COUNT * VARIANT_COUNT * 4
        if (virtual_address <= table_rva
                and table_rva + table_size <= virtual_address + raw_size):
            file_offset = raw_offset + table_rva - virtual_address
            if file_offset + table_size <= len(executable):
                matches.append(file_offset)
    if len(matches) != 1:
        raise ValueError("pinned vehicle resource table does not map uniquely")
    words = struct.unpack_from(f"<{MODEL_COUNT * VARIANT_COUNT}I", executable, matches[0])
    return [
        list(words[row * VARIANT_COUNT:(row + 1) * VARIANT_COUNT])
        for row in range(MODEL_COUNT)
    ]


def _wrap_i32(value: int) -> int:
    value &= 0xFFFFFFFF
    return value - 0x100000000 if value >= 0x80000000 else value


def _trunc_division(value: int, divisor: int) -> int:
    return (1 if value >= 0 else -1) * (abs(value) // divisor)


def _float32(value: float | Fraction) -> float:
    return struct.unpack("<f", struct.pack("<f", float(value)))[0]


def model_start_half_extent(archive: bytes, resource_id: int) -> tuple[float, str, int]:
    """Reproduce the mode-1 vertex-bound path that supplies original +0x80c."""
    if not 0 <= resource_id < DAT_ENTRY_COUNT:
        raise ValueError(f"invalid vehicle DAT resource id {resource_id}")
    offset, length = struct.unpack_from("<II", archive, resource_id * 8)
    if offset < DAT_ENTRY_COUNT * 8 or offset + length > len(archive) or length < 40:
        raise ValueError(f"vehicle resource {resource_id} has an invalid DAT extent")
    payload = archive[offset:offset + length]
    if struct.unpack_from("<I", payload)[0] != 1:
        raise ValueError(f"vehicle resource {resource_id} is not a mode-1 mesh")

    vertex_count = struct.unpack_from("<I", payload, 36)[0]
    vertices_end = 40 + vertex_count * 12
    if vertex_count == 0 or vertices_end > len(payload):
        raise ValueError(f"vehicle resource {resource_id} has invalid vertices")

    first_header, second_header = struct.unpack_from("<ff", payload, 8)
    tenth = _float32(0.1)
    first_offset = int(
        Fraction.from_float(first_header) * Fraction.from_float(tenth) * 2560
        + Fraction(1, 2)
    )
    second_offset = int(
        Fraction.from_float(second_header) * Fraction.from_float(tenth) * 2560
        + Fraction(1, 2)
    )
    recenter = _wrap_i32(
        _trunc_division(_wrap_i32(first_offset + second_offset), 2)
        + _trunc_division(_wrap_i32(second_offset - first_offset), 3)
    )
    recentered_y = [
        _wrap_i32(struct.unpack_from("<i", payload, 44 + index * 12)[0] - recenter)
        for index in range(vertex_count)
    ]
    minimum_y, maximum_y = min(recentered_y), max(recentered_y)

    coordinate_scale = Fraction.from_float(_float32(0.000390625))
    minimum = _float32(Fraction(minimum_y) * coordinate_scale)
    maximum = _float32(Fraction(maximum_y) * coordinate_scale)
    scale = _float32(
        Fraction.from_float(_float32(17.6))
        / Fraction.from_float(_float32(25.6))
        * Fraction.from_float(_float32(0.88))
    )
    midpoint = _float32(
        (Fraction.from_float(maximum) + Fraction.from_float(minimum))
        / 2 * Fraction.from_float(scale)
    )
    half_extent = _float32(
        Fraction.from_float(scale) * Fraction.from_float(maximum)
        - Fraction.from_float(midpoint)
    )
    geometry_prefix_sha256 = hashlib.sha256(payload[:vertices_end]).hexdigest()
    return half_extent, geometry_prefix_sha256, vertex_count


def a1_variant_extent_envelope(
    archive: bytes,
    resource_rows: list[list[int]],
    model_row: int,
    position: list[float],
    heading: float,
    slots: list[dict[str, Any]],
) -> dict[str, Any]:
    variants = []
    slot_errors: dict[int, list[float]] = {slot: [] for slot in range(8)}
    for variant, resource_id in enumerate(resource_rows[model_row]):
        extent, geometry_sha256, vertex_count = model_start_half_extent(archive, resource_id)
        predictions = candidate_predictions(slots, position, heading, extent)
        by_slot = {item["slot"]: item for item in predictions}
        for slot in range(8):
            slot_errors[slot].append(by_slot[slot]["position_error_norm"])
        variants.append({
            "variant": variant,
            "resource_id": resource_id,
            "vertex_count": vertex_count,
            "geometry_prefix_sha256": geometry_sha256,
            "model_half_extent_80c": extent,
            "best_slot": predictions[0]["slot"],
            "best_slot_position_error_m": predictions[0]["position_error_norm"],
        })

    best_slots = sorted({item["best_slot"] for item in variants})
    return {
        "model_row": model_row,
        "original_vehicle_variant_recorded": False,
        "variant_count": len(variants),
        "variants": variants,
        "unique_geometry_prefix_sha256": sorted({
            item["geometry_prefix_sha256"] for item in variants
        }),
        "unique_model_half_extent_80c": sorted({
            item["model_half_extent_80c"] for item in variants
        }),
        "best_slot_candidates_across_variants": best_slots,
        "slot_position_error_range_m_across_variants": {
            str(slot): [min(errors), max(errors)]
            for slot, errors in slot_errors.items()
        },
        "interpretation": (
            "A1 numeric pose-to-slot comparison across all pinned variants for "
            "this model row; not proof of the original copied descriptor or an "
            "all-course player-slot rule"
        ),
    }


def read_a1_sample(path: Path, model_row: int) -> tuple[dict[str, Any], int, dict[str, Any]]:
    capture = json.loads(path.read_text(encoding="utf-8"))
    if capture.get("model_row") != model_row or capture.get("course") not in (None, 0):
        raise ValueError(f"{path.name} is not the expected A1/model-{model_row} trace")
    for index, sample in enumerate(capture.get("samples", [])):
        if sample.get("tick") == 0 and sample.get("pos_x") not in (None, 0):
            return capture, index, sample
    raise ValueError(f"{path.name} has no initialized A1 tick-0 sample")


def address_driver_index(capture: dict[str, Any]) -> int:
    coordinator = int(capture["coordinator_address"], 0)
    player_car = int(capture["player_car_address"], 0)
    relative = player_car - coordinator - DRIVER_ARRAY_OFFSET
    if relative < 0 or relative % DRIVER_STRIDE != 0:
        raise ValueError("saved player address does not resolve to a driver record")
    return relative // DRIVER_STRIDE


def direct_state_case(
    label: str,
    capture_path: Path,
    course_resource: int,
    model_row: int,
    sample_tick: int,
    position: list[float],
    heading: float,
    velocity: list[float],
    steering: float | None,
    throttle: float | None,
    driver_index: int,
    correction: float,
    correction_source: str,
    slots: list[dict[str, Any]],
    extra: dict[str, Any] | None = None,
) -> dict[str, Any]:
    predictions = candidate_predictions(slots, position, heading, correction)
    result = {
        "label": label,
        "capture": str(capture_path.relative_to(REPO)),
        "capture_sha256": sha256(capture_path),
        "course_resource": course_resource,
        "model_row": model_row,
        "original_vehicle_variant_recorded": False,
        "sample_tick": sample_tick,
        "driver_index": driver_index,
        "position_xyz": position,
        "heading_rad": heading,
        "velocity_xyz": velocity,
        "steering": steering,
        "throttle": throttle,
        "candidate_correction_80c": correction,
        "correction_source": correction_source,
        "best_slot_candidate": predictions[0],
        "next_slot_candidate": predictions[1],
        "interpretation": "numeric pose-to-slot match only; not an all-course player-slot rule",
    }
    if extra:
        result.update(extra)
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=REPO / "original/asphalt-duell/AsphaltDuell.exe")
    parser.add_argument("--dat", type=Path, default=REPO / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--raw-dir", type=Path, default=REPO / "analysis/raw")
    parser.add_argument(
        "--native-a1-report",
        type=Path,
        default=REPO / "analysis/raw/mcr10-start-grid/a1-native-start-slot1-20261114.json",
    )
    parser.add_argument("--output-json", type=Path)
    args = parser.parse_args()

    exe, dat, raw_dir = (path.resolve() for path in (args.exe, args.dat, args.raw_dir))
    if not exe.is_file() or sha256(exe) != EXPECTED_EXE_SHA256:
        parser.error("local AsphaltDuell.exe does not match the pinned reference hash")
    if not dat.is_file() or sha256(dat) != EXPECTED_DAT_SHA256:
        parser.error("local datfile.dat does not match the pinned reference hash")
    executable = exe.read_bytes()
    archive = dat.read_bytes()
    resource_rows = binary_vehicle_resource_rows(executable)
    corrections = native_candidate_corrections(args.native_a1_report.resolve())

    reports: list[dict[str, Any]] = []
    variant_envelopes: list[dict[str, Any]] = []
    for model_row, filename in (
        (0, "mcr10_telemetry_flash2_row0_micro.json"),
        (1, "mcr10_telemetry_comparison_row1_row1.json"),
        (2, "mcr10_telemetry_baseline_row2.json"),
    ):
        capture_path = raw_dir / filename
        capture, sample_index, sample = read_a1_sample(capture_path, model_row)
        driver_index = address_driver_index(capture)
        if driver_index != 0:
            raise ValueError(f"{filename}: expected the captured human driver0")
        position = [float(sample[f"pos_{axis}"]) for axis in "xyz"]
        velocity = [float(sample[f"vel_{axis}"]) for axis in "xyz"]
        slots = course_start_slots(archive, 0)
        reports.append(direct_state_case(
            label=f"A1/model-{model_row}",
            capture_path=capture_path,
            course_resource=0,
            model_row=model_row,
            sample_tick=int(sample["tick"]),
            position=position,
            heading=float(sample["heading_rad"]),
            velocity=velocity,
            steering=float(sample["steering_control"]),
            throttle=float(sample["throttle_control"]),
            driver_index=driver_index,
            correction=corrections[model_row],
            correction_source=(
                "native variant-0 --drive_start diagnostic; original variant "
                "unknown; see all-13-variant A1 envelope"
            ),
            slots=slots,
            extra={"sample_index": sample_index},
        ))
        variant_audit = a1_variant_extent_envelope(
            archive,
            resource_rows,
            model_row,
            position,
            float(sample["heading_rad"]),
            slots,
        )
        native_extent = corrections[model_row]
        computed_variant0_extent = variant_audit["variants"][0]["model_half_extent_80c"]
        native_extent_difference = abs(computed_variant0_extent - native_extent)
        if native_extent_difference > 5e-10:
            raise ValueError(
                f"model row {model_row} recomputed variant-0 extent differs from "
                "the retained native report by more than its printed precision"
            )
        variant_audit["native_variant0_reported_extent_80c"] = native_extent
        variant_audit["variant0_extent_difference_from_native_report_m"] = (
            native_extent_difference
        )
        variant_envelopes.append(variant_audit)

    a5_path = raw_dir / "mcr10-start-grid/mcr10-start-requested-course-05-actual-a5-model-2.json"
    a5 = json.loads(a5_path.read_text(encoding="utf-8"))
    a5_active = observed_active_sample(a5)
    a5_slots = capture_slots(a5_active)
    a5_matches = matching_resources(archive, a5_slots)
    if a5_matches != [4]:
        raise ValueError(f"A5 captured start-slot array matches resources {a5_matches}, expected [4]")
    a5_player = a5_active["player"]
    a5_driver = (
        int(a5_player["address"], 0)
        - int(a5_active["coordinator"], 0)
        - DRIVER_ARRAY_OFFSET
    ) // DRIVER_STRIDE
    reports.append(direct_state_case(
        label="A5/model-2",
        capture_path=a5_path,
        course_resource=4,
        model_row=int(a5["model_row"]),
        sample_tick=int(a5_active["tick"]),
        position=[float(value) for value in a5_player["xyz"]],
        heading=float(a5_player["yaw"]),
        velocity=[float(value) for value in a5_player["velocity_xyz"]],
        steering=float(a5_player["steering"]),
        throttle=float(a5_player["throttle"]),
        driver_index=a5_driver,
        correction=corrections[2],
        correction_source=(
            "native row-2/variant-0 candidate; original variant unknown; see "
            "A1 model-row-2 all-13-variant extent envelope"
        ),
        slots=course_start_slots(archive, 4),
        extra={"captured_slot_array_matches_dat_resources": a5_matches},
    ))

    c2_path = raw_dir / "mcr10-start-grid/c2-final-sidecar-20261113T211009Z/mcr10-start-course-11-model-2.json"
    c2 = json.loads(c2_path.read_text(encoding="utf-8"))
    c2_active = observed_active_sample(c2)
    c2_slots = capture_slots(c2_active)
    c2_matches = matching_resources(archive, c2_slots)
    if c2_matches != [11] or c2_active.get("selected_course_id") != 11:
        raise ValueError(f"C2 capture does not unambiguously match DAT resource 11: {c2_matches}")
    participants = c2_active.get("participants", [])
    if not participants or participants[0].get("driver_index") != 0:
        raise ValueError("C2 capture does not map participant 0 to driver0")
    c2_driver = next(
        item for item in c2_active["slots"] if item.get("driver_index") == 0
    )
    c2_state = c2_driver["direct_state"]
    c2_correction = float(c2_active["driver0_start_correction_80c"])
    reports.append(direct_state_case(
        label="C2/model-2",
        capture_path=c2_path,
        course_resource=11,
        model_row=int(c2["model_row"]),
        sample_tick=int(c2_active["tick"]),
        position=[float(value) for value in c2_state["xyz"]],
        heading=float(c2_state["yaw"]),
        velocity=[float(value) for value in c2_state["velocity_xyz"]],
        steering=float(c2_state["steering"]),
        throttle=float(c2_state["throttle"]),
        driver_index=0,
        correction=c2_correction,
        correction_source="original runtime +0x80c sampled at tick 5",
        slots=course_start_slots(archive, 11),
        extra={
            "captured_slot_array_matches_dat_resources": c2_matches,
            "participant_flags_raw_hex": c2_active.get("participant_flags_raw_hex"),
            "participant_map_raw_hex": c2_active.get("participant_map_raw_hex"),
            "coordinator_slot_map_337c_at_capture_tick": c2_active.get(
                "coordinator_slot_map_337c_at_sample",
                c2_active.get("descriptor_slot_indices")),
        },
    ))

    report = {
        "reference": {
            "exe_sha256": EXPECTED_EXE_SHA256,
            "dat_sha256": EXPECTED_DAT_SHA256,
        },
        "method": "match saved original driver poses to corrected DAT slots using the traced `position.xy -= +0x80c * (cos(yaw), sin(yaw))` transform; inspect all 13 pinned PE resource variants for each captured A1 model row",
        "scope": "three captured resources (0/A1, 4/A5, 11/C2), plus all 13 vehicle variants for the three A1 model rows; numeric pose correspondence only",
        "all_course_player_slot_rule": "UNVERIFIED",
        "wine_or_game_launched": False,
        "results": reports,
        "a1_model_variant_extent_envelopes": variant_envelopes,
    }
    serialized = json.dumps(report, indent=2) + "\n"
    if args.output_json:
        output = args.output_json.resolve()
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(serialized, encoding="utf-8")
    print(serialized, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
