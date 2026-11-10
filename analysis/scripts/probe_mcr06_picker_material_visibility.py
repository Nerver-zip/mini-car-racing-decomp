#!/usr/bin/env python3
"""Sample picker geometry, materials, visibility, and rendered output.

The runner performs its normal headless isolation smoke and canonical hash
checks. This process is its ancestor and reads only selected 32-bit process
memory with process_vm_readv. The report stores addresses, state, and hashes;
it never writes memory or saves the proprietary sample bytes.
"""

from __future__ import annotations

import argparse
import atexit
import ctypes
import hashlib
import json
import math
import os
import signal
import struct
import subprocess
import threading
import time
from collections import deque
from pathlib import Path

from PIL import Image


REPO = Path(__file__).resolve().parents[2]
RUN_ROOT = REPO / "analysis/raw/runtime-traces/mcr03/followup"
DAT_PATH = REPO / "extracted/asphalt-duell/datfile.dat"
CATALOG_PATH = REPO / "analysis/evidence/datfile-catalog.json"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
FIRST_DAT_IDS = (266, 279, 253, 292, 305, 344, 318, 331)
PICKER_CHILD_OFFSET = 0x5FC8
PICKER_ROW_OFFSET = 0x1820
PICKER_ANGLE_OFFSET = 0x1824
PREVIEW_ENTRIES_OFFSET = 0x1894
PREVIEW_ENTRY_STRIDE = 0x2E8
PREVIEW_FACE_TABLE_OFFSET = 0x3C
PREVIEW_VERTEX_TABLE_OFFSET = 0x40
PREVIEW_FACE_COUNT_OFFSET = 0x44
PREVIEW_VERTEX_COUNT_OFFSET = 0x48
PREVIEW_FACE_FLAGS_OFFSET = 0x4C
PREVIEW_TEXTURE_TABLE_OFFSET = 0x50
PREVIEW_OUTPUT_OFFSET = 0x14C
PREVIEW_SCREEN_ORIGIN_X_OFFSET = 0x144
PREVIEW_SCREEN_ORIGIN_Y_OFFSET = 0x148
PREVIEW_SURFACE_WIDTH_OFFSET = 0x150
PREVIEW_SURFACE_HEIGHT_OFFSET = 0x154
PREVIEW_CLIPPED_WIDTH_OFFSET = 0x158
PREVIEW_RENDER_MODE_OFFSET = 0x174
LIVE_VERTEX_RECORD_STRIDE = 0x1C
PREVIEW_ROW_RUNS_OFFSET = 0x29C
PREVIEW_VISIBILITY_MASK_OFFSET = 0x2A4
MODEL_TABLE_OFFSET = 0x16C8
MODEL_PRELOAD_ROW_OFFSET = 0x16CC
EXPECTED_SELECTORS = [8, 1, 2, 3, 4, 5, 6, 7]
EXPECTED_LABELS = (
    "Micro",
    "Kleinwagen",
    "Straßenkreuzer",
    "Kleinlaster",
    "Transporter",
    "Multi",
    "Meloreas",
    "Hengst",
)
PICKER_FIRST_ROW_CLICK_SECOND = 74
PICKER_ROW_STEP_SECONDS = 7
PICKER_CAPTURE_DELAY_AFTER_CLICK_SECONDS = 3
MAX_PICKER_SURFACE_BYTES = 128 * 1024
MAX_PICKER_DESTINATION_BYTES = 512 * 1024
PICKER_SURFACE_SAMPLE_RING_SIZE = 512
PICKER_SURFACE_SAMPLE_MAX_OFFSET_MS = 30.0
PICKER_SURFACE_POLL_INTERVAL_NS = 20_000_000


class IOVec(ctypes.Structure):
    _fields_ = [("iov_base", ctypes.c_void_p), ("iov_len", ctypes.c_size_t)]


LIBC = ctypes.CDLL(None, use_errno=True)
LIBC.process_vm_readv.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(IOVec),
    ctypes.c_ulong,
    ctypes.POINTER(IOVec),
    ctypes.c_ulong,
    ctypes.c_ulong,
]
LIBC.process_vm_readv.restype = ctypes.c_ssize_t


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_remote(pid: int, address: int, size: int) -> bytes | None:
    if size <= 0:
        return None
    buffer = ctypes.create_string_buffer(size)
    local = IOVec(ctypes.cast(buffer, ctypes.c_void_p), size)
    remote = IOVec(ctypes.c_void_p(address), size)
    ctypes.set_errno(0)
    read = LIBC.process_vm_readv(
        pid, ctypes.byref(local), 1, ctypes.byref(remote), 1, 0
    )
    return buffer.raw if read == size else None


def u16(data: bytes, offset: int = 0) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int = 0) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def s32(data: bytes, offset: int = 0) -> int:
    value = u32(data, offset)
    return value - (1 << 32) if value & 0x80000000 else value


def read_rgb_screenshot(
    screenshot_path: Path, timeout_seconds: float = 4.0
) -> Image.Image:
    """Wait for a stable, fully decodable capture before reading its pixels."""
    deadline = time.monotonic() + timeout_seconds
    previous_size = -1
    stable_observations = 0
    last_error: OSError | None = None
    while time.monotonic() < deadline:
        try:
            current_size = screenshot_path.stat().st_size
        except OSError as error:
            last_error = error
            current_size = 0
        if current_size >= 1000 and current_size == previous_size:
            stable_observations += 1
        else:
            stable_observations = 0
        previous_size = current_size
        if stable_observations >= 2:
            try:
                with Image.open(screenshot_path) as image_file:
                    image_file.load()
                    return image_file.convert("RGB")
            except OSError as error:
                last_error = error
        time.sleep(0.1)
    detail = f": {last_error}" if last_error else ""
    raise OSError(
        f"picker screenshot did not become a stable, decodable image{detail}"
    )


def summarize_picker_surface(
    pid: int,
    entry_data: bytes,
    screenshot_path: Path,
    surface_sample: dict[str, object] | None = None,
) -> dict[str, object]:
    """Compare the bounded mode-1 or mode-2 buffer with a picker frame."""
    from probe_mcr06_race_visibility import (
        summarize_mode1_surface,
        summarize_mode2_destination_surface,
        summarize_mode2_surface,
    )

    screenshot_mtime_ns = screenshot_path.stat().st_mtime_ns
    sample_started_ns = time.time_ns()
    screenshot = read_rgb_screenshot(screenshot_path)
    summarize_surface = {
        1: summarize_mode1_surface,
        2: summarize_mode2_surface,
    }.get(u32(entry_data, PREVIEW_RENDER_MODE_OFFSET))
    if summarize_surface is None:
        return {
            "status": "unsupported_renderer_mode",
            "renderer_mode": u32(entry_data, PREVIEW_RENDER_MODE_OFFSET),
            "screenshot_mtime_wall_clock_ns": screenshot_mtime_ns,
        }
    surface_bytes = None
    surface_pointer = u32(entry_data, PREVIEW_OUTPUT_OFFSET)
    surface_width = u32(entry_data, PREVIEW_SURFACE_WIDTH_OFFSET)
    surface_height = u32(entry_data, PREVIEW_SURFACE_HEIGHT_OFFSET)
    clipped_width = u32(entry_data, PREVIEW_CLIPPED_WIDTH_OFFSET)
    origin_x = s32(entry_data, PREVIEW_SCREEN_ORIGIN_X_OFFSET)
    origin_y = s32(entry_data, PREVIEW_SCREEN_ORIGIN_Y_OFFSET)
    renderer_mode = u32(entry_data, PREVIEW_RENDER_MODE_OFFSET)
    sample_offset_ms = None
    sample_selection = "direct_process_read"
    if surface_sample is not None:
        surface_bytes = surface_sample.get("surface_bytes")
        surface_pointer = int(surface_sample["surface_pointer"])
        surface_width = int(surface_sample["surface_width"])
        surface_height = int(surface_sample["surface_height"])
        clipped_width = int(surface_sample["clipped_width"])
        origin_x = int(surface_sample["origin_x"])
        origin_y = int(surface_sample["origin_y"])
        renderer_mode = int(surface_sample["renderer_mode"])
        sample_offset_ms = round(
            (
                int(surface_sample["sampled_wall_clock_ns"])
                - screenshot_mtime_ns
            )
            / 1_000_000,
            3,
        )
        sample_selection = "nearest_stable_runtime_sample"
    destination_comparison = None
    destination_bytes = (
        surface_sample.get("destination_bytes") if surface_sample else None
    )
    destination_stable = bool(
        surface_sample
        and surface_sample.get("destination_stable_on_immediate_repeat")
    )
    if renderer_mode == 2:
        if surface_sample and destination_stable and destination_bytes is not None:
            destination_comparison = summarize_mode2_destination_surface(
                destination_bytes,
                int(surface_sample["destination_pointer"]),
                int(surface_sample["destination_pitch_pixels"]),
                clipped_width,
                surface_height,
                screenshot,
                destination_origin_x=int(
                    surface_sample["destination_origin_x"]
                ),
                destination_origin_y=int(
                    surface_sample["destination_origin_y"]
                ),
                source_surface_bytes=surface_bytes,
                source_surface_width=surface_width,
            )
        elif surface_sample:
            destination_comparison = {
                "status": "locked_destination_unreadable_or_unstable",
                "destination_pointer": hex(
                    int(surface_sample["destination_pointer"])
                ),
                "destination_pitch_pixels": int(
                    surface_sample["destination_pitch_pixels"]
                ),
                "stable_on_immediate_repeat": destination_stable,
            }
        result = summarize_mode2_surface(
            pid,
            surface_pointer,
            surface_width,
            surface_height,
            clipped_width,
            origin_x,
            origin_y,
            renderer_mode,
            screenshot,
            surface_bytes,
            search_for_alignment=destination_comparison is None,
        )
    else:
        result = summarize_mode1_surface(
            pid,
            surface_pointer,
            surface_width,
            surface_height,
            clipped_width,
            origin_x,
            origin_y,
            renderer_mode,
            screenshot,
            surface_bytes,
        )
    sample_finished_ns = time.time_ns()
    sample_midpoint_ns = (sample_started_ns + sample_finished_ns) // 2
    return {
        **result,
        "screenshot_mtime_wall_clock_ns": screenshot_mtime_ns,
        "surface_read_started_wall_clock_ns": sample_started_ns,
        "surface_read_finished_wall_clock_ns": sample_finished_ns,
        "surface_sample_selection": sample_selection,
        "runtime_surface_sample_offset_from_screenshot_mtime_ms": sample_offset_ms,
        "locked_destination_comparison": destination_comparison,
        "surface_read_midpoint_minus_screenshot_mtime_ms": round(
            (sample_midpoint_ns - screenshot_mtime_ns) / 1_000_000,
            3,
        ),
    }


