#!/usr/bin/env python3
"""Read the selected renderer material and row-run state at an isolated race start.

The pinned Wine runner supplies the private-Xvfb smoke, read-only media checks,
network isolation, bounded timeout, and per-run cleanup. This process reads
selected low-address memory with process_vm_readv; it does not write memory or
store proprietary texture bytes.
"""

from __future__ import annotations

import argparse
import json
import os
import struct
import subprocess
import time
from pathlib import Path

from probe_mcr06_picker_material_visibility import (
    CATALOG_PATH,
    DAT_PATH,
    EXPECTED_DAT_SHA256,
    RUN_ROOT,
    game_processes,
    parse_model_texture_samples,
    read_remote,
    sha256,
    u16,
    u32,
    wait_for_capture,
)


REPO = Path(__file__).resolve().parents[2]
DEFAULT_ROW = 2
ROW_TEXTURE_OFFSET = 0x50
ROW_TEXTURE_COUNT_OFFSET = 0x54
ROW_FACE_TABLE_OFFSET = 0x3C
ROW_FACE_COUNT_OFFSET = 0x44
ROW_FACE_FLAGS_OFFSET = 0x4C
ROW_RUN_TABLE_OFFSET = 0x29C
ROW_RUN_COUNTS_TABLE_OFFSET = 0x2A0
ROW_VISIBILITY_MASK_OFFSET = 0x2A4
ROW_HEIGHT_OFFSET = 0x154
ROW_RENDER_MODE_OFFSET = 0x174
ROW_OUTPUT_OFFSET = 0x14C
MAX_RUNTIME_ROWS = 1024
MAX_ROW_RUN_WORDS = 4096
MAX_USER_ADDRESS = 0x4000000
MAX_REGION_BYTES = 32 * 1024 * 1024
MAX_SAMPLED_BYTES = 64 * 1024 * 1024
VISIBILITY_TIMELINE_CAPTURE_SECONDS = (106, 109, 112, 115, 117)
DRIVE_TIMELINE_CAPTURE_SECONDS = (106, 112, 115, 118, 121, 124, 130)
DRIVE_FORWARD_GATE_AFTER_SECOND = 106
DRIVE_FORWARD_GATE_TIMEOUT_SECONDS = 14
DRIVE_FORWARD_HOLD_MS = 10_000


def plausible_pointer(value: int) -> bool:
    return 0x10000 <= value < MAX_USER_ADDRESS and value % 4 == 0


def plausible_address(value: int) -> bool:
    return 0x10000 <= value < MAX_USER_ADDRESS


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


