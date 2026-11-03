#!/usr/bin/env python3
"""Replay bounded FUN_0044c0c0 outputs against a pinned DAT visibility grid.

This research comparator reads only the canonical DAT archive, captured call
metadata, and ignored WineDbg row buffers. It checks the existing portable
row-run model against the contiguous output rows captured from the pinned
game; it does not assign game meaning to the run-code bits.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from inspect_mcr06_visibility_resources import (  # noqa: E402
    parse_visibility_payload,
)

EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
TILE_SIZE = 32
MAX_OUTPUT_ROWS = 65_536
COURSE_RESOURCE_IDS = {"initial": 0, "desert": 1, "second-next": 2}
MODEL_VARIANT_8_DAT_IDS = (274, 287, 261, 300, 313, 352, 326, 339)


class ComparisonError(ValueError):
    """A pinned input, bounded capture, or row replay failed validation."""


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def file_sha256(path: Path) -> str:
    return sha256(path.read_bytes())


def signed_i32(value: int) -> int:
    return value - 0x1_0000_0000 if value & 0x8000_0000 else value


def read_u32_words(data: bytes, label: str) -> list[int]:
    if len(data) % 4:
        raise ComparisonError(f"{label} byte count is not divisible by four")
    return [word[0] for word in struct.iter_unpack("<I", data)]


def read_runtime_sample(run_dir: Path) -> dict[str, Any]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    if not report_path.is_file():
        raise ComparisonError(f"missing runtime report: {report_path}")
    report_bytes = report_path.read_bytes()
    report = json.loads(report_bytes)
    if report.get("runner_exit") != 0:
        raise ComparisonError(f"{run_dir.name} outer probe did not complete successfully")
    hash_checks_path = run_dir / "hash-checks.txt"
    if not hash_checks_path.is_file():
        raise ComparisonError(f"missing canonical post-run hash checks: {hash_checks_path}")
    hash_checks = hash_checks_path.read_text()
    if EXPECTED_EXE_SHA256 not in hash_checks or EXPECTED_DAT_SHA256 not in hash_checks:
        raise ComparisonError(f"{run_dir.name} post-run hashes differ from the pinned build")
    if report.get("canonical_dat_sha256") != EXPECTED_DAT_SHA256:
        raise ComparisonError(f"{run_dir.name} report is not bound to the pinned DAT")
    model_row = report.get("model_row")
    course_choice = report.get("course_choice")
    if type(model_row) is not int or not 0 <= model_row < len(MODEL_VARIANT_8_DAT_IDS):
        raise ComparisonError(f"{run_dir.name} has no supported picker model row")
    if not isinstance(course_choice, str) or course_choice not in COURSE_RESOURCE_IDS:
        raise ComparisonError(f"{run_dir.name} has no supported course resource selection")
    variants = report.get("model_dat_ids_by_variant", [])
    expected_model_dat_id = MODEL_VARIANT_8_DAT_IDS[model_row]
    if len(variants) <= 8 or variants[8] != expected_model_dat_id:
        raise ComparisonError(
            f"{run_dir.name} does not bind row {model_row} variant 8 "
            f"to DAT {expected_model_dat_id}"
        )

    helper = report.get("map_helper_call_entry", {})
    if helper.get("status") != "captured" or helper.get("function_va") != "0x44c0c0":
        raise ComparisonError(f"{run_dir.name} has no captured FUN_0044c0c0 entry")
    if not helper.get("active_race_clock_gate_required"):
        raise ComparisonError(f"{run_dir.name} helper capture lacks the active-clock gate")
    controlled_input = report.get("controlled_input") or {}
    movement_input_sent = helper.get("movement_input_sent")
    gate_evidence = []
    if movement_input_sent:
        if controlled_input.get("input_method") != "win32-scancode":
            raise ComparisonError(f"{run_dir.name} movement run did not use Win32 scan-code input")
        gate_evidence = [
            item.get("text", "")
            for item in controlled_input.get("race_start_gate_logs", [])
        ]
        gate_text = " ".join(gate_evidence)
        for required in (
            "race-start gate saw",
            "two dark frames",
            "verified HUD clock advances",
            "SendInput Up scan-code=0x48 extended=1",
            "key-down=1",
            "key-up=1",
        ):
            if required not in gate_text:
                raise ComparisonError(
                    f"{run_dir.name} lacks post-start input evidence: {required}"
                )
    else:
        gate_evidence = [
            line
            for line in helper.get("summary_lines", [])
            if "MCR06_ACTIVE_RACE_CLOCK_GATE" in line
        ]
        if not gate_evidence or "clock_changes=" not in gate_evidence[0] or "no input sent" not in gate_evidence[0]:
            raise ComparisonError(f"{run_dir.name} no-input sample lacks its active-clock gate log")
    call = helper.get("observed_call", {})
    arguments = call.get("stack_arguments", {})
    region = call.get("projected_region", {})
    bounds = region.get("signed_i32_endpoints")
    if not isinstance(bounds, list) or len(bounds) != 4:
        raise ComparisonError(f"{run_dir.name} has no four-endpoint projected region")
    offsets = []
    for name in ("param_7_projected_x_offset_raw", "param_8_projected_y_offset_raw"):
        value = arguments.get(name, {}).get("hex")
        if not isinstance(value, str):
            raise ComparisonError(f"{run_dir.name} has no raw projected offset {name}")
        offsets.append(signed_i32(int(value, 16)))

    course_resource_id = COURSE_RESOURCE_IDS[course_choice]
    # The call-local renderer and post-render sample must both identify the
    # exact course grid before its bytes are used for replay.
    correlations = helper.get("post_render_map_pointer_correlations", [])
    if not correlations or not all(item.get("matches_call_entry_map_object") for item in correlations):
        raise ComparisonError(f"{run_dir.name} call map does not match its renderer samples")
    matching_renderers = []
    renderer_address = (
        helper.get("caller_renderer_correlation", {}).get("caller_renderer")
    )
    capture_sets = [report.get("capture", {})]
    capture_sets.extend(report.get("drive_timeline", []))
    for capture in capture_sets:
        for renderer in capture.get("renderers", []):
            if renderer.get("renderer_address") == renderer_address:
                matching_renderers.append(renderer)
    course_matches = []
    for renderer in matching_renderers:
        grid = (
            renderer.get("visibility_map_call", {})
            .get("visibility_map_object", {})
            .get("grid_summary", {})
        )
        course_matches.extend(
            item
            for item in grid.get("decoded_dat_candidate_comparisons", [])
            if item.get("resource_id") == course_resource_id
        )
    if not course_matches or not all(
        item.get("cell_bytes_match_exactly")
        and item.get("bounds_match")
        and item.get("dimensions_match")
        and item.get("resource_id_matches_owner_candidate")
        for item in course_matches
    ):
        raise ComparisonError(
            f"{run_dir.name} runtime grid is not an exact DAT {course_resource_id} match"
        )

    returned = helper.get("observed_return", {})
    buffers = returned.get("output_buffers", {})
    if buffers.get("status") != "captured":
        raise ComparisonError(f"{run_dir.name} has no bounded row-output capture")
    captured = {}
    for key, item in (
        ("records", buffers.get("records", {})),
        ("row_pointers", buffers.get("row_pointers", {})),
        ("row_word_counts", buffers.get("row_word_counts", {})),
    ):
        path = run_dir / item.get("path", "")
        if not path.is_file():
            raise ComparisonError(f"missing {key} capture: {path}")
        data = path.read_bytes()
        if len(data) != item.get("byte_count") or sha256(data) != item.get("sha256"):
            raise ComparisonError(f"{key} capture hash/size differs from the runtime report")
        captured[key] = data

    row_pointers = read_u32_words(captured["row_pointers"], "row-pointer table")
    row_word_counts = read_u32_words(captured["row_word_counts"], "row-word-count table")
    if len(row_pointers) != len(row_word_counts):
        raise ComparisonError("row-pointer and row-word-count tables have different lengths")

    records_pointer = int(arguments["param_1_run_records_output"], 16)
    rows = []
    expected_pointer = records_pointer
    contiguous = True
    for slot, (pointer, word_count) in enumerate(zip(row_pointers, row_word_counts)):
        offset = pointer - records_pointer
        byte_count = word_count * 2
        available = offset >= 0 and offset + byte_count <= len(captured["records"])
        valid = contiguous and pointer == expected_pointer and available and word_count % 3 == 0
        triples = []
        if available and word_count % 3 == 0:
            words = struct.unpack_from(f"<{word_count}H", captured["records"], offset)
            triples = [list(words[index : index + 3]) for index in range(0, len(words), 3)]
        rows.append(
            {
                "row_slot": slot,
                "row_pointer": hex(pointer),
                "row_word_count": word_count,
                "record_offset_bytes": offset,
                "contiguous_output_row": valid,
                "triples_left_right_code": triples if valid else None,
            }
        )
        if not valid:
            contiguous = False
        else:
            expected_pointer += byte_count

    return {
        "run_id": run_dir.name,
        "run_dir": str(run_dir),
        "report_sha256": sha256(report_bytes),
        "helper_log_sha256": helper.get("log_sha256"),
        "model_row": model_row,
        "vehicle_dat_variant_8": variants[8],
        "course_choice": course_choice,
        "course_resource_id": course_resource_id,
        "movement_input_method": controlled_input.get("input_method"),
        "movement_input_sent": movement_input_sent,
        "race_gate_evidence": gate_evidence,
        "active_race_clock_gate_required": helper.get("active_race_clock_gate_required"),
        "projected_region_xyxy": bounds,
        "projected_offsets_signed_raw": offsets,
        "call_records_pointer": hex(records_pointer),
        "returned_eax": returned.get("return_eax"),
        "rows": rows,
        "captured_row_slots": len(rows),
        "contiguous_output_rows": sum(bool(row["contiguous_output_row"]) for row in rows),
        "returned_buffers": {
            name: {"bytes": len(data), "sha256": sha256(data)}
            for name, data in captured.items()
        },
        "runtime_course_grid_sha256": course_matches[0].get("payload_grid_sha256"),
    }


def replay_grid(visibility: Any, bounds: list[int], offset_x: int, offset_y: int) -> dict[str, Any]:
    left, top, right, bottom = bounds
    if left > right or top > bottom:
        raise ComparisonError("projected bounds are reversed")
    absolute_left, absolute_top = left + offset_x, top + offset_y
    absolute_right, absolute_bottom = right + offset_x, bottom + offset_y
    first_tile_x, last_tile_x = absolute_left // TILE_SIZE, absolute_right // TILE_SIZE
    first_tile_y, last_tile_y = absolute_top // TILE_SIZE, absolute_bottom // TILE_SIZE
    run_left = first_tile_x * TILE_SIZE - offset_x
    run_right = (last_tile_x + 1) * TILE_SIZE - offset_x
    row_count = (last_tile_y + 1) * TILE_SIZE - absolute_top
    if row_count <= 0 or row_count > MAX_OUTPUT_ROWS:
        raise ComparisonError("projected row count exceeds the bounded replay")

    pending: list[list[tuple[int, int, int, dict[str, Any]]]] = [
        [] for _ in range(row_count)
    ]
    touched_cells = []
    first_cell_x = max(first_tile_x, visibility.min_tile_x)
    last_cell_x = min(last_tile_x, visibility.max_tile_x)
    for tile_y in range(first_tile_y, last_tile_y + 1):
        grid_row = tile_y - visibility.min_tile_y
        if grid_row < 0 or grid_row > visibility.max_tile_y - visibility.min_tile_y:
            continue
        row_base = tile_y * TILE_SIZE - absolute_top
        for tile_x in range(first_cell_x, last_cell_x + 1):
            cell_x = tile_x - visibility.min_tile_x
            index = grid_row * visibility.row_stride + cell_x
            cell = visibility.cells[index]
            tile_left = tile_x * TILE_SIZE - offset_x
            touched_cells.append(
                {
                    "tile_xy": [tile_x, tile_y],
                    "grid_cell_index": index,
                    "signed_cell_code": cell.code,
                    "packed_span_count": len(cell.spans),
                }
            )
            if cell.code == -1:
                for span_index, span in enumerate(cell.spans):
                    output_row = row_base + span.row
                    provenance = {
                        "tile_xy": [tile_x, tile_y],
                        "grid_cell_index": index,
                        "signed_cell_code": -1,
                        "tile_local_row": span.row,
                        "packed_span_index": span_index,
                        "packed_start_and_code": span.start_and_code,
                        "packed_end_and_final": span.end_and_final,
                    }
                    if 0 <= output_row < row_count:
                        start = tile_left + (span.start_and_code & 0x1F)
                        end = tile_left + (span.end_and_final & 0x7F)
                        code = span.start_and_code >> 5
                        pending[output_row].append((start, end, code, provenance))
                    if span.end_and_final & 0x80:
                        break
            elif cell.code != 0:
                code = cell.code & 0xFFFF
                for local_row in range(TILE_SIZE):
                    output_row = row_base + local_row
                    if 0 <= output_row < row_count:
                        provenance = {
                            "tile_xy": [tile_x, tile_y],
                            "grid_cell_index": index,
                            "signed_cell_code": cell.code,
                            "tile_local_row": local_row,
                            "packed_span_index": None,
                        }
                        pending[output_row].append(
                            (tile_left, tile_left + TILE_SIZE, code, provenance)
                        )

    output_rows = []
    for row_slot, spans in enumerate(pending):
        cursor = run_left
        result = []
        sources = []
        if not spans:
            result.append([run_left, run_right, 0])
        else:
            for span_left, span_right, code, provenance in spans:
                if span_left != cursor:
                    result.append([cursor, span_left, 0])
                result.append([span_left, span_right, code])
                if code:
                    sources.append(
                        {
                            "interval": [span_left, span_right, code],
                            **provenance,
                        }
                    )
                cursor = span_right
            if cursor != run_right:
                result.append([cursor, run_right, 0])
        absolute_row = absolute_top + row_slot
        output_rows.append(
            {
                "row_slot": row_slot,
                "grid_tile_y": absolute_row // TILE_SIZE,
                "grid_tile_local_y": absolute_row % TILE_SIZE,
                "triples_left_right_code": result,
                "nonzero_sources": sources,
            }
        )
    return {
        "world_bounds_xyxy": [absolute_left, absolute_top, absolute_right, absolute_bottom],
        "tile_bounds_xyxy": [first_tile_x, first_tile_y, last_tile_x, last_tile_y],
        "run_extent_x": [run_left, run_right],
        "expected_output_rows": row_count,
        "touched_grid_cells": touched_cells,
        "rows": output_rows,
    }


def compare_sample(sample: dict[str, Any], visibility: Any) -> dict[str, Any]:
    replay = replay_grid(
        visibility,
        sample["projected_region_xyxy"],
        sample["projected_offsets_signed_raw"][0],
        sample["projected_offsets_signed_raw"][1],
    )
    valid_rows = [row for row in sample["rows"] if row["contiguous_output_row"]]
    compared = min(len(valid_rows), len(replay["rows"]))
    if compared == 0:
        raise ComparisonError(f"{sample['run_id']} has no contiguous current-call rows to compare")
    row_comparisons = []
    for row_slot in range(compared):
        actual = valid_rows[row_slot]["triples_left_right_code"]
        expected = replay["rows"][row_slot]["triples_left_right_code"]
        row_comparisons.append(
            {
                "row_slot": row_slot,
                "matches": actual == expected,
                "actual": actual,
                "replayed": expected,
                "replayed_nonzero_sources": replay["rows"][row_slot]["nonzero_sources"],
            }
        )
    return {
        **{key: value for key, value in sample.items() if key != "rows"},
        "replay": {key: value for key, value in replay.items() if key != "rows"},
        "row_comparison": {
            "captured_contiguous_rows_compared": compared,
            "exact_rows": sum(bool(row["matches"]) for row in row_comparisons),
            "all_compared_rows_match": all(row["matches"] for row in row_comparisons),
            "compared_rows": row_comparisons,
            "nonzero_run_source_cells": [
                source
                for row in replay["rows"][:compared]
                for source in row["nonzero_sources"]
            ],
        },
        "row_capture_boundary": (
            "Only the pointer-contiguous output prefix is treated as current-call data. "
            "Later slots with discontinuous pointers may retain earlier caller contents."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dat", type=Path, default=Path("extracted/asphalt-duell/datfile.dat"))
    parser.add_argument("--moving-run", type=Path)
    parser.add_argument("--no-input-run", type=Path)
    parser.add_argument("--single-run", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    pair_selected = args.moving_run is not None or args.no_input_run is not None
    if args.single_run is not None and pair_selected:
        parser.error("--single-run cannot be combined with --moving-run or --no-input-run")
    if args.single_run is None and (args.moving_run is None or args.no_input_run is None):
        parser.error("provide --single-run or both --moving-run and --no-input-run")

    archive = args.dat.read_bytes()
    archive_sha256 = sha256(archive)
    if archive_sha256 != EXPECTED_DAT_SHA256:
        raise ComparisonError("local DAT SHA-256 does not match the pinned archive")
    if len(archive) < 425 * 8:
        raise ComparisonError("canonical DAT index is truncated")
    if args.single_run is not None:
        samples = [read_runtime_sample(args.single_run)]
        comparison_mode = "single-runtime-call"
    else:
        moving = read_runtime_sample(args.moving_run)
        no_input = read_runtime_sample(args.no_input_run)
        if moving["model_row"] != no_input["model_row"]:
            raise ComparisonError("moving and no-input runs select different vehicle rows")
        if moving["course_choice"] != no_input["course_choice"]:
            raise ComparisonError("moving and no-input runs select different courses")
        if moving["course_resource_id"] != no_input["course_resource_id"]:
            raise ComparisonError("moving and no-input runs select different map resources")
        if moving["movement_input_sent"] is not True or no_input["movement_input_sent"] is not False:
            raise ComparisonError("the selected run pair does not separate gated input from no input")
        samples = [moving, no_input]
        comparison_mode = "matched-input-no-input"

    resource_id = samples[0]["course_resource_id"]
    if any(
        sample["model_row"] != samples[0]["model_row"]
        or sample["course_choice"] != samples[0]["course_choice"]
        or sample["course_resource_id"] != resource_id
        for sample in samples
    ):
        raise ComparisonError("runtime samples do not select the same vehicle row and course")
    offset, length = struct.unpack_from("<II", archive, resource_id * 8)
    if offset < 425 * 8 or length == 0 or offset + length > len(archive):
        raise ComparisonError(f"DAT {resource_id} extent is invalid")
    visibility = parse_visibility_payload(archive[offset : offset + length])
    local_grid_sha256 = sha256(bytes(cell.code & 0xFF for cell in visibility.cells))

    if any(sample["runtime_course_grid_sha256"] != local_grid_sha256 for sample in samples):
        raise ComparisonError(
            f"local DAT {resource_id} grid bytes differ from a runtime map match"
        )
    comparisons = [compare_sample(sample, visibility) for sample in samples]
    if any(not item["row_comparison"]["all_compared_rows_match"] for item in comparisons):
        raise ComparisonError(
            f"one or more contiguous runtime rows differ from DAT {resource_id} replay"
        )

    result = {
        "schema": "mcr06-map-call-output-comparison.v2",
        "comparison_mode": comparison_mode,
        "canonical_executable_sha256": EXPECTED_EXE_SHA256,
        "canonical_dat_sha256": archive_sha256,
        "dat_resource_id": resource_id,
        "dat_resource_payload_bytes": length,
        "dat_resource_grid_sha256": local_grid_sha256,
        "dat_resource_tile_bounds": [
            visibility.min_tile_x,
            visibility.max_tile_x,
            visibility.min_tile_y,
            visibility.max_tile_y,
        ],
        "portable_replay_basis": {
            "header": "include/mcr/render/native_visibility_runs.hpp",
            "implementation": "src/render/native_visibility_runs.cpp",
            "pinned_function": "FUN_0044c0c0, VA 0x44c0c0 / RVA 0x4c0c0",
            "binary_evidence": "ev_732413d094f75872129c3f6d320278d8673275db214242f6b5db9a58d5711c1d",
            "interpretation_boundary": (
                "The replay verifies map coordinates and output intervals for the "
                "captured contiguous prefix. It does not assign gameplay meaning to run codes."
            ),
        },
        "samples": comparisons,
        "summary": {
            "vehicle_row": samples[0]["model_row"],
            "course_choice": samples[0]["course_choice"],
            "same_map_resource": resource_id,
            "direct_raw_offsets_replay_exactly": True,
            "sample_row_counts": [
                {
                    "run_id": item["run_id"],
                    "movement_input_sent": item["movement_input_sent"],
                    "exact_rows": item["row_comparison"]["exact_rows"],
                    "compared_rows": item["row_comparison"]["captured_contiguous_rows_compared"],
                    "replay_expected_rows": item["replay"]["expected_output_rows"],
                    "nonzero_source_tiles": sorted(
                        {
                            tuple(source["tile_xy"])
                            for source in item["row_comparison"]["nonzero_run_source_cells"]
                        }
                    ),
                }
                for item in comparisons
            ],
            "no_input_nonzero_source_tiles": sorted(
                {
                    tuple(source["tile_xy"])
                    for item in comparisons
                    if item["movement_input_sent"] is False
                    for source in item["row_comparison"]["nonzero_run_source_cells"]
                }
            ),
            "moving_nonzero_source_tiles": sorted(
                {
                    tuple(source["tile_xy"])
                    for item in comparisons
                    if item["movement_input_sent"] is True
                    for source in item["row_comparison"]["nonzero_run_source_cells"]
                }
            ),
            "input_gate_boundary": "Every runtime sample passed its reported active-race gate; "
            "movement inputs, if any, were recorded after the gate.",
        },
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    encoded = (json.dumps(result, indent=2, sort_keys=True) + "\n").encode()
    args.output.write_bytes(encoded)
    print(json.dumps({"output": str(args.output), "sha256": sha256(encoded), "summary": result["summary"]}, indent=2))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (ComparisonError, OSError, json.JSONDecodeError, struct.error) as exc:
        raise SystemExit(f"comparison failed: {exc}") from exc