def parse_model_texture_samples(
    dat: bytes, catalog: dict, model_index: int
) -> dict[int, list[bytes]]:
    first_resource_id = FIRST_DAT_IDS[model_index]
    extents = {
        int(entry["id"]): (int(entry["offset"]), int(entry["length"]))
        for entry in catalog["entries"]
    }
    variants: dict[int, list[bytes]] = {}
    for resource_id in range(first_resource_id, first_resource_id + 13):
        offset, length = extents[resource_id]
        payload = dat[offset : offset + length]
        if u32(payload) != 1:
            raise ValueError(f"DAT {resource_id} is not a mode-1 vehicle mesh")
        vertex_count = u32(payload, 36)
        face_count_offset = 40 + vertex_count * 12
        face_count = u32(payload, face_count_offset)
        cursor = face_count_offset + 4 + face_count * 32
        palette_count = u32(payload, cursor)
        cursor += 4 + palette_count * 4
        texture_count = u32(payload, cursor)
        cursor += 4
        samples = []
        for _ in range(texture_count):
            width, height, _opaque = struct.unpack_from("<III", payload, cursor)
            cursor += 12
            sample_size = width * height
            samples.append(payload[cursor : cursor + sample_size])
            cursor += sample_size
        if not samples:
            raise ValueError(f"DAT {resource_id} has no decoded texture samples")
        variants[resource_id] = samples
    expected_count = len(variants[first_resource_id + 8])
    if any(len(samples) != expected_count for samples in variants.values()):
        raise ValueError(
            f"model row {model_index} variants do not share the variant-8 texture count"
        )
    return variants


def parse_model_face_metadata(
    dat: bytes, catalog: dict, model_index: int, variant_index: int = 8
) -> dict:
    """Read source face texture selectors and trailing per-face group bytes."""
    first_resource_id = FIRST_DAT_IDS[model_index]
    resource_id = first_resource_id + variant_index
    extents = {
        int(entry["id"]): (int(entry["offset"]), int(entry["length"]))
        for entry in catalog["entries"]
    }
    offset, length = extents[resource_id]
    payload = dat[offset : offset + length]
    if len(payload) != length:
        raise ValueError(f"DAT {resource_id} has a truncated catalog extent")
    if len(payload) < 44 or u32(payload) != 1:
        raise ValueError(f"DAT {resource_id} is not a complete mode-1 vehicle mesh")

    vertex_count = u32(payload, 36)
    face_count_offset = 40 + vertex_count * 12
    if face_count_offset + 4 > len(payload):
        raise ValueError(f"DAT {resource_id} has a truncated vertex table")
    face_count = u32(payload, face_count_offset)
    face_start = face_count_offset + 4
    face_end = face_start + face_count * 32
    if face_end > len(payload):
        raise ValueError(f"DAT {resource_id} has a truncated face table")
    texture_selectors = bytes(
        payload[face_start + face_index * 32 + 28]
        for face_index in range(face_count)
    )

    cursor = face_end
    if cursor + 4 > len(payload):
        raise ValueError(f"DAT {resource_id} has no palette count")
    palette_count = u32(payload, cursor)
    cursor += 4 + palette_count * 4
    if cursor + 4 > len(payload):
        raise ValueError(f"DAT {resource_id} has no texture count")
    texture_count = u32(payload, cursor)
    cursor += 4
    for _ in range(texture_count):
        if cursor + 12 > len(payload):
            raise ValueError(f"DAT {resource_id} has a truncated texture header")
        width, height, _opaque = struct.unpack_from("<III", payload, cursor)
        cursor += 12
        sample_size = width * height
        if cursor + sample_size > len(payload):
            raise ValueError(f"DAT {resource_id} has truncated texture samples")
        cursor += sample_size

    component_groups = payload[cursor:]
    if len(component_groups) != face_count:
        raise ValueError(
            f"DAT {resource_id} has {len(component_groups)} trailing per-face bytes; "
            f"expected {face_count}"
        )
    return {
        "resource_id": resource_id,
        "face_count": face_count,
        "texture_selectors": texture_selectors,
        "component_groups": component_groups,
    }


def parse_model_source_vertices(
    dat: bytes, catalog: dict, model_index: int, variant_index: int = 8
) -> dict:
    """Read the bounded mode-1 source XYZ table without retaining other fields."""
    if not 0 <= model_index < len(FIRST_DAT_IDS):
        raise ValueError("model row is outside the pinned eight-row table")
    if not 0 <= variant_index < 13:
        raise ValueError("variant index is outside the pinned 13-entry row")
    resource_id = FIRST_DAT_IDS[model_index] + variant_index
    extents = {
        int(entry["id"]): (int(entry["offset"]), int(entry["length"]))
        for entry in catalog["entries"]
    }
    try:
        offset, length = extents[resource_id]
    except KeyError as error:
        raise ValueError(f"DAT {resource_id} is absent from the catalog") from error
    if length > 8 * 1024 * 1024 or offset < 0 or length < 40:
        raise ValueError(f"DAT {resource_id} extent is outside the bounded mesh limits")
    payload = dat[offset : offset + length]
    if len(payload) != length or u32(payload) != 1:
        raise ValueError(f"DAT {resource_id} is not a complete mode-1 vehicle mesh")
    vertex_count = u32(payload, 36)
    if vertex_count <= 0 or vertex_count > 65536:
        raise ValueError(f"DAT {resource_id} source vertex count is outside bounds")
    vertex_end = 40 + vertex_count * 12
    if vertex_end + 4 > len(payload):
        raise ValueError(f"DAT {resource_id} source vertex table is truncated")
    return {
        "resource_id": resource_id,
        "vertex_count": vertex_count,
        "source_xyz_records": payload[40:vertex_end],
    }


def compare_source_vertices_to_live_buffer(
    source_vertices: dict,
    live_vertex_records: bytes,
    live_vertex_count: int,
    record_stride: int = LIVE_VERTEX_RECORD_STRIDE,
    search_all_windows: bool = False,
) -> dict:
    """Compare source XYZ with live records and omit sampled bytes."""
    source_count = source_vertices["vertex_count"]
    source_xyz = source_vertices["source_xyz_records"]
    if source_count <= 0 or source_count > live_vertex_count:
        raise ValueError("source vertex count is outside the live vertex table")
    if record_stride < 12 or record_stride > 256:
        raise ValueError("live vertex record stride cannot contain source XYZ")
    if live_vertex_count <= 0 or live_vertex_count > 65536:
        raise ValueError("live vertex count is outside bounds")
    if len(source_xyz) != source_count * 12:
        raise ValueError("source XYZ buffer length disagrees with its count")
    expected_live_bytes = live_vertex_count * record_stride
    if expected_live_bytes > 16 * 1024 * 1024 or len(live_vertex_records) != expected_live_bytes:
        raise ValueError(
            "live vertex record buffer length disagrees with bounded count and stride"
        )

    live_xyz = bytearray(source_count * 12)
    mismatches = []
    axis_match_counts = [0, 0, 0]
    prefix_deltas = [None, None, None]
    prefix_delta_consistent = [True, True, True]
    for index in range(source_count):
        source_start = index * 12
        live_start = index * record_stride
        record_xyz = live_vertex_records[live_start : live_start + 12]
        live_xyz[source_start : source_start + 12] = record_xyz
        if source_xyz[source_start : source_start + 12] != record_xyz:
            mismatches.append(index)
        source_point = struct.unpack_from("<iii", source_xyz, source_start)
        live_point = struct.unpack_from("<iii", record_xyz)
        for axis in range(3):
            axis_match_counts[axis] += source_point[axis] == live_point[axis]
            delta = source_point[axis] - live_point[axis]
            if prefix_deltas[axis] is None:
                prefix_deltas[axis] = delta
            elif prefix_deltas[axis] != delta:
                prefix_delta_consistent[axis] = False
    exact_match = not mismatches
    comparison = {
        "status": "exact_match" if exact_match else "mismatch",
        "source_resource_id": source_vertices["resource_id"],
        "source_vertex_count": source_count,
        "compared_prefix_vertex_count": source_count,
        "live_vertex_count": live_vertex_count,
        "live_vertex_record_stride_bytes": record_stride,
        "source_xyz_prefix_exact_match": exact_match,
        "source_xyz_mismatch_count": len(mismatches),
        "source_xyz_first_mismatch_indices": mismatches[:16],
        "source_xyz_axis_exact_match_counts": {
            "x": axis_match_counts[0],
            "y": axis_match_counts[1],
            "z": axis_match_counts[2],
        },
        "source_xyz_prefix_constant_delta_axes": {
            "x": prefix_delta_consistent[0],
            "y": prefix_delta_consistent[1],
            "z": prefix_delta_consistent[2],
        },
        "source_xyz_prefix_translation_equivalent": all(prefix_delta_consistent),
        "source_xyz_sha256": sha256(source_xyz),
        "live_xyz_prefix_sha256": sha256(bytes(live_xyz)),
        "additional_live_vertex_count": live_vertex_count - source_count,
    }
    if search_all_windows:
        candidate_count = live_vertex_count - source_count + 1
        operation_count = candidate_count * source_count
        if operation_count > 8_000_000:
            comparison["source_xyz_window_search"] = {
                "status": "candidate_limit_exceeded",
                "candidate_start_count": candidate_count,
                "coordinate_comparisons": operation_count,
                "comparison_limit": 8_000_000,
            }
            comparison["source_xyz_affine_window_search"] = {
                "status": "candidate_limit_exceeded",
                "candidate_start_count": candidate_count,
                "coordinate_comparisons": operation_count,
                "comparison_limit": 8_000_000,
            }
            comparison["source_xyz_translation_window_search"] = {
                "status": "candidate_limit_exceeded",
                "candidate_start_count": candidate_count,
                "coordinate_comparisons": operation_count,
                "comparison_limit": 8_000_000,
            }
        else:
            match_counts = []
            translation_starts = []
            for start in range(candidate_count):
                first_source = struct.unpack_from("<iii", source_xyz, 0)
                first_live = struct.unpack_from(
                    "<iii", live_vertex_records, start * record_stride
                )
                expected_deltas = tuple(
                    first_source[axis] - first_live[axis] for axis in range(3)
                )
                translation_match = True
                matched = sum(
                    source_xyz[index * 12 : index * 12 + 12]
                    == live_vertex_records[
                        (start + index) * record_stride :
                        (start + index) * record_stride + 12
                    ]
                    for index in range(source_count)
                )
                for index in range(1, source_count):
                    source_point = struct.unpack_from("<iii", source_xyz, index * 12)
                    live_point = struct.unpack_from(
                        "<iii", live_vertex_records,
                        (start + index) * record_stride,
                    )
                    if any(
                        source_point[axis] - live_point[axis] != expected_deltas[axis]
                        for axis in range(3)
                    ):
                        translation_match = False
                        break
                if translation_match:
                    translation_starts.append(start)
                match_counts.append(matched)
            best_match_count = max(match_counts)
            best_start_indices = [
                index for index, count in enumerate(match_counts)
                if count == best_match_count
            ]
            exact_start_indices = [
                index for index, count in enumerate(match_counts)
                if count == source_count
            ]
            comparison["source_xyz_window_search"] = {
                "status": "exact_window_found" if exact_start_indices else "no_exact_window",
                "candidate_start_count": candidate_count,
                "best_start_index": best_start_indices[0],
                "best_start_index_count": len(best_start_indices),
                "best_match_count": best_match_count,
                "best_mismatch_count": source_count - best_match_count,
                "exact_start_indices": exact_start_indices[:16],
                "exact_start_index_count": len(exact_start_indices),
                "exact_start_indices_truncated": len(exact_start_indices) > 16,
            }
            comparison["source_xyz_translation_window_search"] = {
                "status": "exact_translation_window_found" if translation_starts else "no_exact_translation_window",
                "candidate_start_count": candidate_count,
                "matching_start_indices": translation_starts[:16],
                "matching_start_index_count": len(translation_starts),
                "matching_start_indices_truncated": len(translation_starts) > 16,
            }
            comparison["source_xyz_affine_window_search"] = (
                search_affine_xyz_windows(
                    source_xyz,
                    live_vertex_records,
                    source_count,
                    live_vertex_count,
                    record_stride,
                )
            )
    return comparison