def scan_renderer_candidates(pid: int, variants: dict[int, list[bytes]]) -> dict[str, object]:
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
            material_candidate = {
                "renderer_address": hex(candidate_address),
                "face_count": face_count,
                "descriptor_table": hex(descriptor_table),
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
            results.append(
                {
                    "renderer_address": hex(candidate_address),
                    "renderer_mode_field_0x174": renderer_mode,
                    "output_pointer_0x14c": hex(u32(data, offset + ROW_OUTPUT_OFFSET)),
                    "face_table": hex(face_table),
                    "face_flags": hex(u32(data, offset + ROW_FACE_FLAGS_OFFSET)),
                    "face_count": face_count,
                    "descriptor_table": hex(descriptor_table),
                    "descriptor_count": descriptor_count,
                    "row_run_table": hex(row_table),
                    "row_run_counts_table": hex(row_counts_table),
                    "visibility_mask": hex(visibility_mask),
                    "row_run_summary": row_run_summary,
                    "material_match": matched_textures,
                }
            )
    return {
        "scan_stats": stats,
        "material_candidates": material_candidates,
        "renderers": results,
    }


def race_command(
    iso: Path,
    course: str,
    advance_race_start: bool = False,
    drive_forward: bool = False,
    select_micro: bool = False,
    visibility_timeline: bool = False,
) -> tuple[list[str], dict[str, str], int]:
    command = [
        "bash",
        str(REPO / "analysis/scripts/run-mcr03-wine.sh"),
        "--skip-trailer-after", "15",
        "--click-after", "37", "82", "110",
        "--click-after", "39", "82", "110",
        "--click-after", "47", "82", "398",
        "--click-after", "49", "82", "398",
        "--click-after", "56", "530", "410",
        "--click-after", "58", "530", "410",
        "--click-after", "65", "443", "449",
        "--click-after", "67", "443", "449",
        "--click-after", "78", "530", "373",
        "--click-after", "81", "530", "373",
        "--capture-at", "84",
    ]
    if select_micro:
        # The captured default picker row is Straßenkreuzer (row 2). Two left
        # arrows select Micro (row 0); capture the changed label before
        # confirming the vehicle and course.
        command.extend(
            [
                "--click-after", "85", "466", "373",
                "--click-after", "88", "466", "373",
                "--capture-at", "90",
            ]
        )
    command.extend(["--click-after", "92", "438", "432"])
    if course == "initial":
        capture_second = 115
        command.extend(
            [
                "--capture-at", "95",
                "--click-after", "103", "443", "449",
            ]
        )
        capture_seconds = (
            VISIBILITY_TIMELINE_CAPTURE_SECONDS
            if visibility_timeline
            else (capture_second,)
        )
        for second in capture_seconds:
            command.extend(["--capture-at", str(second)])
    elif course == "desert":
        # Course loading shifts the race clock relative to wall time; this
        # one-second offset brings the desert sample closer to the initial
        # course's observed 8.00-second race clock at 115 runner seconds.
        capture_second = 116
        command.extend(
            [
                "--click-after", "98", "513", "238",
                "--capture-at", "101",
                "--click-after", "105", "443", "449",
                "--capture-at", str(capture_second),
            ]
        )
    else:
        # Advance twice to sample the next course after the already-tested
        # initial and one-step desert choices while holding the vehicle fixed.
        capture_second = 118
        first_arrow, second_arrow, preview_capture, final_confirm = (
            (96, 99, 102, 103) if advance_race_start else (98, 101, 104, 105)
        )
        command.extend(
            [
                "--click-after", str(first_arrow), "513", "238",
                "--click-after", str(second_arrow), "513", "238",
                "--capture-at", str(preview_capture),
                "--click-after", str(final_confirm), "443", "449",
            ]
        )
        if drive_forward:
            capture_second = DRIVE_TIMELINE_CAPTURE_SECONDS[-1]
            command.extend(
                [
                    "--capture-at", "106",
                    "--key-hold-after-race-start",
                    str(DRIVE_FORWARD_GATE_AFTER_SECOND),
                    str(DRIVE_FORWARD_GATE_TIMEOUT_SECONDS),
                    "Up", str(DRIVE_FORWARD_HOLD_MS),
                ]
            )
            for second in DRIVE_TIMELINE_CAPTURE_SECONDS[1:]:
                command.extend(["--capture-at", str(second)])
        else:
            command.extend(["--capture-at", str(capture_second)])
    command.append(str(iso.resolve()))
    environment = os.environ.copy()
    environment.update(
        MCR03_TIMEOUT_SECONDS="136" if drive_forward else "120",
        MCR03_CAPTURE_DELAY_SECONDS="130" if drive_forward else "118",
        MCR03_CAPTURE_SCREEN="1",
        MCR03_TRACE_FILE_IO="1",
    )
    return command, environment, capture_second


def selection_attempt_metadata(
    select_micro: bool, run_dir: Path
) -> dict[str, object] | None:
    if not select_micro:
        return None
    screenshot = run_dir / "picker-90s.png"
    return {
        "expected_label": "Micro",
        "expected_model_row": 0,
        "selection_action": "two left-arrows from picker row 2",
        "picker_capture_second": 90,
        "picker_screenshot_sha256": sha256(screenshot.read_bytes()),
        "label_requires_visual_confirmation": True,
    }


def capture_renderer_sample(
    runner_pid: int,
    variants: dict[int, list[bytes]],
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
    for pid, process_name in game_processes(runner_pid):
        capture["game_processes"].append({"pid": pid, "name": process_name})
        scan = scan_renderer_candidates(pid, variants)
        capture.setdefault("process_scan_reports", []).append(
            {"pid": pid, "name": process_name, **scan}
        )
        capture["renderers"].extend(scan["renderers"])
    return capture


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", required=True, type=Path, help="read-only mount of the pinned ISO")
    parser.add_argument(
        "--course", choices=("initial", "desert", "second-next"), default="initial"
    )
    parser.add_argument(
        "--advance-race-start",
        action="store_true",
        help="for second-next only, confirm two seconds earlier and sample at the same 118s capture",
    )
    parser.add_argument(
        "--drive-forward",
        action="store_true",
        help="for second-next only, wait for green race-start lamps, then hold Gas (Up) for 10s and capture a movement timeline",
    )
    parser.add_argument(
        "--select-micro",
        action="store_true",
        help="select picker row 0 with two left-arrow clicks before confirming the race",
    )
    parser.add_argument(
        "--visibility-timeline",
        action="store_true",
        help="sample live race renderer state after initial-course entry at runner seconds 106, 109, 112, 115, and 117",
    )
    args = parser.parse_args()
    if args.advance_race_start and args.course != "second-next":
        parser.error("--advance-race-start is only valid with --course second-next")
    if args.drive_forward and args.course != "second-next":
        parser.error("--drive-forward is only valid with --course second-next")
    if args.visibility_timeline and args.course != "initial":
        parser.error("--visibility-timeline is only valid with --course initial")
    dat_bytes = DAT_PATH.read_bytes()
    if sha256(dat_bytes) != EXPECTED_DAT_SHA256:
        raise SystemExit("local DAT SHA-256 does not match the canonical build")
    catalog = json.loads(CATALOG_PATH.read_text(encoding="utf-8"))
    model_row = 0 if args.select_micro else DEFAULT_ROW
    variants = parse_model_texture_samples(dat_bytes, catalog, model_row)
    command, environment, capture_second = race_command(
        args.iso,
        args.course,
        args.advance_race_start,
        args.drive_forward,
        args.select_micro,
        args.visibility_timeline,
    )
    sample_seconds = (
        VISIBILITY_TIMELINE_CAPTURE_SECONDS
        if args.visibility_timeline
        else DRIVE_TIMELINE_CAPTURE_SECONDS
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

        captures = []
        for sample_second in sample_seconds:
            screenshot = run_dir / f"picker-{sample_second}s.png"
            # Scheduled captures and memory reads are close in time, but are
            # not frame-locked. The game remains bounded by the runner timeout.
            if not wait_for_capture(screenshot, runner, timeout=180.0):
                raise SystemExit(f"race visibility screenshot is missing: {screenshot}")
            captures.append(
                capture_renderer_sample(
                    runner.pid,
                    variants,
                    args.course,
                    sample_second,
                    screenshot,
                    capture_label,
                )
            )
        capture = captures[-1]

        report = {
            "schema": "mcr06-race-renderer-visibility-probe.v2",
            "run_dir": str(run_dir),
            "course_choice": args.course,
            "model_row": model_row,
            "model_dat_ids_by_variant": list(variants),
            "canonical_dat_sha256": EXPECTED_DAT_SHA256,
            "selection_attempt": selection_attempt_metadata(args.select_micro, run_dir),
            "controlled_input": (
                {
                    "action": "held acceleration after the race-start signal",
                    "manual_reference_action": "Gas / Pfeil auf",
                    "x11_keysym": "Up",
                    "scheduled_after_runner_second": DRIVE_FORWARD_GATE_AFTER_SECOND,
                    "race_start_gate_timeout_seconds": DRIVE_FORWARD_GATE_TIMEOUT_SECONDS,
                    "race_start_gate": {
                        "condition": "green start lamps observed, then red and green lamps dark in two consecutive root-window captures",
                        "pixel_region_xyxy": [270, 80, 360, 155],
                        "minimum_green_pixels": 40,
                        "maximum_red_pixels": 9,
                        "green_frames_required": 2,
                        "dark_frames_required_after_green": 2,
                        "maximum_dark_red_pixels": 9,
                        "maximum_dark_green_pixels": 9,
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

    result_path = run_dir / "result.txt"
    report["runner_exit"] = runner_status
    report["runner_result"] = result_path.read_text(errors="replace") if result_path.exists() else None
    if args.drive_forward:
        report["controlled_input"]["race_start_gate_logs"] = [
            {
                "file": path.name,
                "text": path.read_text(errors="replace").strip(),
            }
            for path in sorted(run_dir.glob("race-start-key-input-*.log"))
        ]
    report["file_access_log_sha256"] = (
        sha256((run_dir / "file-access.log").read_bytes())
        if (run_dir / "file-access.log").is_file()
        else None
    )
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    log_path.unlink(missing_ok=True)
    print(f"report={output}")
    print(
        "matching_renderers="
        + str(sum(len(item["renderers"]) for item in captures))
    )
    print((report["runner_result"] or "").strip())
    return 0 if any(item["renderers"] for item in captures) else 2


if __name__ == "__main__":
    raise SystemExit(main())
