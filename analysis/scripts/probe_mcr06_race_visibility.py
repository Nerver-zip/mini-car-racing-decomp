#!/usr/bin/env python3
"""Read selected renderer materials, source vertex prefixes, and race row-runs.

The pinned Wine runner supplies the private-Xvfb smoke, read-only media checks,
network isolation, bounded timeout, and per-run cleanup. This process reads
selected low-address memory with process_vm_readv; it does not write memory or
store proprietary texture bytes.
"""

from __future__ import annotations

import argparse
import gzip
import json
import math
import os
import shutil
import struct
import subprocess
import threading
import time
from collections import Counter
from pathlib import Path

from PIL import Image, ImageChops

from inspect_mcr06_visibility_resources import parse_visibility_payload
from probe_mcr06_picker_material_visibility import (
    CATALOG_PATH,
    DAT_PATH,
    EXPECTED_LABELS,
    EXPECTED_DAT_SHA256,
    FIRST_DAT_IDS,
    LIVE_VERTEX_RECORD_STRIDE,
    EXPECTED_SELECTORS,
    MODEL_TABLE_OFFSET,
    PICKER_CHILD_OFFSET,
    PICKER_ROW_OFFSET,
    RUN_ROOT,
    compare_source_vertices_to_live_buffer,
    game_processes,
    parse_model_source_vertices,
    parse_model_texture_samples,
    read_private_writable_maps,
    read_remote,
    search_affine_xyz_windows,
    sha256,
    u16,
    u32,
    wait_for_capture,
)


REPO = Path(__file__).resolve().parents[2]
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"


def read_file_access_log(run_dir: Path) -> bytes:
    """Read plain or archived logs, returning the original trace bytes."""
    plain_path = run_dir / "file-access.log"
    if plain_path.is_file():
        return plain_path.read_bytes()
    gzip_path = run_dir / "file-access.log.gz"
    if gzip_path.is_file():
        with gzip.open(gzip_path, "rb") as stream:
            return stream.read()
    raise FileNotFoundError(
        f"missing file-access.log or file-access.log.gz in {run_dir}"
    )


SENDINPUT_HELPER_SOURCE = REPO / "analysis/scripts/mcr03-win32-sendinput.c"
SENDINPUT_HELPER_WRAPPER = REPO / "analysis/raw/mcr03-win32-sendinput.exe"
SENDINPUT_HELPER_BINARY = REPO / "analysis/raw/mcr03-win32-sendinput.exe.so"
DEFAULT_ROW = 2
ROW_TEXTURE_OFFSET = 0x50
ROW_TEXTURE_COUNT_OFFSET = 0x54
ROW_FACE_TABLE_OFFSET = 0x3C
ROW_VERTEX_TABLE_OFFSET = 0x40
ROW_FACE_COUNT_OFFSET = 0x44
ROW_VERTEX_COUNT_OFFSET = 0x48
ROW_FACE_FLAGS_OFFSET = 0x4C
ROW_RUN_TABLE_OFFSET = 0x29C
ROW_RUN_COUNTS_TABLE_OFFSET = 0x2A0
ROW_VISIBILITY_MASK_OFFSET = 0x2A4
ROW_WHEEL_STEERING_OFFSET = 0x284
ROW_WHEEL_SPIN_OFFSET = 0x288
ROW_HEIGHT_OFFSET = 0x154
ROW_RENDER_MODE_OFFSET = 0x174
ROW_OUTPUT_OFFSET = 0x14C
ROW_ORIGIN_X_OFFSET = 0x144
ROW_ORIGIN_Y_OFFSET = 0x148
ROW_SURFACE_WIDTH_OFFSET = 0x150
ROW_SURFACE_HEIGHT_OFFSET = 0x154
ROW_CLIPPED_WIDTH_OFFSET = 0x158
MAX_RUNTIME_ROWS = 1024
MAX_ROW_RUN_WORDS = 4096
MAX_USER_ADDRESS = 0x4000000
MAX_REGION_BYTES = 32 * 1024 * 1024
MAX_SAMPLED_BYTES = 64 * 1024 * 1024
MAX_RENDER_BUFFER_BYTES = 4 * 1024 * 1024
MAX_VISIBILITY_GRID_BYTES = 16 * 1024 * 1024
PICKER_PREVIEW_PANEL_SEARCH_REGION = (390, 220, 610, 350)
VISIBILITY_TIMELINE_CAPTURE_SECONDS = (106, 109, 112, 115, 117)
DRIVE_TIMELINE_CAPTURE_SECONDS = (106, 112, 115, 118, 121, 124, 130)
DRIVE_FORWARD_GATE_AFTER_SECOND = 106
DRIVE_FORWARD_GATE_TIMEOUT_SECONDS = 16
DRIVE_FORWARD_HOLD_MS = 10_000
RACE_CLOCK_REGION = (500, 39, 610, 65)
RACE_CLOCK_MIN_CHANGED_PIXELS = 8
RACE_CLOCK_SAMPLE_INTERVAL_SECONDS = 1.1
RACE_CLOCK_ADVANCES_REQUIRED = 2
ACTIVE_RACE_CLOCK_CAPTURE_SECONDS = (106, 109, 112)
SCENE_ROOT_VTABLE = 0x45CCAC
SCENE_CHILD_VTABLE = 0x45C1C4
SCENE_SELECTOR_FIRST_OFFSET = 0x3054
SCENE_SELECTOR_SECOND_OFFSET = 0x3058
SCENE_STATE_OFFSET = 0x3034
SCENE_CONTEXT_OFFSET = 0x3030
SCENE_CONTEXT_BLOCK_SIZE = 0x2C
SCENE_MAP_LOOKUP_TABLE_ADDRESS = 0x46F488
# FUN_004215c0 uses these two subobjects for the row-run and map render paths.
VISIBILITY_MAP_SUBOBJECT_OFFSET = 0x44C0
SCENE_RENDERER_SUBOBJECT_OFFSET = 0x843C
SCENE_SELECTOR_SAMPLE_INTERVAL_SECONDS = 0.01


def parse_map_call_entry(
    debug_text: str,
    movement_input_sent: bool = False,
) -> dict[str, object] | None:
    """Parse the one-shot WineDbg markers without inferring coordinate units."""
    call_line = next(
        (line for line in debug_text.splitlines() if line.startswith("MCR06_CALL_ENTRY ")),
        None,
    )
    rect_line = next(
        (line for line in debug_text.splitlines() if line.startswith("MCR06_RECT ")),
        None,
    )
    owner_line = next(
        (line for line in debug_text.splitlines() if line.startswith("MCR06_CALL_OWNER ")),
        None,
    )
    if call_line is None or rect_line is None:
        return None

    def fields(line: str) -> dict[str, str]:
        result = {}
        for token in line.split()[1:]:
            if "=" in token:
                key, value = token.split("=", 1)
                result[key] = value
        return result

    call = fields(call_line)
    rect = fields(rect_line)
    owner = fields(owner_line) if owner_line is not None else {}
    call_values = {
        key: int(call[key], 16)
        for key in ("eip", "ecx", "esp", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "a8")
    }
    rectangle = {
        key: int(rect[key], 10)
        for key in ("x0", "y0", "x1", "y1")
    }
    return {
        "function_va": hex(call_values["eip"]),
        "entry_stack_pointer": hex(call_values["esp"]),
        "this_visibility_map_object": hex(call_values["ecx"]),
        "stack_arguments": {
            "param_1_run_records_output": hex(call_values["a1"]),
            "param_2_row_pointer_output": hex(call_values["a2"]),
            "param_3_per_row_scratch_buffer": hex(call_values["a3"]),
            "param_4_scratch_row_stride_words": call_values["a4"],
            "param_4_scratch_row_stride_bytes": call_values["a4"] * 2,
            "param_5_run_count_output": hex(call_values["a5"]),
            "param_6_projected_region_pointer": hex(call_values["a6"]),
            "param_7_projected_x_offset_raw": {
                "hex": hex(call_values["a7"]),
                "unsigned_value": call_values["a7"],
                "units": "unresolved",
            },
            "param_8_projected_y_offset_raw": {
                "hex": hex(call_values["a8"]),
                "unsigned_value": call_values["a8"],
                "units": "unresolved",
            },
        },
        "projected_region": {
            "address": hex(int(rect["ptr"], 16)),
            "signed_i32_endpoints": [
                rectangle["x0"], rectangle["y0"],
                rectangle["x1"], rectangle["y1"],
            ],
            "endpoint_order": "x0,y0,x1,y1",
        },
        "output_pointer_base_cross_check": {
            "from_row_pointer_output_minus_0x450": hex(call_values["a2"] - 0x450),
            "from_run_count_output_minus_0x754": hex(call_values["a5"] - 0x754),
            "matches": call_values["a2"] - 0x450 == call_values["a5"] - 0x754,
        },
        "caller_object": (
            {
                "status": "captured",
                "scene_this": owner.get("scene_this"),
                "scene_visibility_map": owner.get("scene_map"),
                "linked_list_node": owner.get("node"),
                "renderer": owner.get("renderer"),
                "group_byte": int(owner["group"], 10) if "group" in owner else None,
                "scene_map_matches_helper_this": (
                    int(owner["scene_map"], 16) == call_values["ecx"]
                    if "scene_map" in owner
                    else None
                ),
                "lineage_boundary": (
                    "EDI/ESI-derived caller pointers at FUN_0044c0c0 entry; the "
                    "pinned caller reads node+0x0c and node+0x14 immediately after return"
                ),
            }
            if owner.get("renderer") is not None
            else {
                "status": "not_captured",
                "marker": owner_line,
            }
        ),
        "capture_boundary": (
            "one-shot breakpoint after the active-clock gate during the gated-drive window"
            if movement_input_sent
            else "one-shot breakpoint at function entry after the race-start gate"
        ),
    }


def parse_map_call_return(
    debug_text: str,
    run_dir: Path,
    observed_call: dict[str, object] | None,
) -> dict[str, object]:
    """Parse bounded row-run outputs observed at the helper's return site."""
    return_line = next(
        (
            line
            for line in debug_text.splitlines()
            if line.startswith("MCR06_CALL_RETURN return_address=")
        ),
        None,
    )
    failure_line = next(
        (
            line
            for line in debug_text.splitlines()
            if line.startswith("MCR06_CALL_RETURN=")
        ),
        None,
    )
    capture_line = next(
        (
            line
            for line in debug_text.splitlines()
            if line.startswith("MCR06_RETURN_CAPTURE=")
        ),
        None,
    )
    if return_line is None:
        return {
            "status": "failed" if failure_line else "not_captured",
            "failure_marker": failure_line,
            "output_capture_marker": capture_line,
            "interpretation_boundary": (
                "no helper-return marker was captured; entry-only observations "
                "do not establish populated output arrays"
            ),
        }
    tokens: dict[str, str] = {}
    for token in return_line.split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            tokens[key] = value
    try:
        row_word_count_slot0 = int(tokens["row_word_count_slot0"], 10)
    except (KeyError, ValueError):
        row_word_count_slot0 = None
    result: dict[str, object] = {
        "status": "captured",
        "return_address": tokens.get("return_address"),
        "program_counter_at_capture": tokens.get("pc"),
        "return_eax": tokens.get("eax"),
        "row_word_count_pointer": tokens.get("row_word_count_pointer"),
        "row_word_count_slot0": row_word_count_slot0,
        "output_capture_marker": capture_line,
        "interpretation_boundary": (
            "one call-return pause; count-table values are 16-bit output-word "
            "counts, and triples use the pinned helper's left/right/code write order"
        ),
    }
    if capture_line is None or not capture_line.startswith("MCR06_RETURN_CAPTURE=passed"):
        result["output_buffers"] = {"status": "not_captured"}
        return result

    marker_tokens: dict[str, str] = {}
    for token in capture_line.split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            marker_tokens[key] = value
    try:
        declared_record_bytes = int(marker_tokens["records_bytes"], 10)
        row_slots = int(marker_tokens["row_slots"], 10)
        records_base = int(
            str(
                ((observed_call or {}).get("stack_arguments") or {})
                .get("param_1_run_records_output", "")
            ),
            16,
        )
    except (KeyError, ValueError, TypeError):
        result["output_buffers"] = {"status": "invalid_return_capture_metadata"}
        return result
    if not 1 <= row_slots <= 32 or not 0 <= declared_record_bytes <= MAX_RENDER_BUFFER_BYTES:
        result["output_buffers"] = {"status": "return_capture_outside_bounds"}
        return result

    paths = {
        "records": run_dir / "map-call-return-records.bin",
        "row_pointers": run_dir / "map-call-return-row-pointers.bin",
        "row_word_counts": run_dir / "map-call-return-row-word-counts.bin",
    }
    try:
        buffers = {name: path.read_bytes() for name, path in paths.items()}
    except OSError as error:
        result["output_buffers"] = {
            "status": "missing_return_buffer",
            "error": str(error),
        }
        return result
    expected_table_bytes = row_slots * 4
    if (
        len(buffers["records"]) != declared_record_bytes
        or len(buffers["row_pointers"]) != expected_table_bytes
        or len(buffers["row_word_counts"]) != expected_table_bytes
        or declared_record_bytes % 2
    ):
        result["output_buffers"] = {
            "status": "return_buffer_size_mismatch",
            "observed_sizes": {name: len(data) for name, data in buffers.items()},
            "declared_record_bytes": declared_record_bytes,
            "expected_row_table_bytes": expected_table_bytes,
        }
        return result

    row_pointers = [
        item[0] for item in struct.iter_unpack("<I", buffers["row_pointers"])
    ]
    row_word_counts = [
        item[0] for item in struct.iter_unpack("<I", buffers["row_word_counts"])
    ]
    rows: list[dict[str, object]] = []
    for row_index, (pointer, word_count) in enumerate(zip(row_pointers, row_word_counts)):
        row: dict[str, object] = {
            "row_slot": row_index,
            "row_pointer": hex(pointer),
            "row_word_count": word_count,
        }
        offset = pointer - records_base
        if word_count > MAX_ROW_RUN_WORDS or word_count % 3:
            row["status"] = "invalid_word_count"
        elif offset < 0 or offset + word_count * 2 > declared_record_bytes:
            row["status"] = "outside_captured_record_span"
        else:
            words = struct.unpack_from(
                f"<{word_count}H", buffers["records"], offset
            ) if word_count else ()
            row["status"] = "decoded_from_bounded_capture"
            row["record_offset_bytes"] = offset
            row["triples_left_right_code"] = [
                [int(words[i]), int(words[i + 1]), int(words[i + 2])]
                for i in range(0, word_count, 3)
            ]
        rows.append(row)

    result["output_buffers"] = {
        "status": "captured",
        "row_slots_captured": row_slots,
        "records_pointer": hex(records_base),
        "records": {
            "path": paths["records"].name,
            "byte_count": len(buffers["records"]),
            "sha256": sha256(buffers["records"]),
        },
        "row_pointers": {
            "path": paths["row_pointers"].name,
            "byte_count": len(buffers["row_pointers"]),
            "sha256": sha256(buffers["row_pointers"]),
        },
        "row_word_counts": {
            "path": paths["row_word_counts"].name,
            "byte_count": len(buffers["row_word_counts"]),
            "sha256": sha256(buffers["row_word_counts"]),
            "units": "16-bit output words; each visibility triple consumes three words",
        },
        "rows": rows,
        "interpretation_boundary": (
            "only the 32 bounded output slots and record bytes through the last "
            "validated row end are decoded; map-code display semantics remain separate"
        ),
    }
    return result


def parse_mode1_surface_capture(
    debug_text: str,
    run_dir: Path,
) -> dict[str, object]:
    marker = next(
        (
            line.strip()
            for line in debug_text.splitlines()
            if line.startswith("MCR06_MODE1_SURFACE_CAPTURE=")
        ),
        None,
    )
    entry_marker = next(
        (
            line.strip()
            for line in debug_text.splitlines()
            if line.startswith("MCR06_MODE1_SURFACE_ENTRY ")
        ),
        None,
    )
    hint_path = run_dir / "map-call-mode1-surface-hint-used.json"
    if not hint_path.is_file():
        hint_path = run_dir / "map-call-mode1-surface-hint.json"
    hint = None
    if hint_path.is_file():
        try:
            hint = json.loads(hint_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            hint = None
    if marker is None:
        return {
            "status": (
                "failed"
                if entry_marker is not None
                else "not_captured"
                if hint is not None
                else "hint_unavailable"
            ),
            "gdb_entry_marker": entry_marker,
            "hint": hint,
        }
    tokens = {}
    for token in marker.split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            tokens[key] = value
    entry_tokens = {}
    for token in (entry_marker or "").split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            entry_tokens[key] = value
    raw_path = tokens.get("path")
    return {
        "status": "captured" if marker.startswith("MCR06_MODE1_SURFACE_CAPTURE=passed") else "failed",
        "path": Path(raw_path).name if raw_path else None,
        "sha256": tokens.get("sha256"),
        "gdb_entry_marker": entry_marker,
        "gdb_capture_marker": marker,
        "runtime_layout": {
            "renderer_address": entry_tokens.get("renderer"),
            "surface_pointer": entry_tokens.get("pointer"),
            "surface_width": entry_tokens.get("width"),
            "surface_height": entry_tokens.get("height"),
            "clipped_width": entry_tokens.get("clipped_width"),
            "origin_x": entry_tokens.get("origin_x"),
            "origin_y": entry_tokens.get("origin_y"),
            "byte_count": tokens.get("bytes"),
        },
        "hint": hint,
        "capture_boundary": (
            "GDB dumped the renderer mode-1 RGB565 buffer while stopped at "
            "FUN_0044c0c0; the private Xvfb root was captured before detach"
        ),
    }


def parse_post_413a10_capture(
    debug_text: str,
    run_dir: Path,
) -> dict[str, object]:
    """Verify bounded captures taken after FUN_00413a10 returns."""
    owner = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_POST_413A10 pc=")),
        None,
    )
    layout = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_POST_413A10_SURFACE pointer=")),
        None,
    )
    dump = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_POST_413A10_SURFACE_CAPTURE=")),
        None,
    )
    screen = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_POST_413A10_SCREEN_CAPTURE=")),
        None,
    )

    def tokens(line: str | None) -> dict[str, str]:
        parsed = {}
        for token in (line or "").split()[1:]:
            if "=" in token:
                key, value = token.split("=", 1)
                parsed[key] = value
        return parsed

    owner_fields, layout_fields, dump_fields, screen_fields = (
        tokens(line) for line in (owner, layout, dump, screen)
    )
    surface_path = run_dir / "map-call-post-413a10-mode1-surface.rgb565"
    surface_capture: dict[str, object] = {
        "status": "failed",
        "path": surface_path.name,
        "gdb_layout_marker": layout,
        "gdb_dump_marker": dump,
    }
    if dump and "=passed" in dump:
        try:
            raw = surface_path.read_bytes()
        except OSError:
            surface_capture["reason"] = "GDB reported success but the dump file is missing"
        else:
            expected = int(dump_fields.get("bytes", "0"))
            surface_capture.update({
                "status": "captured" if expected == len(raw) else "failed",
                "byte_count": len(raw),
                "sha256": sha256(raw),
                "file_size_matches_gdb": expected == len(raw),
                "runtime_layout": {
                    "renderer_address": owner_fields.get("renderer"),
                    "surface_pointer": layout_fields.get("pointer"),
                    "surface_width": layout_fields.get("width"),
                    "surface_height": layout_fields.get("height"),
                    "clipped_width": layout_fields.get("clipped_width"),
                    "origin_x": layout_fields.get("origin_x"),
                    "origin_y": layout_fields.get("origin_y"),
                    "byte_count": layout_fields.get("bytes"),
                },
            })
    screen_path = run_dir / "map-call-post-413a10-frame.ppm"
    screen_capture: dict[str, object] = {
        "status": "failed",
        "path": screen_path.name,
        "gdb_marker": screen,
    }
    if screen and "=passed" in screen:
        try:
            raw = screen_path.read_bytes()
        except OSError:
            screen_capture["reason"] = "GDB reported success but the frame is missing"
        else:
            screen_capture.update({
                "status": "captured",
                "byte_count": len(raw),
                "sha256": sha256(raw),
            })
    return {
        "status": "captured" if owner else "not_captured",
        "function_va": "0x413a10",
        "return_site_va": "0x423eba",
        "renderer_address": owner_fields.get("renderer"),
        "object_node": owner_fields.get("node"),
        "component_group": owner_fields.get("group"),
        "pc": owner_fields.get("pc"),
        "surface_capture": surface_capture,
        "screen_capture": screen_capture,
        "capture_boundary": (
            "GDB stopped at the caller return site after FUN_00413a10; "
            "this establishes state timing but not exact consumer semantics"
        ),
    }