def solve_linear_3x3(matrix: list[list[float]], values: list[float]) -> list[float] | None:
    """Solve a small dense system with pivoting; return None for a singular set."""
    augmented = [row[:] + [values[index]] for index, row in enumerate(matrix)]
    for column in range(3):
        pivot = max(range(column, 3), key=lambda row: abs(augmented[row][column]))
        if abs(augmented[pivot][column]) < 1e-12:
            return None
        augmented[column], augmented[pivot] = augmented[pivot], augmented[column]
        divisor = augmented[column][column]
        for index in range(column, 4):
            augmented[column][index] /= divisor
        for row in range(3):
            if row == column:
                continue
            factor = augmented[row][column]
            for index in range(column, 4):
                augmented[row][index] -= factor * augmented[column][index]
    return [augmented[row][3] for row in range(3)]


def search_affine_xyz_windows(
    source_xyz: bytes,
    live_vertex_records: bytes,
    source_count: int,
    live_vertex_count: int,
    record_stride: int,
) -> dict[str, object]:
    """Find the contiguous live block best explained by a 3D affine transform."""
    source = [
        struct.unpack_from("<iii", source_xyz, index * 12)
        for index in range(source_count)
    ]
    means = [sum(point[axis] for point in source) / source_count for axis in range(3)]
    centered_source = [
        tuple(point[axis] - means[axis] for axis in range(3)) for point in source
    ]
    covariance = [
        [
            sum(point[row] * point[column] for point in centered_source)
            for column in range(3)
        ]
        for row in range(3)
    ]

    best: tuple[float, int, float, int, list[list[float]], list[float]] | None = None
    affine_match_starts = []
    candidate_count = live_vertex_count - source_count + 1
    for start in range(candidate_count):
        target = [
            struct.unpack_from("<iii", live_vertex_records, (start + index) * record_stride)
            for index in range(source_count)
        ]
        target_means = [
            sum(point[axis] for point in target) / source_count for axis in range(3)
        ]
        coefficients: list[list[float]] = []
        singular = False
        for target_axis in range(3):
            cross = [
                sum(
                    centered_source[index][source_axis]
                    * (target[index][target_axis] - target_means[target_axis])
                    for index in range(source_count)
                )
                for source_axis in range(3)
            ]
            solution = solve_linear_3x3(covariance, cross)
            if solution is None:
                singular = True
                break
            coefficients.append(solution)
        if singular:
            continue

        squared_error = 0.0
        max_abs_error = 0.0
        vertices_within_one_unit = 0
        for index, source_point in enumerate(centered_source):
            errors = []
            for target_axis in range(3):
                predicted = target_means[target_axis] + sum(
                    source_point[source_axis] * coefficients[target_axis][source_axis]
                    for source_axis in range(3)
                )
                error = predicted - target[index][target_axis]
                errors.append(error)
                squared_error += error * error
                max_abs_error = max(max_abs_error, abs(error))
            vertices_within_one_unit += max(abs(error) for error in errors) <= 1.0
        translation = [
            target_means[target_axis]
            - sum(coefficients[target_axis][axis] * means[axis] for axis in range(3))
            for target_axis in range(3)
        ]
        if vertices_within_one_unit == source_count:
            affine_match_starts.append(start)
        if best is None or squared_error < best[0]:
            best = (
                squared_error,
                start,
                max_abs_error,
                vertices_within_one_unit,
                coefficients,
                translation,
            )

    if best is None:
        return {
            "status": "rank_deficient_source_geometry",
            "candidate_start_count": candidate_count,
            "source_vertex_count": source_count,
        }
    squared_error, start, max_error, within_one, coefficients, translation = best
    return {
        "status": "affine_match_within_one_unit" if within_one == source_count else "affine_residual",
        "model": "centered_3d_affine_least_squares",
        "candidate_start_count": candidate_count,
        "best_start_index": start,
        "affine_match_start_indices": affine_match_starts[:16],
        "affine_match_start_index_count": len(affine_match_starts),
        "affine_match_start_indices_truncated": len(affine_match_starts) > 16,
        "source_vertex_count": source_count,
        "rms_coordinate_error": math.sqrt(squared_error / (source_count * 3)),
        "max_abs_coordinate_error": max_error,
        "vertices_with_max_axis_error_at_most_one": within_one,
        "linear_transform_target_axis_by_source_axis": [
            [round(value, 6) for value in row] for row in coefficients
        ],
        "translation_target_xyz": [round(value, 3) for value in translation],
    }


def compare_face_metadata_buffers(
    source_metadata: dict,
    live_face_records: bytes,
    live_component_groups: bytes,
    live_face_count: int,
    record_stride: int,
) -> dict:
    """Compare source metadata with the corresponding live-array prefixes.

    Only lengths, hashes, equality results, and bounded mismatch indices leave
    this function. The sampled game memory bytes are never serialized.
    """
    source_face_count = source_metadata["face_count"]
    source_selectors = source_metadata["texture_selectors"]
    source_groups = source_metadata["component_groups"]
    if source_face_count <= 0 or source_face_count > live_face_count:
        raise ValueError("source face count is outside the live face table")
    if record_stride <= 0x2C or record_stride > 256:
        raise ValueError("live face record stride cannot contain the selector byte")
    if len(live_face_records) != live_face_count * record_stride:
        raise ValueError("live face record buffer length disagrees with its count and stride")
    if len(live_component_groups) != live_face_count:
        raise ValueError("live component-group buffer length disagrees with its face count")
    if len(source_selectors) != source_face_count or len(source_groups) != source_face_count:
        raise ValueError("source face metadata lengths disagree with the source face count")

    live_selectors = bytes(
        live_face_records[face_index * record_stride + 0x2C]
        for face_index in range(source_face_count)
    )
    live_groups = live_component_groups[:source_face_count]

    def mismatches(left: bytes, right: bytes) -> list[int]:
        return [index for index, (a, b) in enumerate(zip(left, right)) if a != b]

    selector_mismatches = mismatches(source_selectors, live_selectors)
    group_mismatches = mismatches(source_groups, live_groups)
    selectors_match = not selector_mismatches
    groups_match = not group_mismatches
    return {
        "status": "exact_match" if selectors_match and groups_match else "mismatch",
        "source_resource_id": source_metadata["resource_id"],
        "source_face_count": source_face_count,
        "compared_prefix_face_count": source_face_count,
        "live_face_count": live_face_count,
        "live_face_record_stride_bytes": record_stride,
        "texture_selector_prefix_exact_match": selectors_match,
        "component_group_prefix_exact_match": groups_match,
        "texture_selector_mismatch_count": len(selector_mismatches),
        "component_group_mismatch_count": len(group_mismatches),
        "texture_selector_first_mismatch_indices": selector_mismatches[:16],
        "component_group_first_mismatch_indices": group_mismatches[:16],
        "source_texture_selector_sha256": sha256(source_selectors),
        "live_texture_selector_prefix_sha256": sha256(live_selectors),
        "source_component_group_sha256": sha256(source_groups),
        "live_component_group_prefix_sha256": sha256(live_groups),
    }


def process_tree(root_pid: int) -> tuple[set[int], dict[int, str]]:
    parents: dict[int, int] = {}
    names: dict[int, str] = {}
    for entry in os.scandir("/proc"):
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        try:
            stat = Path("/proc", entry.name, "stat").read_text()
            tail = stat[stat.rfind(")") + 2 :].split()
            parents[pid] = int(tail[1])
            names[pid] = stat[stat.find("(") + 1 : stat.rfind(")")]
        except (OSError, ValueError, IndexError):
            continue
    children: dict[int, list[int]] = {}
    for pid, parent in parents.items():
        children.setdefault(parent, []).append(pid)
    descendants = {root_pid}
    pending = [root_pid]
    while pending:
        parent = pending.pop()
        for child in children.get(parent, []):
            if child not in descendants:
                descendants.add(child)
                pending.append(child)
    return descendants, names


