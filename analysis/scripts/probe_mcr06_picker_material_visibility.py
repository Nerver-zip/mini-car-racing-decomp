#!/usr/bin/env python3
"""Sample picker material and visibility fields for all eight live rows.

The runner performs its normal headless isolation smoke and canonical hash
checks. This process is its ancestor and reads only selected 32-bit process
memory with process_vm_readv. The report stores addresses, state, and hashes;
it never writes memory or saves the proprietary sample bytes.
"""

from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import os
import struct
import subprocess
import threading
import time
from pathlib import Path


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
) -> dict:
    """Compare source XYZ with live record prefixes and omit sampled bytes."""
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
    for index in range(source_count):
        source_start = index * 12
        live_start = index * record_stride
        record_xyz = live_vertex_records[live_start : live_start + 12]
        live_xyz[source_start : source_start + 12] = record_xyz
        if source_xyz[source_start : source_start + 12] != record_xyz:
            mismatches.append(index)
    exact_match = not mismatches
    return {
        "status": "exact_match" if exact_match else "mismatch",
        "source_resource_id": source_vertices["resource_id"],
        "source_vertex_count": source_count,
        "compared_prefix_vertex_count": source_count,
        "live_vertex_count": live_vertex_count,
        "live_vertex_record_stride_bytes": record_stride,
        "source_xyz_prefix_exact_match": exact_match,
        "source_xyz_mismatch_count": len(mismatches),
        "source_xyz_first_mismatch_indices": mismatches[:16],
        "source_xyz_sha256": sha256(source_xyz),
        "live_xyz_prefix_sha256": sha256(bytes(live_xyz)),
        "additional_live_vertex_count": live_vertex_count - source_count,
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
) -> None:
    """Read only the adjacent live row and angle words at 100 Hz."""
    while not stop.is_set():
        started_ns = time.time_ns()
        state = read_remote(pid, child + PICKER_ROW_OFFSET, 8)
        finished_ns = time.time_ns()
        if state is not None:
            selected_row, angle = struct.unpack("<II", state)
            samples.append(
                {
                    "selected_row": selected_row,
                    "angle_raw_unsigned_degrees": angle,
                    "sampled_wall_clock_ns": (started_ns + finished_ns) // 2,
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
):
    maps = read_private_writable_maps(pid)
    root_vtable = struct.pack("<I", 0x45CCAC)
    roots = []
    for region in maps:
        data = region["data"]
        cursor = 0
        while True:
            offset = data.find(root_vtable, cursor)
            if offset < 0:
                break
            cursor = offset + 4
            child_offset = offset + PICKER_CHILD_OFFSET
            if (region["low"] + offset) & 3:
                continue
            if child_offset + 0x16D0 > len(data):
                continue
            if u32(data, child_offset) != 0x45C1C4:
                continue
            if u32(data, child_offset + PICKER_ROW_OFFSET) != expected_row:
                continue
            child = region["low"] + child_offset
            table = u32(data, child_offset + MODEL_TABLE_OFFSET)
            table_data = read_remote(pid, table, 8 * 108) if table else None
            if table_data is None:
                continue
            selectors = [u32(table_data, i * 108 + 0x10) for i in range(8)]
            if selectors != EXPECTED_SELECTORS:
                continue
            roots.append((region["low"] + offset, child, table, selectors))
    if not roots:
        return None

    root, child, model_table, selectors = roots[0]
    entry = child + PREVIEW_ENTRIES_OFFSET + expected_row * PREVIEW_ENTRY_STRIDE
    entry_data = read_remote(pid, entry, PREVIEW_ENTRY_STRIDE)
    angle_read_started_wall_clock_ns = time.time_ns()
    angle_data = read_remote(pid, child + PICKER_ANGLE_OFFSET, 4)
    angle_read_finished_wall_clock_ns = time.time_ns()
    row_data = read_remote(pid, child + PICKER_ROW_OFFSET, 4)
    if entry_data is None or angle_data is None or row_data is None:
        return None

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


def wait_for_capture(path: Path, runner: subprocess.Popen, timeout: float = 70.0) -> bool:
    deadline = time.monotonic() + timeout
    last_size = -1
    stable_count = 0
    while time.monotonic() < deadline and runner.poll() is None:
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", required=True, type=Path, help="read-only mount of the pinned ISO")
    args = parser.parse_args()

    dat_bytes = DAT_PATH.read_bytes()
    if sha256(dat_bytes) != EXPECTED_DAT_SHA256:
        raise SystemExit("local DAT SHA-256 does not match the canonical build")
    catalog = json.loads(CATALOG_PATH.read_text(encoding="utf-8"))
    runner_command = [
        "bash",
        str(REPO / "analysis/scripts/run-mcr03-wine.sh"),
        "--click-after", "23", "320", "240",
        "--click-after", "26", "82", "110",
        "--click-after", "29", "80", "398",
        "--click-after", "32", "530", "410",
        "--click-after", "35", "443", "449",
        "--click-after", "39", "530", "373",
        "--click-after", "43", "530", "373",
        "--click-after", "47", "530", "373",
        "--click-after", "51", "530", "373",
        "--click-after", "55", "530", "373",
        "--click-after", "59", "530", "373",
        "--click-after", "63", "530", "373",
        "--capture-at", "36",
        "--capture-at", "38",
        "--capture-at", "41",
        "--capture-at", "42",
        "--capture-at", "45",
        "--capture-at", "49",
        "--capture-at", "53",
        "--capture-at", "57",
        "--capture-at", "61",
        "--capture-at", "65",
        str(args.iso.resolve()),
    ]
    environment = os.environ.copy()
    environment.update(
        MCR03_TIMEOUT_SECONDS="72",
        MCR03_CAPTURE_DELAY_SECONDS="70",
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
            "schema": "mcr06-picker-material-visibility-probe.v6",
            "run_dir": str(run_directory_path),
            "canonical_dat_sha256": EXPECTED_DAT_SHA256,
            "sampled_model_rows": list(range(8)),
            "model_dat_ids_by_row": {
                str(row): list(range(FIRST_DAT_IDS[row], FIRST_DAT_IDS[row] + 13))
                for row in range(8)
            },
            "sample_timing": (
                "after the first renderer is found, only the adjacent selected-row and angle "
                "words are polled at 100 Hz; each capture records the closest poll to its "
                "screenshot file mtime, which is not a frame-presentation timestamp; the "
                "36-second Micro warm-up capture starts this poll before the scored 38-second "
                "capture when the picker renderer is already available"
            ),
            "captures": [],
        }
        angle_samples: list[dict[str, int]] = []
        angle_sampler_stop = threading.Event()
        angle_sampler: threading.Thread | None = None

        def start_angle_sampler(pid: int, state: dict) -> None:
            nonlocal angle_sampler
            if angle_sampler is not None:
                return
            angle_read_midpoint_ns = (
                state["angle_read_started_wall_clock_ns"]
                + state["angle_read_finished_wall_clock_ns"]
            ) // 2
            angle_samples.append(
                {
                    "selected_row": state["selected_row"],
                    "angle_raw_unsigned_degrees": state[
                        "angle_raw_unsigned_degrees"
                    ],
                    "sampled_wall_clock_ns": angle_read_midpoint_ns,
                }
            )
            angle_sampler = threading.Thread(
                target=sample_picker_row_and_angle,
                args=(
                    pid,
                    int(state["preview_child"], 16),
                    angle_sampler_stop,
                    angle_samples,
                ),
                name="mcr06-picker-angle-sampler",
                daemon=True,
            )
            angle_sampler.start()

        warmup_screenshot = run_directory_path / "picker-36s.png"
        warmup = {"second": 36, "expected_row": 0, "status": "not_sampled"}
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
                state = find_selected_preview(
                    pid,
                    0,
                    variants,
                    FIRST_DAT_IDS[0],
                    source_face_metadata,
                    source_vertices,
                )
                if state is None:
                    continue
                start_angle_sampler(pid, state)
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

        row_captures = tuple(
            (second, row, EXPECTED_LABELS[row])
            for second, row in zip((38, 41, 45, 49, 53, 57, 61, 65), range(8))
        )
        for second, expected_row, expected_label in row_captures:
            screenshot = run_directory_path / f"picker-{second}s.png"
            if not wait_for_capture(screenshot, runner):
                report["captures"].append(
                    {"second": second, "error": "capture_missing_or_empty"}
                )
                continue
            screenshot_mtime_ns = screenshot.stat().st_mtime_ns
            capture = {
                "second": second,
                "expected_visible_label": expected_label,
                "expected_row": expected_row,
                "screenshot_bytes": screenshot.stat().st_size,
                "screenshot_sha256": sha256(screenshot.read_bytes()),
                "screenshot_mtime_wall_clock_ns": screenshot_mtime_ns,
                "game_processes": game_processes(runner.pid),
            }
            variants = parse_model_texture_samples(
                dat_bytes, catalog, expected_row
            )
            source_face_metadata = parse_model_face_metadata(
                dat_bytes, catalog, expected_row, variant_index=8
            )
            source_vertices = parse_model_source_vertices(
                dat_bytes, catalog, expected_row, variant_index=8
            )
            for pid, name in capture["game_processes"]:
                state = find_selected_preview(
                    pid,
                    expected_row,
                    variants,
                    FIRST_DAT_IDS[expected_row],
                    source_face_metadata,
                    source_vertices,
                )
                if state is not None:
                    start_angle_sampler(pid, state)
                    angle_read_midpoint_ns = (
                        state["angle_read_started_wall_clock_ns"]
                        + state["angle_read_finished_wall_clock_ns"]
                    ) // 2
                    capture["pid"] = pid
                    capture["process_name"] = name
                    capture["renderer_state"] = state
                    capture["angle_read_midpoint_minus_screenshot_mtime_ms"] = round(
                        (
                            angle_read_midpoint_ns
                            - capture["screenshot_mtime_wall_clock_ns"]
                        )
                        / 1_000_000,
                        3,
                    )
                    nearest_angle = nearest_picker_angle_sample(
                        angle_samples, screenshot_mtime_ns
                    )
                    capture["nearest_runtime_angle_sample_to_screenshot_mtime"] = (
                        nearest_angle
                    )
                    capture["angle_sample_method"] = (
                        "first post-stabilization renderer read"
                        if expected_row == 0
                        else "100-Hz selected-row and angle poll"
                    )
                    break
            if "renderer_state" not in capture:
                capture["error"] = f"selected_row{expected_row}_renderer_not_found"
            report["captures"].append(capture)
            if expected_row == 1:
                repeated_second = 42
                repeated_screenshot = run_directory_path / "picker-42s.png"
                repeat = {
                    "second": repeated_second,
                    "expected_row": 1,
                    "screenshot_bytes": None,
                    "screenshot_sha256": None,
                    "screenshot_mtime_wall_clock_ns": None,
                    "game_processes": [],
                }
                if wait_for_capture(repeated_screenshot, runner):
                    repeated_mtime_ns = repeated_screenshot.stat().st_mtime_ns
                    repeat.update(
                        {
                            "screenshot_bytes": repeated_screenshot.stat().st_size,
                            "screenshot_sha256": sha256(
                                repeated_screenshot.read_bytes()
                            ),
                            "screenshot_mtime_wall_clock_ns": repeated_mtime_ns,
                            "game_processes": game_processes(runner.pid),
                        }
                    )
                    for pid, name in repeat["game_processes"]:
                        repeated_state = find_selected_preview(
                            pid,
                            1,
                            variants,
                            FIRST_DAT_IDS[1],
                            source_face_metadata,
                            source_vertices,
                        )
                        if repeated_state is None:
                            continue
                        repeat["pid"] = pid
                        repeat["process_name"] = name
                        repeat["renderer_state"] = repeated_state
                        repeat[
                            "nearest_runtime_angle_sample_to_screenshot_mtime"
                        ] = nearest_picker_angle_sample(
                            angle_samples, repeated_mtime_ns
                        )
                        break
                    if "renderer_state" not in repeat:
                        repeat["error"] = "selected_row1_renderer_not_found"
                else:
                    repeat["error"] = "capture_missing_or_empty"
                report.setdefault("picker_repeat_captures", []).append(repeat)
            output = run_directory_path / "runtime-picker-material-visibility-probe.json"
            output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            print(
                f"capture={second}s row={capture.get('renderer_state', {}).get('selected_row')} "
                f"textures={capture.get('renderer_state', {}).get('exact_variant_matches_all_textures')}",
                flush=True,
            )
        runner_status = runner.wait()
        angle_sampler_stop.set()
        if angle_sampler is not None:
            angle_sampler.join(timeout=2)

    result_path = run_directory_path / "result.txt"
    report["runner_exit"] = runner_status
    report["runner_result"] = result_path.read_text(errors="replace") if result_path.exists() else None
    report["runner_log"] = temporary_log.read_text(encoding="utf-8", errors="replace")
    output = run_directory_path / "runtime-picker-material-visibility-probe.json"
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    temporary_log.unlink(missing_ok=True)
    print(f"report={output}")
    print((report["runner_result"] or "").strip())
    return 0 if all("renderer_state" in item for item in report["captures"]) else 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit(f"runtime picker probe failed: {error}") from error