def parse_scene_array_snapshot(
    debug_text: str,
    run_dir: Path,
) -> dict[str, object]:
    """Validate the bounded per-category scene-array snapshot artifacts."""
    definitions = {
        "type0": 0x2C,
        "type1": 0x1C,
        "type2": 0x1C,
        "type3": 0x28,
        "type4": 0x1C,
    }
    snapshot_line = next(
        (
            line.strip()
            for line in debug_text.splitlines()
            if line.startswith("MCR07_SCENE_ARRAY_SNAPSHOT=")
        ),
        None,
    )

    def fields(line: str) -> dict[str, str]:
        result: dict[str, str] = {}
        for token in line.split()[1:]:
            if "=" in token:
                key, value = token.split("=", 1)
                result[key] = value
        return result

    categories: dict[str, dict[str, object]] = {}
    for category, stride in definitions.items():
        marker = next(
            (
                line.strip()
                for line in debug_text.splitlines()
                if line.startswith(
                    f"MCR07_SCENE_ARRAY_CAPTURE category={category} "
                )
            ),
            None,
        )
        if marker is None:
            categories[category] = {"status": "missing", "stride": stride}
            continue
        values = fields(marker)
        try:
            count = int(values["count"])
            copied = int(values["copied"])
            observed_stride = int(values["stride"])
        except (KeyError, ValueError):
            categories[category] = {"status": "malformed", "marker": marker}
            continue
        artifact_path = run_dir / f"mcr07-scene-array-{category}.bin"
        expected_bytes = copied * stride
        actual_bytes = artifact_path.stat().st_size if artifact_path.is_file() else 0
        artifact_matches = (
            observed_stride == stride
            and expected_bytes == actual_bytes
            and (copied == 0 or artifact_path.is_file())
        )
        status = (
            "captured"
            if values.get("status") == "passed" and artifact_matches
            else "invalid"
        )
        categories[category] = {
            "status": status,
            "count": count,
            "copied": copied,
            "stride": observed_stride,
            "truncated": values.get("truncated") == "1",
            "artifact": artifact_path.name if artifact_path.is_file() else None,
            "artifact_bytes": actual_bytes,
            "artifact_sha256": (
                sha256(artifact_path.read_bytes()) if artifact_path.is_file() else None
            ),
        }
    snapshot_passed = snapshot_line is not None and snapshot_line.startswith(
        "MCR07_SCENE_ARRAY_SNAPSHOT=passed"
    )
    mcr08_events = [
        line.strip()
        for line in debug_text.splitlines()
        if line.startswith("MCR08_")
    ]
    mcr08_artifacts = {}
    for name in (
        "mcr08-scene-view-matrix-f32.bin",
        "mcr08-scene-view-offset-f32.bin",
        "mcr08-vehicle-matrix-184-f32.bin",
        "mcr08-vehicle-matrix-1c4-f32.bin",
        "mcr08-vehicle-matrix-204-f32.bin",
        "mcr08-vehicle-matrix-244-f32.bin",
        "mcr08-composed-frame.ppm",
    ):
        artifact_path = run_dir / name
        mcr08_artifacts[name] = {
            "status": "captured" if artifact_path.is_file() else "missing",
            "bytes": artifact_path.stat().st_size if artifact_path.is_file() else 0,
            "sha256": sha256(artifact_path.read_bytes()) if artifact_path.is_file() else None,
        }
    all_categories_captured = all(
        item.get("status") == "captured" for item in categories.values()
    )
    return {
        "status": "captured" if snapshot_passed and all_categories_captured else "partial",
        "marker": snapshot_line,
        "categories": categories,
        "mcr08_events": mcr08_events,
        "mcr08_artifacts": mcr08_artifacts,
        "capture_boundary": (
            "per-view arrays after FUN_00423a20 projection at VA 0x421880; optional "
            "MCR-08 evidence records the same-iteration tile call, scene view and "
            "vehicle state, post-FUN_00416f50 matrices, and Xvfb root at Flip return"
        ),
    }


def parse_directdraw_flip_capture(
    debug_text: str,
    run_dir: Path,
) -> dict[str, object]:
    """Parse Flip, scene-render target, and post-Flip transfer captures."""
    flip = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_DIRECTDRAW_FLIP_RETURN ")),
        None,
    )
    surface_chain = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_DIRECTDRAW_SURFACE_CHAIN ")),
        None,
    )
    screen = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_DIRECTDRAW_FLIP_FRAME_CAPTURE=")),
        None,
    )
    target_pixel = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_TEXTURE_PIXEL_AT_FLIP_RETURN ")
         or line.startswith("MCR06_TEXTURE_PIXEL_AT_FLIP_RETURN=")),
        None,
    )
    next_scene_render_pixel = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER ")
         or line.startswith("MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER=")
         or line.startswith("MCR06_TEXTURE_PIXEL_AT_NEXT_LOCK ")
         or line.startswith("MCR06_TEXTURE_PIXEL_AT_NEXT_LOCK=")),
        None,
    )
    flip_fields: dict[str, str] = {}
    for token in (flip or "").split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            flip_fields[key] = value
    screen_fields: dict[str, str] = {}
    for token in (screen or "").split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            screen_fields[key] = value
    surface_fields: dict[str, str] = {}
    for token in (surface_chain or "").split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            surface_fields[key] = value
    target_pixel_fields: dict[str, str] = {}
    if target_pixel is not None:
        payload = target_pixel.removeprefix("MCR06_TEXTURE_PIXEL_AT_FLIP_RETURN").lstrip(" =")
        for token in payload.split():
            if "=" in token:
                key, value = token.split("=", 1)
                target_pixel_fields[key] = value
    if "locked_pixel_pointer" in target_pixel_fields:
        target_pixel_fields.setdefault(
            "render_target_pointer",
            target_pixel_fields["locked_pixel_pointer"],
        )
    target_pixel_status = "not_captured"
    if target_pixel is not None:
        if "word" in target_pixel_fields:
            target_pixel_status = "captured"
        elif (
            "outside_scene_render_target" in target_pixel
            or "outside_locked_surface" in target_pixel
        ):
            target_pixel_status = "outside_target_bounds"
    next_scene_render_fields: dict[str, str] = {}
    if next_scene_render_pixel is not None:
        marker_name = (
            "MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER"
            if "MCR06_TEXTURE_PIXEL_AT_NEXT_SCENE_RENDER" in next_scene_render_pixel
            else "MCR06_TEXTURE_PIXEL_AT_NEXT_LOCK"
        )
        payload = next_scene_render_pixel.removeprefix(marker_name).lstrip(" =")
        for token in payload.split():
            if "=" in token:
                key, value = token.split("=", 1)
                next_scene_render_fields[key] = value
    for old_name, new_name in (
        ("locked_pixel_pointer", "render_target_pointer"),
        ("previous_locked_pixel_pointer", "previous_render_target_pointer"),
    ):
        if old_name in next_scene_render_fields and new_name not in next_scene_render_fields:
            next_scene_render_fields[new_name] = next_scene_render_fields[old_name]
    next_scene_render_status = "not_captured"
    if next_scene_render_pixel is not None:
        if "word" in next_scene_render_fields:
            next_scene_render_status = "captured"
        elif (
            "outside_target_bounds" in next_scene_render_pixel
            or "outside_scene_render_target" in next_scene_render_pixel
            or "outside_locked_surface" in next_scene_render_pixel
        ):
            next_scene_render_status = "outside_target_bounds"
    next_scene_render_frame_path = run_dir / "map-call-next-scene-render-frame.ppm"
    legacy_next_lock_frame_path = run_dir / "map-call-next-lock-frame.ppm"
    if not next_scene_render_frame_path.is_file() and legacy_next_lock_frame_path.is_file():
        next_scene_render_frame_path = legacy_next_lock_frame_path
    next_scene_render_frame_marker = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_NEXT_SCENE_RENDER_FRAME_CAPTURE=")
         or line.startswith("MCR06_NEXT_LOCK_FRAME_CAPTURE=")),
        None,
    )
    next_scene_render_frame_capture: dict[str, object] = {
        "status": "not_captured",
        "path": next_scene_render_frame_path.name,
        "gdb_marker": next_scene_render_frame_marker,
    }
    if next_scene_render_frame_path.is_file():
        try:
            next_scene_render_image = Image.open(next_scene_render_frame_path).convert("RGB")
            xy = (
                [int(next_scene_render_fields["x"]), int(next_scene_render_fields["y"])]
                if "x" in next_scene_render_fields and "y" in next_scene_render_fields
                else None
            )
            next_scene_render_frame_capture.update({
                "status": "captured",
                "byte_count": next_scene_render_frame_path.stat().st_size,
                "sha256": sha256(next_scene_render_frame_path.read_bytes()),
                "dimensions": list(next_scene_render_image.size),
                "target_pixel_rgb": (
                    list(next_scene_render_image.getpixel(tuple(xy)))
                    if xy is not None
                    and 0 <= xy[0] < next_scene_render_image.width
                    and 0 <= xy[1] < next_scene_render_image.height
                    else None
                ),
            })
        except OSError as error:
            next_scene_render_frame_capture["reason"] = str(error)

    surface_transfer_calls: list[dict[str, str]] = []
    for marker_name, operation, callsite in (
        ("MCR06_BLTFAST_CALL", "BltFast", "0x441b8b"),
        ("MCR06_BLT_CALL", "Blt", "0x441e39"),
    ):
        marker = next(
            (line.strip() for line in debug_text.splitlines()
             if line.startswith(f"{marker_name} ")
             or line.startswith(f"{marker_name}=")),
            None,
        )
        if marker is None:
            continue
        transfer_fields: dict[str, str] = {
            "operation": operation,
            "callsite_va": callsite,
            "status": "captured",
        }
        marker_payload = marker[len(marker_name):].strip()
        for token in marker_payload.split():
            if "=" in token:
                key, value = token.split("=", 1)
                if key:
                    transfer_fields[key] = value
                else:
                    transfer_fields["capture_status"] = value
        transfer_fields["gdb_marker"] = marker
        surface_transfer_calls.append(transfer_fields)

    bltfast_return = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_BLTFAST_RETURN ")
         or line.startswith("MCR06_BLTFAST_RETURN=")),
        None,
    )
    bltfast_return_fields: dict[str, str] = {}
    if bltfast_return is not None:
        payload = bltfast_return.removeprefix("MCR06_BLTFAST_RETURN").lstrip(" =")
        for token in payload.split():
            if "=" in token:
                key, value = token.split("=", 1)
                bltfast_return_fields[key] = value
    bltfast_return_status = "not_captured"
    if bltfast_return is not None:
        if "hresult" in bltfast_return_fields:
            bltfast_return_status = "captured"
        elif "target_outside_bound" in bltfast_return:
            bltfast_return_status = "captured_target_outside_bound"
    bltfast_frame_path = run_dir / "map-call-post-bltfast-return-frame.ppm"
    bltfast_frame_marker = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_BLTFAST_RETURN_FRAME_CAPTURE=")),
        None,
    )
    bltfast_frame_capture: dict[str, object] = {
        "status": "not_captured",
        "path": bltfast_frame_path.name,
        "gdb_marker": bltfast_frame_marker,
    }
    if bltfast_frame_path.is_file():
        try:
            bltfast_image = Image.open(bltfast_frame_path).convert("RGB")
            xy = (
                [int(bltfast_return_fields["x"]), int(bltfast_return_fields["y"])]
                if "x" in bltfast_return_fields and "y" in bltfast_return_fields
                else None
            )
            bltfast_frame_capture.update({
                "status": "captured",
                "byte_count": bltfast_frame_path.stat().st_size,
                "sha256": sha256(bltfast_frame_path.read_bytes()),
                "dimensions": list(bltfast_image.size),
                "target_pixel_rgb": (
                    list(bltfast_image.getpixel(tuple(xy)))
                    if xy is not None
                    and 0 <= xy[0] < bltfast_image.width
                    and 0 <= xy[1] < bltfast_image.height
                    else None
                ),
            })
        except OSError as error:
            bltfast_frame_capture["reason"] = str(error)

    path = run_dir / "map-call-post-flip-frame.ppm"
    report: dict[str, object] = {
        "status": "not_captured" if flip is None else "failed",
        "function_wrapper_va": "0x441650",
        "directdraw_flip_call_site_va": "0x42190e",
        "return_site_va": flip_fields.get("return_site", "0x421913"),
        "program_counter": flip_fields.get("pc"),
        "wrapper_return_eax": flip_fields.get("wrapper_return_eax"),
        "resolved_target_pixel_at_flip": {
            "status": target_pixel_status,
            "screen_xy": (
                [int(target_pixel_fields["x"]), int(target_pixel_fields["y"])]
                if "x" in target_pixel_fields and "y" in target_pixel_fields
                else None
            ),
            "fields": target_pixel_fields,
            "gdb_marker": target_pixel,
            "capture_boundary": (
                "renderer RGB565 target word sampled at main-view Flip return; "
                "the target pointer is correlated to renderer +0x104/+0x108"
            ),
        },
        "same_screen_pixel_at_next_scene_render": {
            "status": next_scene_render_status,
            "screen_xy": (
                [int(next_scene_render_fields["x"]), int(next_scene_render_fields["y"])]
                if "x" in next_scene_render_fields and "y" in next_scene_render_fields
                else None
            ),
            "fields": next_scene_render_fields,
            "gdb_marker": next_scene_render_pixel,
            "capture_boundary": (
                "same screen coordinate sampled from the render-target pointer passed "
                "to the next FUN_00423c50 scene-render call after the traced Flip return"
            ),
        },
        "next_scene_render_root_capture": next_scene_render_frame_capture,
        "surface_chain_gdb_marker": surface_chain,
        "surface_chain": {
            "manager": surface_fields.get("manager"),
            "flip_surface_com": surface_fields.get("flip_surface_com"),
            "lock_surface_com": surface_fields.get("lock_surface_com"),
            "other_surface_com": surface_fields.get("other_surface_com"),
            "current_unlock_surface_com": surface_fields.get("current_unlock_surface_com"),
            "render_target_pointer": surface_fields.get(
                "render_target_pointer",
                surface_fields.get("locked_pixel_pointer"),
            ),
            "flip_equals_lock": surface_fields.get("flip_equals_lock"),
            "flip_equals_other": surface_fields.get("flip_equals_other"),
            "status": "captured" if surface_chain else "not_captured",
        },
        "surface_transfer_calls": surface_transfer_calls,
        "bltfast_return": {
            "status": bltfast_return_status,
            "fields": bltfast_return_fields,
            "gdb_marker": bltfast_return,
            "capture_boundary": (
                "HRESULT and tracked resolve-target word sampled at the caller's "
                "first instruction after the pinned BltFast vtable call"
            ),
        },
        "post_bltfast_return_root_capture": bltfast_frame_capture,
        "surface_transfer_capture_boundary": (
            "one-shot BltFast and Blt callsite breakpoints were enabled after "
            "the gated FUN_0044c0c0 entry and before the main-view Flip return; "
            "an empty list means neither pinned callsite was observed in that interval"
        ),
        "path": path.name,
        "flip_gdb_marker": flip,
        "screen_capture_marker": screen,
        "capture_boundary": (
            "private Xvfb root captured after FUN_00441650 returned from the "
            "main-view IDirectDrawSurface::Flip call"
        ),
    }
    if screen and "=passed" in screen:
        try:
            raw = path.read_bytes()
        except OSError:
            report["reason"] = "capture helper reported success but the frame is missing"
        else:
            actual_hash = sha256(raw)
            report.update({
                "status": "captured" if actual_hash == screen_fields.get("sha256") else "failed",
                "byte_count": len(raw),
                "sha256": actual_hash,
                "file_hash_matches_marker": actual_hash == screen_fields.get("sha256"),
            })
    return report


def parse_projected_face_target_capture(
    debug_text: str,
    run_dir: Path,
    stage: str,
) -> dict[str, object]:
    marker = f"MCR06_PROJECTED_FACE_TARGET_{stage}"
    state_line = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith(marker + " pointer=")),
        None,
    )
    capture_line = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith(marker + "_CAPTURE=")),
        None,
    )

    def tokens(line: str | None) -> dict[str, str]:
        result = {}
        for token in (line or "").split()[1:]:
            if "=" in token:
                key, value = token.split("=", 1)
                result[key] = value
        return result

    state = tokens(state_line)
    capture = tokens(capture_line)
    suffix = "entry" if stage == "ENTRY" else "post-413a10"
    path = run_dir / f"map-call-{suffix}-projected-face-target.rgb565"
    report: dict[str, object] = {
        "status": "not_captured" if state_line is None else "failed",
        "stage": stage,
        "fields": {
            "target_pointer": state.get("pointer"),
            "pitch_words": state.get("pitch_words"),
            "row_limit": state.get("row_limit"),
            "renderer_mode_0x100": state.get("mode"),
            "region_xyxy": state.get("region_xyxy"),
            "region_width": state.get("region_width"),
            "region_height": state.get("region_height"),
            "byte_count": state.get("bytes"),
        },
        "path": path.name,
        "gdb_state_marker": state_line,
        "gdb_capture_marker": capture_line,
    }
    if capture_line and "=passed" in capture_line:
        try:
            raw = path.read_bytes()
        except OSError:
            report["reason"] = "GDB reported success but target buffer file is missing"
        else:
            expected_bytes = int(capture.get("bytes", "0"))
            report.update({
                "status": "captured" if len(raw) == expected_bytes else "failed",
                "byte_count": len(raw),
                "sha256": sha256(raw),
                "file_size_matches_gdb": len(raw) == expected_bytes,
            })
    return report


def parse_textured_face_consumer_trace(
    debug_text: str,
    target_screen_xy: tuple[int, int] | None = None,
) -> dict[str, object]:
    """Summarize one bounded live textured-face-to-resolve debugger trace."""
    prefixes = {
        "face_entry": "MCR06_TEXTURE_FACE_ENTRY renderer=",
        "descriptor": "MCR06_TEXTURE_FACE_DESCRIPTOR ",
        "uv": "MCR06_TEXTURE_FACE_UV ",
        "sample": "MCR06_TEXTURE_SAMPLE ",
        "pixel_store": "MCR06_TEXTURE_PIXEL_STORE ",
        "pixel_coordinate": "MCR06_TEXTURE_PIXEL_COORD ",
        "resolve_entry": "MCR06_TEXTURE_RESOLVE_ENTRY ",
        "resolve_pixel_pending": "MCR06_TEXTURE_RESOLVE_PIXEL_PENDING ",
        "resolve_pixel_return": "MCR06_TEXTURE_RESOLVE_PIXEL_RETURN ",
        "target_match": "MCR06_TEXTURE_FACE_TARGET_MATCH ",
        "target_not_found": "MCR06_TEXTURE_FACE_TARGET=not_found ",
    }
    markers: dict[str, str | None] = {}
    for name, prefix in prefixes.items():
        markers[name] = next(
            (line.strip() for line in debug_text.splitlines() if line.startswith(prefix)),
            None,
        )
    corners = [
        line.strip()
        for line in debug_text.splitlines()
        if line.startswith("MCR06_TEXTURE_FACE_CORNER ")
    ]
    resolve_return = markers["resolve_pixel_return"] or ""
    if "expected_matches=1" in resolve_return:
        status = "resolved_pixel_matches_rgb565_pair_average"
    elif markers["resolve_pixel_return"]:
        status = "resolved_pixel_captured"
    elif markers["pixel_store"]:
        status = "textured_pixel_store_captured_no_resolve_return"
    elif markers["face_entry"]:
        status = "textured_face_captured_no_pixel_store"
    else:
        status = "not_captured"
    return {
        "status": status,
        **markers,
        "target_request": (
            {
                "screen_xy": list(target_screen_xy),
                "status": "matched"
                if markers["target_match"]
                else "not_found_before_flip"
                if markers["target_not_found"]
                else "no_target_marker",
                "coordinate_mapping": (
                    "mode-1 scratch word pair mapped through renderer origin; "
                    "source_x // 2 and source_y are the observed resolver coordinates"
                ),
            }
            if target_screen_xy is not None
            else None
        ),
        "corners": corners,
        "capture_boundary": (
            "one face passed through FUN_004142e0; the texel read, post-store word, "
            "and optional FUN_00414d00 return are captured at pinned instruction sites"
        ),
        "interpretation_boundary": (
            "the scanline face UVs and transformed-corner fields are direct runtime "
            "observations; RGB565 resolve equality validates one target pixel only"
        ),
    }


def parse_scene_render_target_binding(debug_text: str) -> dict[str, object]:
    line = next(
        (line.strip() for line in debug_text.splitlines()
         if line.startswith("MCR06_SCENE_RENDER_TARGET_CORRELATION ")
         or line.startswith("MCR06_VIEW_QUEUE_CORRELATION ")),
        None,
    )
    if line is None:
        return {"status": "not_captured"}
    values = {}
    for token in line.split()[1:]:
        if "=" in token:
            key, value = token.split("=", 1)
            values[key] = value
    scene_matches = values.get("scene_matches") == "1"
    target_matches = values.get("target_matches", values.get("surface_matches")) == "1"
    pitch_matches = values.get("pitch_matches") == "1"
    render_target_pointer = values.get(
        "render_target_pointer",
        values.get("locked_surface_pointer"),
    )
    target_pitch_words = values.get("target_pitch_words", values.get("half_pitch"))
    return {
        "status": "matched" if scene_matches and target_matches and pitch_matches else "partial_match",
        "scene_render_call_this": values.get("caller_this", values.get("view_this")),
        "scene_render_call_return_address": values.get("return_address"),
        "render_target_pointer_argument": render_target_pointer,
        "target_pitch_words_argument": target_pitch_words,
        "map_helper_scene_this": values.get("helper_scene"),
        "renderer_plus_0x104_pointer": values.get("renderer_target_pointer"),
        "renderer_plus_0x108_pitch_words": values.get("renderer_pitch_words"),
        "matches": {
            "scene_this_matches_helper": scene_matches,
            "target_pointer_matches_renderer": target_matches,
            "target_pitch_matches_renderer": pitch_matches,
        },
        "static_basis": {
            "FUN_004215c0_evidence": "ev_14d228ca4e6502b423204254e9ebddbcdd7bb34a503dcb32bcc2cdcba72eb735",
            "FUN_00423c50_evidence": "ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a",
            "FUN_00441710_evidence": "ev_9fe633a7b6322b8a0f2d3c9c4ec8fbdfc8969b51a4bbe0b464bd17b907823614",
            "callsite_va": "0x421880",
            "caller_return_address_va": "0x421885",
            "canonical_executable_sha256": EXPECTED_EXE_SHA256,
        },
        "gdb_marker": line,
        "interpretation_boundary": (
            "live equality check between FUN_00423c50's incoming scene render-target "
            "pointer/word pitch and renderer fields read by FUN_00417050; this callsite "
            "is not a DirectDraw Lock call, and surface presentation timing remains separate"
        ),
    }