def game_processes(root_pid: int) -> list[tuple[int, str]]:
    descendants, names = process_tree(root_pid)
    return [
        (pid, name)
        for pid, name in names.items()
        if pid in descendants and name.startswith("AsphaltDuell")
    ]


def sample_picker_row_and_angle(
    pid: int,
    child: int,
    stop: threading.Event,
    samples: list[dict[str, int]],
    surface_samples: deque[dict[str, object]],
    surface_samples_lock: threading.Lock,
) -> None:
    """Poll row, angle, and bounded stable render surfaces near 100 Hz."""
    next_surface_sample_ns = 0
    while not stop.is_set():
        started_ns = time.time_ns()
        state = read_remote(pid, child + PICKER_ROW_OFFSET, 8)
        if state is not None:
            selected_row, angle = struct.unpack("<II", state)
            row_angle_midpoint_ns = time.time_ns()
            samples.append(
                {
                    "selected_row": selected_row,
                    "angle_raw_unsigned_degrees": angle,
                    "sampled_wall_clock_ns": row_angle_midpoint_ns,
                }
            )
            now_ns = time.monotonic_ns()
            if (
                now_ns >= next_surface_sample_ns
                and 0 <= selected_row < len(EXPECTED_LABELS)
            ):
                next_surface_sample_ns = (
                    now_ns + PICKER_SURFACE_POLL_INTERVAL_NS
                )
                entry_address = (
                    child
                    + PREVIEW_ENTRIES_OFFSET
                    + selected_row * PREVIEW_ENTRY_STRIDE
                )
                entry_data = read_remote(pid, entry_address, PREVIEW_ENTRY_STRIDE)
                if entry_data is not None:
                    surface_pointer = u32(entry_data, PREVIEW_OUTPUT_OFFSET)
                    surface_width = u32(entry_data, PREVIEW_SURFACE_WIDTH_OFFSET)
                    surface_height = u32(entry_data, PREVIEW_SURFACE_HEIGHT_OFFSET)
                    clipped_width = u32(entry_data, PREVIEW_CLIPPED_WIDTH_OFFSET)
                    renderer_mode = u32(entry_data, PREVIEW_RENDER_MODE_OFFSET)
                    byte_count = surface_width * surface_height * 2
                    destination_pointer = u32(entry_data, 0)
                    destination_pitch_pixels = u32(entry_data, 0x14)
                    destination_origin_x = s32(
                        entry_data, PREVIEW_SCREEN_ORIGIN_X_OFFSET
                    )
                    destination_origin_y = s32(
                        entry_data, PREVIEW_SCREEN_ORIGIN_Y_OFFSET
                    )
                    destination_width = clipped_width // 2
                    destination_height = surface_height // 2
                    destination_byte_count = (
                        (
                            (
                                destination_origin_y
                                + destination_height
                                - 1
                            )
                            * destination_pitch_pixels
                            + destination_origin_x
                            + destination_width
                        )
                        * 2
                        if destination_height > 0
                        and destination_origin_x >= 0
                        and destination_origin_y >= 0
                        else 0
                    )
                    layout_valid = (
                        0x10000 <= surface_pointer < 0x4000000
                        and surface_pointer % 4 == 0
                        and surface_width > 0
                        and surface_height > 0
                        and byte_count <= MAX_PICKER_SURFACE_BYTES
                        and renderer_mode in (1, 2)
                    )
                    if layout_valid:
                        surface_started_ns = time.time_ns()
                        surface_bytes = read_remote(
                            pid, surface_pointer, byte_count
                        )
                        repeat_bytes = (
                            read_remote(pid, surface_pointer, byte_count)
                            if surface_bytes is not None
                            else None
                        )
                        destination_layout_valid = (
                            0x10000 <= destination_pointer < 0x4000000
                            and destination_pointer % 4 == 0
                            and renderer_mode == 2
                            and destination_width > 0
                            and destination_height > 0
                            and destination_origin_x + destination_width
                            <= destination_pitch_pixels
                            and destination_pitch_pixels <= 4096
                            and destination_origin_x >= 0
                            and destination_origin_y >= 0
                            and destination_byte_count
                            <= MAX_PICKER_DESTINATION_BYTES
                        )
                        destination_bytes = (
                            read_remote(
                                pid, destination_pointer, destination_byte_count
                            )
                            if destination_layout_valid
                            else None
                        )
                        destination_repeat_bytes = (
                            read_remote(
                                pid, destination_pointer, destination_byte_count
                            )
                            if destination_bytes is not None
                            else None
                        )
                        surface_finished_ns = time.time_ns()
                        stable = surface_bytes is not None and surface_bytes == repeat_bytes
                        destination_stable = (
                            destination_bytes is not None
                            and destination_bytes == destination_repeat_bytes
                        )
                        with surface_samples_lock:
                            surface_samples.append(
                                {
                                    "pid": pid,
                                    "selected_row": selected_row,
                                    "angle_raw_unsigned_degrees": angle,
                                    "renderer_mode": renderer_mode,
                                    "surface_pointer": surface_pointer,
                                    "surface_width": surface_width,
                                    "surface_height": surface_height,
                                    "clipped_width": clipped_width,
                                    "origin_x": destination_origin_x,
                                    "origin_y": destination_origin_y,
                                    "destination_pointer": destination_pointer,
                                    "destination_pitch_pixels": destination_pitch_pixels,
                                    "destination_origin_x": destination_origin_x,
                                    "destination_origin_y": destination_origin_y,
                                    "destination_byte_count": destination_byte_count,
                                    "sampled_wall_clock_ns": (
                                        surface_started_ns + surface_finished_ns
                                    )
                                    // 2,
                                    "surface_read_duration_ms": round(
                                        (surface_finished_ns - surface_started_ns)
                                        / 1_000_000,
                                        3,
                                    ),
                                    "stable_on_immediate_repeat": stable,
                                    "destination_stable_on_immediate_repeat": (
                                        destination_stable
                                    ),
                                    "surface_sha256": (
                                        sha256(surface_bytes)
                                        if stable and surface_bytes is not None
                                        else None
                                    ),
                                    # Keep bytes only in this bounded in-memory ring.
                                    "surface_bytes": surface_bytes if stable else None,
                                    "destination_sha256": (
                                        sha256(destination_bytes)
                                        if destination_stable
                                        else None
                                    ),
                                    "destination_bytes": (
                                        destination_bytes if destination_stable else None
                                    ),
                                }
                            )
        stop.wait(0.01)


def nearest_picker_angle_sample(
    samples: list[dict[str, int]], screenshot_mtime_ns: int
) -> dict[str, int | float] | None:
    if not samples:
        return None
    sample = min(
        samples,
        key=lambda item: abs(item["sampled_wall_clock_ns"] - screenshot_mtime_ns),
    )
    angle = sample["angle_raw_unsigned_degrees"]
    return {
        "selected_row": sample["selected_row"],
        "angle_raw_unsigned_degrees": angle,
        "angle_modulo_360": angle % 360,
        "sampled_wall_clock_ns": sample["sampled_wall_clock_ns"],
        "signed_offset_from_screenshot_mtime_ms": round(
            (sample["sampled_wall_clock_ns"] - screenshot_mtime_ns) / 1_000_000,
            3,
        ),
    }


def nearest_picker_surface_sample(
    samples: deque[dict[str, object]],
    samples_lock: threading.Lock,
    screenshot_mtime_ns: int,
    expected_row: int,
    capture_interval_ns: tuple[int, int] | None = None,
    capture_anchor: str = "midpoint",
) -> dict[str, object] | None:
    """Return the nearest stable surface sample for the displayed model row."""
    with samples_lock:
        candidates = [
            sample
            for sample in samples
            if sample["selected_row"] == expected_row
            and sample["stable_on_immediate_repeat"]
            and sample["surface_bytes"] is not None
        ]
    if not candidates:
        return None
    if capture_anchor not in {"start", "midpoint", "end"}:
        raise ValueError("capture anchor must be start, midpoint, or end")
    if capture_interval_ns is not None:
        request_started_ns, request_finished_ns = capture_interval_ns
        if request_finished_ns >= request_started_ns:
            request_samples = [
                sample
                for sample in candidates
                if request_started_ns
                <= int(sample["sampled_wall_clock_ns"])
                <= request_finished_ns
            ]
            stable_request_destinations = [
                sample
                for sample in request_samples
                if sample["destination_stable_on_immediate_repeat"]
                and sample["destination_bytes"] is not None
            ]
            request_candidates = stable_request_destinations or request_samples
            if request_candidates:
                request_target_ns = {
                    "start": request_started_ns,
                    "midpoint": (request_started_ns + request_finished_ns) // 2,
                    "end": request_finished_ns,
                }[capture_anchor]
                return min(
                    request_candidates,
                    key=lambda item: abs(
                        int(item["sampled_wall_clock_ns"])
                        - request_target_ns
                    ),
                )
    within_time_window = [
        sample
        for sample in candidates
        if abs(
            int(sample["sampled_wall_clock_ns"]) - screenshot_mtime_ns
        )
        <= PICKER_SURFACE_SAMPLE_MAX_OFFSET_MS * 1_000_000
    ]
    if not within_time_window:
        return None
    stable_destinations = [
        sample
        for sample in within_time_window
        if sample["destination_stable_on_immediate_repeat"]
        and sample["destination_bytes"] is not None
    ]
    candidates = stable_destinations or within_time_window
    sample = min(
        candidates,
        key=lambda item: (
            not bool(item["destination_stable_on_immediate_repeat"]),
            abs(int(item["sampled_wall_clock_ns"]) - screenshot_mtime_ns),
        ),
    )
    offset_ms = (
        int(sample["sampled_wall_clock_ns"]) - screenshot_mtime_ns
    ) / 1_000_000
    return sample


def describe_picker_surface_sample(
    sample: dict[str, object] | None, target_wall_clock_ns: int | None
) -> dict[str, object] | None:
    """Return sample identity and timing without serializing sampled bytes."""
    if sample is None:
        return None
    timestamp_ns = int(sample["sampled_wall_clock_ns"])
    angle = int(sample["angle_raw_unsigned_degrees"])
    return {
        "selected_row": int(sample["selected_row"]),
        "angle_raw_unsigned_degrees": angle,
        "angle_modulo_360": angle % 360,
        "sampled_wall_clock_ns": timestamp_ns,
        "signed_offset_from_capture_anchor_ms": (
            round((timestamp_ns - target_wall_clock_ns) / 1_000_000, 3)
            if target_wall_clock_ns is not None
            else None
        ),
        "surface_sha256": sample.get("surface_sha256"),
        "destination_sha256": sample.get("destination_sha256"),
        "destination_stable_on_immediate_repeat": bool(
            sample.get("destination_stable_on_immediate_repeat")
        ),
    }


def summarize_picker_surface_samples(
    samples: deque[dict[str, object]], samples_lock: threading.Lock
) -> dict[str, object]:
    with samples_lock:
        snapshot = list(samples)
    timestamps = [int(sample["sampled_wall_clock_ns"]) for sample in snapshot]
    intervals_ms = [
        (right - left) / 1_000_000
        for left, right in zip(timestamps, timestamps[1:])
    ]
    stable = [
        sample
        for sample in snapshot
        if sample["stable_on_immediate_repeat"]
        and sample["surface_bytes"] is not None
    ]
    destination_stable = [
        sample
        for sample in stable
        if sample["destination_stable_on_immediate_repeat"]
        and sample["destination_bytes"] is not None
    ]
    per_row = {}
    for row in range(len(EXPECTED_LABELS)):
        row_samples = [sample for sample in stable if sample["selected_row"] == row]
        byte_sizes = [len(sample["surface_bytes"]) for sample in row_samples]
        per_row[str(row)] = {
            "stable_sample_count_in_ring": len(row_samples),
            "distinct_surface_byte_size_count": len(set(byte_sizes)),
            "minimum_surface_byte_size": min(byte_sizes) if byte_sizes else None,
            "maximum_surface_byte_size": max(byte_sizes) if byte_sizes else None,
        }
    sorted_intervals = sorted(intervals_ms)
    median_interval = (
        sorted_intervals[len(sorted_intervals) // 2]
        if sorted_intervals
        else None
    )
    return {
        "ring_capacity": PICKER_SURFACE_SAMPLE_RING_SIZE,
        "samples_retained": len(snapshot),
        "stable_samples_retained": len(stable),
        "stable_destination_samples_retained": len(destination_stable),
        "unstable_or_unreadable_samples_retained": len(snapshot) - len(stable),
        "median_sample_interval_ms": median_interval,
        "max_immediate_read_duration_ms": max(
            (float(sample["surface_read_duration_ms"]) for sample in snapshot),
            default=None,
        ),
        "per_row": per_row,
        "surface_bytes_are_omitted_from_report": True,
    }


def read_private_writable_maps(pid: int) -> list[dict]:
    """Read the bounded low 32-bit private writable maps used by this process."""
    result = []
    sampled_bytes = 0
    for line in Path("/proc", str(pid), "maps").read_text().splitlines():
        fields = line.split(None, 5)
        low, high = (int(value, 16) for value in fields[0].split("-"))
        permissions = fields[1]
        label = fields[5] if len(fields) > 5 else ""
        size = high - low
        if (
            not permissions.startswith("rw")
            or "s" in permissions
            or low >= 0x4000000
            or size > 2 * 1024 * 1024
            or sampled_bytes + size > 8 * 1024 * 1024
        ):
            continue
        data = read_remote(pid, low, size)
        if data is None:
            continue
        result.append(
            {"low": low, "high": high, "permissions": permissions, "label": label, "data": data}
        )
        sampled_bytes += len(data)
    return result


def find_selected_preview(
    pid: int,
    expected_row: int,
    variants: dict[int, list[bytes]],
    first_resource_id: int,
    source_face_metadata: dict,
    source_vertices: dict,
    screenshot_path: Path,
    surface_samples: deque[dict[str, object]] | None = None,
    surface_samples_lock: threading.Lock | None = None,
    diagnostics: dict[str, object] | None = None,
    on_preview_root_found=None,
):
    maps = read_private_writable_maps(pid)
    if diagnostics is not None:
        diagnostics.update(
            {
                "writable_maps_sampled": len(maps),
                "sampled_writable_bytes": sum(len(region["data"]) for region in maps),
                "root_vtable_markers": 0,
                "child_vtable_matches": 0,
                "observed_selected_rows": [],
                "expected_row_matches": 0,
                "selector_table_reads": 0,
                "selector_matches": 0,
                "root_candidates": 0,
            }
        )
    root_vtable = struct.pack("<I", 0x45CCAC)
    roots = []
    observed_rows = set()
    for region in maps:
        data = region["data"]
        cursor = 0
        while True:
            offset = data.find(root_vtable, cursor)
            if offset < 0:
                break
            cursor = offset + 4
            if diagnostics is not None:
                diagnostics["root_vtable_markers"] = (
                    int(diagnostics["root_vtable_markers"]) + 1
                )
            child_offset = offset + PICKER_CHILD_OFFSET
            if (region["low"] + offset) & 3:
                continue
            if child_offset + 0x16D0 > len(data):
                continue
            if u32(data, child_offset) != 0x45C1C4:
                continue
            if diagnostics is not None:
                diagnostics["child_vtable_matches"] = (
                    int(diagnostics["child_vtable_matches"]) + 1
                )
            observed_row = u32(data, child_offset + PICKER_ROW_OFFSET)
            observed_rows.add(observed_row)
            if observed_row == expected_row and diagnostics is not None:
                diagnostics["expected_row_matches"] = (
                    int(diagnostics["expected_row_matches"]) + 1
                )
            child = region["low"] + child_offset
            table = u32(data, child_offset + MODEL_TABLE_OFFSET)
            table_data = read_remote(pid, table, 8 * 108) if table else None
            if table_data is None:
                continue
            if diagnostics is not None:
                diagnostics["selector_table_reads"] = (
                    int(diagnostics["selector_table_reads"]) + 1
                )
            selectors = [u32(table_data, i * 108 + 0x10) for i in range(8)]
            if selectors != EXPECTED_SELECTORS:
                continue
            if diagnostics is not None:
                diagnostics["selector_matches"] = (
                    int(diagnostics["selector_matches"]) + 1
                )
            roots.append((region["low"] + offset, child, table, selectors))
    if diagnostics is not None:
        diagnostics["observed_selected_rows"] = sorted(observed_rows)
        diagnostics["root_candidates"] = len(roots)
    if not roots:
        return None

    root, child, model_table, selectors = roots[0]
    if on_preview_root_found is not None:
        on_preview_root_found(pid, child)
    entry = child + PREVIEW_ENTRIES_OFFSET + expected_row * PREVIEW_ENTRY_STRIDE
    entry_data = read_remote(pid, entry, PREVIEW_ENTRY_STRIDE)
    angle_read_started_wall_clock_ns = time.time_ns()
    angle_data = read_remote(pid, child + PICKER_ANGLE_OFFSET, 4)
    angle_read_finished_wall_clock_ns = time.time_ns()
    row_data = read_remote(pid, child + PICKER_ROW_OFFSET, 4)
    if entry_data is None or angle_data is None or row_data is None:
        if diagnostics is not None:
            diagnostics["selected_renderer_state_readable"] = False
        return None
    if diagnostics is not None:
        diagnostics["selected_renderer_state_readable"] = True

    surface_sample = None
    if surface_samples is not None and surface_samples_lock is not None:
        surface_sample = nearest_picker_surface_sample(
            surface_samples,
            surface_samples_lock,
            screenshot_path.stat().st_mtime_ns,
            expected_row,
        )
    surface_comparison = summarize_picker_surface(
        pid, entry_data, screenshot_path, surface_sample
    )

    face_table = u32(entry_data, PREVIEW_FACE_TABLE_OFFSET)
    vertex_table = u32(entry_data, PREVIEW_VERTEX_TABLE_OFFSET)
    face_count = u32(entry_data, PREVIEW_FACE_COUNT_OFFSET)
    vertex_count = u32(entry_data, PREVIEW_VERTEX_COUNT_OFFSET)
    face_flags = u32(entry_data, PREVIEW_FACE_FLAGS_OFFSET)
    face_table_extent = face_flags - face_table
    face_record_stride = (
        face_table_extent // face_count
        if face_count and face_table_extent > 0 and face_table_extent % face_count == 0
        else None
    )
    face_metadata_comparison = {"status": "unreadable"}
    if (
        face_record_stride is not None
        and 0 < face_count <= 4096
        and face_record_stride <= 256
        and face_table
        and face_flags
    ):
        live_face_records = read_remote(
            pid, face_table, face_count * face_record_stride
        )
        live_component_groups = read_remote(pid, face_flags, face_count)
        if live_face_records is not None and live_component_groups is not None:
            try:
                face_metadata_comparison = compare_face_metadata_buffers(
                    source_face_metadata,
                    live_face_records,
                    live_component_groups,
                    face_count,
                    face_record_stride,
                )
            except ValueError as error:
                face_metadata_comparison = {
                    "status": "invalid_layout",
                    "reason": str(error),
                }
    vertex_geometry_comparison = {"status": "unreadable"}
    if (
        vertex_table
        and 0 < vertex_count <= 65536
        and vertex_count * LIVE_VERTEX_RECORD_STRIDE <= 16 * 1024 * 1024
    ):
        live_vertex_records = read_remote(
            pid, vertex_table, vertex_count * LIVE_VERTEX_RECORD_STRIDE
        )
        if live_vertex_records is not None:
            try:
                vertex_geometry_comparison = compare_source_vertices_to_live_buffer(
                    source_vertices,
                    live_vertex_records,
                    vertex_count,
                    LIVE_VERTEX_RECORD_STRIDE,
                )
            except ValueError as error:
                vertex_geometry_comparison = {
                    "status": "invalid_layout",
                    "reason": str(error),
                }
    descriptor_table = u32(entry_data, PREVIEW_TEXTURE_TABLE_OFFSET)
    descriptor_count = u32(entry_data, PREVIEW_TEXTURE_TABLE_OFFSET + 4)
    row_runs = u32(entry_data, PREVIEW_ROW_RUNS_OFFSET)
    visibility_mask = u16(entry_data, PREVIEW_VISIBILITY_MASK_OFFSET)
    texture_details = []
    match_sets = []
    expected_texture_count = len(variants[first_resource_id + 8])
    for texture_index in range(min(expected_texture_count, descriptor_count)):
        descriptor = descriptor_table + texture_index * 0x18
        descriptor_data = read_remote(pid, descriptor, 0x18)
        if descriptor_data is None:
            texture_details.append({"texture_index": texture_index, "error": "descriptor_unreadable"})
            match_sets.append(set())
            continue
        words = [u32(descriptor_data, offset) for offset in range(0, 0x18, 4)]
        sample_pointer = words[4]
        sample_length = len(variants[first_resource_id + 8][texture_index])
        runtime_samples = read_remote(pid, sample_pointer, sample_length) if sample_pointer else None
        exact_matches = []
        if runtime_samples is not None:
            exact_matches = [
                resource_id - first_resource_id
                for resource_id, source_samples in variants.items()
                if runtime_samples == source_samples[texture_index]
            ]
        match_sets.append(set(exact_matches))
        texture_details.append(
            {
                "texture_index": texture_index,
                "descriptor_address": hex(descriptor),
                "descriptor_dwords": [hex(word) for word in words],
                "sample_pointer": hex(sample_pointer),
                "sample_length": sample_length,
                "runtime_read": runtime_samples is not None,
                "runtime_sample_sha256": sha256(runtime_samples) if runtime_samples else None,
                "exact_variant_matches": exact_matches,
            }
        )

    all_textures_read = (
        descriptor_count == expected_texture_count
        and len(match_sets) == expected_texture_count
        and all(match_sets)
    )
    common_matches = set.intersection(*match_sets) if all_textures_read else set()
    rowrun_table = read_remote(pid, row_runs, 240 * 4) if row_runs else None
    row_entries = []
    if rowrun_table is not None:
        for row in range(240):
            record_pointer = u32(rowrun_table, row * 4)
            record = read_remote(pid, record_pointer, 6) if record_pointer else None
            if record is None:
                continue
            left, end, flags = struct.unpack("<3h", record)
            row_entries.append(
                {
                    "source_row": row,
                    "record_ptr": hex(record_pointer),
                    "left": left,
                    "end": end,
                    "flags": flags,
                    "mask_suppresses": bool(visibility_mask & (flags & 0xFFFF)),
                }
            )

    return {
        "root": hex(root),
        "preview_child": hex(child),
        "selected_row": u32(row_data),
        "memory_scan_selected_row": u32(row_data),
        "screenshot_row_from_nearest_surface_sample": (
            surface_sample.get("selected_row") if surface_sample else None
        ),
        "angle_raw_unsigned_degrees": u32(angle_data),
        "angle_modulo_360": u32(angle_data) % 360,
        "angle_read_started_wall_clock_ns": angle_read_started_wall_clock_ns,
        "angle_read_finished_wall_clock_ns": angle_read_finished_wall_clock_ns,
        "model_table": hex(model_table),
        "selectors": selectors,
        "selected_preview_entry": hex(entry),
        "face_table": hex(face_table),
        "face_count": face_count,
        "vertex_table": hex(vertex_table),
        "vertex_count": vertex_count,
        "vertex_record_stride_bytes": LIVE_VERTEX_RECORD_STRIDE,
        "vertex_geometry_comparison": vertex_geometry_comparison,
        "face_flags": hex(face_flags),
        "face_table_extent_bytes": face_table_extent,
        "face_record_stride_bytes": face_record_stride,
        "face_metadata_comparison": face_metadata_comparison,
        "renderer_mode_field_0x174": u32(
            entry_data, PREVIEW_RENDER_MODE_OFFSET
        ),
        "surface_sample_layout": (
            {
                key: surface_sample[key]
                for key in (
                    "renderer_mode",
                    "surface_pointer",
                    "surface_width",
                    "surface_height",
                    "clipped_width",
                    "origin_x",
                    "origin_y",
                    "surface_read_duration_ms",
                    "surface_sha256",
                    "destination_pointer",
                    "destination_pitch_pixels",
                    "destination_byte_count",
                    "destination_stable_on_immediate_repeat",
                    "destination_sha256",
                )
            }
            if surface_sample
            else None
        ),
        "render_surface_comparison": surface_comparison,
        "descriptor_table": hex(descriptor_table),
        "descriptor_count": descriptor_count,
        "texture_descriptors": texture_details,
        "all_source_texture_descriptors_sampled": all_textures_read,
        "exact_variant_matches_all_textures": sorted(common_matches),
        "row_run_table": hex(row_runs),
        "visibility_mask": hex(visibility_mask),
        "row_run_table_readable": rowrun_table is not None,
        "row_run_summary": {
            "readable_rows": len(row_entries),
            "distinct_flags": sorted({row["flags"] for row in row_entries}),
            "distinct_left": sorted({row["left"] for row in row_entries}),
            "distinct_end": sorted({row["end"] for row in row_entries}),
            "rows_suppressed_by_mask": sum(row["mask_suppresses"] for row in row_entries),
            "first_eight_rows": row_entries[:8],
        },
        "sampled_writable_bytes": sum(len(region["data"]) for region in maps),
        "sampled_map_count": len(maps),
    }


def wait_for_capture(
    path: Path, runner: subprocess.Popen, timeout: float = 130.0
) -> bool:
    deadline = time.monotonic() + timeout
    runner_exit_grace_deadline = None
    last_size = -1
    stable_count = 0
    while time.monotonic() < deadline:
        now = time.monotonic()
        if runner.poll() is not None:
            if runner_exit_grace_deadline is None:
                runner_exit_grace_deadline = min(deadline, now + 2.0)
            elif now >= runner_exit_grace_deadline:
                break
        try:
            size = path.stat().st_size
        except FileNotFoundError:
            size = 0
        if size >= 1000 and size == last_size:
            stable_count += 1
            if stable_count >= 2:
                return True
        else:
            stable_count = 0
        last_size = size
        time.sleep(0.1)
    return path.is_file() and path.stat().st_size >= 1000


def parse_capture_request_log(
    log_text: str, screenshot_path: Path
) -> dict[str, object] | None:
    """Find the recorded ImageMagick request interval for one screenshot."""
    records: list[dict[str, str]] = []
    current: dict[str, str] | None = None
    for line in log_text.splitlines():
        key, separator, value = line.partition("=")
        if not separator:
            continue
        if key == "capture_path":
            if current is not None:
                records.append(current)
            current = {key: value}
        elif current is not None and key in {
            "capture_started_wall_clock_ns",
            "capture_finished_wall_clock_ns",
            "capture_status",
        }:
            current[key] = value
    if current is not None:
        records.append(current)

    target_path = screenshot_path.resolve()
    for record in records:
        try:
            recorded_path = Path(record["capture_path"]).resolve()
            started_ns = int(record["capture_started_wall_clock_ns"])
            finished_ns = int(record["capture_finished_wall_clock_ns"])
            capture_status = int(record["capture_status"])
        except (KeyError, OSError, ValueError):
            continue
        if (
            recorded_path == target_path
            and capture_status == 0
            and finished_ns >= started_ns
        ):
            return {
                "capture_path": str(recorded_path),
                "request_started_wall_clock_ns": started_ns,
                "request_finished_wall_clock_ns": finished_ns,
                "request_duration_ms": round(
                    (finished_ns - started_ns) / 1_000_000, 3
                ),
                "capture_status": capture_status,
            }
    return None


def find_capture_request_interval(
    run_directory: Path, screenshot_path: Path
) -> dict[str, object] | None:
    """Read the bounded capture log that names this screenshot."""
    for log_path in sorted(run_directory.glob("capture*-input-*.log")):
        try:
            parsed = parse_capture_request_log(
                log_path.read_text(encoding="utf-8", errors="replace"),
                screenshot_path,
            )
        except OSError:
            continue
        if parsed is not None:
            return {"log_path": log_path.name, **parsed}
    return None


def picker_row_capture_schedule(rows: tuple[int, ...] | list[int]) -> dict[str, object]:
    """Schedule visible picker captures from the default row-0 state."""
    if not rows:
        raise ValueError("at least one picker row is required")
    if any(
        isinstance(row, bool) or not isinstance(row, int) or not 0 <= row < 8
        for row in rows
    ):
        raise ValueError("picker rows must be integers from 0 through 7")
    if len(set(rows)) != len(rows):
        raise ValueError("picker rows must be unique")

    ordered_rows = tuple(sorted(rows))
    last_row = ordered_rows[-1]
    captures = [
        (
            69
            if row == 0
            else PICKER_FIRST_ROW_CLICK_SECOND
            + PICKER_ROW_STEP_SECONDS * (row - 1)
            + PICKER_CAPTURE_DELAY_AFTER_CLICK_SECONDS,
            row,
            EXPECTED_LABELS[row],
        )
        for row in ordered_rows
    ]
    last_capture_second = captures[-1][0]
    return {
        "warmup_second": 67,
        "rows": ordered_rows,
        "click_seconds": [
            PICKER_FIRST_ROW_CLICK_SECOND
            + PICKER_ROW_STEP_SECONDS * (row - 1)
            for row in range(1, last_row + 1)
        ],
        "captures": captures,
        "capture_delay_seconds": last_capture_second + 2,
        "timeout_seconds": last_capture_second + 5,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", required=True, type=Path, help="read-only mount of the pinned ISO")
    parser.add_argument(
        "--rows",
        nargs="+",
        type=int,
        choices=range(8),
        default=list(range(8)),
        help="picker rows to capture; navigation starts from default row 0",
    )
    parser.add_argument(
        "--capture-burst-count",
        type=int,
        default=0,
        help=(
            "capture this many frames 50 ms apart for the last requested row, "
            "recording each isolated X11 capture request interval"
        ),
    )
    args = parser.parse_args()
    if args.capture_burst_count and not 2 <= args.capture_burst_count <= 20:
        parser.error("--capture-burst-count must be from 2 through 20")
    try:
        schedule = picker_row_capture_schedule(args.rows)
    except ValueError as error:
        parser.error(str(error))

    dat_bytes = DAT_PATH.read_bytes()
    if sha256(dat_bytes) != EXPECTED_DAT_SHA256:
        raise SystemExit("local DAT SHA-256 does not match the canonical build")
    catalog = json.loads(CATALOG_PATH.read_text(encoding="utf-8"))
    runner_command = [
        "bash",
        str(REPO / "analysis/scripts/run-mcr03-wine.sh"),
        "--capture-at", str(schedule["warmup_second"]),
        "--click-after", "54", "320", "240",
        "--click-after", "57", "82", "110",
        "--click-after", "60", "80", "398",
        "--click-after", "63", "530", "410",
        "--click-after", "66", "443", "449",
    ]
    for second in schedule["click_seconds"]:
        runner_command.extend(["--click-after", str(second), "530", "373"])
    last_row = int(schedule["rows"][-1])
    last_capture_second = int(schedule["captures"][-1][0])
    for second, row, _label in schedule["captures"]:
        if args.capture_burst_count and row == last_row:
            continue
        runner_command.extend(["--capture-at", str(second)])
    if args.capture_burst_count:
        runner_command.extend(
            [
                "--capture-burst-after",
                str(last_capture_second),
                str(args.capture_burst_count),
                "50",
            ]
        )
    runner_command.append(str(args.iso.resolve()))
    environment = os.environ.copy()
    environment.update(
        MCR03_TIMEOUT_SECONDS=str(schedule["timeout_seconds"]),
        MCR03_CAPTURE_DELAY_SECONDS=str(schedule["capture_delay_seconds"]),
        MCR03_CAPTURE_SCREEN="1",
        MCR03_TRACE_FILE_IO="1",
    )
    temporary_log = REPO / "analysis/raw/mcr06-picker-material-visibility-runner.log"
    with temporary_log.open("w", encoding="utf-8") as log:
        runner = subprocess.Popen(
            runner_command,
            cwd=REPO,
            env=environment,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )

        def stop_runner_after_probe_exit() -> None:
            if runner.poll() is not None:
                return
            try:
                os.killpg(runner.pid, signal.SIGTERM)
                runner.wait(timeout=6)
            except ProcessLookupError:
                return
            except subprocess.TimeoutExpired:
                os.killpg(runner.pid, signal.SIGKILL)
                runner.wait()

        atexit.register(stop_runner_after_probe_exit)
        print(f"runner_pid={runner.pid}", flush=True)
        run_directory = RUN_ROOT / f"*-{runner.pid}"
        run_directory_path = None
        for _ in range(300):
            matches = list(RUN_ROOT.glob(run_directory.name))
            if matches:
                run_directory_path = matches[0]
                break
            if runner.poll() is not None:
                break
            time.sleep(0.1)
        if run_directory_path is None:
            runner.wait()
            raise SystemExit("isolated runner did not create its evidence directory")

        report = {
            "schema": "mcr06-picker-material-visibility-probe.v16",
            "run_dir": str(run_directory_path),
            "canonical_dat_sha256": EXPECTED_DAT_SHA256,
            "sampled_model_rows": list(schedule["rows"]),
            "capture_burst_schedule": (
                {
                    "row": last_row,
                    "visible_label": EXPECTED_LABELS[last_row],
                    "start_second": last_capture_second,
                    "frame_count": args.capture_burst_count,
                    "minimum_interval_ms": 50,
                }
                if args.capture_burst_count
                else None
            ),
            "model_dat_ids_by_row": {
                str(row): list(range(FIRST_DAT_IDS[row], FIRST_DAT_IDS[row] + 13))
                for row in schedule["rows"]
            },
            "sample_timing": (
                "after the first renderer is found, the selected row and angle are polled "
                "at 100 Hz and its bounded RGB565 source and locked target are sampled at "
                "50 Hz; a surface is "
                "kept only when two immediate reads match, in a 512-entry in-memory ring; "
                "ordinary screenshots pin the nearest stable row sample within 30 ms "
                "of the file mtime; file mtime is not a frame-presentation "
                "timestamp; after the prior run observed the main menu at 46 seconds, "
                "the documented setup clicks and row captures were shifted 31 seconds; "
                "the 67-second Micro warm-up starts polling before the scored 69-second "
                "capture; later rows are reached by one right-arrow click every seven "
                "seconds; locked-target reads include the projected +0x144/+0x148 "
                "origin before scoring DirectDraw pixels; a second target alignment "
                "search uses only output pixels backed by fully nonzero source blocks; "
                "those covered pixels are also scored at the full-target search's "
                "top candidate placements without re-optimizing their positions; optional "
                "capture bursts record isolated X11 request intervals and prefer the "
                "stable matching surface sample nearest request start; start, midpoint, "
                "and end sample hashes are retained; for the first burst screenshot, "
                "midpoint and end samples are scored at the start-sample whole-target "
                "winner without re-optimizing placement, while later burst screenshots "
                "retain timing samples without another panel search"
            ),
            "captures": [],
        }
        angle_samples: list[dict[str, int]] = []
        surface_samples: deque[dict[str, object]] = deque(
            maxlen=PICKER_SURFACE_SAMPLE_RING_SIZE
        )
        surface_samples_lock = threading.Lock()
        angle_sampler_stop = threading.Event()
        angle_sampler: threading.Thread | None = None
        pending_surface_captures: list[
            tuple[
                dict[str, object],
                Path,
                dict[str, object],
                dict[str, object] | None,
                dict[str, object] | None,
            ]
        ] = []

        def start_angle_sampler(pid: int, child: int) -> None:
            nonlocal angle_sampler
            if angle_sampler is not None:
                return
            angle_read_started_ns = time.time_ns()
            state = read_remote(pid, child + PICKER_ROW_OFFSET, 8)
            angle_read_finished_ns = time.time_ns()
            if state is None:
                return
            selected_row, angle = struct.unpack("<II", state)
            angle_samples.append(
                {
                    "selected_row": selected_row,
                    "angle_raw_unsigned_degrees": angle,
                    "sampled_wall_clock_ns": (
                        angle_read_started_ns + angle_read_finished_ns
                    )
                    // 2,
                }
            )
            angle_sampler = threading.Thread(
                target=sample_picker_row_and_angle,
                args=(
                    pid,
                    child,
                    angle_sampler_stop,
                    angle_samples,
                    surface_samples,
                    surface_samples_lock,
                ),
                name="mcr06-picker-angle-sampler",
                daemon=True,
            )
            angle_sampler.start()

        warmup_screenshot = run_directory_path / "picker-67s.ppm"
        warmup = {"second": 67, "expected_row": 0, "status": "not_sampled"}
        if wait_for_capture(warmup_screenshot, runner):
            warmup_mtime_ns = warmup_screenshot.stat().st_mtime_ns
            warmup.update(
                {
                    "screenshot_bytes": warmup_screenshot.stat().st_size,
                    "screenshot_sha256": sha256(warmup_screenshot.read_bytes()),
                    "screenshot_mtime_wall_clock_ns": warmup_mtime_ns,
                }
            )
            warmup["game_processes"] = game_processes(runner.pid)
            variants = parse_model_texture_samples(dat_bytes, catalog, 0)
            source_face_metadata = parse_model_face_metadata(
                dat_bytes, catalog, 0, variant_index=8
            )
            source_vertices = parse_model_source_vertices(
                dat_bytes, catalog, 0, variant_index=8
            )
            for pid, name in warmup["game_processes"]:
                renderer_search_diagnostics: dict[str, object] = {}
                state = find_selected_preview(
                    pid,
                    0,
                    variants,
                    FIRST_DAT_IDS[0],
                    source_face_metadata,
                    source_vertices,
                    warmup_screenshot,
                    surface_samples,
                    surface_samples_lock,
                    renderer_search_diagnostics,
                    start_angle_sampler,
                )
                if state is None:
                    warmup["renderer_search_diagnostics"] = (
                        renderer_search_diagnostics
                    )
                    continue
                start_angle_sampler(pid, int(state["preview_child"], 16))
                warmup.update(
                    {
                        "status": "angle_sampler_started",
                        "process_name": name,
                        "selected_row": state["selected_row"],
                        "angle_modulo_360": state["angle_modulo_360"],
                        "angle_sample_minus_screenshot_mtime_ms": round(
                            (
                                (
                                    state["angle_read_started_wall_clock_ns"]
                                    + state["angle_read_finished_wall_clock_ns"]
                                )
                                // 2
                                - warmup_mtime_ns
                            )
                            / 1_000_000,
                            3,
                        ),
                    }
                )
                break
            if warmup["status"] == "not_sampled":
                warmup["status"] = "renderer_not_found"
        else:
            warmup["status"] = "capture_missing_or_empty"
        report["angle_sampler_warmup"] = warmup

        def pin_surface_capture(
            second: int,
            expected_row: int,
            expected_label: str,
            *,
            repeated: bool = False,
            screenshot_path: Path | None = None,
            capture_index: int | None = None,
        ) -> dict[str, object]:
            screenshot = screenshot_path or (
                run_directory_path / f"picker-{second}s.ppm"
            )
            capture: dict[str, object] = {
                "second": second,
                "capture_index": capture_index,
                "screenshot_name": screenshot.name,
                "expected_visible_label": expected_label,
                "expected_row": expected_row,
                "screenshot_bytes": None,
                "screenshot_sha256": None,
                "screenshot_mtime_wall_clock_ns": None,
                "status": "not_sampled",
            }
            if not wait_for_capture(screenshot, runner):
                capture["status"] = "capture_missing_or_empty"
            else:
                screenshot_mtime_ns = screenshot.stat().st_mtime_ns
                capture_request = find_capture_request_interval(
                    run_directory_path, screenshot
                )
                capture_interval_ns = (
                    (
                        int(capture_request["request_started_wall_clock_ns"]),
                        int(capture_request["request_finished_wall_clock_ns"]),
                    )
                    if capture_request is not None
                    else None
                )
                capture.update(
                    {
                        "screenshot_bytes": screenshot.stat().st_size,
                        "screenshot_sha256": sha256(screenshot.read_bytes()),
                        "screenshot_mtime_wall_clock_ns": screenshot_mtime_ns,
                        "x11_capture_request": capture_request,
                    }
                )
                midpoint_surface_sample = None
                end_surface_sample = None
                if capture_interval_ns is not None:
                    request_midpoint_ns = sum(capture_interval_ns) // 2
                    request_anchor_samples = {
                        anchor: nearest_picker_surface_sample(
                            surface_samples,
                            surface_samples_lock,
                            screenshot_mtime_ns,
                            expected_row,
                            capture_interval_ns,
                            anchor,
                        )
                        for anchor in ("start", "midpoint", "end")
                    }
                    surface_sample = request_anchor_samples["start"]
                    midpoint_surface_sample = request_anchor_samples["midpoint"]
                    end_surface_sample = request_anchor_samples["end"]
                    capture["surface_sample_capture_anchors"] = {
                        anchor: describe_picker_surface_sample(
                            anchor_sample,
                            {
                                "start": capture_interval_ns[0],
                                "midpoint": request_midpoint_ns,
                                "end": capture_interval_ns[1],
                            }[anchor],
                        )
                        for anchor, anchor_sample in request_anchor_samples.items()
                    }
                else:
                    surface_sample = nearest_picker_surface_sample(
                        surface_samples,
                        surface_samples_lock,
                        screenshot_mtime_ns,
                        expected_row,
                    )
                capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = (
                    nearest_picker_angle_sample(angle_samples, screenshot_mtime_ns)
                )
                if capture_interval_ns is not None:
                    capture_midpoint_ns = sum(capture_interval_ns) // 2
                    capture_angle = nearest_picker_angle_sample(
                        angle_samples, capture_midpoint_ns
                    )
                    if capture_angle is not None:
                        angle_offset = capture_angle.pop(
                            "signed_offset_from_screenshot_mtime_ms"
                        )
                        capture_angle[
                            "signed_offset_from_capture_midpoint_ms"
                        ] = angle_offset
                    capture["nearest_runtime_angle_sample_to_capture_midpoint"] = (
                        capture_angle
                    )
                if surface_sample is None:
                    capture["status"] = "no_near_time_stable_surface_sample"
                else:
                    sample_offset_ms = round(
                        (
                            int(surface_sample["sampled_wall_clock_ns"])
                            - screenshot_mtime_ns
                        )
                        / 1_000_000,
                        3,
                    )
                    capture.update(
                        {
                            "status": "surface_sample_pinned",
                            "sampled_row_at_screenshot": surface_sample[
                                "selected_row"
                            ],
                            "surface_sample_offset_from_screenshot_mtime_ms": (
                                sample_offset_ms
                            ),
                            "surface_sample_selection_basis": (
                                "nearest_capture_request_start_sample"
                                if capture_interval_ns is not None
                                and capture_interval_ns[0]
                                <= int(surface_sample["sampled_wall_clock_ns"])
                                <= capture_interval_ns[1]
                                else "nearest_screenshot_mtime"
                            ),
                            "surface_sample_inside_x11_capture_request": bool(
                                capture_interval_ns is not None
                                and capture_interval_ns[0]
                                <= int(surface_sample["sampled_wall_clock_ns"])
                                <= capture_interval_ns[1]
                            ),
                            "surface_sample_offset_from_capture_midpoint_ms": (
                                round(
                                    (
                                        int(surface_sample["sampled_wall_clock_ns"])
                                        - (
                                            capture_interval_ns[0]
                                            + capture_interval_ns[1]
                                        )
                                        // 2
                                    )
                                    / 1_000_000,
                                    3,
                                )
                                if capture_interval_ns is not None
                                else None
                            ),
                            "surface_sample_layout": {
                                key: surface_sample[key]
                                for key in (
                                    "pid",
                                    "angle_raw_unsigned_degrees",
                                    "renderer_mode",
                                    "surface_pointer",
                                    "surface_width",
                                    "surface_height",
                                    "clipped_width",
                                    "origin_x",
                                    "origin_y",
                                    "surface_sha256",
                                    "destination_pointer",
                                    "destination_pitch_pixels",
                                    "destination_origin_x",
                                    "destination_origin_y",
                                    "destination_byte_count",
                                    "destination_stable_on_immediate_repeat",
                                    "destination_sha256",
                                )
                            },
                        }
                    )
                    if (
                        args.capture_burst_count
                        and capture_index not in (None, 0)
                    ):
                        capture["status"] = "capture_interval_sample_pinned"
                    else:
                        pending_surface_captures.append(
                            (
                                capture,
                                screenshot,
                                surface_sample,
                                midpoint_surface_sample,
                                end_surface_sample,
                            )
                        )
            if repeated:
                report.setdefault("picker_repeat_captures", []).append(capture)
            else:
                report["captures"].append(capture)
            output_path = (
                run_directory_path
                / "runtime-picker-material-visibility-probe.json"
            )
            output_path.write_text(
                json.dumps(report, indent=2) + "\n", encoding="utf-8"
            )
            print(
                f"capture={second}s expected_row={expected_row} "
                f"sampled_row={capture.get('sampled_row_at_screenshot')} "
                f"status={capture['status']}",
                flush=True,
            )
            return capture

        for second, expected_row, expected_label in schedule["captures"]:
            if args.capture_burst_count and expected_row == last_row:
                for capture_index in range(args.capture_burst_count):
                    screenshot = run_directory_path / (
                        f"picker-{second}s-burst-{capture_index:02d}.ppm"
                    )
                    pin_surface_capture(
                        second,
                        expected_row,
                        expected_label,
                        screenshot_path=screenshot,
                        capture_index=capture_index,
                    )
            else:
                pin_surface_capture(second, expected_row, expected_label)
            if expected_row == 1:
                pin_surface_capture(
                    81,
                    1,
                    EXPECTED_LABELS[1],
                    repeated=True,
                )
        runner_status = runner.wait()
        angle_sampler_stop.set()
        if angle_sampler is not None:
            angle_sampler.join(timeout=2)
        report["surface_sampler_summary"] = summarize_picker_surface_samples(
            surface_samples, surface_samples_lock
        )
        for (
            capture,
            screenshot,
            surface_sample,
            midpoint_surface_sample,
            end_surface_sample,
        ) in pending_surface_captures:
            synthetic_entry = bytearray(PREVIEW_ENTRY_STRIDE)
            struct.pack_into(
                "<I",
                synthetic_entry,
                PREVIEW_RENDER_MODE_OFFSET,
                int(surface_sample["renderer_mode"]),
            )
            surface_comparison = summarize_picker_surface(
                int(surface_sample["pid"]),
                bytes(synthetic_entry),
                screenshot,
                surface_sample,
            )
            capture["render_surface_comparison"] = surface_comparison
            for anchor_name, anchor_sample in (
                ("midpoint", midpoint_surface_sample),
                ("end", end_surface_sample),
            ):
                if (
                    anchor_sample is None
                    or anchor_sample.get("surface_sha256")
                    == surface_sample.get("surface_sha256")
                    or not anchor_sample.get(
                        "destination_stable_on_immediate_repeat"
                    )
                    or anchor_sample.get("destination_bytes") is None
                    or int(anchor_sample.get("renderer_mode", 0)) != 2
                    or int(surface_sample.get("renderer_mode", 0)) != 2
                ):
                    continue
                from probe_mcr06_race_visibility import (
                    summarize_mode2_destination_surface,
                )

                primary_destination = surface_comparison.get(
                    "locked_destination_comparison", {}
                )
                candidates = primary_destination.get(
                    "screen_alignment_search", {}
                ).get("best_candidates", [])
                if not candidates:
                    continue
                rect = candidates[0].get("output_rect_xyxy")
                clipped_width = int(anchor_sample["clipped_width"])
                surface_height = int(anchor_sample["surface_height"])
                output_width = clipped_width // 2
                output_height = surface_height // 2
                if (
                    not isinstance(rect, list)
                    or len(rect) != 4
                    or output_width <= 0
                    or output_height <= 0
                ):
                    continue
                left, top = int(rect[0]), int(rect[1])
                screenshot_image = read_rgb_screenshot(screenshot)
                anchor_comparison = summarize_mode2_destination_surface(
                    anchor_sample["destination_bytes"],
                    int(anchor_sample["destination_pointer"]),
                    int(anchor_sample["destination_pitch_pixels"]),
                    clipped_width,
                    surface_height,
                    screenshot_image,
                    search_region=(
                        left,
                        top,
                        left + output_width,
                        top + output_height,
                    ),
                    destination_origin_x=int(
                        anchor_sample["destination_origin_x"]
                    ),
                    destination_origin_y=int(
                        anchor_sample["destination_origin_y"]
                    ),
                    source_surface_bytes=anchor_sample["surface_bytes"],
                    source_surface_width=int(anchor_sample["surface_width"]),
                )
                anchor_full = anchor_comparison.get(
                    "screen_alignment_search", {}
                ).get("best_candidates", [])
                anchor_covered = anchor_comparison.get(
                    "covered_source_pixels_at_full_target_placements", {}
                ).get("best_candidates", [])
                request = capture.get("x11_capture_request", {})
                anchor_target_ns = (
                    (
                        int(request["request_started_wall_clock_ns"])
                        + int(request["request_finished_wall_clock_ns"])
                    )
                    // 2
                    if anchor_name == "midpoint"
                    else int(request["request_finished_wall_clock_ns"])
                )
                capture[
                    f"capture_{anchor_name}_sample_at_start_sample_winner"
                ] = {
                    "sample": describe_picker_surface_sample(
                        anchor_sample, anchor_target_ns
                    ),
                    "whole_target_winner_from_start_sample": rect,
                    "anchor_sample_at_shared_position_full_target": (
                        anchor_full[0] if anchor_full else None
                    ),
                    "anchor_sample_at_shared_position_covered": (
                        anchor_covered[0] if anchor_covered else None
                    ),
                }
            capture["status"] = "pixel_comparison_complete"

    result_path = run_directory_path / "result.txt"
    report["runner_exit"] = runner_status
    report["runner_result"] = result_path.read_text(errors="replace") if result_path.exists() else None
    report["runner_log"] = temporary_log.read_text(encoding="utf-8", errors="replace")
    output = run_directory_path / "runtime-picker-material-visibility-probe.json"
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    temporary_log.unlink(missing_ok=True)
    print(f"report={output}")
    print((report["runner_result"] or "").strip())
    return 0 if all(
        item.get("sampled_row_at_screenshot") == item.get("expected_row")
        and (
            item.get("status") == "capture_interval_sample_pinned"
            or item.get("render_surface_comparison", {})
            .get("locked_destination_comparison", {})
            .get("status")
            == "sampled"
        )
        for item in report["captures"]
    ) else 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit(f"runtime picker probe failed: {error}") from error