def integrate_map_call_entry(
    report: dict[str, object],
    debug_text: str,
    movement_input_sent: bool = False,
) -> None:
    """Keep call-local values separate from scheduled post-render samples."""
    observation = parse_map_call_entry(debug_text, movement_input_sent)
    if observation is None:
        return
    helper_report = report.get("map_helper_call_entry")
    if not isinstance(helper_report, dict):
        return
    helper_report["observed_call"] = observation

    call_map = observation["this_visibility_map_object"]
    pointer_correlations = []
    seen_captures = set()
    target_captures: list[dict[str, object]] = []
    capture = report.get("capture")
    if isinstance(capture, dict):
        target_captures.append(capture)
    for name in ("visibility_timeline", "drive_timeline"):
        timeline = report.get(name)
        if isinstance(timeline, list):
            target_captures.extend(item for item in timeline if isinstance(item, dict))

    for capture in target_captures:
        capture_key = (
            capture.get("label"),
            capture.get("second"),
            capture.get("screenshot_sha256"),
        )
        if capture_key in seen_captures:
            continue
        seen_captures.add(capture_key)
        for renderer in capture.get("renderers", []):
            map_call = renderer.get("visibility_map_call")
            if not isinstance(map_call, dict):
                continue
            runtime_args = map_call.get("fun_0044c0c0_arguments")
            sample_map = (
                runtime_args.get("this_visibility_map_object")
                if isinstance(runtime_args, dict)
                else None
            )
            if sample_map is not None:
                pointer_correlations.append(
                    {
                        "capture_label": capture.get("label"),
                        "runner_second": capture.get("second"),
                        "screenshot_sha256": capture.get("screenshot_sha256"),
                        "renderer_address": renderer.get("renderer_address"),
                        "post_render_map_object": sample_map,
                        "matches_call_entry_map_object": sample_map == call_map,
                    }
                )

    helper_report["post_render_map_pointer_correlations"] = pointer_correlations
    helper_report["argument_sample_boundary"] = {
        "call_entry_rectangle_and_offsets_attached_to_scheduled_samples": False,
        "scheduled_memory_samples_frame_locked_to_call_entry": False,
        "note": (
            "Call-local rectangle and X/Y values belong only to observed_call; "
            "scheduled post-render samples retain their independently sampled values."
        ),
    }


def plausible_pointer(value: int) -> bool:
    return 0x10000 <= value < MAX_USER_ADDRESS and value % 4 == 0


def plausible_address(value: int) -> bool:
    return 0x10000 <= value < MAX_USER_ADDRESS


def find_scene_selector_roots(pid: int) -> list[dict[str, object]]:
    """Find the live root/child pair by vtables and the picker row table."""
    roots = []
    marker = struct.pack("<I", SCENE_ROOT_VTABLE)
    try:
        writable_maps = read_private_writable_maps(pid)
    except OSError:
        return roots
    for region in writable_maps:
        data = region["data"]
        cursor = 0
        while True:
            offset = data.find(marker, cursor)
            if offset < 0:
                break
            cursor = offset + 4
            child_offset = offset + PICKER_CHILD_OFFSET
            if (
                (region["low"] + offset) & 3
                or child_offset + 0x16D0 > len(data)
                or u32(data, child_offset) != SCENE_CHILD_VTABLE
            ):
                continue
            selected_row = u32(data, child_offset + PICKER_ROW_OFFSET)
            table = u32(data, child_offset + MODEL_TABLE_OFFSET)
            if selected_row >= len(EXPECTED_LABELS) or not plausible_pointer(table):
                continue
            table_data = read_remote(pid, table, 8 * 108)
            if table_data is None:
                continue
            selectors = [u32(table_data, index * 108 + 0x10) for index in range(8)]
            if selectors != EXPECTED_SELECTORS:
                continue
            roots.append(
                {
                    "pid": pid,
                    "root": region["low"] + offset,
                    "child": region["low"] + child_offset,
                    "table": table,
                    "selected_row_at_discovery": selected_row,
                    "model_selectors": selectors,
                }
            )
    return roots


def sample_scene_selector_pair(
    runner_pid: int,
    run_dir: Path,
    stop: threading.Event,
    result: dict[str, object],
) -> None:
    """Poll scene selector candidates and child+0x1820 row from the runner."""
    output = run_dir / "scene-selector-pair-fast-poll.jsonl"
    counts: Counter[tuple[int, int]] = Counter()
    candidate_row_counts: Counter[int | None] = Counter()
    transitions = []
    candidate_row_transitions = []
    candidates: list[dict[str, object]] = []
    scanned_pids: set[int] = set()
    scan_attempts = 0
    sample_records = 0
    jsonl_records = 0
    saw_game_process = False
    previous_pairs: dict[tuple[int, int], tuple[int, int]] = {}
    previous_candidate_rows: dict[tuple[int, int], int] = {}
    candidate_snapshots: Counter[str] = Counter()
    next_scan = 0.0
    next_sample = 0.0

    with output.open("w", encoding="utf-8") as stream:
        while not stop.is_set():
            now = time.monotonic()
            processes = game_processes(runner_pid)
            if processes:
                saw_game_process = True
            elif saw_game_process:
                break
            if not processes and not Path("/proc", str(runner_pid)).exists():
                break

            for pid, _name in processes:
                if pid in scanned_pids or now < next_scan:
                    continue
                next_scan = now + 1.0
                scan_attempts += 1
                roots = find_scene_selector_roots(pid)
                if roots:
                    scanned_pids.add(pid)
                    candidates.extend(roots)

            if candidates and now >= next_sample:
                next_sample = now + SCENE_SELECTOR_SAMPLE_INTERVAL_SECONDS
                wall_time_ns = time.time_ns()
                monotonic_ns = time.monotonic_ns()
                for candidate in candidates:
                    pid = int(candidate["pid"])
                    root = int(candidate["root"])
                    child = int(candidate["child"])
                    state = read_remote(
                        pid, root + SCENE_CONTEXT_OFFSET, SCENE_CONTEXT_BLOCK_SIZE
                    )
                    selected_row_data = read_remote(
                        pid, child + PICKER_ROW_OFFSET, 4
                    )
                    map_lookup_data = read_remote(
                        pid, SCENE_MAP_LOOKUP_TABLE_ADDRESS, 12
                    )
                    root_vtable_data = read_remote(pid, root, 4)
                    child_vtable_data = read_remote(pid, child, 4)
                    if state is None:
                        record = {
                            "wall_time_ns": wall_time_ns,
                            "monotonic_ns": monotonic_ns,
                            "pid": pid,
                            "root": hex(root),
                            "status": "root_state_unreadable",
                        }
                    else:
                        first = u32(
                            state,
                            SCENE_SELECTOR_FIRST_OFFSET - SCENE_CONTEXT_OFFSET,
                        )
                        second = u32(
                            state,
                            SCENE_SELECTOR_SECOND_OFFSET - SCENE_CONTEXT_OFFSET,
                        )
                        state_value = u32(
                            state, SCENE_STATE_OFFSET - SCENE_CONTEXT_OFFSET
                        )
                        context_value = u32(state, 0)
                        map_context = u32(
                            state, 0x3044 - SCENE_CONTEXT_OFFSET
                        )
                        selector_input = u32(
                            state, 0x304C - SCENE_CONTEXT_OFFSET
                        )
                        map_lookup_values = (
                            list(struct.unpack("<3I", map_lookup_data))
                            if map_lookup_data is not None
                            else None
                        )
                        selected_row = (
                            u32(selected_row_data, 0)
                            if selected_row_data is not None
                            else None
                        )
                        pair_key = (pid, root)
                        candidate_row_counts[selected_row] += 1
                        previous_candidate_row = previous_candidate_rows.get(pair_key)
                        if (
                            previous_candidate_row is not None
                            and selected_row is not None
                            and previous_candidate_row != selected_row
                        ):
                            candidate_row_transitions.append(
                                {
                                    "wall_time_ns": wall_time_ns,
                                    "pid": pid,
                                    "root": hex(root),
                                    "child": hex(child),
                                    "from": previous_candidate_row,
                                    "to": selected_row,
                                    "selector_pair": [first, second],
                                    "state_3034": state_value,
                                }
                            )
                        if selected_row is not None:
                            previous_candidate_rows[pair_key] = selected_row
                        pair = (first, second)
                        counts[pair] += 1
                        previous = previous_pairs.get(pair_key)
                        if previous is not None and previous != pair:
                            transitions.append(
                                {
                                    "wall_time_ns": wall_time_ns,
                                    "pid": pid,
                                    "root": hex(root),
                                    "from": list(previous),
                                    "to": list(pair),
                                    "state_3034": state_value,
                                    "selected_row": selected_row,
                                }
                            )
                        previous_pairs[pair_key] = pair
                        selector_snapshot = {
                            "candidate_child_row_value": selected_row,
                            "context_3030": context_value,
                            "state_3034": state_value,
                            "context_3044": map_context,
                            "selector_input_304c": selector_input,
                            "selector_3054": first,
                            "selector_3058": second,
                            "map_lookup_table_160_162": map_lookup_values,
                        }
                        candidate_snapshots[
                            json.dumps(selector_snapshot, sort_keys=True)
                        ] += 1
                        record = {
                            "wall_time_ns": wall_time_ns,
                            "monotonic_ns": monotonic_ns,
                            "pid": pid,
                            "root": hex(root),
                            "child": hex(child),
                            "root_vtable": (
                                hex(u32(root_vtable_data, 0))
                                if root_vtable_data is not None
                                else None
                            ),
                            "child_vtable": (
                                hex(u32(child_vtable_data, 0))
                                if child_vtable_data is not None
                                else None
                            ),
                            **selector_snapshot,
                            "selector_3054": first,
                            "selector_3058": second,
                            "selected_row": selected_row,
                        }
                        sample_records += 1
                    stream.write(json.dumps(record, separators=(",", ":")) + "\n")
                    jsonl_records += 1
                if sample_records % 250 == 0:
                    stream.flush()
            time.sleep(0.002)
        stream.flush()

    summary = {
        "status": "sampled" if sample_records else "no_validated_root_found",
        "runner_pid": runner_pid,
        "scan_attempts": scan_attempts,
        "sample_records": sample_records,
        "jsonl_records": jsonl_records,
        "sampling_interval_ms": SCENE_SELECTOR_SAMPLE_INTERVAL_SECONDS * 1000,
        "root_identity_rule": (
            "0x45ccac root vtable, 0x45c1c4 child vtable, and the observed "
            "eight-entry model selector table [8,1,2,3,4,5,6,7]"
        ),
        "selector_field_offsets": [
            hex(SCENE_SELECTOR_FIRST_OFFSET),
            hex(SCENE_SELECTOR_SECOND_OFFSET),
        ],
        "candidate_child_row_field": {
            "address_rule": f"child+{hex(PICKER_ROW_OFFSET)}",
            "semantic_status": (
                "candidate field; validate against the displayed picker label and "
                "selected race renderer for each run"
            ),
        },
        "observed_candidate_child_row_counts": [
            {"row": row, "sample_count": count}
            for row, count in sorted(
                candidate_row_counts.items(),
                key=lambda item: (item[0] is None, -1 if item[0] is None else item[0]),
            )
        ],
        "candidate_child_row_transitions": candidate_row_transitions,
        "candidate_roots": [
            {
                **candidate,
                "root": hex(int(candidate["root"])),
                "child": hex(int(candidate["child"])),
                "table": hex(int(candidate["table"])),
            }
            for candidate in candidates
        ],
        "observed_pair_counts": [
            {"pair": list(pair), "sample_count": count}
            for pair, count in sorted(counts.items())
        ],
        "observed_candidate_field_snapshots": [
            {**json.loads(snapshot), "sample_count": count}
            for snapshot, count in sorted(candidate_snapshots.items())
        ],
        "pair_transitions": transitions,
        "samples_path": str(output),
        "samples_sha256": (
            sha256(output.read_bytes()) if output.is_file() else None
        ),
    }
    summary_path = run_dir / "scene-selector-pair-fast-poll-summary.json"
    summary_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    result["summary"] = summary


def s32(data: bytes, offset: int) -> int:
    value = u32(data, offset)
    return value - (1 << 32) if value & 0x80000000 else value


def average_rgb565_pair(left: int, right: int, background: int = 0) -> int:
    """Match FUN_00414d00's per-channel RGB565 averaging and zero fallback."""
    if left == 0:
        left = background
    if right == 0:
        right = background
    red = (((left & 0xF800) + (right & 0xF800)) >> 1) & 0xF800
    green = (((left & 0x07E0) + (right & 0x07E0)) >> 1) & 0x07E0
    blue = (((left & 0x001F) + (right & 0x001F)) >> 1) & 0x001F
    return red | green | blue


def average_rgb565_quad(
    samples: tuple[int, int, int, int] | list[int], background: int = 0
) -> int:
    """Match the picker's masked 2x2 average and zero-underlay rule."""
    if len(samples) != 4:
        raise ValueError("a mode-2 output pixel requires exactly four samples")
    values = [background if sample == 0 else sample for sample in samples]
    red = (sum(sample & 0xF800 for sample in values) >> 2) & 0xF800
    green = (sum(sample & 0x07E0 for sample in values) >> 2) & 0x07E0
    blue = (sum(sample & 0x001F for sample in values) >> 2) & 0x001F
    return red | green | blue


def decode_rgb565(pixel: int) -> tuple[int, int, int]:
    red = (pixel >> 11) & 0x1F
    green = (pixel >> 5) & 0x3F
    blue = pixel & 0x1F
    return (
        (red << 3) | (red >> 2),
        (green << 2) | (green >> 4),
        (blue << 3) | (blue >> 2),
    )


def summarize_active_race_clock_progression(
    images: list[Image.Image],
) -> dict[str, object]:
    """Require two successive advancing HUD-clock observations in captures."""
    if len(images) < RACE_CLOCK_ADVANCES_REQUIRED + 1:
        return {
            "passed": False,
            "changed_pixels_between_captures": [],
            "successive_advances_required": RACE_CLOCK_ADVANCES_REQUIRED,
            "minimum_changed_pixels_per_interval": RACE_CLOCK_MIN_CHANGED_PIXELS,
        }
    clock_images = []
    for image in images:
        if image.width < RACE_CLOCK_REGION[2] or image.height < RACE_CLOCK_REGION[3]:
            return {
                "passed": False,
                "changed_pixels_between_captures": [],
                "failure": "capture is smaller than the HUD clock region",
                "successive_advances_required": RACE_CLOCK_ADVANCES_REQUIRED,
                "minimum_changed_pixels_per_interval": RACE_CLOCK_MIN_CHANGED_PIXELS,
            }
        clock_images.append(image.convert("RGB").crop(RACE_CLOCK_REGION))
    changes = []
    for previous, current in zip(clock_images, clock_images[1:]):
        difference = ImageChops.difference(previous, current)
        changes.append(
            sum(
                pixel != (0, 0, 0)
                for pixel in difference.get_flattened_data()
            )
        )
    advancing = [
        count >= RACE_CLOCK_MIN_CHANGED_PIXELS for count in changes
    ]
    passed = any(
        all(advancing[index:index + RACE_CLOCK_ADVANCES_REQUIRED])
        for index in range(len(advancing) - RACE_CLOCK_ADVANCES_REQUIRED + 1)
    )
    return {
        "passed": passed,
        "changed_pixels_between_captures": changes,
        "successive_advances_required": RACE_CLOCK_ADVANCES_REQUIRED,
        "minimum_changed_pixels_per_interval": RACE_CLOCK_MIN_CHANGED_PIXELS,
    }


def summarize_mode1_surface(
    pid: int,
    surface_pointer: int,
    surface_width: int,
    surface_height: int,
    clipped_width: int,
    origin_x: int,
    origin_y: int,
    renderer_mode: int,
    screenshot: Image.Image,
    surface_bytes: bytes | None = None,
) -> dict[str, object]:
    report: dict[str, object] = {
        "status": "unavailable",
        "surface_pointer": hex(surface_pointer),
        "surface_width": surface_width,
        "surface_height": surface_height,
        "clipped_width": clipped_width,
        "origin_xy": [origin_x, origin_y],
        "renderer_mode": renderer_mode,
    }
    if renderer_mode != 1:
        return {**report, "status": "unsupported_renderer_mode"}
    if (
        not plausible_pointer(surface_pointer)
        or surface_width <= 0
        or surface_height <= 0
        or surface_width & 1
        or clipped_width <= 0
        or clipped_width & 1
    ):
        return {**report, "status": "invalid_surface_layout"}
    byte_count = surface_width * surface_height * 2
    if byte_count > MAX_RENDER_BUFFER_BYTES:
        return {
            **report,
            "status": "surface_exceeds_read_limit",
            "byte_count": byte_count,
            "byte_limit": MAX_RENDER_BUFFER_BYTES,
        }
    pixels = surface_bytes
    sample_source = "provided_runtime_sample" if pixels is not None else "direct_process_read"
    if pixels is not None and len(pixels) != byte_count:
        return {
            **report,
            "status": "provided_surface_sample_size_mismatch",
            "byte_count": byte_count,
            "provided_byte_count": len(pixels),
        }
    if pixels is None:
        pixels = read_remote(pid, surface_pointer, byte_count)
    if pixels is None:
        return {**report, "status": "surface_unreadable", "byte_count": byte_count}

    words = list(struct.iter_unpack("<H", pixels))
    words = [word[0] for word in words]
    nonzero = [index for index, pixel in enumerate(words) if pixel != 0]
    unique_nonzero = len(set(words) - {0})
    if nonzero:
        xs = [index % surface_width for index in nonzero]
        ys = [index // surface_width for index in nonzero]
        buffer_bounds = [min(xs), min(ys), max(xs) + 1, max(ys) + 1]
    else:
        buffer_bounds = None
    output_width = clipped_width // 2
    output_height = surface_height
    output_rect = [
        origin_x,
        origin_y,
        origin_x + output_width,
        origin_y + output_height,
    ]
    report.update(
        {
            "status": "sampled",
            "bits_per_pixel": 16,
            "pixel_format": "RGB565",
            "byte_count": byte_count,
            "surface_sample_source": sample_source,
            "buffer_sha256": sha256(pixels),
            "nonzero_pixel_count": len(nonzero),
            "unique_nonzero_color_count": unique_nonzero,
            "nonzero_buffer_bounds_xyxy": buffer_bounds,
            "mode1_output_rect_xyxy": output_rect,
            "mode1_output_extent_from_width_and_height": [output_width, output_height],
            "screen_comparison": {"status": "not_compared"},
        }
    )
    left, top, right, bottom = output_rect
    if (
        left < 0
        or top < 0
        or right > screenshot.width
        or bottom > screenshot.height
        or right <= left
        or bottom <= top
    ):
        report["screen_comparison"] = {"status": "output_rect_outside_screenshot"}
        return report

    compared = 0
    exact = 0
    within_one = 0
    max_channel_error = 0
    screenshot_bytes = bytearray()
    predicted_bytes = bytearray()
    for y in range(output_height):
        for x in range(output_width):
            first_index = y * surface_width + x * 2
            first = words[first_index]
            second = words[first_index + 1]
            # Zero samples use the destination surface as the color fallback.
            # Compare only fully covered pairs until the pre-render backdrop is
            # sampled from the live DirectDraw surface.
            if first == 0 or second == 0:
                continue
            predicted = decode_rgb565(average_rgb565_pair(first, second))
            actual = screenshot.getpixel((left + x, top + y))
            channel_errors = [abs(predicted[i] - actual[i]) for i in range(3)]
            compared += 1
            exact += predicted == actual
            within_one += max(channel_errors) <= 1
            max_channel_error = max(max_channel_error, *channel_errors)
            predicted_bytes.extend(predicted)
            screenshot_bytes.extend(actual)
    report["screen_comparison"] = {
        "status": "compared_fully_covered_horizontal_pairs",
        "compared_pixels": compared,
        "exact_rgb888_matches": exact,
        "exact_match_ratio": exact / compared if compared else None,
        "within_one_channel_level_pixels": within_one,
        "mean_abs_channel_error": (
            sum(
                abs(predicted_bytes[index] - screenshot_bytes[index])
                for index in range(len(predicted_bytes))
            ) / len(predicted_bytes)
            if predicted_bytes
            else None
        ),
        "max_channel_error": max_channel_error,
        "predicted_rgb_sha256": sha256(bytes(predicted_bytes)),
        "screenshot_sample_rgb_sha256": sha256(bytes(screenshot_bytes)),
        "zero_or_partially_covered_pairs_excluded": True,
        "comparison_is_frame_locked": False,
    }
    return report


def search_mode2_screen_alignment(
    predicted_pixels: list[tuple[int, int, tuple[int, int, int]]],
    screenshot: Image.Image,
    output_width: int,
    output_height: int,
    search_region: tuple[int, int, int, int] = PICKER_PREVIEW_PANEL_SEARCH_REGION,
) -> dict[str, object]:
    """Search a bounded picker-panel ROI for the 2x buffer's pixel placement."""
    try:
        import numpy as np
    except ImportError:
        return {"status": "numpy_unavailable_for_bounded_alignment_search"}
    if not predicted_pixels:
        return {"status": "no_fully_covered_pixels"}
    region_left, region_top, region_right, region_bottom = search_region
    region_left = max(0, region_left)
    region_top = max(0, region_top)
    region_right = min(screenshot.width, region_right)
    region_bottom = min(screenshot.height, region_bottom)
    first_x = region_left
    last_x = region_right - output_width
    first_y = region_top
    last_y = region_bottom - output_height
    if last_x < first_x or last_y < first_y:
        return {
            "status": "search_region_smaller_than_output",
            "search_region_xyxy": [region_left, region_top, region_right, region_bottom],
        }

    screen = np.asarray(screenshot.convert("RGB"), dtype=np.int16)
    region = screen[region_top:region_bottom, region_left:region_right]
    candidate_rows = last_y - first_y + 1
    candidate_columns = last_x - first_x + 1
    exact_counts = np.zeros((candidate_rows, candidate_columns), dtype=np.int32)
    within_one_counts = np.zeros_like(exact_counts)
    channel_error_sums = np.zeros_like(exact_counts)
    max_channel_errors = np.zeros_like(exact_counts, dtype=np.int16)
    for relative_x, relative_y, predicted in predicted_pixels:
        actual = region[
            relative_y : relative_y + candidate_rows,
            relative_x : relative_x + candidate_columns,
            :,
        ]
        errors = np.abs(
            actual - np.asarray(predicted, dtype=np.int16).reshape((1, 1, 3))
        )
        pixel_max_errors = np.max(errors, axis=2)
        exact_counts += np.all(errors == 0, axis=2)
        within_one_counts += pixel_max_errors <= 1
        channel_error_sums += np.sum(errors, axis=2)
        max_channel_errors = np.maximum(max_channel_errors, pixel_max_errors)
    row_grid, column_grid = np.indices(exact_counts.shape)
    order = np.lexsort(
        (
            column_grid.ravel(),
            row_grid.ravel(),
            max_channel_errors.ravel(),
            channel_error_sums.ravel(),
            -within_one_counts.ravel(),
            -exact_counts.ravel(),
        )
    )
    pixel_count = len(predicted_pixels)
    positions = []
    for flat_index in order[:5]:
        row, column = np.unravel_index(flat_index, exact_counts.shape)
        exact = int(exact_counts[row, column])
        within_one = int(within_one_counts[row, column])
        error_sum = int(channel_error_sums[row, column])
        positions.append(
            {
                "output_rect_xyxy": [
                    first_x + int(column),
                    first_y + int(row),
                    first_x + int(column) + output_width,
                    first_y + int(row) + output_height,
                ],
                "exact_rgb888_matches": exact,
                "exact_match_ratio": exact / pixel_count,
                "within_one_channel_level_pixels": within_one,
                "mean_abs_channel_error": error_sum / (pixel_count * 3),
                "max_channel_error": int(max_channel_errors[row, column]),
            }
        )
    return {
        "status": "searched_observed_picker_preview_panel_roi",
        "search_region_xyxy": [region_left, region_top, region_right, region_bottom],
        "candidate_positions_tested": candidate_rows * candidate_columns,
        "fully_covered_pixels_per_candidate": pixel_count,
        "score_order": "most_exact_then_most_within_one_then_lowest_mean_channel_error",
        "best_candidates": positions,
    }


def score_mode2_pixels_at_placements(
    predicted_pixels: list[tuple[int, int, tuple[int, int, int]]],
    screenshot: Image.Image,
    output_width: int,
    output_height: int,
    placements: list[dict[str, object]],
) -> dict[str, object]:
    """Score a pixel subset at placements selected by a separate full-image search."""
    if not predicted_pixels:
        return {"status": "no_source_covered_pixels", "placements": []}
    scored = []
    for placement in placements:
        rect = placement.get("output_rect_xyxy")
        if not isinstance(rect, list) or len(rect) != 4:
            continue
        left, top, right, bottom = (int(value) for value in rect)
        if (
            right - left != output_width
            or bottom - top != output_height
            or left < 0
            or top < 0
            or right > screenshot.width
            or bottom > screenshot.height
        ):
            continue
        exact = 0
        within_one = 0
        error_sum = 0
        max_error = 0
        for relative_x, relative_y, predicted in predicted_pixels:
            actual = screenshot.getpixel((left + relative_x, top + relative_y))
            errors = tuple(abs(predicted[channel] - actual[channel]) for channel in range(3))
            exact += not any(errors)
            within_one += max(errors) <= 1
            error_sum += sum(errors)
            max_error = max(max_error, *errors)
        count = len(predicted_pixels)
        scored.append(
            {
                "output_rect_xyxy": [left, top, right, bottom],
                "exact_rgb888_matches": exact,
                "exact_match_ratio": exact / count,
                "within_one_channel_level_pixels": within_one,
                "mean_abs_channel_error": error_sum / (count * 3),
                "max_channel_error": max_error,
            }
        )
    return {
        "status": "scored_at_full_target_candidate_placements",
        "selection_basis": "full_target_rgb565_output_including_underlay",
        "candidate_positions_tested": len(scored),
        "fully_covered_pixels_per_candidate": len(predicted_pixels),
        "best_candidates": scored,
    }


def summarize_mode2_surface(
    pid: int,
    surface_pointer: int,
    surface_width: int,
    surface_height: int,
    clipped_width: int,
    origin_x: int,
    origin_y: int,
    renderer_mode: int,
    screenshot: Image.Image,
    surface_bytes: bytes | None = None,
    search_for_alignment: bool = True,
) -> dict[str, object]:
    """Compare a mode-2 2x RGB565 buffer with the corresponding screen rect."""
    report: dict[str, object] = {
        "status": "unavailable",
        "surface_pointer": hex(surface_pointer),
        "surface_width": surface_width,
        "surface_height": surface_height,
        "clipped_width": clipped_width,
        "origin_xy": [origin_x, origin_y],
        "renderer_mode": renderer_mode,
    }
    if renderer_mode != 2:
        return {**report, "status": "unsupported_renderer_mode"}
    if (
        not plausible_pointer(surface_pointer)
        or surface_width <= 0
        or surface_height <= 0
        or surface_width & 1
        or surface_height & 1
        or clipped_width <= 0
        or clipped_width & 1
        or clipped_width > surface_width
    ):
        return {**report, "status": "invalid_surface_layout"}
    byte_count = surface_width * surface_height * 2
    if byte_count > MAX_RENDER_BUFFER_BYTES:
        return {
            **report,
            "status": "surface_exceeds_read_limit",
            "byte_count": byte_count,
            "byte_limit": MAX_RENDER_BUFFER_BYTES,
        }
    pixels = surface_bytes
    sample_source = "provided_runtime_sample" if pixels is not None else "direct_process_read"
    if pixels is not None and len(pixels) != byte_count:
        return {
            **report,
            "status": "provided_surface_sample_size_mismatch",
            "byte_count": byte_count,
            "provided_byte_count": len(pixels),
        }
    if pixels is None:
        pixels = read_remote(pid, surface_pointer, byte_count)
    if pixels is None:
        return {**report, "status": "surface_unreadable", "byte_count": byte_count}

    words = [word[0] for word in struct.iter_unpack("<H", pixels)]
    nonzero = [index for index, pixel in enumerate(words) if pixel != 0]
    if nonzero:
        xs = [index % surface_width for index in nonzero]
        ys = [index // surface_width for index in nonzero]
        buffer_bounds = [min(xs), min(ys), max(xs) + 1, max(ys) + 1]
    else:
        buffer_bounds = None
    output_width = clipped_width // 2
    output_height = surface_height // 2
    output_rect = [
        origin_x,
        origin_y,
        origin_x + output_width,
        origin_y + output_height,
    ]
    report.update(
        {
            "status": "sampled",
            "bits_per_pixel": 16,
            "pixel_format": "RGB565",
            "byte_count": byte_count,
            "surface_sample_source": sample_source,
            "buffer_sha256": sha256(pixels),
            "nonzero_pixel_count": len(nonzero),
            "unique_nonzero_color_count": len(set(words) - {0}),
            "nonzero_buffer_bounds_xyxy": buffer_bounds,
            "mode2_output_rect_xyxy": output_rect,
            "mode2_output_extent_from_clipped_width_and_height": [
                output_width,
                output_height,
            ],
            "screen_comparison": {"status": "not_compared"},
        }
    )
    left, top, right, bottom = output_rect
    if (
        left < 0
        or top < 0
        or right > screenshot.width
        or bottom > screenshot.height
        or right <= left
        or bottom <= top
    ):
        report["screen_comparison"] = {"status": "output_rect_outside_screenshot"}
        return report

    compared = 0
    exact = 0
    within_one = 0
    max_channel_error = 0
    fully_covered = 0
    partially_covered = 0
    empty_blocks = 0
    screenshot_bytes = bytearray()
    predicted_bytes = bytearray()
    predicted_blocks: list[tuple[int, int, tuple[int, int, int]]] = []
    for y in range(output_height):
        for x in range(output_width):
            source_index = (y * 2) * surface_width + (x * 2)
            samples = (
                words[source_index],
                words[source_index + 1],
                words[source_index + surface_width],
                words[source_index + surface_width + 1],
            )
            if not any(samples):
                empty_blocks += 1
                continue
            if any(sample == 0 for sample in samples):
                partially_covered += 1
                continue
            fully_covered += 1
            predicted = decode_rgb565(average_rgb565_quad(samples))
            predicted_blocks.append((x, y, predicted))
            actual = screenshot.getpixel((left + x, top + y))
            channel_errors = [abs(predicted[i] - actual[i]) for i in range(3)]
            compared += 1
            exact += predicted == actual
            within_one += max(channel_errors) <= 1
            max_channel_error = max(max_channel_error, *channel_errors)
            predicted_bytes.extend(predicted)
            screenshot_bytes.extend(actual)
    report["screen_comparison"] = {
        "status": "compared_fully_covered_2x2_blocks",
        "compared_pixels": compared,
        "exact_rgb888_matches": exact,
        "exact_match_ratio": exact / compared if compared else None,
        "within_one_channel_level_pixels": within_one,
        "mean_abs_channel_error": (
            sum(
                abs(predicted_bytes[index] - screenshot_bytes[index])
                for index in range(len(predicted_bytes))
            ) / len(predicted_bytes)
            if predicted_bytes
            else None
        ),
        "max_channel_error": max_channel_error,
        "predicted_rgb_sha256": sha256(bytes(predicted_bytes)),
        "screenshot_sample_rgb_sha256": sha256(bytes(screenshot_bytes)),
        "fully_covered_blocks": fully_covered,
        "partial_coverage_blocks_excluded_for_unknown_underlay": partially_covered,
        "empty_blocks_excluded": empty_blocks,
        "comparison_is_frame_locked": False,
    }
    report["screen_alignment_search"] = (
        search_mode2_screen_alignment(
            predicted_blocks,
            screenshot,
            output_width,
            output_height,
        )
        if search_for_alignment
        else {"status": "not_run_locked_destination_is_aligned_separately"}
    )
    return report


def summarize_mode2_destination_surface(
    destination_bytes: bytes,
    destination_pointer: int,
    destination_pitch_pixels: int,
    clipped_width: int,
    surface_height: int,
    screenshot: Image.Image,
    search_region: tuple[int, int, int, int] = PICKER_PREVIEW_PANEL_SEARCH_REGION,
    destination_origin_x: int = 0,
    destination_origin_y: int = 0,
    source_surface_bytes: bytes | None = None,
    source_surface_width: int | None = None,
) -> dict[str, object]:
    """Compare mode-2 target pixels and isolate source-covered vehicle pixels."""
    output_width = clipped_width // 2
    output_height = surface_height // 2
    required_bytes = (
        (
            (destination_origin_y + output_height - 1)
            * destination_pitch_pixels
            + destination_origin_x
            + output_width
        )
        * 2
        if output_height > 0 and destination_origin_y >= 0 and destination_origin_x >= 0
        else 0
    )
    report = {
        "status": "invalid_destination_layout",
        "destination_pointer": hex(destination_pointer),
        "destination_pitch_pixels": destination_pitch_pixels,
        "output_extent": [output_width, output_height],
        "destination_origin_xy": [destination_origin_x, destination_origin_y],
        "required_byte_count": required_bytes,
    }
    if (
        not plausible_pointer(destination_pointer)
        or output_width <= 0
        or output_height <= 0
        or destination_origin_x < 0
        or destination_origin_y < 0
        or destination_pitch_pixels < output_width
        or destination_origin_x + output_width > destination_pitch_pixels
        or destination_pitch_pixels > 4096
        or required_bytes > MAX_RENDER_BUFFER_BYTES
    ):
        return report
    if len(destination_bytes) != required_bytes:
        return {
            **report,
            "status": "destination_sample_size_mismatch",
            "provided_byte_count": len(destination_bytes),
        }

    predicted_pixels = []
    for y in range(output_height):
        for x in range(output_width):
            word = struct.unpack_from(
                "<H",
                destination_bytes,
                (
                    (destination_origin_y + y) * destination_pitch_pixels
                    + destination_origin_x
                    + x
                )
                * 2,
            )[0]
            predicted_pixels.append((x, y, decode_rgb565(word)))
    result = search_mode2_screen_alignment(
        predicted_pixels,
        screenshot,
        output_width,
        output_height,
        search_region,
    )
    covered_source_pixels: list[tuple[int, int, tuple[int, int, int]]] = []
    if source_surface_bytes is None or source_surface_width is None:
        covered_source_search = {"status": "source_surface_unavailable"}
        covered_source_at_full_target_placements = {
            "status": "source_surface_unavailable",
            "best_candidates": [],
        }
    elif (
        source_surface_width <= 0
        or source_surface_width & 1
        or source_surface_width < clipped_width
        or surface_height <= 0
        or surface_height & 1
        or len(source_surface_bytes) != source_surface_width * surface_height * 2
    ):
        covered_source_search = {"status": "invalid_source_surface_layout"}
    else:
        for y in range(output_height):
            for x in range(output_width):
                source_offset = ((y * 2) * source_surface_width + x * 2) * 2
                source_words = (
                    *struct.unpack_from("<2H", source_surface_bytes, source_offset),
                    *struct.unpack_from(
                        "<2H",
                        source_surface_bytes,
                        source_offset + source_surface_width * 2,
                    ),
                )
                if any(word == 0 for word in source_words):
                    continue
                destination_word = struct.unpack_from(
                    "<H",
                    destination_bytes,
                    (
                        (destination_origin_y + y) * destination_pitch_pixels
                        + destination_origin_x
                        + x
                    )
                    * 2,
                )[0]
                covered_source_pixels.append(
                    (x, y, decode_rgb565(destination_word))
                )
        covered_source_search = search_mode2_screen_alignment(
            covered_source_pixels,
            screenshot,
            output_width,
            output_height,
            search_region,
        )
        covered_source_at_full_target_placements = score_mode2_pixels_at_placements(
            covered_source_pixels,
            screenshot,
            output_width,
            output_height,
            result.get("best_candidates", []),
        )
    return {
        "status": "sampled",
        **{key: value for key, value in report.items() if key != "status"},
        "destination_byte_count": len(destination_bytes),
        "destination_buffer_sha256": sha256(destination_bytes),
        "screen_alignment_search": result,
        "fully_covered_source_pixel_count": len(covered_source_pixels),
        "covered_source_pixel_alignment_search": covered_source_search,
        "covered_source_pixels_at_full_target_placements": (
            covered_source_at_full_target_placements
        ),
        "comparison_scope": "all_resolved_target_pixels_including_destination_underlay",
    }


def summarize_row_runs(
    pid: int,
    row_table: int,
    row_counts_table: int,
    render_height: int,
    renderer_mode: int,
    visibility_mask: int,
) -> dict[str, object]:
    row_count = (render_height + 1) // 2 if renderer_mode == 2 else render_height
    pointers_data = read_remote(pid, row_table, row_count * 4)
    run_counts_data = read_remote(pid, row_counts_table, row_count * 4)
    if pointers_data is None or run_counts_data is None:
        return {
            "declared_rows": row_count,
            "row_pointer_table_readable": pointers_data is not None,
            "run_count_table_readable": run_counts_data is not None,
            "readable_rows": 0,
            "suppressed_runs": None,
        }

    flags: list[int] = []
    valid_rows = 0
    nonempty_extents = 0
    invalid_rows = 0
    empty_rows = 0
    suppressed_runs = 0
    total_runs = 0
    for row_index in range(row_count):
        record_pointer = u32(pointers_data, row_index * 4)
        run_word_count = u32(run_counts_data, row_index * 4)
        if run_word_count == 0:
            empty_rows += 1
            continue
        if (
            not plausible_address(record_pointer)
            or run_word_count > MAX_ROW_RUN_WORDS
            or run_word_count % 3 != 0
        ):
            invalid_rows += 1
            continue
        records = read_remote(pid, record_pointer, run_word_count * 2)
        if records is None:
            invalid_rows += 1
            continue
        valid_rows += 1
        for run_offset in range(0, run_word_count * 2, 6):
            left, end, row_flags = struct.unpack_from("<3h", records, run_offset)
            flags.append(row_flags)
            nonempty_extents += end > left
            suppressed_runs += bool(visibility_mask & (row_flags & 0xFFFF))
            total_runs += 1

    frequencies: dict[str, int] = {}
    for value in flags:
        key = str(value)
        frequencies[key] = frequencies.get(key, 0) + 1
    return {
        "declared_rows": row_count,
        "row_pointer_table_readable": True,
        "run_count_table_readable": True,
        "readable_rows": valid_rows,
        "invalid_rows": invalid_rows,
        "empty_rows": empty_rows,
        "total_runs": total_runs,
        "runs_with_nonempty_extent": nonempty_extents,
        "distinct_flags": sorted(set(flags)),
        "flag_frequencies": frequencies,
        "suppressed_runs": suppressed_runs,
    }


def summarize_visibility_map_call(
    pid: int,
    row_table: int,
    row_counts_table: int,
    visibility_candidates: dict[int, dict[str, object]],
) -> dict[str, object]:
    """Recover FUN_00423c50's map arguments from its two output-array addresses.

    The relationship is tied to the canonical callsite: row pointers are
    written at caller+0x450 and run-count pointers at caller+0x754. Only
    bounded metadata and aggregate hashes are retained; grid and span bytes
    are never copied into the report.
    """
    caller_from_rows = row_table - 0x450
    caller_from_counts = row_counts_table - 0x754
    result: dict[str, object] = {
        "status": "unresolved",
        "static_callsite": "FUN_00423c50 -> FUN_0044c0c0 at VA 0x423d9d",
        "row_pointer_table_address": hex(row_table),
        "run_count_table_address": hex(row_counts_table),
        "caller_base_candidates": {
            "from_row_pointer_table_minus_0x450": hex(caller_from_rows),
            "from_run_count_table_minus_0x754": hex(caller_from_counts),
        },
        "caller_base_relationship_matches": caller_from_rows == caller_from_counts,
    }
    if (
        caller_from_rows != caller_from_counts
        or not plausible_pointer(caller_from_rows)
    ):
        result["reason"] = "live output arrays do not match the static caller layout"
        return result

    caller_base = caller_from_rows
    map_slot = read_remote(pid, caller_base + 0x414, 4)
    run_records_slot = read_remote(pid, caller_base + 0x44C, 4)
    scratch_buffer_slot = read_remote(pid, caller_base + 0x750, 4)
    if map_slot is None or run_records_slot is None or scratch_buffer_slot is None:
        result["reason"] = "one or more caller argument slots were unreadable"
        return result

    map_object = u32(map_slot, 0)
    run_records = u32(run_records_slot, 0)
    scratch_buffer = u32(scratch_buffer_slot, 0)
    owner_from_scene_renderer = caller_base - SCENE_RENDERER_SUBOBJECT_OFFSET
    owner_from_map_object = map_object - VISIBILITY_MAP_SUBOBJECT_OFFSET
    owner_lineage_matches = owner_from_scene_renderer == owner_from_map_object
    resource_selector_address = owner_from_scene_renderer + 0x414B0
    resource_selector_bytes = read_remote(pid, resource_selector_address, 4)
    resource_selector_value = (
        u32(resource_selector_bytes, 0)
        if resource_selector_bytes is not None
        else None
    )
    result.update(
        {
            "status": "caller_layout_matched",
            "caller_base": hex(caller_base),
            "dispatch_owner_lineage": {
                "status": "derived_match" if owner_lineage_matches else "mismatch",
                "owner_from_FUN_00423c50_this_minus_0x843c": hex(
                    owner_from_scene_renderer
                ),
                "owner_from_visibility_map_minus_0x44c0": hex(
                    owner_from_map_object
                ),
                "addresses_match": owner_lineage_matches,
                "static_relationship": (
                    "FUN_004215c0 passes owner+0x843c as FUN_00423c50 this and "
                    "owner+0x44c0 as FUN_0044bd80 this; FUN_00423c50 loads "
                    "the FUN_0044c0c0 map this pointer from its +0x414 slot"
                ),
                "runtime_relationship": (
                    "owner bases independently derived from live output-array "
                    "addresses and the sampled map pointer; no call-entry "
                    "breakpoint was used"
                ),
                "selector_field_meaning": (
                    "owner+0x414b0 is a resource-ID candidate read at the "
                    "FUN_0044c6f0 loader entry; the +0x3054/+0x3058 pair "
                    "remains unresolved"
                ),
                "map_resource_id_candidate": {
                    "field_address": hex(resource_selector_address),
                    "field_offset_from_owner": "0x414b0",
                    "readable": resource_selector_bytes is not None,
                    "value": resource_selector_value,
                    "static_relationship": (
                        "FUN_0041dd00 reads owner+0x414b0 before passing the "
                        "resource buffer to FUN_0044c6f0; one direct loader "
                        "entry recorded this value as 1"
                    ),
                    "semantic_status": (
                        "candidate; compare the observed value with the exact "
                        "grid match in this runtime sample"
                    ),
                },
            },
            "fun_0044c0c0_arguments": {
                "this_visibility_map_object": hex(map_object),
                "param_1_run_records_output": hex(run_records),
                "param_2_row_pointer_output": hex(caller_base + 0x450),
                "param_3_per_row_scratch_buffer": hex(scratch_buffer),
                "param_1_and_param_3_share_buffer": run_records == scratch_buffer,
                "param_4_scratch_row_stride_words": 0x180,
                "param_4_scratch_row_stride_bytes": 0x180 * 2,
                "param_5_run_count_output": hex(caller_base + 0x754),
                "param_6_projected_region": "caller stack local; not retained after call",
                "param_7_projected_x_offset": (
                    "not sampled; FUN_004215c0 passes the transformed object X "
                    "coordinate minus half the viewport width"
                ),
                "param_8_projected_y_offset": (
                    "not sampled; FUN_004215c0 passes the transformed object Y "
                    "coordinate minus half the viewport height"
                ),
                "capture_boundary": "pointer arguments reconstructed from live caller fields after rendering; not a call-entry register/stack capture",
            },
        }
    )
    if not plausible_pointer(map_object):
        result["status"] = "caller_layout_matched_map_pointer_invalid"
        return result

    object_fields = read_remote(pid, map_object + 0x27B0, 0x28)
    if object_fields is None:
        result["status"] = "caller_layout_matched_map_object_unreadable"
        return result

    cell_table = u32(object_fields, 0x00)
    span_pointer_table = u32(object_fields, 0x04)
    min_tile_x = s32(object_fields, 0x14)
    max_tile_x = s32(object_fields, 0x18)
    tile_y_origin = s32(object_fields, 0x1C)
    max_tile_y = s32(object_fields, 0x20)
    row_stride = u32(object_fields, 0x24)
    x_extent = max_tile_x - min_tile_x
    y_extent = max_tile_y - tile_y_origin
    result["visibility_map_object"] = {
        "address": hex(map_object),
        "cell_table_pointer": hex(cell_table),
        "packed_span_pointer_table": hex(span_pointer_table),
        "unknown_object_words": {
            "0x27b8": hex(u32(object_fields, 0x08)),
            "0x27bc": hex(u32(object_fields, 0x0C)),
            "0x27c0": hex(u32(object_fields, 0x10)),
        },
        "tile_bounds_and_layout": {
            "min_tile_x": min_tile_x,
            "max_tile_x": max_tile_x,
            "tile_y_origin": tile_y_origin,
            "max_tile_y": max_tile_y,
            "x_extent_tiles": x_extent,
            "y_extent_tiles": y_extent,
            "row_stride_cells": row_stride,
            "row_stride_matches_x_extent": row_stride == x_extent,
        },
    }

    grid_byte_count = row_stride * y_extent
    bounded_grid = (
        0 < row_stride <= 65536
        and 0 < y_extent <= 65536
        and grid_byte_count <= MAX_VISIBILITY_GRID_BYTES
    )
    if not bounded_grid:
        result["visibility_map_object"]["grid_summary"] = {
            "status": "not_read_size_outside_probe_bound",
            "declared_cell_bytes": grid_byte_count,
            "maximum_cell_bytes": MAX_VISIBILITY_GRID_BYTES,
        }
        return result

    if not plausible_pointer(cell_table):
        result["visibility_map_object"]["grid_summary"] = {
            "status": "invalid_cell_table_pointer",
            "declared_cell_bytes": grid_byte_count,
        }
        return result
    cell_bytes = read_remote(pid, cell_table, grid_byte_count)
    if cell_bytes is None:
        result["visibility_map_object"]["grid_summary"] = {
            "status": "cell_table_unreadable",
            "declared_cell_bytes": grid_byte_count,
        }
        return result

    code_counts: dict[str, int] = {}
    for value in cell_bytes:
        signed_value = value if value < 0x80 else value - 0x100
        key = str(signed_value)
        code_counts[key] = code_counts.get(key, 0) + 1
    top_codes = sorted(code_counts.items(), key=lambda item: (-item[1], int(item[0])))[:16]
    candidate_comparisons = []
    runtime_bounds = [min_tile_x, max_tile_x, tile_y_origin, max_tile_y]
    for resource_id, candidate in sorted(visibility_candidates.items()):
        candidate_bytes = candidate["grid_bytes"]
        candidate_bounds = candidate["tile_bounds"]
        exact_grid_match = cell_bytes == candidate_bytes
        candidate_comparisons.append(
            {
                "resource_id": resource_id,
                "payload_tile_bounds": candidate_bounds,
                "payload_row_stride": candidate["row_stride"],
                "payload_row_count": candidate["row_count"],
                "payload_grid_sha256": candidate["grid_sha256"],
                "bounds_match": runtime_bounds == candidate_bounds,
                "dimensions_match": (
                    row_stride == candidate["row_stride"]
                    and y_extent == candidate["row_count"]
                ),
                "cell_bytes_match_exactly": exact_grid_match,
                "resource_id_matches_owner_candidate": (
                    resource_selector_value == resource_id
                    if resource_selector_value is not None
                    else None
                ),
            }
        )
    result["visibility_map_object"]["grid_summary"] = {
        "status": "read_and_summarized",
        "cell_bytes": len(cell_bytes),
        "sha256": sha256(cell_bytes),
        "zero_cells": code_counts.get("0", 0),
        "packed_span_cells_code_minus_1": code_counts.get("-1", 0),
        "nonzero_cells": len(cell_bytes) - code_counts.get("0", 0),
        "most_common_signed_codes": [
            {"code": int(code), "cells": count} for code, count in top_codes
        ],
        "decoded_dat_candidate_comparisons": candidate_comparisons,
    }

    pointer_bytes = grid_byte_count * 4
    if not plausible_pointer(span_pointer_table):
        result["visibility_map_object"]["span_pointer_summary"] = {
            "status": "invalid_span_pointer_table",
            "declared_pointer_count": grid_byte_count,
        }
    elif pointer_bytes > MAX_VISIBILITY_GRID_BYTES:
        result["visibility_map_object"]["span_pointer_summary"] = {
            "status": "not_read_size_outside_probe_bound",
            "declared_pointer_bytes": pointer_bytes,
            "maximum_pointer_bytes": MAX_VISIBILITY_GRID_BYTES,
        }
    else:
        pointers = read_remote(pid, span_pointer_table, pointer_bytes)
        if pointers is None:
            result["visibility_map_object"]["span_pointer_summary"] = {
                "status": "span_pointer_table_unreadable",
                "declared_pointer_count": grid_byte_count,
            }
        else:
            values = [u32(pointers, offset) for offset in range(0, len(pointers), 4)]
            nonnull = [value for value in values if value]
            result["visibility_map_object"]["span_pointer_summary"] = {
                "status": "read_and_summarized",
                "pointer_count": len(values),
                "nonnull_pointer_count": len(nonnull),
                "unique_nonnull_pointer_count": len(set(nonnull)),
                "first_nonnull_pointer": hex(nonnull[0]) if nonnull else None,
                "last_nonnull_pointer": hex(nonnull[-1]) if nonnull else None,
            }
    return result


def read_race_writable_maps(pid: int) -> tuple[list[dict], dict[str, int]]:
    regions = []
    stats = {
        "writable_private_regions": 0,
        "oversized_regions_skipped": 0,
        "sample_limit_regions_skipped": 0,
        "unreadable_regions": 0,
        "sampled_bytes": 0,
    }
    for line in Path("/proc", str(pid), "maps").read_text().splitlines():
        fields = line.split(None, 5)
        low, high = (int(value, 16) for value in fields[0].split("-"))
        permissions = fields[1]
        label = fields[5] if len(fields) > 5 else ""
        size = high - low
        if not permissions.startswith("rw") or "s" in permissions or low >= MAX_USER_ADDRESS:
            continue
        stats["writable_private_regions"] += 1
        if size > MAX_REGION_BYTES:
            stats["oversized_regions_skipped"] += 1
            continue
        if stats["sampled_bytes"] + size > MAX_SAMPLED_BYTES:
            stats["sample_limit_regions_skipped"] += 1
            continue
        data = read_remote(pid, low, size)
        if data is None:
            stats["unreadable_regions"] += 1
            continue
        regions.append(
            {"low": low, "high": high, "permissions": permissions, "label": label, "data": data}
        )
        stats["sampled_bytes"] += len(data)
    stats["sampled_regions"] = len(regions)
    return regions, stats


def first_variant_resource_id(variants: dict[int, list[bytes]]) -> int:
    resource_ids = sorted(variants)
    if not resource_ids:
        raise ValueError("candidate model has no DAT variants")
    expected_ids = list(range(resource_ids[0], resource_ids[0] + len(resource_ids)))
    if resource_ids != expected_ids:
        raise ValueError("candidate DAT variant IDs are not contiguous")
    return resource_ids[0]


def candidate_texture_count(variants: dict[int, list[bytes]]) -> int:
    if not variants:
        raise ValueError("candidate model has no DAT variants")
    texture_counts = {len(samples) for samples in variants.values()}
    if len(texture_counts) != 1:
        raise ValueError("candidate model variants do not share one texture count")
    return next(iter(texture_counts))


def decode_visibility_candidates(
    dat_bytes: bytes, catalog: dict
) -> dict[int, dict[str, object]]:
    """Decode only the grid code bytes for race-map candidates DAT 0–2."""
    extents = {
        int(entry["id"]): (int(entry["offset"]), int(entry["length"]))
        for entry in catalog["entries"]
    }
    candidates = {}
    for resource_id in (0, 1, 2):
        if resource_id not in extents:
            raise ValueError(f"visibility candidate DAT {resource_id} is absent")
        offset, length = extents[resource_id]
        if offset < 0 or length <= 0 or offset + length > len(dat_bytes):
            raise ValueError(f"visibility candidate DAT {resource_id} has an invalid extent")
        visibility = parse_visibility_payload(dat_bytes[offset : offset + length])
        grid_bytes = bytes(cell.code & 0xFF for cell in visibility.cells)
        candidates[resource_id] = {
            "payload_bytes": length,
            "tile_bounds": [
                visibility.min_tile_x,
                visibility.max_tile_x,
                visibility.min_tile_y,
                visibility.max_tile_y,
            ],
            "row_stride": visibility.row_stride,
            "row_count": visibility.row_count,
            "grid_cell_count": len(grid_bytes),
            "grid_sha256": sha256(grid_bytes),
            "grid_bytes": grid_bytes,
        }
    return candidates


def parse_mode1_header_words(
    dat: bytes, catalog: dict, model_row: int, variant_index: int = 8
) -> tuple[int, ...]:
    if not 0 <= model_row < len(FIRST_DAT_IDS) or not 0 <= variant_index < 13:
        raise ValueError("vehicle model or variant is outside the pinned table")
    resource_id = FIRST_DAT_IDS[model_row] + variant_index
    extents = {
        int(entry["id"]): (int(entry["offset"]), int(entry["length"]))
        for entry in catalog["entries"]
    }
    if resource_id not in extents:
        raise ValueError(f"DAT {resource_id} is absent from the catalog")
    offset, length = extents[resource_id]
    if length < 40 or offset < 0 or offset + length > len(dat):
        raise ValueError(f"DAT {resource_id} has an invalid mode-1 extent")
    words = struct.unpack_from("<10I", dat, offset)
    if words[0] != 1:
        raise ValueError(f"DAT {resource_id} is not a mode-1 vehicle mesh")
    return words


def generate_mode1_wheel_source_xyz(
    header_words: tuple[int, ...],
) -> list[tuple[int, int, int]] | None:
    """Reproduce the raw 64-vertex mode-1 wheel profiles before placement."""
    if len(header_words) < 9 or header_words[0] != 1 or header_words[1] != 1:
        return None
    dimensions = [
        struct.unpack("<f", struct.pack("<I", header_words[index]))[0]
        for index in range(2, 9)
    ]
    if not all(math.isfinite(value) for value in dimensions):
        return None
    axle_front, axle_rear, vertical_offset, track_width, front_radius, rear_radius, width = dimensions
    if min(track_width, front_radius, rear_radius, width) <= 0.0:
        return None

    def trunc_after_half(value: float) -> int:
        return math.trunc(value + 0.5)

    vertices = []
    for wheel_index in range(4):
        radius = front_radius if wheel_index < 2 else rear_radius
        x_sides = (
            trunc_after_half(width * 128.0),
            trunc_after_half(-width * 128.0),
        )
        for segment in range(8):
            angle = segment * (2.0 * math.pi / 8.0)
            local_y = trunc_after_half(radius * 256.0 * math.cos(angle))
            local_z = trunc_after_half(radius * 256.0 * (math.sin(angle) + 1.0))
            for raw_x in x_sides:
                vertices.append(
                    (
                        raw_x,
                        local_y,
                        local_z,
                    )
                )
    return vertices


def compare_generated_wheel_suffix(
    live_vertex_records: bytes,
    source_vertex_count: int,
    live_vertex_count: int,
    expected_wheel_xyz: list[tuple[int, int, int]] | None,
    affine_search: dict,
    runtime_angles: tuple[float, float] | None,
    record_stride: int = LIVE_VERTEX_RECORD_STRIDE,
) -> dict[str, object]:
    report: dict[str, object] = {
        "expected_vertex_count": 64,
        "live_suffix_vertex_count": live_vertex_count - source_vertex_count,
        "source_affine_start_index": affine_search.get("best_start_index"),
        "runtime_angle_fields_observed": runtime_angles is not None,
    }
    if expected_wheel_xyz is None or len(expected_wheel_xyz) != 64:
        return {"status": "static_wheel_geometry_unavailable", **report}
    if affine_search.get("status") != "affine_match_within_one_unit":
        return {"status": "source_affine_mapping_unresolved", **report}
    source_start = affine_search.get("best_start_index")
    if not isinstance(source_start, int) or source_start < 0:
        return {"status": "source_affine_start_unresolved", **report}
    suffix_start = source_start + source_vertex_count
    suffix_count = live_vertex_count - suffix_start
    report["live_suffix_vertex_count"] = suffix_count
    if suffix_count != len(expected_wheel_xyz):
        return {"status": "live_suffix_count_mismatch", **report}
    report["runtime_steering_radians"] = (
        round(runtime_angles[0], 6)
        if runtime_angles is not None and math.isfinite(runtime_angles[0])
        else None
    )
    report["runtime_spin_radians"] = (
        round(runtime_angles[1], 6)
        if runtime_angles is not None and math.isfinite(runtime_angles[1])
        else None
    )
    report["runtime_pose_fields_are_sampled_separately"] = True
    exact_vertices = 0
    within_one_unit_vertices = 0
    squared_error = 0.0
    max_error = 0.0
    per_wheel = []
    for wheel_index in range(4):
        wheel_exact = 0
        wheel_within_one = 0
        wheel_group_marker_matches = 0
        for local_index in range(16):
            index = wheel_index * 16 + local_index
            source_xyz = expected_wheel_xyz[index]
            live_xyz = struct.unpack_from(
                "<iii",
                live_vertex_records,
                (suffix_start + index) * record_stride,
            )
            errors = [source_xyz[axis] - live_xyz[axis] for axis in range(3)]
            live_group_id = struct.unpack_from(
                "<h",
                live_vertex_records,
                (suffix_start + index) * record_stride + 0x1A,
            )[0]
            wheel_group_marker_matches += live_group_id == wheel_index + 1
            for error in errors:
                squared_error += error * error
                max_error = max(max_error, abs(error))
            exact = max(abs(error) for error in errors) < 1e-8
            within_one = max(abs(error) for error in errors) <= 1.0
            exact_vertices += exact
            within_one_unit_vertices += within_one
            wheel_exact += exact
            wheel_within_one += within_one
        per_wheel.append(
            {
                "wheel_index": wheel_index,
                "exact_vertices": wheel_exact,
                "vertices_with_max_axis_error_at_most_one": wheel_within_one,
                "group_marker_matches": wheel_group_marker_matches,
            }
        )
    group_marker_matches = sum(
        wheel["group_marker_matches"] for wheel in per_wheel
    )
    report.update(
        {
            "status": (
                "native_wheel_source_profile_match"
                if within_one_unit_vertices == 64 and group_marker_matches == 64
                else "native_wheel_source_profile_mismatch"
            ),
            "comparison_space": "raw_generated_xyz_before_placement_transform",
            "exact_vertices": exact_vertices,
            "vertices_with_max_axis_error_at_most_one": within_one_unit_vertices,
            "group_marker_matches": group_marker_matches,
            "rms_coordinate_error": math.sqrt(squared_error / (64 * 3)),
            "max_abs_coordinate_error": max_error,
            "per_wheel": per_wheel,
        }
    )
    return report


def summarize_live_projected_vertex_fields(
    live_vertex_records: bytes,
    live_vertex_count: int,
    source_vertex_count: int,
    record_stride: int = LIVE_VERTEX_RECORD_STRIDE,
) -> dict[str, object]:
    """Summarize transformed XYZ fields without retaining process-memory bytes."""
    if record_stride < 0x18 or record_stride > 256:
        raise ValueError("live vertex record stride cannot contain transformed XYZ")
    if not 0 < source_vertex_count <= live_vertex_count <= 65536:
        raise ValueError("source and live vertex counts are outside bounds")
    if len(live_vertex_records) != live_vertex_count * record_stride:
        raise ValueError("live vertex bytes disagree with the bounded record extent")

    def summarize_range(first: int, count: int) -> dict[str, object]:
        records = []
        transformed_bytes = bytearray()
        for index in range(first, first + count):
            offset = index * record_stride + 0x0C
            transformed = struct.unpack_from("<iii", live_vertex_records, offset)
            records.append(transformed)
            transformed_bytes.extend(live_vertex_records[offset : offset + 12])
        minima = [min(point[axis] for point in records) for axis in range(3)]
        maxima = [max(point[axis] for point in records) for axis in range(3)]
        return {
            "vertex_count": count,
            "q16_16_min_xyz": minima,
            "q16_16_max_xyz": maxima,
            "decoded_min_xyz": [round(value / 65536.0, 6) for value in minima],
            "decoded_max_xyz": [round(value / 65536.0, 6) for value in maxima],
            "unique_projected_xy_count": len({(point[0], point[1]) for point in records}),
            "transformed_xyz_sha256": sha256(bytes(transformed_bytes)),
        }

    body = summarize_range(0, source_vertex_count)
    generated = summarize_range(
        source_vertex_count,
        live_vertex_count - source_vertex_count,
    ) if live_vertex_count > source_vertex_count else {
        "vertex_count": 0,
        "q16_16_min_xyz": None,
        "q16_16_max_xyz": None,
        "decoded_min_xyz": None,
        "decoded_max_xyz": None,
        "unique_projected_xy_count": 0,
        "transformed_xyz_sha256": sha256(b""),
    }
    return {
        "status": "summarized",
        "record_stride_bytes": record_stride,
        "transformed_xyz_offsets": ["0x0c", "0x10", "0x14"],
        "encoding": "signed fixed16.16 as established for FUN_00413a60",
        "relative_screen_origin_and_clip_offsets_resolved": False,
        "source_body": body,
        "generated_suffix": generated,
    }


def summarize_native_projected_affine_fit(
    source_vertices: dict,
    live_vertex_records: bytes,
    source_vertex_count: int,
    live_vertex_count: int,
    record_stride: int = LIVE_VERTEX_RECORD_STRIDE,
) -> dict[str, object]:
    """Fit source XYZ to runtime Q16.16 transformed XYZ without retaining bytes."""
    if not 0 < source_vertex_count <= live_vertex_count <= 65536:
        raise ValueError("source and live vertex counts are outside projection bounds")
    if record_stride < 0x18 or record_stride > 256:
        raise ValueError("live vertex stride cannot contain transformed XYZ")
    if len(live_vertex_records) != live_vertex_count * record_stride:
        raise ValueError("live vertex records disagree with projection fit extent")
    source_xyz = source_vertices["source_xyz_records"]
    if len(source_xyz) != source_vertex_count * 12:
        raise ValueError("source XYZ bytes disagree with projection fit count")

    projected_xyz = bytearray(source_vertex_count * 12)
    for index in range(source_vertex_count):
        source_offset = index * 12
        live_offset = index * record_stride + 0x0C
        projected_xyz[source_offset : source_offset + 12] = live_vertex_records[
            live_offset : live_offset + 12
        ]
    fit = search_affine_xyz_windows(
        source_xyz,
        bytes(projected_xyz),
        source_vertex_count,
        source_vertex_count,
        12,
    )
    fit["source_resource_id"] = source_vertices["resource_id"]
    fit["projection_encoding"] = "signed Q16.16 runtime fields at record +0x0c"
    fit["source_xyz_sha256"] = sha256(source_xyz)
    fit["projected_xyz_sha256"] = sha256(bytes(projected_xyz))
    fit["linear_transform_decimal_units_per_source_unit"] = [
        [round(value / 65536.0, 9) for value in row]
        for row in fit.get("linear_transform_target_axis_by_source_axis", [])
    ]
    fit["translation_decimal_units"] = [
        round(value / 65536.0, 6)
        for value in fit.get("translation_target_xyz", [])
    ]
    fit["rms_error_decimal_units"] = round(
        float(fit.get("rms_coordinate_error", 0.0)) / 65536.0, 9
    )
    fit["max_error_decimal_units"] = round(
        float(fit.get("max_abs_coordinate_error", 0.0)) / 65536.0, 9
    )
    return fit


def exact_texture_matches(
    pid: int, descriptor_table: int, descriptor_count: int, variants: dict[int, list[bytes]]
) -> dict[str, object] | None:
    first_resource_id = first_variant_resource_id(variants)
    reference_samples = variants[first_resource_id + 8]
    if descriptor_count != len(reference_samples):
        return None
    table = read_remote(pid, descriptor_table, descriptor_count * 0x18)
    if table is None:
        return None

    texture_reports = []
    variant_match_sets = []
    dimensions = []
    for texture_index in range(descriptor_count):
        descriptor = table[texture_index * 0x18 : (texture_index + 1) * 0x18]
        words = [u32(descriptor, offset) for offset in range(0, 0x18, 4)]
        width, height = words[0], words[1]
        sample_pointer = words[4]
        sample_length = width * height
        if (
            width == 0
            or height == 0
            or sample_length != len(reference_samples[texture_index])
            or not plausible_pointer(sample_pointer)
        ):
            return None
        sample = read_remote(pid, sample_pointer, sample_length)
        if sample is None:
            return None
        matches = [
            resource_id - first_resource_id
            for resource_id, source_samples in variants.items()
            if sample == source_samples[texture_index]
        ]
        variant_match_sets.append(set(matches))
        dimensions.append([width, height])
        texture_reports.append(
            {
                "texture_index": texture_index,
                "width": width,
                "height": height,
                "sample_length": sample_length,
                "sample_pointer": hex(sample_pointer),
                "sample_sha256": sha256(sample),
                "exact_variant_matches": matches,
            }
        )

    common = (
        set.intersection(*variant_match_sets)
        if variant_match_sets and all(variant_match_sets)
        else set()
    )
    return {
        "dimensions": dimensions,
        "textures": texture_reports,
        "all_descriptors_sampled": len(texture_reports) == descriptor_count,
        "exact_variant_matches_all_textures": sorted(common),
    }


def scan_renderer_candidates(
    pid: int,
    variants: dict[int, list[bytes]],
    source_vertices: dict,
    expected_wheel_xyz: list[tuple[int, int, int]] | None,
    screenshot: Image.Image,
    visibility_candidates: dict[int, dict[str, object]],
) -> dict[str, object]:
    maps, map_stats = read_race_writable_maps(pid)
    results = []
    material_candidates = []
    stats = {
        **map_stats,
        "texture_count_markers": 0,
        "plausible_face_counts": 0,
        "descriptor_candidates": 0,
        "complete_descriptor_tables": 0,
        "variant_matched_material_candidates": 0,
        "rowrun_pointer_candidates": 0,
        "strict_renderer_candidates": 0,
    }
    seen = set()
    texture_count = candidate_texture_count(variants)
    texture_count_marker = struct.pack("<I", texture_count)
    for region in maps:
        data = region["data"]
        cursor = ROW_TEXTURE_COUNT_OFFSET
        while True:
            marker_offset = data.find(texture_count_marker, cursor)
            if marker_offset < 0:
                break
            cursor = marker_offset + 1
            offset = marker_offset - ROW_TEXTURE_COUNT_OFFSET
            if offset < 0 or offset & 3 or offset + ROW_VISIBILITY_MASK_OFFSET + 2 > len(data):
                continue
            stats["texture_count_markers"] += 1
            face_count = u32(data, offset + ROW_FACE_COUNT_OFFSET)
            descriptor_table = u32(data, offset + ROW_TEXTURE_OFFSET)
            descriptor_count = u32(data, offset + ROW_TEXTURE_COUNT_OFFSET)
            if not 32 <= face_count <= 2000:
                continue
            stats["plausible_face_counts"] += 1
            if descriptor_count != texture_count or not plausible_pointer(descriptor_table):
                continue
            stats["descriptor_candidates"] += 1
            candidate_address = region["low"] + offset
            matched_textures = exact_texture_matches(
                pid, descriptor_table, descriptor_count, variants
            )
            if matched_textures is None or not matched_textures["all_descriptors_sampled"]:
                continue
            stats["complete_descriptor_tables"] += 1
            if matched_textures["exact_variant_matches_all_textures"]:
                stats["variant_matched_material_candidates"] += 1
            vertex_table = u32(data, offset + ROW_VERTEX_TABLE_OFFSET)
            vertex_count = u32(data, offset + ROW_VERTEX_COUNT_OFFSET)
            vertex_geometry_comparison = {"status": "unreadable"}
            live_vertices = None
            runtime_angles = None
            if (
                plausible_pointer(vertex_table)
                and 0 < vertex_count <= 65536
                and vertex_count * LIVE_VERTEX_RECORD_STRIDE <= 16 * 1024 * 1024
            ):
                live_vertices = read_remote(
                    pid, vertex_table, vertex_count * LIVE_VERTEX_RECORD_STRIDE
                )
                if live_vertices is not None:
                    try:
                        vertex_geometry_comparison = compare_source_vertices_to_live_buffer(
                            source_vertices,
                            live_vertices,
                            vertex_count,
                            LIVE_VERTEX_RECORD_STRIDE,
                            search_all_windows=True,
                        )
                        angle_bytes = read_remote(
                            pid,
                            candidate_address + ROW_WHEEL_STEERING_OFFSET,
                            8,
                        )
                        runtime_angles = (
                            struct.unpack("<ff", angle_bytes)
                            if angle_bytes is not None
                            else None
                        )
                        vertex_geometry_comparison[
                            "generated_wheel_suffix_comparison"
                        ] = compare_generated_wheel_suffix(
                            live_vertices,
                            source_vertices["vertex_count"],
                            vertex_count,
                            expected_wheel_xyz,
                            vertex_geometry_comparison.get(
                                "source_xyz_affine_window_search", {}
                            ),
                            runtime_angles,
                        )
                        vertex_geometry_comparison[
                            "live_projected_vertex_fields"
                        ] = summarize_live_projected_vertex_fields(
                            live_vertices,
                            vertex_count,
                            source_vertices["vertex_count"],
                        )
                        projected_fit = summarize_native_projected_affine_fit(
                            source_vertices,
                            live_vertices,
                            source_vertices["vertex_count"],
                            vertex_count,
                        )
                        projected_fit["renderer_mode"] = u32(
                            data, offset + ROW_RENDER_MODE_OFFSET
                        )
                        projected_fit["surface_origin_xy"] = [
                            s32(data, offset + ROW_ORIGIN_X_OFFSET),
                            s32(data, offset + ROW_ORIGIN_Y_OFFSET),
                        ]
                        projected_fit["surface_size_xy"] = [
                            u32(data, offset + ROW_SURFACE_WIDTH_OFFSET),
                            u32(data, offset + ROW_SURFACE_HEIGHT_OFFSET),
                        ]
                        vertex_geometry_comparison[
                            "native_projected_affine_fit"
                        ] = projected_fit
                    except ValueError as error:
                        vertex_geometry_comparison = {
                            "status": "invalid_layout",
                            "reason": str(error),
                        }
            vertex_table_extent = (
                descriptor_table - vertex_table
                if plausible_pointer(vertex_table) and descriptor_table > vertex_table
                else None
            )
            material_candidate = {
                "renderer_address": hex(candidate_address),
                "face_count": face_count,
                "descriptor_table": hex(descriptor_table),
                "vertex_table": hex(vertex_table),
                "vertex_count": vertex_count,
                "vertex_table_extent_bytes": vertex_table_extent,
                "vertex_table_extent_matches_count_and_stride": (
                    vertex_table_extent == vertex_count * LIVE_VERTEX_RECORD_STRIDE
                    if vertex_table_extent is not None
                    else False
                ),
                "vertex_geometry_comparison": vertex_geometry_comparison,
                "object_fields": {
                    "face_table_0x3c": hex(u32(data, offset + ROW_FACE_TABLE_OFFSET)),
                    "face_flags_0x4c": hex(u32(data, offset + ROW_FACE_FLAGS_OFFSET)),
                    "row_run_table_0x29c": hex(u32(data, offset + ROW_RUN_TABLE_OFFSET)),
                    "row_run_counts_table_0x2a0": hex(
                        u32(data, offset + ROW_RUN_COUNTS_TABLE_OFFSET)
                    ),
                    "render_height_0x154": u32(data, offset + ROW_HEIGHT_OFFSET),
                    "renderer_mode_0x174": u32(data, offset + ROW_RENDER_MODE_OFFSET),
                    "visibility_mask_0x2a4": hex(u16(data, offset + ROW_VISIBILITY_MASK_OFFSET)),
                    "wheel_steering_radians_0x284": (
                        round(runtime_angles[0], 6)
                        if live_vertices is not None and runtime_angles is not None
                        and math.isfinite(runtime_angles[0])
                        else None
                    ),
                    "wheel_spin_radians_0x288": (
                        round(runtime_angles[1], 6)
                        if live_vertices is not None and runtime_angles is not None
                        and math.isfinite(runtime_angles[1])
                        else None
                    ),
                },
                "material_match": matched_textures,
            }
            material_candidates.append(material_candidate)

            row_table = u32(data, offset + ROW_RUN_TABLE_OFFSET)
            row_counts_table = u32(data, offset + ROW_RUN_COUNTS_TABLE_OFFSET)
            face_table = u32(data, offset + ROW_FACE_TABLE_OFFSET)
            render_height = u32(data, offset + ROW_HEIGHT_OFFSET)
            if (
                not plausible_pointer(face_table)
                or not plausible_pointer(row_table)
                or not plausible_pointer(row_counts_table)
                or not 1 <= render_height <= MAX_RUNTIME_ROWS
            ):
                continue
            stats["rowrun_pointer_candidates"] += 1
            renderer_mode = u32(data, offset + ROW_RENDER_MODE_OFFSET)
            if renderer_mode > 2:
                continue
            visibility_mask = u16(data, offset + ROW_VISIBILITY_MASK_OFFSET)
            signature = (face_table, descriptor_table, row_table, face_count)
            if signature in seen:
                continue
            seen.add(signature)
            stats["strict_renderer_candidates"] += 1
            row_run_summary = summarize_row_runs(
                pid,
                row_table,
                row_counts_table,
                render_height,
                renderer_mode,
                visibility_mask,
            )
            visibility_map_call = summarize_visibility_map_call(
                pid, row_table, row_counts_table, visibility_candidates
            )
            mode1_surface_comparison = summarize_mode1_surface(
                pid,
                u32(data, offset + ROW_OUTPUT_OFFSET),
                u32(data, offset + ROW_SURFACE_WIDTH_OFFSET),
                u32(data, offset + ROW_SURFACE_HEIGHT_OFFSET),
                u32(data, offset + ROW_CLIPPED_WIDTH_OFFSET),
                s32(data, offset + ROW_ORIGIN_X_OFFSET),
                s32(data, offset + ROW_ORIGIN_Y_OFFSET),
                renderer_mode,
                screenshot,
            )
            results.append(
                {
                    "renderer_address": hex(candidate_address),
                    "renderer_mode_field_0x174": renderer_mode,
                    "output_pointer_0x14c": hex(u32(data, offset + ROW_OUTPUT_OFFSET)),
                    "face_table": hex(face_table),
                    "vertex_table": hex(vertex_table),
                    "vertex_count": vertex_count,
                    "vertex_table_extent_bytes": vertex_table_extent,
                    "vertex_table_extent_matches_count_and_stride": (
                        vertex_table_extent == vertex_count * LIVE_VERTEX_RECORD_STRIDE
                        if vertex_table_extent is not None
                        else False
                    ),
                    "face_flags": hex(u32(data, offset + ROW_FACE_FLAGS_OFFSET)),
                    "face_count": face_count,
                    "descriptor_table": hex(descriptor_table),
                    "descriptor_count": descriptor_count,
                    "row_run_table": hex(row_table),
                    "row_run_counts_table": hex(row_counts_table),
                    "visibility_mask": hex(visibility_mask),
                    "row_run_summary": row_run_summary,
                    "visibility_map_call": visibility_map_call,
                    "vertex_geometry_comparison": vertex_geometry_comparison,
                    "mode1_surface_comparison": mode1_surface_comparison,
                    "material_match": matched_textures,
                }
            )
    return {
        "scan_stats": stats,
        "material_candidates": material_candidates,
        "renderers": results,
    }


def picker_selection_schedule(selected_model_row: int) -> dict[str, object]:
    if (
        isinstance(selected_model_row, bool)
        or not isinstance(selected_model_row, int)
        or not 0 <= selected_model_row < len(EXPECTED_LABELS)
    ):
        raise ValueError("selected model row must be from 0 through 7")
    click_count = abs(selected_model_row - DEFAULT_ROW)
    direction_x = 466 if selected_model_row < DEFAULT_ROW else 529
    click_seconds = [85 + 3 * index for index in range(click_count)]
    picker_capture_second = (
        max(90, click_seconds[-1] + 2) if click_seconds else 90
    )
    vehicle_confirm_second = picker_capture_second + 2
    return {
        "selected_model_row": selected_model_row,
        "click_count": click_count,
        "direction_x": direction_x,
        "click_seconds": click_seconds,
        "picker_capture_second": picker_capture_second,
        "vehicle_confirm_second": vehicle_confirm_second,
        "race_schedule_shift_seconds": vehicle_confirm_second - 92,
    }


def race_command(
    iso: Path,
    course: str,
    advance_race_start: bool = False,
    drive_forward: bool = False,
    drive_input_method: str = "x11",
    selected_model_row: int | None = None,
    visibility_timeline: bool = False,
    trace_map_call_entry: bool = False,
    trace_scene_arrays: bool = False,
    trace_projected_body: bool = False,
    map_call_entry_after_runner_second: int | None = None,
    trace_map_call_entry_during_drive: bool = False,
    map_call_entry_drive_after_second: int | None = None,
    trace_map_loader: bool = False,
    schedule_delay_seconds: int = 0,
) -> tuple[list[str], dict[str, str], int]:
    if not 0 <= schedule_delay_seconds <= 20:
        raise ValueError("schedule delay must be from 0 through 20 seconds")
    if drive_input_method not in {"x11", "win32-scancode"}:
        raise ValueError("drive input method must be x11 or win32-scancode")
    command = [
        "bash",
        str(REPO / "analysis/scripts/run-mcr03-wine.sh"),
        "--skip-trailer-after", "15",
        "--click-after", str(37 + schedule_delay_seconds), "82", "110",
        "--click-after", str(39 + schedule_delay_seconds), "82", "110",
        "--click-after", str(47 + schedule_delay_seconds), "82", "398",
        "--click-after", str(49 + schedule_delay_seconds), "82", "398",
        "--click-after", str(56 + schedule_delay_seconds), "530", "410",
        "--click-after", str(58 + schedule_delay_seconds), "530", "410",
        "--click-after", str(65 + schedule_delay_seconds), "443", "449",
        "--click-after", str(67 + schedule_delay_seconds), "443", "449",
        "--click-after", str(78 + schedule_delay_seconds), "530", "373",
        "--click-after", str(81 + schedule_delay_seconds), "530", "373",
        "--capture-at", str(84 + schedule_delay_seconds),
    ]
    schedule_shift = schedule_delay_seconds
    vehicle_confirm_second = 92 + schedule_delay_seconds
    if selected_model_row is not None:
        selection = picker_selection_schedule(selected_model_row)
        schedule_shift += int(selection["race_schedule_shift_seconds"])
        vehicle_confirm_second = (
            int(selection["vehicle_confirm_second"]) + schedule_delay_seconds
        )
        for second in selection["click_seconds"]:
            command.extend(
                [
                    "--click-after",
                    str(second + schedule_delay_seconds),
                    str(selection["direction_x"]),
                    "373",
                ]
            )
        command.extend(
            [
                "--capture-at",
                str(int(selection["picker_capture_second"]) + schedule_delay_seconds),
            ]
        )
    command.extend(["--click-after", str(vehicle_confirm_second), "438", "432"])
    if course == "initial":
        capture_second = (
            min(139, 130 + schedule_shift)
            if trace_map_call_entry
            else 115 + schedule_shift
        )
        command.extend(
            [
                "--capture-at", str(95 + schedule_shift),
                "--click-after", str(103 + schedule_shift), "443", "449",
            ]
        )
        base_capture_seconds = (
            VISIBILITY_TIMELINE_CAPTURE_SECONDS
            if visibility_timeline
            else ACTIVE_RACE_CLOCK_CAPTURE_SECONDS
        )
        capture_seconds = tuple(
            second + schedule_shift for second in base_capture_seconds
        )
        if not visibility_timeline:
            capture_seconds = (*capture_seconds, capture_second)
        if drive_forward:
            capture_second = DRIVE_TIMELINE_CAPTURE_SECONDS[-1] + schedule_shift
            input_option = (
                "--key-hold-after-race-start"
                if drive_input_method == "x11"
                else "--win32-key-hold-after-race-start"
            )
            command.extend(
                [
                    "--capture-at", str(106 + schedule_shift),
                    input_option,
                    str(DRIVE_FORWARD_GATE_AFTER_SECOND + schedule_shift),
                    str(DRIVE_FORWARD_GATE_TIMEOUT_SECONDS),
                    "Up", str(DRIVE_FORWARD_HOLD_MS),
                ]
            )
            capture_seconds = tuple(
                second + schedule_shift
                for second in DRIVE_TIMELINE_CAPTURE_SECONDS[1:]
            )
        for second in capture_seconds:
            command.extend(["--capture-at", str(second)])
    elif course == "desert":
        # Course loading shifts the race clock relative to wall time; this
        # one-second offset brings the desert sample closer to the initial
        # course's observed 8.00-second race clock at 115 runner seconds.
        capture_second = (
            min(139, 130 + schedule_shift)
            if trace_map_call_entry or trace_map_loader
            else 116 + schedule_shift
        )
        command.extend(
            [
                "--click-after", str(98 + schedule_shift), "513", "238",
                "--capture-at", str(101 + schedule_shift),
                "--click-after", str(105 + schedule_shift), "443", "449",
            ]
        )
        if trace_map_loader:
            command.extend(
                ["--trace-map-loader-after", str(99 + schedule_shift)]
            )
        command.extend(["--capture-at", str(capture_second)])
    else:
        # Advance twice to sample the next course after the already-tested
        # initial and one-step desert choices while holding the vehicle fixed.
        capture_second = (
            min(139, 130 + schedule_shift)
            if trace_map_call_entry or visibility_timeline
            else 118 + schedule_shift
        )
        first_arrow, second_arrow, preview_capture, final_confirm = (
            (96, 99, 102, 103) if advance_race_start else (98, 101, 104, 105)
        )
        command.extend(
            [
                "--click-after", str(first_arrow + schedule_shift), "513", "238",
                "--click-after", str(second_arrow + schedule_shift), "513", "238",
                "--capture-at", str(preview_capture + schedule_shift),
                "--click-after", str(final_confirm + schedule_shift), "443", "449",
            ]
        )
        if drive_forward:
            capture_second = DRIVE_TIMELINE_CAPTURE_SECONDS[-1] + schedule_shift
            input_option = (
                "--key-hold-after-race-start"
                if drive_input_method == "x11"
                else "--win32-key-hold-after-race-start"
            )
            command.extend(
                [
                    "--capture-at", str(106 + schedule_shift),
                    input_option,
                    str(DRIVE_FORWARD_GATE_AFTER_SECOND + schedule_shift),
                    str(DRIVE_FORWARD_GATE_TIMEOUT_SECONDS),
                    "Up", str(DRIVE_FORWARD_HOLD_MS),
                ]
            )
            for second in DRIVE_TIMELINE_CAPTURE_SECONDS[1:]:
                command.extend(["--capture-at", str(second + schedule_shift)])
        elif visibility_timeline:
            for second in DRIVE_TIMELINE_CAPTURE_SECONDS:
                command.extend(["--capture-at", str(second + schedule_shift)])
        else:
            command.extend(["--capture-at", str(capture_second)])
    if trace_map_call_entry:
        if map_call_entry_after_runner_second is None:
            command.extend(
                [
                    "--trace-map-call-after-race-start",
                    str(100 + schedule_shift),
                    "30",
                ]
            )
        else:
            command.extend(
                [
                    "--trace-map-call-after-active-race",
                    str(map_call_entry_after_runner_second + schedule_shift),
                    "6",
                ]
            )
    if trace_map_call_entry_during_drive:
        drive_gate_after = (
            map_call_entry_drive_after_second
            if map_call_entry_drive_after_second is not None
            else DRIVE_TIMELINE_CAPTURE_SECONDS[3] + 2
        ) + schedule_shift
        command.extend(
            [
                "--trace-map-call-after-active-race",
                str(drive_gate_after),
                "6",
            ]
        )
    if trace_map_loader and course != "desert":
        raise ValueError("map-loader entry capture is currently scoped to the desert course")
    command.append(str(iso.resolve()))
    environment = os.environ.copy()
    environment["MCR07_SCENE_ARRAY_TRACE"] = "1" if trace_scene_arrays else "0"
    environment["MCR08_PROJECTED_BODY_TRACE"] = "1" if trace_projected_body else "0"
    scene_composition_trace = (
        environment.get("MCR08_SCENE_COMPOSITION_TRACE") == "1"
    )
    if trace_scene_arrays or trace_projected_body:
        effective_gate_second = (
            int(map_call_entry_after_runner_second or 0) + schedule_shift
        )
        if scene_composition_trace or trace_projected_body:
            # The first MCR-08 attempt was killed at the 142-second derived
            # limit before the scene-boundary breakpoint fired. Keep the
            # longer, still-bounded debugger window scoped to this opt-in trace.
            timeout_seconds = min(
                185,
                max(capture_second + 55, effective_gate_second + 45),
            )
        else:
            timeout_seconds = min(
                180,
                max(capture_second + 12, effective_gate_second + 15),
            )
    elif (
        trace_map_call_entry
        and map_call_entry_after_runner_second is not None
    ):
        effective_gate_second = (
            map_call_entry_after_runner_second + schedule_shift
        )
        timeout_seconds = min(
            180,
            max(136 + schedule_shift, effective_gate_second + 45),
        )
    elif trace_map_call_entry or trace_map_loader:
        timeout_seconds = 185
    elif trace_map_call_entry_during_drive:
        requested_gate_second = (
            map_call_entry_drive_after_second
            if map_call_entry_drive_after_second is not None
            else DRIVE_TIMELINE_CAPTURE_SECONDS[3] + 2
        )
        effective_gate_second = requested_gate_second + schedule_shift
        # Leave a bounded debugger window after the active-race gate. A fixed
        # 136-second timeout left only 12 seconds after a second-124 request,
        # so Wine killed the game before GDB could attach to the render call.
        timeout_seconds = min(
            180,
            max(136 + schedule_shift, effective_gate_second + 45),
        )
    else:
        no_input_visibility_timeline = (
            visibility_timeline and course == "second-next"
        )
        timeout_seconds = min(
            180,
            (136 if drive_forward or no_input_visibility_timeline else 120)
            + schedule_shift,
        )
    if (
        trace_map_call_entry
        and map_call_entry_after_runner_second is not None
    ):
        capture_delay_seconds = capture_second
    else:
        capture_delay_seconds = (
            180
            if trace_map_call_entry or trace_map_loader
            else min(
                160,
                (
                    130
                    if drive_forward
                    or (visibility_timeline and course == "second-next")
                    else 118
                )
                + schedule_shift,
            )
        )
    environment.update(
        MCR03_TIMEOUT_SECONDS=str(timeout_seconds),
        MCR03_CAPTURE_DELAY_SECONDS=str(capture_delay_seconds),
        MCR03_CAPTURE_SCREEN="1",
        MCR03_TRACE_FILE_IO="1",
    )
    return command, environment, capture_second


def build_win32_sendinput_helper() -> dict[str, object]:
    """Build the bounded key helper; the helper only runs inside Wine/Xvfb."""
    compiler = shutil.which("winegcc")
    if compiler is None:
        raise SystemExit("winegcc is required to build the SendInput probe helper")
    SENDINPUT_HELPER_WRAPPER.parent.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [
            compiler,
            "-o",
            str(SENDINPUT_HELPER_WRAPPER),
            str(SENDINPUT_HELPER_SOURCE),
            "-luser32",
        ],
        cwd=REPO,
        check=False,
        capture_output=True,
        text=True,
        timeout=60,
    )
    if result.returncode != 0:
        raise SystemExit(
            "could not build the Wine SendInput helper: "
            + (result.stderr.strip() or result.stdout.strip())
        )
    for artifact in (SENDINPUT_HELPER_WRAPPER, SENDINPUT_HELPER_BINARY):
        if not artifact.is_file() or artifact.stat().st_size == 0:
            raise SystemExit(f"winegcc did not produce helper artifact: {artifact}")
    return {
        "method": "Wine Win32 SendInput API via the mcr03 named desktop",
        "source": str(SENDINPUT_HELPER_SOURCE.relative_to(REPO)),
        "source_sha256": sha256(SENDINPUT_HELPER_SOURCE.read_bytes()),
        "wrapper_sha256": sha256(SENDINPUT_HELPER_WRAPPER.read_bytes()),
        "binary_sha256": sha256(SENDINPUT_HELPER_BINARY.read_bytes()),
        "compiler": compiler,
        "compiler_stdout": result.stdout.strip(),
        "compiler_stderr": result.stderr.strip(),
    }


def selection_attempt_metadata(
    selected_model_row: int | None, run_dir: Path
) -> dict[str, object] | None:
    if selected_model_row is None or isinstance(selected_model_row, bool):
        return None
    selection = picker_selection_schedule(selected_model_row)
    screenshot_second = int(selection["picker_capture_second"])
    screenshot = run_dir / f"picker-{screenshot_second}s.ppm"
    clicks_from_default = int(selection["click_count"])
    direction = (
        "left" if selected_model_row < DEFAULT_ROW else "right"
    )
    arrow_word = "arrow" if clicks_from_default == 1 else "arrows"
    return {
        "expected_label": EXPECTED_LABELS[selected_model_row],
        "expected_model_row": selected_model_row,
        "selection_action": (
            "kept default picker row 2"
            if clicks_from_default == 0
            else f"{clicks_from_default} {direction} {arrow_word} from picker row 2"
        ),
        "picker_capture_second": screenshot_second,
        "race_schedule_shift_seconds": selection["race_schedule_shift_seconds"],
        "picker_screenshot_sha256": sha256(screenshot.read_bytes()),
        "label_requires_visual_confirmation": True,
    }


def capture_renderer_sample(
    runner_pid: int,
    variants: dict[int, list[bytes]],
    source_vertices: dict,
    expected_wheel_xyz: list[tuple[int, int, int]] | None,
    visibility_candidates: dict[int, dict[str, object]],
    course: str,
    sample_second: int,
    screenshot: Path,
    label: str,
) -> dict[str, object]:
    capture: dict[str, object] = {
        "course_choice": course,
        "second": sample_second,
        "label": label,
        "screenshot_sha256": sha256(screenshot.read_bytes()),
        "game_processes": [],
        "renderers": [],
    }
    with Image.open(screenshot) as image_file:
        screenshot_image = image_file.convert("RGB")
    for pid, process_name in game_processes(runner_pid):
        capture["game_processes"].append({"pid": pid, "name": process_name})
        scan = scan_renderer_candidates(
            pid,
            variants,
            source_vertices,
            expected_wheel_xyz,
            screenshot_image,
            visibility_candidates,
        )
        capture.setdefault("process_scan_reports", []).append(
            {"pid": pid, "name": process_name, **scan}
        )
        capture["renderers"].extend(scan["renderers"])
    return capture


def write_map_call_surface_hint(run_dir: Path, capture: dict[str, object]) -> None:
    """Publish bounded mode-1 buffer metadata for the paused WineDbg action."""
    for renderer in capture.get("renderers", []):
        surface = renderer.get("mode1_surface_comparison")
        if not isinstance(surface, dict) or surface.get("status") != "sampled":
            continue
        width = int(surface["surface_width"])
        height = int(surface["surface_height"])
        byte_count = int(surface["byte_count"])
        pointer = int(surface["surface_pointer"], 16)
        if (
            not plausible_pointer(pointer)
            or width <= 0
            or height <= 0
            or byte_count != width * height * 2
            or byte_count > MAX_RENDER_BUFFER_BYTES
        ):
            continue
        hint = {
            "schema": "mcr06-paused-mode1-surface-hint.v1",
            "source_capture_second": capture.get("second"),
            "source_screenshot_sha256": capture.get("screenshot_sha256"),
            "renderer_address": renderer["renderer_address"],
            "surface_pointer": surface["surface_pointer"],
            "surface_width": width,
            "surface_height": height,
            "clipped_width": int(surface["clipped_width"]),
            "origin_xy": surface["origin_xy"],
            "byte_count": byte_count,
            "source_boundary": (
                "renderer metadata read after its scheduled screenshot stabilized; "
                "GDB must re-read and match these fields at the call breakpoint"
            ),
        }
        target = run_dir / "map-call-mode1-surface-hint.json"
        temporary = target.with_suffix(".json.tmp")
        temporary.write_text(json.dumps(hint, indent=2) + "\n", encoding="utf-8")
        temporary.chmod(0o600)
        temporary.replace(target)
        return


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", required=True, type=Path, help="read-only mount of the pinned ISO")
    parser.add_argument(
        "--course", choices=("initial", "desert", "second-next"), default="initial"
    )
    parser.add_argument(
        "--advance-race-start",
        action="store_true",
        help="for second-next only, use the verified two-arrow course-entry schedule",
    )
    parser.add_argument(
        "--drive-forward",
        action="store_true",
        help="for the initial or second-next course, wait for green lamps to clear and the race clock to advance, then hold Gas (Up) for 10s and capture a movement timeline",
    )
    parser.add_argument(
        "--drive-input-method",
        choices=("x11", "win32-scancode"),
        default="x11",
        help="deliver gated Up through X11 key events (default) or the Wine Win32 extended scan code",
    )
    parser.add_argument(
        "--select-micro",
        action="store_true",
        help="select picker row 0 with two left-arrow clicks before confirming the race",
    )
    parser.add_argument(
        "--select-kleinwagen",
        action="store_true",
        help="select picker row 1 with one left-arrow click before confirming the race",
    )
    parser.add_argument(
        "--select-kleinlaster",
        action="store_true",
        help="select picker row 3 with one right-arrow click before confirming the race",
    )
    parser.add_argument(
        "--select-transporter",
        action="store_true",
        help="select picker row 4 with two right-arrow clicks before confirming the race",
    )
    parser.add_argument(
        "--select-row",
        type=int,
        choices=range(8),
        help="select a picker model row from 0 through 7 before confirming the race",
    )
    parser.add_argument(
        "--visibility-timeline",
        action="store_true",
        help=(
            "sample live race renderer state without driving input; initial-course "
            "captures are at 106, 109, 112, 115 and 117, while second-next "
            "captures require --advance-race-start and use 106, 112, 115, 118, 121, 124 and 130"
        ),
    )
    parser.add_argument(
        "--trace-resource-selectors",
        action="store_true",
        help=(
            "poll the scene selector pair and candidate child+0x1820 row at "
            "100 Hz; validate the row against the picker label and race renderer"
        ),
    )
    parser.add_argument(
        "--trace-map-call-entry",
        action="store_true",
        help="after the active-race clock gate, attach WineDbg briefly and capture one FUN_0044c0c0 call entry",
    )
    parser.add_argument(
        "--trace-scene-arrays",
        action="store_true",
        help=(
            "with --trace-map-call-entry on the initial course, capture the five "
            "projected scene arrays at VA 0x421880 and detach immediately"
        ),
    )
    parser.add_argument(
        "--trace-projected-body",
        action="store_true",
        help=(
            "after the active-race gate on the initial course, capture the first "
            "FUN_00413700 projected mesh return and its FUN_004137a0 face-call inputs"
        ),
    )
    parser.add_argument(
        "--map-call-entry-after-runner-second",
        type=int,
        help=(
            "with --trace-map-call-entry and no driving input, schedule the "
            "active-race clock gate at this runner second"
        ),
    )
    parser.add_argument(
        "--texture-target-pixel",
        nargs=2,
        type=int,
        metavar=("X", "Y"),
        help=(
            "capture the first mode-1 textured-face sample resolving to this "
            "640x480 game pixel; requires a started race and a scheduled active-clock map call"
        ),
    )
    parser.add_argument(
        "--trace-map-call-entry-during-drive",
        action="store_true",
        help="after gated Up input begins, verify the advancing race clock and capture one FUN_0044c0c0 call entry during the drive timeline",
    )
    parser.add_argument(
        "--map-call-entry-drive-after-second",
        type=int,
        help="runner second for the later active-clock gate when tracing a moving call entry (default 120, before any schedule delay or row shift)",
    )
    parser.add_argument(
        "--schedule-delay-seconds",
        type=int,
        default=0,
        help=(
            "delay all scheduled route actions by 0 through 20 seconds; "
            "use when the isolated game window starts late"
        ),
    )
    parser.add_argument(
        "--trace-map-loader-before-course-confirm",
        action="store_true",
        help="attach before desert-course confirmation and capture FUN_0041dd00 to FUN_0044c6f0 resource selection",
    )
    args = parser.parse_args()
    if not 0 <= args.schedule_delay_seconds <= 20:
        parser.error("--schedule-delay-seconds must be from 0 through 20")
    if args.advance_race_start and args.course != "second-next":
        parser.error("--advance-race-start is only valid with --course second-next")
    if args.drive_forward and args.course not in {"initial", "second-next"}:
        parser.error("--drive-forward is only valid with --course initial or second-next")
    if args.drive_input_method != "x11" and not args.drive_forward:
        parser.error("--drive-input-method requires --drive-forward")
    if args.trace_map_call_entry and args.drive_forward:
        parser.error("--trace-map-call-entry cannot be combined with --drive-forward")
    if args.trace_scene_arrays and not args.trace_map_call_entry:
        parser.error("--trace-scene-arrays requires --trace-map-call-entry")
    if args.trace_projected_body and not args.trace_map_call_entry:
        parser.error("--trace-projected-body requires --trace-map-call-entry")
    if args.trace_scene_arrays and args.trace_projected_body:
        parser.error("choose one of --trace-scene-arrays or --trace-projected-body")
    if args.trace_scene_arrays and args.course != "initial":
        parser.error("--trace-scene-arrays is currently scoped to the initial course")
    if args.trace_scene_arrays and args.map_call_entry_after_runner_second is None:
        parser.error(
            "--trace-scene-arrays requires --map-call-entry-after-runner-second "
            "so its active-race gate follows the course start"
        )
    if args.trace_projected_body and args.course != "initial":
        parser.error("--trace-projected-body is currently scoped to the initial course")
    if args.trace_projected_body and args.map_call_entry_after_runner_second is None:
        parser.error(
            "--trace-projected-body requires --map-call-entry-after-runner-second "
            "so its active-race gate follows the course start"
        )
    if (
        args.map_call_entry_after_runner_second is not None
        and not args.trace_map_call_entry
    ):
        parser.error("--map-call-entry-after-runner-second requires --trace-map-call-entry")
    if args.texture_target_pixel is not None:
        target_x, target_y = args.texture_target_pixel
        if not (0 <= target_x < 640 and 0 <= target_y < 480):
            parser.error("--texture-target-pixel coordinates must be inside 640x480")
        if not (
            args.trace_map_call_entry
            and args.map_call_entry_after_runner_second is not None
            and args.advance_race_start
            and not args.drive_forward
        ):
            parser.error(
                "--texture-target-pixel requires --trace-map-call-entry, "
                "--map-call-entry-after-runner-second, --advance-race-start, and no driving input"
            )
    if args.trace_map_call_entry_during_drive and not args.drive_forward:
        parser.error("--trace-map-call-entry-during-drive requires --drive-forward")
    if args.trace_map_call_entry_during_drive and args.trace_map_call_entry:
        parser.error("choose one map-call entry capture mode")
    if (
        args.map_call_entry_drive_after_second is not None
        and not args.trace_map_call_entry_during_drive
    ):
        parser.error("--map-call-entry-drive-after-second requires --trace-map-call-entry-during-drive")
    if args.trace_map_loader_before_course_confirm and args.drive_forward:
        parser.error("--trace-map-loader-before-course-confirm cannot be combined with --drive-forward")
    if args.trace_map_loader_before_course_confirm and args.course != "desert":
        parser.error("--trace-map-loader-before-course-confirm currently requires --course desert")
    legacy_selection_rows = [
        row
        for enabled, row in (
            (args.select_micro, 0),
            (args.select_kleinwagen, 1),
            (args.select_kleinlaster, 3),
            (args.select_transporter, 4),
        )
        if enabled
    ]
    if len(legacy_selection_rows) > 1 or (
        args.select_row is not None and legacy_selection_rows
    ):
        parser.error("vehicle selection options cannot be combined")
    selected_for_schedule = (
        args.select_row
        if args.select_row is not None
        else legacy_selection_rows[0]
        if legacy_selection_rows
        else None
    )
    if args.map_call_entry_after_runner_second is not None:
        row_shift = (
            int(picker_selection_schedule(selected_for_schedule)["race_schedule_shift_seconds"])
            if selected_for_schedule is not None
            else 0
        ) + args.schedule_delay_seconds
        actual_gate_second = args.map_call_entry_after_runner_second + row_shift
        if not 1 <= actual_gate_second <= 180:
            parser.error("active-race map-call gate second must be from 1 through 180 after schedule adjustment")
    if args.map_call_entry_drive_after_second is not None:
        row_shift = (
            int(picker_selection_schedule(selected_for_schedule)["race_schedule_shift_seconds"])
            if selected_for_schedule is not None
            else 0
        ) + args.schedule_delay_seconds
        actual_gate_second = args.map_call_entry_drive_after_second + row_shift
        if not 1 <= actual_gate_second <= 180:
            parser.error("moving map-call gate second must be from 1 through 180 after schedule adjustment")
    if args.visibility_timeline and args.course not in {"initial", "second-next"}:
        parser.error("--visibility-timeline is only valid with --course initial or second-next")
    if (
        args.visibility_timeline
        and args.course == "second-next"
        and not args.advance_race_start
    ):
        parser.error(
            "second-next --visibility-timeline requires --advance-race-start"
        )
    if args.visibility_timeline and args.drive_forward:
        parser.error("--visibility-timeline cannot be combined with --drive-forward")
    dat_bytes = DAT_PATH.read_bytes()
    if sha256(dat_bytes) != EXPECTED_DAT_SHA256:
        raise SystemExit("local DAT SHA-256 does not match the canonical build")
    catalog = json.loads(CATALOG_PATH.read_text(encoding="utf-8"))
    selected_model_row = (
        args.select_row
        if args.select_row is not None
        else legacy_selection_rows[0]
        if legacy_selection_rows
        else None
    )
    model_row = DEFAULT_ROW if selected_model_row is None else selected_model_row
    variants = parse_model_texture_samples(dat_bytes, catalog, model_row)
    source_vertices = parse_model_source_vertices(dat_bytes, catalog, model_row, 8)
    visibility_candidates = decode_visibility_candidates(dat_bytes, catalog)
    model_header = parse_mode1_header_words(dat_bytes, catalog, model_row, 8)
    expected_wheel_xyz = generate_mode1_wheel_source_xyz(model_header)
    sendinput_helper_artifact = (
        build_win32_sendinput_helper()
        if args.drive_forward and args.drive_input_method == "win32-scancode"
        else None
    )
    command, environment, capture_second = race_command(
        args.iso,
        args.course,
        advance_race_start=args.advance_race_start,
        drive_forward=args.drive_forward,
        drive_input_method=args.drive_input_method,
        selected_model_row=selected_model_row,
        visibility_timeline=args.visibility_timeline,
        trace_map_call_entry=args.trace_map_call_entry,
        trace_scene_arrays=args.trace_scene_arrays,
        trace_projected_body=args.trace_projected_body,
        map_call_entry_after_runner_second=(
            args.map_call_entry_after_runner_second
        ),
        trace_map_call_entry_during_drive=args.trace_map_call_entry_during_drive,
        map_call_entry_drive_after_second=args.map_call_entry_drive_after_second,
        trace_map_loader=args.trace_map_loader_before_course_confirm,
        schedule_delay_seconds=args.schedule_delay_seconds,
    )
    schedule_shift = (
        args.schedule_delay_seconds
        + (
            int(picker_selection_schedule(selected_model_row)["race_schedule_shift_seconds"])
            if selected_model_row is not None
            else 0
        )
    )
    map_call_entry_drive_scheduled_after_second = (
        (
            args.map_call_entry_drive_after_second
            if args.map_call_entry_drive_after_second is not None
            else DRIVE_TIMELINE_CAPTURE_SECONDS[3] + 2
        )
        + schedule_shift
        if args.trace_map_call_entry_during_drive
        else None
    )
    map_call_entry_scheduled_after_runner_second = (
        args.map_call_entry_after_runner_second + schedule_shift
        if (
            args.trace_map_call_entry
            and args.map_call_entry_after_runner_second is not None
        )
        else None
    )
    if (
        map_call_entry_scheduled_after_runner_second is not None
        and map_call_entry_scheduled_after_runner_second >= capture_second
    ):
        parser.error(
            "active-race map-call gate must precede the final scheduled capture"
        )
    sample_seconds = (
        tuple(
            second + schedule_shift
            for second in (
                VISIBILITY_TIMELINE_CAPTURE_SECONDS
                if args.course == "initial"
                else DRIVE_TIMELINE_CAPTURE_SECONDS
            )
        )
        if args.visibility_timeline
        else tuple(second + schedule_shift for second in DRIVE_TIMELINE_CAPTURE_SECONDS)
        if args.drive_forward
        else (capture_second,)
    )
    capture_label = (
        "Race visibility sample"
        if args.visibility_timeline
        else "Drive input timeline"
        if args.drive_forward
        else "Race start"
    )
    log_path = REPO / "analysis/raw/mcr06-race-visibility-runner.log"

    with log_path.open("w", encoding="utf-8") as log:
        runner = subprocess.Popen(
            command,
            cwd=REPO,
            env=environment,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        print(f"runner_pid={runner.pid}", flush=True)
        run_glob = RUN_ROOT / f"*-{runner.pid}"
        run_dir = None
        for _ in range(300):
            matches = list(RUN_ROOT.glob(run_glob.name))
            if matches:
                run_dir = matches[0]
                break
            if runner.poll() is not None:
                break
            time.sleep(0.1)
        if run_dir is None:
            runner.wait()
            raise SystemExit("isolated runner did not create its evidence directory")

        texture_target_request = None
        if args.texture_target_pixel is not None:
            texture_target_request = {
                "schema": "mcr06-texture-target-pixel-request.v1",
                "screen_xy": list(args.texture_target_pixel),
                "coordinate_space": "640x480 game viewport, origin at top left",
                "method": (
                    "GDB conditional breakpoint at the pinned mode-1 texture "
                    "sample instruction, matching the output-pointer-derived "
                    "DirectDraw destination coordinate"
                ),
            }
            target_request_path = run_dir / "map-call-face-target-request.json"
            target_request_path.write_text(
                json.dumps(texture_target_request, indent=2) + "\n",
                encoding="utf-8",
            )
            target_request_path.chmod(0o600)

        selector_trace_stop = threading.Event()
        selector_trace_result: dict[str, object] = {}
        selector_trace_thread = None
        if args.trace_resource_selectors:
            selector_trace_thread = threading.Thread(
                target=sample_scene_selector_pair,
                args=(
                    runner.pid,
                    run_dir,
                    selector_trace_stop,
                    selector_trace_result,
                ),
                name="mcr06-scene-selector-sampler",
                daemon=True,
            )
            selector_trace_thread.start()

        active_race_clock_gate = None
        active_clock_gate_required = (
            args.course == "initial"
            and not args.visibility_timeline
            and not args.drive_forward
        ) or (
            args.course == "second-next"
            and args.visibility_timeline
            and not args.drive_forward
        )
        if active_clock_gate_required:
            gate_base_seconds = (
                ACTIVE_RACE_CLOCK_CAPTURE_SECONDS
                if args.course == "initial"
                else (106, 112, 115)
            )
            gate_seconds = tuple(
                second + schedule_shift for second in gate_base_seconds
            ) + (capture_second,)
            gate_images = []
            for second in gate_seconds:
                gate_screenshot = run_dir / f"picker-{second}s.ppm"
                if not wait_for_capture(gate_screenshot, runner, timeout=180.0):
                    raise SystemExit(
                        f"race clock gate screenshot is missing: {gate_screenshot}"
                    )
                with Image.open(gate_screenshot) as image_file:
                    gate_images.append(image_file.convert("RGB"))
            active_race_clock_gate = summarize_active_race_clock_progression(
                gate_images
            )
            active_race_clock_gate["capture_seconds"] = list(gate_seconds)
            active_race_clock_gate["pixel_region_xyxy"] = list(RACE_CLOCK_REGION)
            if not active_race_clock_gate["passed"]:
                if runner.poll() is None:
                    runner.terminate()
                    runner.wait()
                raise SystemExit(
                    "the HUD race clock did not advance across two successive "
                    "capture intervals; refusing to report an active-race sample"
                )

        captures = []
        for sample_second in sample_seconds:
            screenshot = run_dir / f"picker-{sample_second}s.ppm"
            # Scheduled captures and memory reads are close in time, but are
            # not frame-locked. The game remains bounded by the runner timeout.
            if not wait_for_capture(screenshot, runner, timeout=180.0):
                raise SystemExit(f"race visibility screenshot is missing: {screenshot}")
            capture_sample = capture_renderer_sample(
                runner.pid,
                variants,
                source_vertices,
                expected_wheel_xyz,
                visibility_candidates,
                args.course,
                sample_second,
                screenshot,
                capture_label,
            )
            captures.append(capture_sample)
            if args.trace_map_call_entry_during_drive:
                write_map_call_surface_hint(run_dir, capture_sample)
        capture = captures[-1]

        report = {
            "schema": "mcr06-race-renderer-visibility-probe.v19",
            "run_dir": str(run_dir),
            "course_choice": args.course,
            "model_row": model_row,
            "model_dat_ids_by_variant": list(variants),
            "canonical_dat_sha256": EXPECTED_DAT_SHA256,
            "visibility_payload_candidates": {
                str(resource_id): {
                    key: value
                    for key, value in candidate.items()
                    if key != "grid_bytes"
                }
                for resource_id, candidate in visibility_candidates.items()
            },
            "selection_attempt": selection_attempt_metadata(
                selected_model_row,
                run_dir,
            ),
            "active_race_clock_gate": active_race_clock_gate,
            "map_helper_call_entry_requested": (
                (args.trace_map_call_entry and not args.trace_projected_body)
                or args.trace_map_call_entry_during_drive
            ),
            "projected_body_trace_requested": args.trace_projected_body,
            "map_helper_call_entry_during_drive_requested": (
                args.trace_map_call_entry_during_drive
            ),
            "map_helper_call_entry_during_drive_scheduled_after_runner_second": (
                map_call_entry_drive_scheduled_after_second
            ),
            "texture_face_target_request": texture_target_request,
            "map_loader_call_entry_requested": args.trace_map_loader_before_course_confirm,
            "controlled_input": (
                {
                    "action": "held acceleration after the HUD confirmed active race time",
                    "manual_reference_action": "Gas / Pfeil auf",
                    "x11_keysym": "Up",
                    "input_delivery": (
                        "XTEST key event to the focused game window on private "
                        "Xvfb after the active-race gate"
                        if args.drive_input_method == "x11"
                        else "Win32 SendInput extended scan-code event 0x48/E0 "
                        "on the mcr03 Wine desktop after isolated X11 focus verification"
                    ),
                    "input_method": args.drive_input_method,
                    "scheduled_after_runner_second": (
                        DRIVE_FORWARD_GATE_AFTER_SECOND + schedule_shift
                    ),
                    "race_start_gate_timeout_seconds": DRIVE_FORWARD_GATE_TIMEOUT_SECONDS,
                    "race_start_gate": {
                        "condition": "green start lamps observed, then red and green lamps dark in two consecutive root-window captures, followed by a HUD race-time change from the pre-countdown frame and a further change during active play",
                        "pixel_region_xyxy": [270, 80, 360, 155],
                        "minimum_green_pixels": 40,
                        "maximum_red_pixels": 9,
                        "green_frames_required": 2,
                        "dark_frames_required_after_green": 2,
                        "maximum_dark_red_pixels": 9,
                        "maximum_dark_green_pixels": 9,
                    },
                    "race_clock_gate": {
                        "pixel_region_xyxy": list(RACE_CLOCK_REGION),
                        "minimum_changed_pixels_per_interval": RACE_CLOCK_MIN_CHANGED_PIXELS,
                        "sample_interval_seconds": RACE_CLOCK_SAMPLE_INTERVAL_SECONDS,
                        "successive_advances_required": RACE_CLOCK_ADVANCES_REQUIRED,
                        "first_advance_reference": "HUD clock frame captured when the race-start gate begins, before the green-to-dark sequence",
                        "timeout_seconds": 8,
                    },
                    "duration_ms": DRIVE_FORWARD_HOLD_MS,
                    "selected_model_row": model_row,
                    "manual_control_confirmation": (
                        "project owner confirmed Arrow Up accelerates forward in Wine"
                    ),
                }
                if args.drive_forward
                else None
            ),
            "input_helper_artifact": sendinput_helper_artifact,
            "memory_sample_timing": "after the scheduled screenshot file stabilized",
            "capture": capture,
        }
        if args.visibility_timeline:
            report["visibility_timeline"] = captures
        if args.drive_forward:
            report["drive_timeline"] = captures
        output = run_dir / "runtime-race-renderer-visibility-probe.json"
        output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        runner_status = runner.wait()
        if selector_trace_thread is not None:
            selector_trace_stop.set()
            selector_trace_thread.join(timeout=5)
            report["runtime_scene_selector_pair_trace"] = selector_trace_result.get(
                "summary",
                {"status": "sampler_summary_unavailable"},
            )

    result_path = run_dir / "result.txt"
    report["runner_exit"] = runner_status
    report["runner_result"] = result_path.read_text(errors="replace") if result_path.exists() else None
    if args.trace_map_call_entry or args.trace_map_call_entry_during_drive:
        debug_log = run_dir / "map-call-entry.log"
        debug_text = debug_log.read_text(errors="replace") if debug_log.is_file() else ""
        if args.trace_projected_body:
            body_events = [
                line.strip()
                for line in debug_text.splitlines()
                if line.startswith("MCR08_PROJECTED_BODY_")
                or line.startswith("MCR08_FACE_")
                or line.startswith("MCR08_BODY_")
            ]
            body_artifacts = {}
            for artifact_name in (
                "mcr08-projected-body-vertices.bin",
                "mcr08-projected-body-vertices-before-faces.bin",
                "mcr08-body-directdraw-rows190-249-at-13700-return.rgb565",
                "mcr08-body-intermediate-at-13700-return.rgb565",
                "mcr08-body-directdraw-rows190-249-before-faces.rgb565",
                "mcr08-body-directdraw-rows190-249-after-faces.rgb565",
                "mcr08-body-intermediate-before-faces.rgb565",
                "mcr08-body-intermediate-after-faces.rgb565",
                "mcr08-body-wheel-renderer-state.bin",
                *(f"mcr08-body-matrix-{offset:x}.bin" for offset in (0x184, 0x1C4, 0x204, 0x244)),
            ):
                artifact_path = run_dir / artifact_name
                body_artifacts[artifact_name] = {
                    "status": "captured" if artifact_path.is_file() else "missing",
                    "bytes": artifact_path.stat().st_size if artifact_path.is_file() else 0,
                    "sha256": sha256(artifact_path.read_bytes()) if artifact_path.is_file() else None,
                }
            body_return_line = next(
                (line for line in body_events if line.startswith("MCR08_PROJECTED_BODY_RETURN ")),
                None,
            )
            body_face_capture = any(
                line == "MCR08_BODY_FACE_CALL_CAPTURE=passed" for line in body_events
            )
            body_face_post = any(
                line == "MCR08_BODY_FACE_POST_CAPTURE=passed" for line in body_events
            )
            body_face_pre = any(
                line.startswith("MCR08_FACE_CALL_PRE pc=") for line in body_events
            )
            body_face_not_reached = any(
                line == "MCR08_FACE_CALL_PRE=not_reached reason=FUN_00413700_returned_invisible"
                for line in body_events
            )
            visible = (
                ("visible=1" in body_return_line)
                if body_return_line is not None
                else None
            )
            body_complete = body_return_line is not None and (
                (visible and body_face_capture and body_face_post)
                or (visible is False and body_face_not_reached)
            )
            report["projected_body_trace"] = {
                "status": (
                    "captured"
                    if body_complete
                    else "partial"
                    if body_return_line
                    else "not_captured"
                ),
                "body_return_captured": body_return_line is not None,
                "visible": visible,
                "face_call_observed": body_face_pre,
                "face_call_status": (
                    "captured"
                    if body_face_capture
                    else "not_reached_invisible"
                    if body_face_not_reached
                    else "observed_partial"
                    if body_face_pre
                    else "missing"
                    if visible
                    else "not_applicable"
                ),
                "return_site_va": "0x424278",
                "face_call_site_va": "0x4242c8",
                "events": body_events,
                "artifacts": body_artifacts,
                "capture_boundary": (
                    "post-FUN_00413700 projected vertices and clip result, then "
                    "pre-FUN_004137a0 face-call arguments; not a post-face draw capture"
                ),
            }
        observed_call = parse_map_call_entry(
            debug_text,
            movement_input_sent=args.trace_map_call_entry_during_drive,
        )
        scene_array_snapshot = parse_scene_array_snapshot(debug_text, run_dir)
        mode1_surface_capture = parse_mode1_surface_capture(debug_text, run_dir)
        post_413a10_capture = parse_post_413a10_capture(debug_text, run_dir)
        projected_face_target_buffers = {
            "before_helper": parse_projected_face_target_capture(
                debug_text, run_dir, "ENTRY"
            ),
            "after_fun_00413a10": parse_projected_face_target_capture(
                debug_text, run_dir, "POST"
            ),
            "field_basis": (
                "FUN_00417050 reads renderer +0x104/+0x108 as the RGB565 target "
                "and word pitch at VA 0x4171b2-0x4171c8; live DirectDraw Lock "
                "pointer/pitch equality is recorded separately"
            ),
        }
        runtime_layout = mode1_surface_capture.get("runtime_layout")
        if observed_call is not None and isinstance(runtime_layout, dict):
            endpoints = observed_call["projected_region"]["signed_i32_endpoints"]
            if len(endpoints) == 4 and all(
                runtime_layout.get(key) is not None
                for key in (
                    "surface_width", "surface_height", "clipped_width",
                    "origin_x", "origin_y",
                )
            ):
                rect_x0, rect_y0, rect_x1, rect_y1 = (
                    int(value) for value in endpoints
                )
                rect_width = rect_x1 - rect_x0
                rect_height = rect_y1 - rect_y0
                mode1_surface_capture["call_rectangle_correlation"] = {
                    "rectangle_xyxy": list(endpoints),
                    "renderer_origin_xy": [
                        int(runtime_layout["origin_x"]),
                        int(runtime_layout["origin_y"]),
                    ],
                    "rectangle_extent_xy": [rect_width, rect_height],
                    "renderer_clipped_width": int(runtime_layout["clipped_width"]),
                    "renderer_surface_height": int(runtime_layout["surface_height"]),
                    "origin_matches_rectangle_top_left": (
                        int(runtime_layout["origin_x"]) == rect_x0
                        and int(runtime_layout["origin_y"]) == rect_y0
                    ),
                    "clipped_width_matches_rectangle_width": (
                        int(runtime_layout["clipped_width"]) == rect_width
                    ),
                    "surface_height_matches_rectangle_height": (
                        int(runtime_layout["surface_height"]) == rect_height
                    ),
                    "boundary": (
                        "renderer fields and FUN_0044c0c0 stack rectangle read at "
                        "the same WineDbg breakpoint; semantic interpretation remains open"
                    ),
                }
        breakpoint_frame = run_dir / "map-call-entry-frame.ppm"
        report["map_helper_call_entry"] = {
            "status": (
                "captured"
                if observed_call is not None
                or (
                    args.trace_scene_arrays
                    and scene_array_snapshot["status"] == "captured"
                )
                else "not_captured"
            ),
            "debugger_completion_status": (
                "passed"
                if "MCR06_CALL_ENTRY_CAPTURE=passed" in debug_text
                or (
                    args.trace_scene_arrays
                    and scene_array_snapshot["status"] == "captured"
                )
                else "partial"
                if observed_call is not None
                else "not_captured"
            ),
            "function_va": "0x421880" if args.trace_scene_arrays else "0x44c0c0",
            "race_start_gate_required": not (
                args.trace_map_call_entry_during_drive
                or map_call_entry_scheduled_after_runner_second is not None
            ),
            "active_race_clock_gate_required": (
                args.trace_map_call_entry_during_drive
                or map_call_entry_scheduled_after_runner_second is not None
            ),
            "movement_input_sent": args.drive_forward,
            "scheduled_after_runner_second": (
                map_call_entry_drive_scheduled_after_second
                if map_call_entry_drive_scheduled_after_second is not None
                else map_call_entry_scheduled_after_runner_second
            ),
            "log_sha256": sha256(debug_log.read_bytes()) if debug_log.is_file() else None,
            "observed_call": observed_call,
            "observed_return": parse_map_call_return(
                debug_text, run_dir, observed_call
            ),
            "mode1_surface_capture": mode1_surface_capture,
            "post_413a10_return_capture": post_413a10_capture,
            "directdraw_flip_capture": parse_directdraw_flip_capture(
                debug_text, run_dir
            ),
            "textured_face_consumer_trace": parse_textured_face_consumer_trace(
                debug_text,
                tuple(args.texture_target_pixel)
                if args.texture_target_pixel is not None
                else None,
            ),
            "projected_face_target_buffers": projected_face_target_buffers,
            "scene_array_snapshot": scene_array_snapshot,
            "scene_render_target_binding": parse_scene_render_target_binding(
                debug_text
            ),
            "breakpoint_frame_capture": {
                "status": "captured" if breakpoint_frame.is_file() else "not_captured",
                "path": breakpoint_frame.name,
                "sha256": sha256(breakpoint_frame.read_bytes())
                if breakpoint_frame.is_file()
                else None,
                "boundary": "private Xvfb root captured while stopped at the helper-entry breakpoint",
            },
            "summary_lines": [
                line.strip()
                for line in debug_text.splitlines()
                if line.startswith((
                    "MCR06_ACTIVE_RACE_GATE",
                    "MCR06_ACTIVE_RACE_CLOCK_GATE",
                    "MCR06_TARGET_WPID=",
                    "MCR06_CALL_ENTRY ",
                    "MCR06_CALL_OWNER ",
                    "MCR06_CALL_RETURN_PC ",
                    "MCR06_RECT ",
                    "MCR06_CALL_ENTRY_CAPTURE=",
                    "MCR06_CALL_SCREEN_CAPTURE=",
                    "MCR06_MODE1_SURFACE_ENTRY ",
                    "MCR06_MODE1_SURFACE_CAPTURE=",
                    "MCR06_CALL_RETURN ",
                    "MCR06_RETURN_WORDS ",
                    "MCR06_RETURN_CAPTURE=",
                    "MCR06_TEXTURE_FACE_ENTRY ",
                    "MCR06_TEXTURE_FACE_TARGET_MATCH ",
                    "MCR06_TEXTURE_FACE_TARGET=not_found ",
                    "MCR06_TEXTURE_FACE_DESCRIPTOR ",
                    "MCR06_TEXTURE_FACE_UV ",
                    "MCR06_TEXTURE_FACE_CORNER ",
                    "MCR06_TEXTURE_SAMPLE ",
                    "MCR06_TEXTURE_PIXEL_STORE ",
                    "MCR06_TEXTURE_PIXEL_COORD ",
                    "MCR06_TEXTURE_RESOLVE_ENTRY ",
                    "MCR06_TEXTURE_RESOLVE_PIXEL_PENDING ",
                    "MCR06_TEXTURE_RESOLVE_PIXEL_RETURN ",
                    "MCR07_COURSE_OBJECT_CANDIDATE",
                    "MCR07_SCENE_TARGET_DUMP=",
                    "MCR07_SCENE_QUEUE_BEGIN",
                    "MCR07_SCENE_QUEUE_ITEM",
                    "MCR07_SCENE_MESH",
                    "MCR07_SCENE_QUEUE_END",
                    "MCR07_SCENE_ARRAY_CALLSITE",
                    "MCR07_SCENE_ARRAY_CAPTURE ",
                    "MCR07_SCENE_ARRAY_SNAPSHOT=",
                    "MCR08_",
                ))
            ],
        }
        if observed_call is not None:
            caller_object = observed_call.get("caller_object") or {}
            caller_renderer = caller_object.get("renderer")
            timeline = report.get("drive_timeline") or []
            renderer_matches = []
            if isinstance(caller_renderer, str):
                for sample in timeline:
                    if not isinstance(sample, dict):
                        continue
                    for renderer in sample.get("renderers", []):
                        if (
                            isinstance(renderer, dict)
                            and renderer.get("renderer_address") == caller_renderer
                        ):
                            material = renderer.get("material_match") or {}
                            renderer_matches.append(
                                {
                                    "runner_second": sample.get("second"),
                                    "renderer_address": caller_renderer,
                                    "renderer_mode": renderer.get("renderer_mode_field_0x174"),
                                    "vertex_count": renderer.get("vertex_count"),
                                    "face_count": renderer.get("face_count"),
                                    "exact_variant_matches_all_textures": material.get(
                                        "exact_variant_matches_all_textures", []
                                    ),
                                }
                            )
            report["map_helper_call_entry"]["caller_renderer_correlation"] = {
                "status": "matched" if renderer_matches else "no_exact_sample_match",
                "caller_renderer": caller_renderer,
                "selected_model_row": report.get("model_row"),
                "selected_model_dat_ids_by_variant": report.get("model_dat_ids_by_variant"),
                "scheduled_renderer_matches": renderer_matches,
                "boundary": (
                    "exact renderer address equality between the helper caller node "
                    "and later scheduled runtime samples; those samples are not tick-locked"
                ),
            }
            integrate_map_call_entry(
                report,
                debug_text,
                movement_input_sent=args.trace_map_call_entry_during_drive,
            )
    if args.trace_map_loader_before_course_confirm:
        loader_report_path = run_dir / "runtime-map-loader-entry.json"
        loader_log_path = run_dir / "map-loader-entry.log"
        if loader_report_path.is_file():
            loader_report = json.loads(loader_report_path.read_text(encoding="utf-8"))
        else:
            loader_report = {
                "schema": "mcr06-map-loader-entry.v1",
                "status": "not_captured",
                "reason": "WineDbg helper did not write a loader-entry report",
            }
        loader_entry = loader_report.get("observed_loader_entry") or {}
        selected_resource_id = loader_entry.get("selected_resource_id")
        loader_this = loader_entry.get("this")
        loader_correlations = []
        for renderer in capture.get("renderers", []):
            visibility_map = (renderer.get("visibility_map_call") or {}).get(
                "visibility_map_object", {}
            )
            grid = visibility_map.get("grid_summary", {})
            candidate = next(
                (
                    item
                    for item in grid.get("decoded_dat_candidate_comparisons", [])
                    if item.get("resource_id") == selected_resource_id
                ),
                None,
            )
            runtime_map_address = visibility_map.get("address")
            loader_correlations.append(
                {
                    "renderer_address": renderer.get("renderer_address"),
                    "loader_this": hex(loader_this) if isinstance(loader_this, int) else None,
                    "runtime_visibility_map_address": runtime_map_address,
                    "loader_this_matches_runtime_visibility_map": (
                        isinstance(loader_this, int)
                        and isinstance(runtime_map_address, str)
                        and int(runtime_map_address, 0) == loader_this
                    ),
                    "selected_resource_id": selected_resource_id,
                    "selected_resource_grid_matches_exactly": (
                        candidate.get("cell_bytes_match_exactly")
                        if candidate is not None
                        else None
                    ),
                    "matched_grid_sha256": (
                        candidate.get("payload_grid_sha256")
                        if candidate is not None
                        else None
                    ),
                }
            )
        loader_report["same_run_renderer_correlations"] = loader_correlations
        report["map_loader_call_entry"] = {
            **loader_report,
            "runner_log_sha256": (
                sha256(loader_log_path.read_bytes())
                if loader_log_path.is_file()
                else None
            ),
            "course_confirm_runner_second": 105 + schedule_shift,
            "debugger_attach_runner_second": 99 + schedule_shift,
            "movement_input_sent": False,
            "race_start_gate_required": False,
        }
    if args.drive_forward:
        report["controlled_input"]["race_start_gate_logs"] = [
            {
                "file": path.name,
                "text": path.read_text(errors="replace").strip(),
            }
            for path in sorted(run_dir.glob("race-start-key-input-*.log"))
        ]
        sendinput_log = run_dir / "tmp/mcr03-sendinput-result.txt"
        report["controlled_input"]["sendinput_helper_log"] = (
            sendinput_log.read_text(errors="replace").strip()
            if sendinput_log.is_file()
            else None
        )
    try:
        trace_bytes = read_file_access_log(run_dir)
    except FileNotFoundError:
        trace_bytes = None
    report["file_access_log_sha256"] = (
        sha256(trace_bytes) if trace_bytes is not None else None
    )
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    log_path.unlink(missing_ok=True)
    print(f"report={output}")
    print(
        "matching_renderers="
        + str(sum(len(item["renderers"]) for item in captures))
    )
    print((report["runner_result"] or "").strip())
    if (
        (args.trace_map_call_entry and not args.trace_projected_body)
        or args.trace_map_call_entry_during_drive
    ) and report["map_helper_call_entry"]["status"] != "captured":
        return 3
    if args.trace_projected_body and report.get("projected_body_trace", {}).get("status") != "captured":
        return 3
    if (
        args.trace_map_loader_before_course_confirm
        and report["map_loader_call_entry"]["status"] != "captured"
    ):
        return 3
    return 0 if any(item["renderers"] for item in captures) else 2


if __name__ == "__main__":
    raise SystemExit(main())
