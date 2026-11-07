#!/usr/bin/env python3
"""Render the MCR-06 stage matrix from a schema-9 canonical run report.

The tracked matrix mixes generated and hand-written text. Only the lines between
the ``BEGIN GENERATED`` and ``END GENERATED`` markers belong to this script.
Writing to an existing ``--output`` replaces only that block; the frontmatter,
title, current-status summary and dated manual sections stay byte-for-byte
unchanged. An existing target without exactly one valid marker pair, or whose
block holds lines the current rendering cannot reproduce, is refused and left
unchanged. A new ``--output`` path receives a complete standalone document
(frontmatter, markers and block) for review.
"""

from __future__ import annotations

import argparse
from datetime import datetime
import gzip
import hashlib
import json
from pathlib import Path
import sys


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


EXPECTED = {(model, variant) for model in range(8) for variant in range(13)}
# Picker labels follow the pinned executable's row + 0xb0 localized string table.
MODELS = {
    0: "Micro",
    1: "Kleinwagen",
    2: "Straßenkreuzer",
    3: "Kleinlaster",
    4: "Transporter",
    5: "Multi",
    6: "Meloreas",
    7: "Hengst",
}
MODEL_LABEL_TO_INDEX = {label: index for index, label in MODELS.items()}
EXPECTED_CULLING_LABELS = {
    "Micro": 0,
    "Kleinwagen": 1,
    "Meloreas": 6,
    "Hengst": 7,
}
MODEL_RESOURCE_BASE_IDS = {
    0: 266,
    1: 279,
    2: 253,
    3: 292,
    4: 305,
    5: 344,
    6: 318,
    7: 331,
}
PINNED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
PINNED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
PIPELINE = (
    "geometry_pass",
    "texture_decode_pass",
    "pixel_format_conversion_pass",
    "uv_addressing_pass",
    "material_binding_pass",
    "texture_application_pass",
    "component_group_metadata_pass",
    "wheel_assembly_pass",
    "gpu_draw_pass",
    "visible_geometry_pass",
    "integer_scanline_render_pass",
    "native_viewport_clipping_pass",
)
PIPELINE_LABELS = {
    "geometry_pass": "Geometry",
    "texture_decode_pass": "Texture decode",
    "pixel_format_conversion_pass": "Pixel conversion",
    "uv_addressing_pass": "UV addressing",
    "material_binding_pass": "Material binding",
    "texture_application_pass": "Texture application",
    "component_group_metadata_pass": "Component-group metadata",
    "wheel_assembly_pass": "Wheel geometry",
    "gpu_draw_pass": "GPU draw",
    "visible_geometry_pass": "Visible geometry",
    "integer_scanline_render_pass": "Integer scanline render",
    "native_viewport_clipping_pass": "Native viewport clipping",
}
# Every schema-9 *_pass flag per resource: the pipeline stages plus the two wheel flags.
VIEWER_PASS_FLAGS = PIPELINE + ("wheel_uv_pass", "wheel_material_pass")
GENERATED_BEGIN = "<!-- BEGIN GENERATED: analysis/scripts/render_mcr06_stage_matrix.py -->"
GENERATED_END = "<!-- END GENERATED: analysis/scripts/render_mcr06_stage_matrix.py -->"


def capture_hashes(directory: Path) -> dict[str, str]:
    if not directory.is_dir():
        raise ValueError(f"capture directory does not exist: {directory}")
    files = sorted(path for path in directory.glob("*.ppm") if path.is_file())
    if len(files) != 104:
        raise ValueError(f"expected 104 PPM captures in {directory}, got {len(files)}")
    return {
        path.name: hashlib.sha256(path.read_bytes()).hexdigest()
        for path in files
    }


def color_candidate_summary(path: Path) -> str:
    data = json.loads(path.read_text(encoding="utf-8"))
    if (data.get("reference_executable_sha256") !=
            "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"):
        raise ValueError("color ranking is not bound to the pinned executable")
    rows = data.get("rows")
    if not isinstance(rows, list) or len(rows) != 8:
        raise ValueError("color ranking must cover all eight picker rows")
    wins: dict[int, int] = {}
    wins_by_model: dict[int, dict[int, int]] = {}
    comparisons = 0
    for row in rows:
        model_index = int(row["model_index"])
        if model_index not in MODELS:
            raise ValueError("color ranking contains an unknown model row")
        metric_results = row.get("metric_results")
        if not isinstance(metric_results, dict) or len(metric_results) != 4:
            raise ValueError("color ranking must contain four metrics per picker row")
        for result in metric_results.values():
            ranked = result.get("ranked_variants")
            if not isinstance(ranked, list) or not ranked:
                raise ValueError("color ranking metric has no ranked variants")
            winner = int(ranked[0]["variant"])
            wins[winner] = wins.get(winner, 0) + 1
            per_model = wins_by_model.setdefault(model_index, {})
            per_model[winner] = per_model.get(winner, 0) + 1
            comparisons += 1
    winner = max(wins, key=wins.get)
    if set(wins_by_model) != set(MODELS):
        raise ValueError("color ranking must cover each model row exactly")
    row_summary = "; ".join(
        f"{MODELS[model]} {wins_by_model[model].get(8, 0)}/4"
        + (f" (variant 12 leads {wins_by_model[model][12]})"
           if wins_by_model[model].get(12, 0) else "")
        for model in range(8)
    )
    return (
        f"- Color-only candidate ranking from `{path.as_posix()}`: variant "
        f"{winner} ranked first in {wins[winner]}/{comparisons} hue-histogram "
        f"comparisons ({row_summary}). This is candidate evidence, not a live "
        "runtime DAT selection or appearance-parity result."
    )


def silhouette_candidate_summary(path: Path) -> str:
    data = json.loads(path.read_text(encoding="utf-8"))
    comparisons = data.get("comparisons")
    if not isinstance(comparisons, list) or not comparisons:
        raise ValueError("angle review contains no silhouette comparisons")
    by_variant: dict[str, dict[str, float]] = {}
    for row in comparisons:
        matches = row.get("best_matches")
        if not isinstance(matches, list) or not matches:
            raise ValueError("angle review comparison has no best silhouette match")
        label = str(row["original_label"])
        variant = str(row["candidate_variant"])
        by_variant.setdefault(variant, {})[label] = float(matches[0]["silhouette_iou"])
    variants = sorted(by_variant, key=lambda value: int(value))
    if len(variants) != 2:
        raise ValueError("angle review must compare exactly two variants")
    labels = sorted(set(by_variant[variants[0]]) & set(by_variant[variants[1]]))
    if not labels:
        raise ValueError("angle review variants do not share reference poses")
    averages = {
        variant: sum(by_variant[variant][label] for label in labels) / len(labels)
        for variant in variants
    }
    wins = {
        variant: sum(
            by_variant[variant][label] > by_variant[variants[1 - index]][label]
            for label in labels
        )
        for index, variant in enumerate(variants)
    }
    return (
        f"- Silhouette candidate comparison from `{path.as_posix()}`: mean best-angle "
        f"IoU {averages[variants[0]]:.4f} / {averages[variants[1]]:.4f} for variants "
        f"{variants[0]} / {variants[1]}; wins {wins[variants[0]]} / "
        f"{wins[variants[1]]} across {len(labels)} isolated picker captures. The masks "
        "include livery and all rendered non-background surfaces, including the pale "
        "lower faces visible in these candidates, and independently normalize framing; "
        "they rank viewpoint and shape only, not pixel parity."
    )


def culling_diagnostic_summary(path: Path) -> str:
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("comparison_status") != "qualitative_only":
        raise ValueError("culling report is not marked qualitative_only")
    comparisons = data.get("comparisons")
    if not isinstance(comparisons, list) or len(comparisons) != 8:
        raise ValueError("culling report must contain four off/on row pairs")

    by_label: dict[str, dict[str, float]] = {}
    for row in comparisons:
        label = str(row.get("original_label"))
        variant = str(row.get("candidate_variant"))
        if label not in EXPECTED_CULLING_LABELS or variant not in {"off", "on"}:
            raise ValueError("culling report contains an unexpected row or mode")
        if variant in by_label.setdefault(label, {}):
            raise ValueError("culling report duplicates a row/mode pair")
        model = EXPECTED_CULLING_LABELS[label]
        directory = Path(str(row.get("candidate_directory", "")))
        manifest_path = directory / "sweep.json"
        if not manifest_path.is_file():
            raise ValueError(f"culling sweep manifest is missing: {manifest_path}")
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        if (manifest.get("executable_sha256") != PINNED_EXE_SHA256
                or manifest.get("dat_sha256") != PINNED_DAT_SHA256
                or manifest.get("model_index") != model
                or manifest.get("variant_index") != 8
                or manifest.get("backface_culling", False) != (variant == "on")
                or len(manifest.get("captures", [])) != 37):
            raise ValueError("culling sweep manifest is not the expected pinned run")
        matches = row.get("best_matches")
        if not isinstance(matches, list) or not matches:
            raise ValueError("culling comparison has no best silhouette score")
        score = float(matches[0]["silhouette_iou"])
        if not 0.0 <= score <= 1.0:
            raise ValueError("culling silhouette IoU is outside [0, 1]")
        by_label[label][variant] = score

    if set(by_label) != set(EXPECTED_CULLING_LABELS):
        raise ValueError("culling report does not cover all four expected picker rows")
    if any(set(scores) != {"off", "on"} for scores in by_label.values()):
        raise ValueError("culling report is missing an off/on comparison")

    labels = sorted(EXPECTED_CULLING_LABELS, key=EXPECTED_CULLING_LABELS.get)
    means = {
        mode: sum(by_label[label][mode] for label in labels) / len(labels)
        for mode in ("off", "on")
    }
    wins_on = sum(by_label[label]["on"] > by_label[label]["off"] for label in labels)
    wins_off = sum(by_label[label]["off"] > by_label[label]["on"] for label in labels)
    return (
        f"- Projected-winding culling diagnostic from `{path.as_posix()}`: mean "
        f"best-angle IoU {means['off']:.6f} off / {means['on']:.6f} on; culling-on "
        f"wins {wins_on} rows and loses {wins_off}. The viewer's projected-area "
        "test is not equivalent to `FUN_00413e40`'s transformed-normal and face-flag "
        "gate; this is qualitative evidence, and the 104-resource baseline remains "
        "culling-off."
    )


def runtime_dat_read_section(path: Path) -> list[str]:
    data = json.loads(path.read_text(encoding="utf-8"))
    if (data.get("schema") != "mcr.mcr03-dat-read-summary.v2"
            or data.get("schema_version") != 2
            or data.get("reference_executable_sha256") != PINNED_EXE_SHA256
            or data.get("reference_dat_sha256") != PINNED_DAT_SHA256):
        raise ValueError("runtime DAT read summary is not bound to the pinned assets")
    resources = data.get("resource_reads")
    if not isinstance(resources, list):
        raise ValueError("runtime DAT read summary has no resource list")
    first_read_order = data.get("resource_first_read_order")
    if not isinstance(first_read_order, list) or not first_read_order:
        raise ValueError("runtime DAT read summary has no ordered first-read records")
    first_read_by_id: dict[int, dict[str, object]] = {}
    for ordinal, item in enumerate(first_read_order, start=1):
        if (not isinstance(item, dict)
                or int(item.get("ordinal", -1)) != ordinal
                or not isinstance(item.get("timestamp"), str)
                or not isinstance(item.get("pid"), int)):
            raise ValueError("runtime DAT first-read order has malformed records")
        resource_id = int(item["id"])
        if resource_id in first_read_by_id:
            raise ValueError("runtime DAT first-read order repeats a resource ID")
        first_read_by_id[resource_id] = item
    visibility_candidates = set(range(40)) | set(range(41, 51))
    read_resource_ids = {int(item["id"]) for item in resources}
    visibility_reads = sorted(read_resource_ids & visibility_candidates)

    observed: dict[tuple[int, int], dict[str, int]] = {}
    for item in resources:
        resource_id = int(item["id"])
        for model_index, base_id in MODEL_RESOURCE_BASE_IDS.items():
            if base_id <= resource_id < base_id + 13:
                variant = resource_id - base_id
                observed[(model_index, variant)] = item
    expected = {(model_index, 8) for model_index in range(8)}
    if set(observed) != expected:
        raise ValueError("runtime picker trace must cover exactly the eight variant-8 model resources")
    if set(first_read_by_id) != read_resource_ids:
        raise ValueError("runtime DAT first-read order does not cover every read resource")
    for item in observed.values():
        if (item.get("unique_bytes") != item.get("length")
                or item.get("bytes_read") != item.get("length")
                or item.get("read_calls") != 1):
            raise ValueError("each reported picker model resource must be read once and in full")
        first_read = first_read_by_id[int(item["id"])]
        if (first_read.get("offset") != item.get("offset")
                or first_read.get("bytes") != item.get("length")):
            raise ValueError("picker resource first-read record is not its full entry read")

    expected_row_resource_ids = [observed[(model_index, 8)]["id"]
                                  for model_index in range(8)]
    expected_first_reads = [first_read_by_id[resource_id]
                            for resource_id in expected_row_resource_ids]
    first_ordinals = [int(item["ordinal"]) for item in expected_first_reads]
    ordered_row_ids = [
        int(item["id"]) for item in sorted(expected_first_reads, key=lambda row: int(row["ordinal"]))
    ]
    consecutive_row_preload = (
        ordered_row_ids == expected_row_resource_ids
        and first_ordinals == list(range(first_ordinals[0], first_ordinals[0] + 8))
    )
    same_preload_process = len({int(item["pid"]) for item in expected_first_reads}) == 1
    preload_start = str(expected_first_reads[0]["timestamp"])
    preload_end = str(expected_first_reads[-1]["timestamp"])
    if consecutive_row_preload and same_preload_process:
        preload_note = (
            f"The eight model-resource first reads occur consecutively in row order "
            f"at distinct-resource ordinals {first_ordinals[0]}–{first_ordinals[-1]}, "
            f"all from PID {expected_first_reads[0]['pid']} between {preload_start} "
            f"and {preload_end}. In the pinned picker code, one preview child receives "
            f"the current row in its +0x16cc field; the row loop advances 0–7 in "
            f"108-byte table records, and the preview lookup reads each record's "
            f"+0x10 selector before mapping it to a DAT ID. The observed read order "
            f"matches that row sequence and supports variant 8 being loaded for each "
            f"row update in this run. The live field value and submitted render "
            f"pointer were not sampled from process memory."
        )
    else:
        preload_note = (
            "The ordered first-read records do not form one consecutive, same-process "
            "row-order block, so the trace establishes full resource reads but does "
            "not independently join their order to picker-object construction."
        )

    run_id = str(data.get("run_id", "unknown run"))
    picker_label = data.get("observed_picker_label")
    if picker_label is not None and picker_label not in MODELS.values():
        raise ValueError("runtime read report contains an unknown picker label")
    picker_captures = data.get("observed_picker_captures")
    capture_lines: list[str] = []
    if picker_captures is not None:
        if not isinstance(picker_captures, list) or len(picker_captures) != 8:
            raise ValueError("runtime picker report must contain eight labeled captures")
        seen_models: set[int] = set()
        seen_seconds: set[int] = set()
        for capture in picker_captures:
            label = capture.get("label")
            seconds = int(capture["seconds"])
            screenshot = str(capture["screenshot"])
            screenshot_sha256 = str(capture["screenshot_sha256"])
            if label not in MODEL_LABEL_TO_INDEX:
                raise ValueError("runtime picker report contains an unknown label")
            model_index = MODEL_LABEL_TO_INDEX[label]
            if model_index in seen_models or seconds in seen_seconds:
                raise ValueError("runtime picker report repeats a model or capture time")
            if screenshot != f"picker-{seconds}s.png" or len(screenshot_sha256) != 64:
                raise ValueError("runtime picker capture name or screenshot hash is invalid")
            seen_models.add(model_index)
            seen_seconds.add(seconds)
            capture_lines.append(
                f"| {seconds}s | {label} | {model_index} | `{screenshot_sha256}` |"
            )
        if seen_models != set(MODELS):
            raise ValueError("runtime picker report does not cover all eight model rows")
        capture_lines = [
            "| Capture | Visible picker label | Model row from the pinned label table | Screenshot SHA-256 |",
            "| ---: | --- | ---: | --- |",
            *capture_lines,
        ]
        capture_note = (
            "The run captured the eight picker rows in one cycle. Labels were read "
            "visually from the private-Xvfb screenshots; model-row associations use "
            "the pinned MCR-04 label table and are not live memory reads."
        )
    else:
        capture_note = (
            f"The 55-second picker capture is visually labeled `{picker_label}`."
            if picker_label is not None
            else "The run also captured the picker at 55 seconds; its label was not supplied."
        )
    lines = [
        "## Isolated picker row cycle and startup DAT reads",
        "",
        f"The path-filtered trace from isolated run `{run_id}` records one complete read of each model's variant-8 resource. {capture_note} The DAT ID-to-model/variant association comes from the static MCR-04 table mapping. {preload_note}",
        "",
    ]
    if not visibility_reads:
        lines.extend([
            "No DAT resource in the visibility-selector candidate set (IDs 0–39 and 41–50) was read during this picker cycle. The pinned type-0 scene path conditionally calls `FUN_0044c0c0` from `FUN_00423c50`, but Ghidra cannot resolve whether the picker path reaches that helper because indirect call targets are missing. The absent reads do not prove the picker skips visibility; its selected row-run map and applied group mask remain unknown.",
            "",
        ])
    else:
        lines.extend([
            f"Visibility-selector candidate resources read in this run: {', '.join(map(str, visibility_reads))}. This does not by itself identify the selected map or applied group mask.",
            "",
        ])
    if capture_lines:
        lines.extend(capture_lines)
        lines.append("")
    lines.extend([
        "| Model | Model row | DAT ID | Variant | First-read ordinal / time / PID | Archive offset | Length | Read bytes | Unique bytes | Read calls |",
        "| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |",
    ])
    for model_index in range(8):
        item = observed[(model_index, 8)]
        first_read = first_read_by_id[int(item["id"])]
        lines.append(
            f"| {MODELS[model_index]} | {model_index} | {item['id']} | 8 | "
            f"{first_read['ordinal']} / {first_read['timestamp']} / {first_read['pid']} | "
            f"{item['offset']} | {item['length']} | {item['bytes_read']} | "
            f"{item['unique_bytes']} | {item['read_calls']} |"
        )
    lines.extend(
        [
            "",
            f"Trace SHA-256: `{data['trace_sha256']}`. The trace contains no read buffer contents; the summarized report is `{path.as_posix()}` under ignored `analysis/raw/`.",
        ]
    )
    return lines


def read_race_entry_report(
    path: Path,
    expected_captures: dict[int, str],
    vehicle_dat_id: int = 287,
    vehicle_length: int = 45651,
    vehicle_read_calls: int = 2,
) -> dict[str, object]:
    data = json.loads(path.read_text(encoding="utf-8"))
    if (data.get("schema") != "mcr.mcr03-dat-read-summary.v2"
            or data.get("schema_version") != 2
            or data.get("reference_executable_sha256") != PINNED_EXE_SHA256
            or data.get("reference_dat_sha256") != PINNED_DAT_SHA256):
        raise ValueError("race-entry DAT read summary is not bound to the pinned assets")
    run_id = str(data.get("run_id", ""))
    if not run_id or run_id != path.parent.name:
        raise ValueError("race-entry DAT read summary run ID does not match its directory")
    resources = data.get("resource_reads")
    if not isinstance(resources, list):
        raise ValueError("race-entry DAT read summary has no resource list")
    by_id = {int(item["id"]): item for item in resources}
    if len(by_id) != len(resources):
        raise ValueError("race-entry DAT read summary contains duplicate resource IDs")
    event_counts = data.get("event_counts")
    if (not isinstance(event_counts, dict)
            or int(event_counts.get("failed_reads", -1)) != 0
            or int(event_counts.get("read_calls", 0)) <= 0):
        raise ValueError("race-entry trace has failed reads or no read events")
    vehicle = by_id.get(vehicle_dat_id)
    visibility_candidates = set(range(40)) | set(range(41, 51))
    visibility_reads = sorted(set(by_id) & visibility_candidates)
    if (vehicle is None or vehicle.get("length") != vehicle_length
            or vehicle.get("unique_bytes") != vehicle.get("length")
            or vehicle.get("bytes_read") != vehicle_read_calls * vehicle.get("length")
            or vehicle.get("read_calls") != vehicle_read_calls):
        raise ValueError(
            f"race-entry trace must contain {vehicle_read_calls} full reads of "
            f"DAT {vehicle_dat_id}"
        )
    if len(visibility_reads) != 1:
        raise ValueError("race-entry trace must contain exactly one visibility candidate")
    visibility_id = visibility_reads[0]
    visibility = by_id[visibility_id]
    if (visibility.get("unique_bytes") != visibility.get("length")
            or visibility.get("bytes_read") != visibility.get("length")
            or visibility.get("length", 0) <= 0):
        raise ValueError(f"visibility candidate DAT {visibility_id} was not read in full")
    first_read_order = data.get("resource_first_read_order")
    if not isinstance(first_read_order, list):
        raise ValueError("race-entry DAT read summary has no first-read order")
    first_vehicle = next(
        (item for item in first_read_order
         if int(item.get("id", -1)) == vehicle_dat_id), None
    )
    first_visibility = next(
        (item for item in first_read_order
         if int(item.get("id", -1)) == visibility_id), None
    )
    if (first_vehicle is None or first_visibility is None
            or not isinstance(first_visibility.get("timestamp"), str)
            or int(first_visibility.get("ordinal", -1))
            <= int(first_vehicle.get("ordinal", -1))):
        raise ValueError(
            f"visibility resource was not first read after vehicle DAT {vehicle_dat_id}"
        )
    try:
        trace_bytes = read_file_access_log(path.parent)
    except FileNotFoundError:
        trace_bytes = b""
    if not trace_bytes or hashlib.sha256(trace_bytes).hexdigest() != data.get("trace_sha256"):
        raise ValueError("race-entry trace file does not match the summarized SHA-256")
    observed_captures = data.get("observed_picker_captures")
    if not isinstance(observed_captures, list):
        raise ValueError("race-entry summary has no capture hashes")
    capture_by_time = {int(item["seconds"]): item for item in observed_captures}
    if len(capture_by_time) != len(observed_captures):
        raise ValueError("race-entry summary contains duplicate capture times")
    capture_rows: list[dict[str, str | int]] = []
    for seconds, label in expected_captures.items():
        observed = capture_by_time.get(seconds)
        if observed is None or observed.get("label") != label:
            raise ValueError(f"race-entry summary has no matching {seconds}s {label} capture")
        capture_name = str(observed.get("screenshot", ""))
        if Path(capture_name).name != capture_name:
            raise ValueError("race-entry capture name must be a local filename")
        capture = path.parent / capture_name
        if not capture.is_file():
            raise ValueError(f"race-entry screenshot is missing: {capture}")
        digest = hashlib.sha256(capture.read_bytes()).hexdigest()
        if digest != observed.get("screenshot_sha256"):
            raise ValueError(f"race-entry screenshot hash does not match the summary: {capture}")
        capture_rows.append(
            {"seconds": seconds, "label": label, "sha256": digest}
        )
    trace_hash = str(data.get("trace_sha256", ""))
    if len(trace_hash) != 64:
        raise ValueError("race-entry trace SHA-256 is malformed")
    return {
        "run_id": run_id,
        "trace_sha256": trace_hash,
        "read_calls": int(event_counts["read_calls"]),
        "vehicle": vehicle,
        "first_vehicle": first_vehicle,
        "visibility": visibility,
        "first_visibility": first_visibility,
        "captures": capture_rows,
        "resources": by_id,
    }


def race_entry_read_section(
    path: Path, alternate_course_path: Path | None
) -> list[str]:
    baseline = read_race_entry_report(
        path, {95: "Track selection", 115: "Race start"}
    )
    baseline_visibility = baseline["visibility"]
    baseline_first = baseline["first_visibility"]
    if alternate_course_path is not None:
        alternate = read_race_entry_report(
            alternate_course_path,
            {101: "Track selection after one next-arrow click", 118: "Race start"},
        )
        alternate_visibility = alternate["visibility"]
        alternate_first = alternate["first_visibility"]
        if (baseline_visibility["id"] != 0 or alternate_visibility["id"] != 1
                or baseline["vehicle"]["id"] != alternate["vehicle"]["id"]):
            raise ValueError("course comparison must hold DAT 287 and change DAT 0 to DAT 1")
        capture_rows = [
            "| Initial course (green/hillside preview) | `DAT 287` / Kleinwagen variant 8 | `DAT 0` | "
            f"{baseline_first['ordinal']} / {baseline_first['timestamp']} | "
            f"`{baseline['captures'][0]['sha256']}` | `{baseline['captures'][1]['sha256']}` |",
            "| One next-arrow step (desert preview) | `DAT 287` / Kleinwagen variant 8 | `DAT 1` | "
            f"{alternate_first['ordinal']} / {alternate_first['timestamp']} | "
            f"`{alternate['captures'][0]['sha256']}` | `{alternate['captures'][1]['sha256']}` |",
        ]
        comparison = (
            "Across the same vehicle-selection sequence, advancing the course selector once changed the visible course preview and the sole fully read visibility-table candidate from DAT 0 to DAT 1; both runs fully read DAT 287 twice and show the yellow Kleinwagen at race start. This supports a course-dependent visibility-resource load. It still does not reveal the runtime selector pair, prove the row-run helper applied either payload, or identify the view-group mask. Visibility masks therefore remain `NOT_APPLIED` for all 104 viewer rows."
        )
        trace_note = (
            f"Buffer-free DAT trace SHA-256 values are `{baseline['trace_sha256']}` "
            f"({baseline['read_calls']} reads) and `{alternate['trace_sha256']}` "
            f"({alternate['read_calls']} reads). Full summaries are `{path.as_posix()}` "
            f"and `{alternate_course_path.as_posix()}` under ignored `analysis/raw/`."
        )
        heading = "## Race-entry vehicle and course-dependent visibility-resource reads"
        table_rows = [
            "| Course choice | Vehicle resource loaded | Visibility candidate | First-read ordinal / time | Track screenshot SHA-256 | Race-start screenshot SHA-256 |",
            "| --- | --- | --- | --- | --- | --- |",
            *capture_rows,
        ]
    else:
        capture_table = [
            "| Capture | Observed screen | Screenshot SHA-256 |",
            "| ---: | --- | --- |",
            *[
                f"| {item['seconds']}s | {item['label']} | `{item['sha256']}` |"
                for item in baseline["captures"]
            ],
        ]
        comparison = (
            f"Run `{baseline['run_id']}` fully read visibility candidate DAT "
            f"{baseline_visibility['id']} after the complete DAT 287 vehicle read. "
            "This supports a scene-entry resource load, but does not reveal the runtime selector pair, prove the row-run helper applied its data, or identify the view-group mask. Visibility masks remain `NOT_APPLIED` for all 104 viewer rows."
        )
        trace_note = (
            f"The buffer-free DAT trace SHA-256 is `{baseline['trace_sha256']}`; "
            f"it records {baseline['read_calls']} reads. The full summary is "
            f"`{path.as_posix()}` under ignored `analysis/raw/`."
        )
        heading = "## Race-entry vehicle and visibility-resource reads"
        table_rows = capture_table
    run_names = (
        f"runs `{baseline['run_id']}` and `{alternate_course_path.parent.name}`"
        if alternate_course_path is not None
        else f"run `{baseline['run_id']}`"
    )
    return [
        heading,
        "",
        f"The {run_names} use the pinned isolated headless runner. Each reads "
        "the complete 45,651-byte Kleinwagen row-1 variant-8 entry (DAT 287) "
        "twice; the submitted render pointer remains unsampled.",
        "",
        comparison,
        "",
        *table_rows,
        "",
        trace_note,
    ]


def selected_model_race_read_section(
    path: Path,
    projection_path: Path | None,
    alternate_course_vehicle_path: Path,
) -> list[str]:
    report = read_race_entry_report(
        path,
        {
            84: "Straßenkreuzer",
            95: "Track selection",
            115: "Race start",
        },
        vehicle_dat_id=261,
        vehicle_length=38170,
        vehicle_read_calls=2,
    )
    resources = report["resources"]
    other_vehicle = resources.get(287)
    if (other_vehicle is None or other_vehicle.get("length") != 45651
            or other_vehicle.get("read_calls") != 1
            or other_vehicle.get("bytes_read") != 45651
            or other_vehicle.get("unique_bytes") != 45651):
        raise ValueError("Straßenkreuzer race run must read DAT 287 only once")
    if report["visibility"]["id"] != 0:
        raise ValueError("Straßenkreuzer run must retain visibility candidate DAT 0")
    if (int(report["first_vehicle"].get("ordinal", -1)) != 44
            or int(report["first_visibility"].get("ordinal", -1)) <= 44):
        raise ValueError("Straßenkreuzer and visibility-resource read order is unexpected")
    read_events = report["vehicle"].get("read_events")
    if not isinstance(read_events, list) or len(read_events) != 2:
        raise ValueError("DAT 261 summary must retain its two complete read events")
    vehicle_offset = int(report["vehicle"]["offset"])
    vehicle_length = int(report["vehicle"]["length"])
    if any(
        event.get("offset") != vehicle_offset
        or event.get("bytes") != vehicle_length
        or event.get("syscall") != "read"
        for event in read_events
    ):
        raise ValueError("DAT 261 read events must each cover the full payload")

    def map_load_after_vehicle_read(model_report: dict[str, object]) -> float:
        selected_events = model_report["vehicle"].get("read_events")
        map_events = model_report["visibility"].get("read_events")
        if (not isinstance(selected_events, list) or len(selected_events) != 2
                or not isinstance(map_events, list) or not map_events):
            raise ValueError("selected-car and visibility summaries must retain read events")
        selected_event = selected_events[-1]
        map_event = map_events[0]
        if selected_event.get("pid") != map_event.get("pid"):
            raise ValueError("vehicle and visibility resources were not read by the same process")
        selected_time = datetime.strptime(
            selected_event["timestamp"], "%H:%M:%S.%f"
        )
        map_time = datetime.strptime(map_event["timestamp"], "%H:%M:%S.%f")
        delay = (map_time - selected_time).total_seconds()
        if not 0 <= delay <= 1:
            raise ValueError("visibility candidate did not begin loading after the selected car")
        return delay

    map_after_vehicle = map_load_after_vehicle_read(report)
    click_path = path.parent / "click-input-11.log"
    buy_path = path.parent / "click-input-10.log"
    car_cycle_paths = (path.parent / "click-input-8.log", path.parent / "click-input-9.log")
    if (not click_path.is_file() or not buy_path.is_file()
            or any(not item.is_file() for item in car_cycle_paths)):
        raise ValueError("Straßenkreuzer runtime input logs are incomplete")
    if ("(438,432)" not in buy_path.read_text(encoding="utf-8")
            or "(443,449)" not in click_path.read_text(encoding="utf-8")
            or any("(530,373)" not in item.read_text(encoding="utf-8")
                   for item in car_cycle_paths)):
        raise ValueError("Straßenkreuzer purchase or final track-confirm input differs")
    click_time = datetime.fromtimestamp(click_path.stat().st_mtime).strftime("%H:%M:%S.%f")
    click_dt = datetime.strptime(click_time, "%H:%M:%S.%f")
    selected_read_dt = datetime.strptime(read_events[1]["timestamp"], "%H:%M:%S.%f")
    delay_seconds = (selected_read_dt - click_dt).total_seconds()
    if not 0 <= delay_seconds <= 1:
        raise ValueError("DAT 261 full reread did not immediately follow track confirmation")

    alternate = read_race_entry_report(
        alternate_course_vehicle_path,
        {
            101: "Track selection after one next-arrow click",
            118: "Race start",
        },
        vehicle_dat_id=261,
        vehicle_length=38170,
        vehicle_read_calls=2,
    )
    alternate_resources = alternate["resources"]
    alternate_other_vehicle = alternate_resources.get(287)
    if (alternate_other_vehicle is None
            or alternate_other_vehicle.get("length") != 45651
            or alternate_other_vehicle.get("read_calls") != 1
            or alternate_other_vehicle.get("bytes_read") != 45651
            or alternate_other_vehicle.get("unique_bytes") != 45651
            or alternate["visibility"]["id"] != 1
            or int(alternate["first_vehicle"].get("ordinal", -1)) != 44
            or int(alternate["first_visibility"].get("ordinal", -1)) <= 44):
        raise ValueError(
            "Straßenkreuzer desert run must keep DAT 261 and change visibility to DAT 1"
        )
    alternate_events = alternate["vehicle"].get("read_events")
    if (not isinstance(alternate_events, list) or len(alternate_events) != 2
            or any(event.get("offset") != int(alternate["vehicle"]["offset"])
                   or event.get("bytes") != int(alternate["vehicle"]["length"])
                   or event.get("syscall") != "read"
                   for event in alternate_events)):
        raise ValueError("desert run DAT 261 read events must each cover the full payload")
    alternate_map_after_vehicle = map_load_after_vehicle_read(alternate)
    alternate_dir = alternate_course_vehicle_path.parent
    alternate_confirm_path = alternate_dir / "click-input-12.log"
    alternate_course_path = alternate_dir / "click-input-11.log"
    alternate_buy_path = alternate_dir / "click-input-10.log"
    if (not alternate_confirm_path.is_file()
            or not alternate_course_path.is_file()
            or not alternate_buy_path.is_file()
            or "(443,449)" not in alternate_confirm_path.read_text(encoding="utf-8")
            or "(513,238)" not in alternate_course_path.read_text(encoding="utf-8")
            or "(438,432)" not in alternate_buy_path.read_text(encoding="utf-8")):
        raise ValueError("Straßenkreuzer desert run inputs do not match the controlled sequence")
    alternate_click_time = datetime.fromtimestamp(
        alternate_confirm_path.stat().st_mtime
    ).strftime("%H:%M:%S.%f")
    alternate_click_dt = datetime.strptime(alternate_click_time, "%H:%M:%S.%f")
    alternate_read_dt = datetime.strptime(
        alternate_events[1]["timestamp"], "%H:%M:%S.%f"
    )
    alternate_delay = (alternate_read_dt - alternate_click_dt).total_seconds()
    if not 0 <= alternate_delay <= 1:
        raise ValueError("desert run DAT 261 reread did not immediately follow track confirmation")

    first_vehicle = report["first_vehicle"]
    capture_rows = sorted(
        [*report["captures"], *alternate["captures"]],
        key=lambda item: item["seconds"],
    )
    if [item["seconds"] for item in capture_rows] != [84, 95, 101, 115, 118]:
        raise ValueError("Straßenkreuzer report capture order is unexpected")
    vehicle_course_rows = [
        "| Straßenkreuzer course choice | Complete vehicle reads | Visibility candidate first read |",
        "| --- | --- | --- |",
        f"| Initial course | `DAT 261` ×2; `DAT 287` ×1 | `DAT 0` / ordinal {report['first_visibility']['ordinal']} at `{report['first_visibility']['timestamp']}` ({map_after_vehicle:.3f}s after DAT 261 reread) |",
        f"| One next-arrow step (desert) | `DAT 261` ×2; `DAT 287` ×1 | `DAT 1` / ordinal {alternate['first_visibility']['ordinal']} at `{alternate['first_visibility']['timestamp']}` ({alternate_map_after_vehicle:.3f}s after DAT 261 reread) |",
    ]
    projection_lines: list[str] = []
    if projection_path is not None:
        projection = json.loads(projection_path.read_text(encoding="utf-8"))
        reference = projection.get("reference")
        candidates = projection.get("candidates")
        if (projection.get("schema_version") != 1
                or projection.get("comparison_status") != "qualitative_only"
                or not isinstance(reference, dict)
                or reference.get("label") != "Straßenkreuzer"
                or reference.get("model_index") != 2
                or reference.get("capture_sha256") != capture_rows[0]["sha256"]
                or not isinstance(candidates, list)):
            raise ValueError("picker projection report is not bound to the selected-car capture")
        by_variant = {int(item["variant_index"]): item for item in candidates}
        if len(by_variant) != len(candidates) or set(by_variant) != {0, 8}:
            raise ValueError("picker projection comparison must include variants 0 and 8")
        for variant, expected_dat_id in ((0, 253), (8, 261)):
            candidate = by_variant[variant]
            sweep = Path(str(candidate["candidate_directory"])) / "sweep.json"
            if (candidate.get("model_index") != 2
                    or candidate.get("dat_resource_id") != expected_dat_id
                    or not sweep.is_file()
                    or hashlib.sha256(sweep.read_bytes()).hexdigest()
                    != candidate.get("sweep_manifest_sha256")):
                raise ValueError(f"picker projection candidate variant {variant} lost its pinned sweep")
        variant_0 = by_variant[0]
        variant_8 = by_variant[8]
        fit = variant_8.get("local_fit")
        unit = variant_8.get("unit_projection_at_normalized_best")
        if (not isinstance(fit, dict) or not isinstance(unit, dict)
                or fit.get("yaw_degrees") != 120
                or fit.get("uniform_scale") != 1.005
                or fit.get("translation_x_px") != 5
                or fit.get("translation_y_px") != 0
                or float(fit.get("delta_from_unit_projection", 0)) <= 0):
            raise ValueError("picker projection report has no improving local variant-8 fit")
        projection_lines = [
            "",
            f"Against the 84-second picker capture (SHA-256 `{capture_rows[0]['sha256']}`), normalized silhouettes rank model-2 variants 0 and 8 almost evenly at {variant_0['normalized_shape_best']['iou']:.6f} and {variant_8['normalized_shape_best']['iou']:.6f}; normalized shape alone does not distinguish them. At captured viewer scale after bounding-box centering, variant 8 scores {variant_8['captured_scale_centered_best']['iou']:.6f}, versus {variant_0['captured_scale_centered_best']['iou']:.6f} for variant 0. The full DAT 261 reread and pixel-scale comparison both support variant 8, while the render pointer is still unsampled.",
            "",
            f"The variant-8 unit projection at yaw {unit['yaw_degrees']} scores {unit['iou']:.6f}. A local fit within ±{fit['search']['yaw_radius_degrees']}° and the recorded scale/translation grid reaches {fit['iou']:.6f} (Δ{fit['delta_from_unit_projection']:+.6f}) at yaw {fit['yaw_degrees']}°, scale {fit['uniform_scale']:.3f}, and shift ({fit['translation_x_px']:+d},{fit['translation_y_px']:+d}) pixels. This is a single-image silhouette calibration; it does not recover native screen parameters or establish texture, lighting, visibility, or pixel parity.",
        ]
    return [
        "## Runtime model selection across picker and race entry",
        "",
        f"In isolated run `{report['run_id']}`, the 84-second picker frame visibly labels the selected model `Straßenkreuzer` (model row 2). The same process reads the row-2 variant-8 resource DAT 261 fully twice, while Kleinwagen DAT 287 is read once. Its second full DAT 261 read starts at `{read_events[1]['timestamp']}`, {delay_seconds:.3f} seconds after the final track-confirm click at `{click_time}`; the 115-second race-start capture shows the selected yellow Straßenkreuzer. The neighboring first-read order is DAT 287 ordinal 43, then DAT 261 ordinal {first_vehicle['ordinal']}. This strongly supports DAT 261 / row 2 / variant 8 being loaded for the race vehicle, but the submitted render pointer remains unsampled.",
        "",
        f"The initial-course run retains visibility candidate DAT 0, and the same Straßenkreuzer selected with one course-arrow step loads candidate DAT 1. Both runs read all of DAT 261 twice and DAT 287 once; the DAT 261 rereads begin {delay_seconds:.3f}s and {alternate_delay:.3f}s after their final confirmation clicks, followed {map_after_vehicle:.3f}s and {alternate_map_after_vehicle:.3f}s later by the selected course map. Together with the Kleinwagen DAT 287 / candidate DAT 0-to-DAT 1 pair, these four runs separate vehicle-resource choice from course-dependent visibility-resource loading. They still do not prove the row-run helper applied either map or identify the active group mask.",
        "",
        *vehicle_course_rows,
        "",
        "| Capture | Visually observed screen | Screenshot SHA-256 |",
        "| ---: | --- | --- |",
        *[
            f"| {item['seconds']}s | {item['label']} | `{item['sha256']}` |"
            for item in capture_rows
        ],
        *projection_lines,
        "",
        f"Buffer-free trace SHA-256 values are `{report['trace_sha256']}` ({report['read_calls']} reads) and `{alternate['trace_sha256']}` ({alternate['read_calls']} reads); both contain zero failed reads. Their summaries are `{path.as_posix()}` and `{alternate_course_vehicle_path.as_posix()}` under ignored `analysis/raw/`; they retain per-resource read timestamps and offsets without syscall buffers.",
    ]


def picker_projection_section(
    runtime_read_report: Path,
    color_report: Path,
    angle_off_report: Path,
    angle_on_report: Path,
    capture_dir: Path,
) -> list[str]:
    runtime = json.loads(runtime_read_report.read_text(encoding="utf-8"))
    color = json.loads(color_report.read_text(encoding="utf-8"))
    if color.get("reference_executable_sha256") != PINNED_EXE_SHA256:
        raise ValueError("picker color ranking is not bound to the pinned executable")

    colors = color.get("rows")
    if not isinstance(colors, list) or len(colors) != 8:
        raise ValueError("picker color ranking must cover all eight model rows")
    color_wins: dict[int, dict[int, int]] = {}
    for row in colors:
        model = int(row["model_index"])
        metrics = row.get("metric_results")
        if model not in MODELS or not isinstance(metrics, dict) or len(metrics) != 4:
            raise ValueError("picker color ranking has an invalid row or metric set")
        row_wins: dict[int, int] = {}
        for result in metrics.values():
            ranked = result.get("ranked_variants")
            if not isinstance(ranked, list) or not ranked:
                raise ValueError("picker color metric has no ranked variants")
            variant = int(ranked[0]["variant"])
            row_wins[variant] = row_wins.get(variant, 0) + 1
        color_wins[model] = row_wins
    if set(color_wins) != set(MODELS):
        raise ValueError("picker color ranking is missing a model row")

    captures = runtime.get("observed_picker_captures")
    if not isinstance(captures, list) or len(captures) != 8:
        raise ValueError("picker projection table requires eight timestamped runtime captures")
    capture_seconds = {
        MODEL_LABEL_TO_INDEX[capture["label"]]: int(capture["seconds"])
        for capture in captures
    }
    run_id = str(runtime.get("run_id", ""))
    capture_paths = {
        MODEL_LABEL_TO_INDEX[capture["label"]]: (
            Path("analysis/raw/runtime-traces/mcr03/followup")
            / run_id / str(capture["screenshot"])
        ).as_posix()
        for capture in captures
    }
    if set(capture_seconds) != set(MODELS):
        raise ValueError("picker runtime captures do not map to every model row")
    if Path(str(color.get("viewer_capture_directory", ""))) != capture_dir:
        raise ValueError("picker color ranking does not use the requested matrix capture directory")

    def read_best_matches(
        path: Path, culling: bool
    ) -> tuple[dict[int, dict[str, float]], dict[int, dict[str, object]]]:
        report = json.loads(path.read_text(encoding="utf-8"))
        if (report.get("comparison_status") != "qualitative_only"
                or report.get("metric") != "intersection-over-union of independently normalized binary silhouettes"
                or report.get("supplemental_metric") != "intersection-over-union at captured viewer pixel scale after bounding-box center alignment"):
            raise ValueError("picker angle report does not use the expected qualitative metric")
        comparisons = report.get("comparisons")
        if not isinstance(comparisons, list) or len(comparisons) != 64:
            raise ValueError("picker angle report must contain all 64 model-pair comparisons")
        observed: dict[tuple[int, int], dict[str, object]] = {}
        sweep_profiles: dict[int, dict[str, object]] = {}
        for row in comparisons:
            label = str(row.get("original_label"))
            if label not in MODEL_LABEL_TO_INDEX:
                raise ValueError("picker angle report contains an unknown reference label")
            variant = str(row.get("candidate_variant"))
            if not variant.startswith("model") or not variant.endswith("-v8"):
                raise ValueError("picker angle report contains a non-variant-8 candidate")
            try:
                candidate_model = int(variant[len("model"):-len("-v8")])
            except ValueError as error:
                raise ValueError("picker angle report has a malformed candidate model") from error
            if candidate_model not in MODELS:
                raise ValueError("picker angle report contains an unknown candidate model")
            pair = (MODEL_LABEL_TO_INDEX[label], candidate_model)
            if pair in observed:
                raise ValueError("picker angle report duplicates a model-pair comparison")
            if str(row.get("original_capture")) != capture_paths[pair[0]]:
                raise ValueError("picker angle report does not use the labeled runtime screenshot")
            directory = Path(str(row.get("candidate_directory", "")))
            manifest_path = directory / "sweep.json"
            if not manifest_path.is_file():
                raise ValueError(f"picker angle sweep manifest is missing: {manifest_path}")
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            scope = manifest.get("capture_scope", "full_sweep")
            captures_in_sweep = manifest.get("captures", [])
            if (manifest.get("executable_sha256") != PINNED_EXE_SHA256
                    or manifest.get("dat_sha256") != PINNED_DAT_SHA256
                    or manifest.get("model_index") != candidate_model
                    or manifest.get("variant_index") != 8
                    or manifest.get("backface_culling", False) != culling):
                raise ValueError("picker angle sweep manifest does not match the requested pinned candidate")
            if scope == "focused_window":
                center = manifest.get("focus_center_degrees")
                radius = manifest.get("focus_radius_degrees")
                step = manifest.get("angle_step_degrees")
                if (not isinstance(center, int) or not isinstance(radius, int)
                        or step != 2 or len(captures_in_sweep) != 11
                        or manifest.get("angles_degrees") != list(
                            range(center - radius, center + radius + 1, 2)
                        )):
                    raise ValueError("focused picker sweep manifest has an invalid angle window")
                profile = {
                    "scope": scope,
                    "step": step,
                    "radius": radius,
                    "center": center,
                }
            elif scope == "full_sweep":
                if (manifest.get("angle_step_degrees") != 10
                        or len(captures_in_sweep) != 37):
                    raise ValueError("full picker sweep manifest does not contain 37 ten-degree frames")
                profile = {"scope": scope, "step": 10, "radius": None, "center": None}
            else:
                raise ValueError("picker angle sweep manifest has an unknown capture scope")
            previous_profile = sweep_profiles.setdefault(candidate_model, profile)
            if previous_profile != profile:
                raise ValueError("picker angle report mixes capture windows for a model")
            matches = row.get("best_matches")
            if not isinstance(matches, list) or not matches:
                raise ValueError("picker angle comparison has no best match")
            best = matches[0]
            angle = int(best["angle_degrees"])
            score = float(best["silhouette_iou"])
            if angle < 0 or angle >= 360 or not 0.0 <= score <= 1.0:
                raise ValueError("picker angle match is outside its valid range")
            observed[pair] = {"angle": angle, "score": score}
        if set(observed) != {(left, right) for left in MODELS for right in MODELS}:
            raise ValueError("picker angle report does not contain the complete 8 by 8 comparison")
        diagonal: dict[int, dict[str, float]] = {}
        for model in MODELS:
            best = observed[(model, model)]
            reference_label = MODELS[model]
            comparison = next(
                row for row in comparisons
                if row["original_label"] == reference_label
                and row["candidate_variant"] == f"model{model}-v8"
            )
            shape_match = comparison["best_matches"][0]
            fixed_matches = comparison.get("best_scale_preserving_matches")
            if not isinstance(fixed_matches, list) or not fixed_matches:
                raise ValueError("picker score report lacks scale-preserving matches")
            fixed_match = fixed_matches[0]
            fixed_angle = int(fixed_match["angle_degrees"])
            fixed_score = float(fixed_match["scale_preserving_iou"])
            width_ratio = float(fixed_match["bbox_width_ratio"])
            height_ratio = float(fixed_match["bbox_height_ratio"])
            shift_x = float(fixed_match["required_center_shift_x_px"])
            shift_y = float(fixed_match["required_center_shift_y_px"])
            if (fixed_angle < 0 or fixed_angle >= 360
                    or not 0.0 <= fixed_score <= 1.0
                    or width_ratio <= 0.0 or height_ratio <= 0.0):
                raise ValueError("scale-preserving picker match is outside its valid range")
            diagonal[model] = {
                "angle": int(best["angle"]),
                "score": float(best["score"]),
                "fixed_angle": fixed_angle,
                "fixed_score": fixed_score,
                "width_ratio": width_ratio,
                "height_ratio": height_ratio,
                "shift_x": shift_x,
                "shift_y": shift_y,
                "shape_angle": int(shape_match["angle_degrees"]),
            }
        if set(sweep_profiles) != set(MODELS):
            raise ValueError("picker angle reports do not cover every candidate model")
        return diagonal, sweep_profiles

    off, off_profiles = read_best_matches(angle_off_report, False)
    on, on_profiles = read_best_matches(angle_on_report, True)
    if off_profiles != on_profiles:
        raise ValueError("culling-off and culling-on reports use different yaw search windows")
    focused_windows = all(
        profile["scope"] == "focused_window" for profile in off_profiles.values()
    )
    if not focused_windows and any(
        profile["scope"] != "full_sweep" for profile in off_profiles.values()
    ):
        raise ValueError("picker angle reports mix full and focused sweeps")
    mean_off = sum(row["score"] for row in off.values()) / 8
    mean_on = sum(row["score"] for row in on.values()) / 8
    wins_on = sum(on[model]["score"] > off[model]["score"] for model in MODELS)
    wins_off = sum(off[model]["score"] > on[model]["score"] for model in MODELS)
    mean_fixed_off = sum(row["fixed_score"] for row in off.values()) / 8
    mean_fixed_on = sum(row["fixed_score"] for row in on.values()) / 8
    fixed_wins_on = sum(
        on[model]["fixed_score"] > off[model]["fixed_score"] for model in MODELS
    )
    fixed_wins_off = sum(
        off[model]["fixed_score"] > on[model]["fixed_score"] for model in MODELS
    )
    fixed_yaw_matches = sum(
        off[model]["fixed_angle"] == off[model]["angle"]
        and on[model]["fixed_angle"] == on[model]["angle"]
        for model in MODELS
    )
    width_ratios = [off[model]["width_ratio"] for model in MODELS]
    height_ratios = [off[model]["height_ratio"] for model in MODELS]

    lines = [
        "## Picker model, variant candidate, and projection review",
        "",
        "Runtime labels map to model rows through the pinned MCR-04 text table. The picker loop updates one preview child's row field through rows 0–7; its resource lookup reads the current 108-byte table record's `+0x10` model/variant selector. In the isolated run, the eight corresponding variant-8 DAT payloads are the final eight distinct first-read resources, consecutively in the same row order. This supports variant 8 being loaded for each row update in this run, while the live field value and submitted render pointer remain unsampled. Color ranking independently places variant 8 first in 30/32 comparisons, with the Kleinwagen 8/12 split noted above.",
        "",
        (
            f"A focused 2-degree sweep samples 11 yaws within ±{off_profiles[0]['radius']}° of each model's prior 10-degree candidate. Mean normalized silhouette IoU is {mean_off:.6f} with projected-winding culling off and {mean_on:.6f} on. Culling-on wins {wins_on} rows and loses {wins_off}; this local search does not establish a global best angle or native visibility. The scores also do not compare screen scale, position, lighting, occlusion, or pixels."
            if focused_windows else
            f"The same-model silhouette sweep gives mean best-angle IoU {mean_off:.6f} with projected-winding culling off and {mean_on:.6f} on. Culling-on wins {wins_on} rows and loses {wins_off}; the scores independently normalize the vehicle masks and do not compare screen scale, position, lighting, occlusion, or pixels."
        ),
        "",
        "| Model | Row | Original capture | Variant-8 color rank | Best yaw, culling off | Silhouette IoU, off | Best yaw, culling on | Silhouette IoU, on | Δ IoU (on-off) |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for model in range(8):
        wins = color_wins[model]
        rank = f"8: {wins.get(8, 0)}/4"
        if wins.get(12, 0):
            rank += f"; 12: {wins[12]}/4"
        off_score = off[model]["score"]
        on_score = on[model]["score"]
        lines.append(
            f"| {MODELS[model]} | {model} | {capture_seconds[model]}s | {rank} | "
            f"{off[model]['angle']}° | {off_score:.6f} | "
            f"{on[model]['angle']}° | {on_score:.6f} | "
            f"{on_score - off_score:+.6f} |"
        )
    fixed_delta = mean_fixed_on - mean_fixed_off
    lines.extend([
        "",
        f"A second comparison keeps each candidate at its viewer-captured pixel scale and aligns only the silhouette bounding-box centers. It compares the original `(416, 242)–(584, 326)` thumbnail crop with the viewer `(0, 112)–(960, 912)` scene crop. Mean scale-preserving IoU is {mean_fixed_off:.6f} off / {mean_fixed_on:.6f} on ({fixed_delta:+.6f}); culling-on wins {fixed_wins_on} and loses {fixed_wins_off}. Scale-preserving and normalized rankings select the same yaw for {fixed_yaw_matches}/8 rows. Original/viewer bounding-box width ratios range {min(width_ratios):.3f}–{max(width_ratios):.3f}; height ratios range {min(height_ratios):.3f}–{max(height_ratios):.3f}. The score removes translation; the reported center shifts show the correction needed to align each candidate with its original thumbnail, not recovered native renderer offsets.",
        "",
        "| Model | Scale-preserving yaw, off / on | Scale-preserving IoU, off / on | Original/viewer bbox width ratio | Original/viewer bbox height ratio | Center correction Δx, Δy (px) |",
        "| --- | ---: | ---: | ---: | ---: | ---: |",
    ])
    for model in range(8):
        off_row = off[model]
        on_row = on[model]
        lines.append(
            f"| {MODELS[model]} | {off_row['fixed_angle']}° / {on_row['fixed_angle']}° | "
            f"{off_row['fixed_score']:.6f} / {on_row['fixed_score']:.6f} | "
            f"{off_row['width_ratio']:.3f} / {on_row['width_ratio']:.3f} | "
            f"{off_row['height_ratio']:.3f} / {on_row['height_ratio']:.3f} | "
            f"{off_row['shift_x']:+.1f}, {off_row['shift_y']:+.1f} |"
        )
    return lines


def shared_projection_fit_section(path: Path) -> list[str]:
    data = json.loads(path.read_text(encoding="utf-8"))
    if (data.get("schema_version") != 1
            or data.get("comparison_status") != "shared_projection_fit_diagnostic"):
        raise ValueError("picker projection fit report has an unsupported schema")
    shared = data.get("shared_fit")
    unadjusted = data.get("unadjusted_best_yaw")
    independent = data.get("independent_center_fit")
    if not all(isinstance(item, dict) for item in (shared, unadjusted, independent)):
        raise ValueError("picker projection fit report is incomplete")
    shared_rows = shared.get("rows")
    independent_rows = independent.get("rows")
    if (not isinstance(shared_rows, dict) or not isinstance(independent_rows, dict)
            or set(shared_rows) != set(MODEL_LABEL_TO_INDEX)
            or set(independent_rows) != set(MODEL_LABEL_TO_INDEX)):
        raise ValueError("picker projection fit report must cover all eight model rows")
    scale = float(shared["uniform_scale"])
    dx = float(shared["translation_x_px"])
    dy = float(shared["translation_y_px"])
    shared_mean = float(shared["mean_iou"])
    unadjusted_mean = float(unadjusted["mean_iou"])
    independent_mean = float(independent["mean_iou"])
    if (not 0.5 <= scale <= 1.5
            or not -64 <= dx <= 64 or not -64 <= dy <= 64
            or any(not 0 <= value <= 1 for value in
                   (shared_mean, unadjusted_mean, independent_mean))):
        raise ValueError("picker projection fit report contains an out-of-range metric")
    lines = [
        "### Shared picker projection fit (diagnostic)",
        "",
        f"A single uniform 2D fit across the eight original picker crops selects scale {scale:.4f} and center-relative translation ({dx:+.1f}, {dy:+.1f}) px. Mean silhouette IoU is {shared_mean:.6f}, compared with {unadjusted_mean:.6f} at the captured projection with no added fit ({shared_mean - unadjusted_mean:+.6f}); {int(shared['improved_rows_vs_unadjusted'])}/8 rows improve. Per-row center alignment reaches {independent_mean:.6f}, which is a looser diagnostic because it permits a different translation for every vehicle. This fit is empirical and does not identify native viewport parameters, visibility, or pixel parity.",
        "",
        "| Model | Shared-fit yaw | Shared-fit IoU | Individual-center IoU | Individual correction Δx, Δy (px) |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for label, model_index in sorted(MODEL_LABEL_TO_INDEX.items(), key=lambda item: item[1]):
        shared_row = shared_rows[label]
        independent_row = independent_rows[label]
        shared_iou = float(shared_row["iou"])
        independent_iou = float(independent_row["iou"])
        shift_x = float(independent_row["translation_x_px"])
        shift_y = float(independent_row["translation_y_px"])
        if (not 0 <= shared_iou <= 1 or not 0 <= independent_iou <= 1
                or not -64 <= shift_x <= 64 or not -64 <= shift_y <= 64):
            raise ValueError("picker projection fit row contains an out-of-range value")
        lines.append(
            f"| {MODELS[model_index]} | {int(shared_row['yaw_degrees'])}° | "
            f"{shared_iou:.6f} | {independent_iou:.6f} | "
            f"{shift_x:+.1f}, {shift_y:+.1f} |"
        )
    return lines


def _generated_marker_indices(lines: list[str], label: str) -> tuple[int, int]:
    begins = [index for index, line in enumerate(lines) if line.startswith("<!-- BEGIN GENERATED")]
    ends = [index for index, line in enumerate(lines) if line.startswith("<!-- END GENERATED")]
    if (len(begins) != 1 or len(ends) != 1
            or lines[begins[0]] != GENERATED_BEGIN or lines[ends[0]] != GENERATED_END):
        raise ValueError(
            f"{label} must contain exactly one valid generated-block marker pair; "
            "refusing to write so that manual content cannot be overwritten"
        )
    if begins[0] > ends[0]:
        raise ValueError(f"{label} has its END marker before its BEGIN marker; refusing to write")
    return begins[0], ends[0]


def write_generated_block(output_path: Path, document_lines: list[str]) -> None:
    """Write ``document_lines``, replacing only the marked block of an existing target.

    A new path receives the complete document. An existing path must contain
    exactly one valid marker pair, and its block may hold only lines the current
    rendering reproduces; otherwise regenerating would erase hand-written text.
    Only the lines between the markers are replaced and every other byte is
    preserved. Any other existing target raises ``ValueError`` before anything
    is written.
    """
    begin, end = _generated_marker_indices(document_lines, "the rendered document")
    if not output_path.exists():
        output_path.write_bytes("\n".join(document_lines).encode("utf-8"))
        return
    existing = output_path.read_bytes().decode("utf-8").split("\n")
    target_begin, target_end = _generated_marker_indices(existing, output_path.as_posix())
    rendered_block = document_lines[begin + 1:end]
    rendered = set(rendered_block)
    unreproduced = [
        line for line in existing[target_begin + 1:target_end]
        if line.strip() and line not in rendered
    ]
    if unreproduced:
        raise ValueError(
            f"{output_path.as_posix()}: the marked block holds {len(unreproduced)} line(s) "
            f"the current generator does not reproduce (first: {unreproduced[0][:70]!r}); "
            "regenerating would erase them, so reconcile the block with the generator first"
        )
    updated = existing[:target_begin + 1] + rendered_block + existing[target_end:]
    output_path.write_bytes("\n".join(updated).encode("utf-8"))


def render(
    report_path: Path,
    output_path: Path,
    capture_dir: Path,
    previous_capture_dir: Path | None,
    color_report: Path | None,
    angle_report: Path | None,
    culling_report: Path | None,
    runtime_read_report: Path | None,
    race_entry_read_report: Path | None,
    alternate_course_read_report: Path | None,
    alternate_vehicle_read_report: Path | None,
    alternate_course_vehicle_read_report: Path | None,
    selected_model_projection_report: Path | None,
    picker_angle_off_report: Path | None,
    picker_angle_on_report: Path | None,
    projection_fit_report: Path | None,
) -> None:
    picker_review_args = (
        runtime_read_report, color_report,
        picker_angle_off_report, picker_angle_on_report,
    )
    if any(value is not None for value in picker_review_args) and not all(
            value is not None for value in picker_review_args):
        raise ValueError("the focused picker review needs runtime, color, and both angle reports")
    has_picker_review = all(value is not None for value in picker_review_args)
    data = json.loads(report_path.read_text(encoding="utf-8"))
    resources = data.get("resources")
    if data.get("schema_version") != 9 or not isinstance(resources, list):
        raise ValueError("expected a schema-9 report with a resource list")
    if len(resources) != 104:
        raise ValueError("expected exactly 104 model/variant rows")
    if data.get("reference_executable_sha256") != "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af":
        raise ValueError("report is not bound to the pinned executable")
    if (data.get("wheel_material_status", "").split(":", 1)[0] != "pass"
            or data.get("wheel_texture_asset", {}).get("status") != "loaded"):
        raise ValueError("report does not bind the pinned embedded wheel material")
    if data.get("integer_scanline_preview_status", "").split(":", 1)[0] != "pass":
        raise ValueError("report does not include the recovered integer scanline preview")
    pairs = {(row.get("model_index"), row.get("variant_index")) for row in resources}
    if pairs != EXPECTED:
        raise ValueError("report does not contain the complete 8 by 13 matrix")
    for row in resources:
        if any(row.get(field) != "pass" for field in PIPELINE):
            raise ValueError("required pipeline stage did not pass for every resource")
        if (row.get("wheel_instance_count") != 4
                or row.get("wheel_vertex_count") != 64
                or row.get("wheel_face_count") != 52
                or row.get("wheel_uv_pass") != "pass"
                or row.get("wheel_material_pass") != "pass"):
            raise ValueError("native wheel geometry or material status is incomplete")
        counts = row.get("component_group_face_counts")
        if not isinstance(counts, dict) or sum(counts.values()) != row.get("faces"):
            raise ValueError("component-group counts do not cover the face count")

    captures = capture_hashes(capture_dir)
    capture_comparison = "No previous capture comparison was requested."
    if previous_capture_dir is not None:
        previous_captures = capture_hashes(previous_capture_dir)
        status = "byte-identical" if captures == previous_captures else "different"
        comparison = "are byte-identical to" if status == "byte-identical" else "differ from"
        capture_comparison = (
            f"The 104 PPM captures in `{capture_dir.as_posix()}` {comparison} "
            f"`{previous_capture_dir.as_posix()}`."
        )

    resources.sort(key=lambda row: (row["model_index"], row["variant_index"]))
    pipeline_counts = {
        field: sum(row[field] == "pass" for row in resources) for field in PIPELINE
    }
    if alternate_course_read_report is not None:
        race_entry_summary = (
            "Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while both runs load vehicle DAT 287. The selector pair and applied group mask remain unknown."
        )
        visibility_summary = (
            "A controlled course-choice comparison fully reads candidate DAT 0 for the initial course and DAT 1 after one next-arrow step, with DAT 287 loaded in both runs; the runtime selector pair and applied view mask remain unobserved."
        )
    elif race_entry_read_report is not None:
        race_entry_summary = (
            "A race-entry trace reads visibility candidate DAT 0; the live selector pair and applied group mask remain unknown, so row masks are not applied to these 104 renders."
        )
        visibility_summary = (
            "A race-entry trace fully reads candidate DAT 0; the runtime selector pair and applied view mask remain unobserved."
        )
    else:
        race_entry_summary = "Runtime visibility-resource selection and the applied group mask remain unobserved."
        visibility_summary = race_entry_summary
    if alternate_vehicle_read_report is not None:
        if race_entry_read_report is None:
            raise ValueError("alternate vehicle report requires --race-entry-dat-read-report")
        race_entry_summary += (
            " Two Straßenkreuzer race-entry runs read DAT 261 twice and DAT 287 once each; the initial course loads candidate DAT 0, and one course-arrow step changes it to candidate DAT 1."
        )
        visibility_summary += (
            " With Straßenkreuzer held at DAT 261, one course-arrow step changes the sole candidate read from DAT 0 to DAT 1; paired Kleinwagen runs show the same course-dependent change while DAT 287 stays fixed."
        )
        if alternate_course_vehicle_read_report is None:
            raise ValueError(
                "selected-model race reports require --alternate-vehicle-course-dat-read-report"
            )
    elif (selected_model_projection_report is not None
            or alternate_course_vehicle_read_report is not None):
        raise ValueError(
            "selected-model reports require --alternate-vehicle-dat-read-report"
        )
    report_label = report_path.as_posix()
    lines = [
        "---",
        'title: "MCR-06 Full Stage Matrix (Generated)"',
        'summary: "Combines a generator-owned block, delimited by BEGIN and END GENERATED markers, with manually maintained dated evidence. Only the marked block is regenerated by analysis/scripts/render_mcr06_stage_matrix.py. The manual sections are edited by hand."',
        "category: evidence",
        "status: current",
        "tags:",
        "  - rendering",
        "  - validation",
        "  - generated",
        "  - mcr-06",
        "---",
        "",
        "# MCR-06 full stage matrix",
        "",
        "**Status note:** MCR-06 was merged to `main` via PR #8 as `a9e11c5`. Dated sections below that describe PR #8 as Draft, or the protected workflow as absent from `main`, record the pre-merge state and are kept as written. Current state is in [the project handoff](../../docs/HANDOFF.md).",
        "",
        f"The marked generated block is rendered from the fresh schema-9 report at `{report_label}` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](MCR-06-VEHICLE-APPEARANCE.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The optional picker camera applies the traced 8.8 matrix conversion, fixed-point vertex transform, and `FUN_004156c0` mode-2 viewport clipping at viewer-chosen centered offsets. The integer preview then applies recovered edge/span and UV stepping, and resolves a 2× RGB565 sample buffer through the traced mode-2 compositor; pipeline passes do not establish native-appearance compatibility or the runtime's picker offsets. A graphics-free port of the native visibility-grid-to-row-run builder passes synthetic regressions, and a hash-pinned metadata audit decodes all 50 table candidates with their static cell/span meanings resolved. {race_entry_summary}",
        "",
        "## Aggregate results",
        "",
        "- Matrix shape: 8 models × 13 variants = 104 rows.",
        f"- Viewer pass flags: {len(VIEWER_PASS_FLAGS)} per resource, namely the {len(PIPELINE)} pipeline stages (geometry, texture decode, pixel conversion, UV addressing, material binding, texture application, component-group metadata, generated wheel geometry, integer scanline render, native viewport clipping, GPU draw, and visible geometry) plus wheel UV and wheel material in the next bullet: "
        + "; ".join(f"{PIPELINE_LABELS[field]} {count}/104 `PASS`" for field, count in pipeline_counts.items())
        + ".",
        "- Generated wheel geometry: 104/104 `PASS`, with four groups, 64 generated vertices, and 52 generated faces per resource. Wheel cap UV mapping: 104/104 `PASS`; pinned executable material binding: 104/104 `PASS`. The embedded palette and indexed texture are read from the ignored local executable by hash and are not stored in Git. Angle bytes are traced to steering on wheel groups 1-2 and spin on all four groups; the viewer exposes byte-stepped diagnostic poses, while batch captures retain the zero-angle baseline. Live vehicle values and matched nonzero-angle projection remain unverified.",
        "- Native visibility masks: `NOT_APPLIED` for all 104 resources. Synthetic regressions cover the bounded grid-to-row-run helper; the metadata-only audit decoded all 50 candidate IDs (551,660 cells and 1,821,529 terminated span records) with no bounds or terminator failures. " + visibility_summary,
        "- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The 8.8 coefficient conversion matches `FUN_004255d0`; the fixed-point body transform and mode-2 viewport clipping are applied. Center placement is a viewer input; native runtime offsets, live angle, lighting, and renderer row-span masks remain unmatched.",
        (
            "- Original-image comparison: 104/104 `NOT_COMPARED`; the eight-row silhouette diagnostics below now quantify captured scale and a shared translation fit, but still do not match lighting, visibility, rasterization, or final pixel parity."
            if has_picker_review else
            "- Original-image comparison: 104/104 `NOT_COMPARED`; picker projection, lighting, rasterization, and selected DAT-to-render binding remain unmatched."
        ),
        "",
        "## Per-resource matrix",
        "",
        "Pipeline order: Geometry / Decode / Pixel / UV / Material / Apply / Groups / Wheel geometry / GPU / Visible / Integer scanline / Native viewport clipping. Group entries list `group_id:face_count` for every byte value present in that resource.",
        "",
        "| Model | Variant | DAT | Vertices | Faces | Textured faces | Textures | Groups (face counts) | Pipeline | Wheels | Wheel UV | Wheel material | Visibility masks | Reference |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- | --- | --- | --- | --- |",
    ]
    comparison_insert = lines.index("## Per-resource matrix") - 1
    if color_report is not None:
        lines.insert(comparison_insert, color_candidate_summary(color_report))
        comparison_insert += 1
    if angle_report is not None:
        lines.insert(comparison_insert, silhouette_candidate_summary(angle_report))
        comparison_insert += 1
    if culling_report is not None:
        lines.insert(comparison_insert, culling_diagnostic_summary(culling_report))
    if runtime_read_report is not None:
        matrix_index = lines.index("## Per-resource matrix")
        lines[matrix_index:matrix_index] = runtime_dat_read_section(runtime_read_report) + [""]
    # The marked block starts here. Everything above it (frontmatter, status, aggregate and
    # the isolated picker section) is outside the markers in the tracked file.
    block_start = lines.index("## Per-resource matrix")
    if race_entry_read_report is not None:
        matrix_index = lines.index("## Per-resource matrix")
        lines[matrix_index:matrix_index] = race_entry_read_section(
            race_entry_read_report, alternate_course_read_report
        ) + [""]
    elif alternate_course_read_report is not None:
        raise ValueError("alternate course report requires --race-entry-dat-read-report")
    if alternate_vehicle_read_report is not None:
        matrix_index = lines.index("## Per-resource matrix")
        lines[matrix_index:matrix_index] = selected_model_race_read_section(
            alternate_vehicle_read_report,
            selected_model_projection_report,
            alternate_course_vehicle_read_report,
        ) + [""]
    if all(value is not None for value in picker_review_args):
        matrix_index = lines.index("## Per-resource matrix")
        lines[matrix_index:matrix_index] = picker_projection_section(
            runtime_read_report, color_report,
            picker_angle_off_report, picker_angle_on_report, capture_dir,
        ) + [""]
    if projection_fit_report is not None:
        matrix_index = lines.index("## Per-resource matrix")
        lines[matrix_index:matrix_index] = shared_projection_fit_section(projection_fit_report) + [""]
    for row in resources:
        model = MODELS[row["model_index"]]
        groups = ", ".join(
            f"{int(group)}:{count}"
            for group, count in sorted(row["component_group_face_counts"].items(), key=lambda item: int(item[0]))
        )
        pipeline = " / ".join(row[field].upper() for field in PIPELINE)
        wheels = f"PASS ({row['wheel_instance_count']}/{row['wheel_vertex_count']}/{row['wheel_face_count']})"
        lines.append(
            f"| {model} | {row['variant_index']} | {row['dat_id']} | {row['vertices']} | {row['faces']} | {row['textured_faces']} | {row['textures']} | {groups} | {pipeline} | {wheels} | {row['wheel_uv_pass'].upper()} | {row['wheel_material_pass'].upper()} | NOT_APPLIED | {row['reference_comparison_status'].upper()} |"
        )

    lines.extend(
        [
            "",
            "The mode-1 loader generates two 16-vertex front/rear wheel pairs using the header radii and width, then emits eight side quads, four tire-side triangles, and one cap quad per wheel. `FUN_00416470` selects the front/rear axle offsets and alternates lateral reflection. The same function applies field `+0x284` as steering to wheel group markers 1-2 and field `+0x288` as spin to all four markers; `FUN_00423c50` fills these fields from angle bytes in both type-0 render queues. The viewer steps those byte inputs through its geometric diagnostic but does not sample live game state. `FUN_00415ec0` maps the cap quad across the embedded 64×16 descriptor. The viewer reads its 16-entry palette and indexed pixels from the hash-pinned executable at file offset 397432 and binds them as a separate palette-backed layer. Live per-frame values, matched nonzero-angle projection, native lighting, and exact raster parity remain open.",
            "",
            f"The component-group byte is separate from the texture selector; canonical resources use group values 0–4. All 104 local PPM captures and the full report remain ignored under `analysis/raw/`. The isolated RGB565 masks describe one Wine 640×480×16 run. The picker preview applies the native fixed-point vertex transform and `FUN_004156c0` mode-2 clipping at viewer-centered offsets, then uses the recovered scanline edge and UV divisions, writes RGB565 pixels, and applies the mode-2 2× resolve before OpenGL upload. Runtime offsets, renderer row-span masks, exact lighting, live angle values, and the current row's submitted DAT-to-pixel pointer remain open. The ordered runtime/static trace supports variant 8 for each row update in the captured picker setup; {race_entry_summary} The exact submitted pointer and applied row-run mask remain unobserved. Protected remote validation is unavailable: the protected workflow is on `main` since PR #8, but GitHub reports no branch protection, environment, or self-hosted runner, and no protected run exists. The public Draft check is skipped by policy and is not counted as validation. See [reproduction and protected-CI status](../../docs/MCR-06-APPEARANCE-VALIDATION.md).",
            capture_comparison,
            "",
        ]
    )
    document = [*lines[:block_start], GENERATED_BEGIN, *lines[block_start:], GENERATED_END, ""]
    write_generated_block(output_path, document)


def main() -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Render the MCR-06 stage matrix. An existing --output must contain exactly one "
            "BEGIN/END GENERATED marker pair; only the lines between the markers are "
            "replaced. An existing target without that pair, or whose block holds lines the "
            "current rendering cannot reproduce, is refused unchanged. A new --output path "
            "receives a complete standalone document for review."
        )
    )
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument(
        "--output", type=Path, required=True,
        help="tracked matrix (only its marked block is replaced) or a new path for a standalone render",
    )
    parser.add_argument("--capture-dir", type=Path, required=True)
    parser.add_argument("--previous-capture-dir", type=Path)
    parser.add_argument("--color-ranking-report", type=Path)
    parser.add_argument("--angle-review-report", type=Path)
    parser.add_argument("--culling-diagnostic-report", type=Path)
    parser.add_argument("--runtime-dat-read-report", type=Path)
    parser.add_argument("--race-entry-dat-read-report", type=Path)
    parser.add_argument("--alternate-course-dat-read-report", type=Path)
    parser.add_argument("--alternate-vehicle-dat-read-report", type=Path)
    parser.add_argument("--alternate-vehicle-course-dat-read-report", type=Path)
    parser.add_argument("--selected-model-projection-report", type=Path)
    parser.add_argument("--picker-angle-off-report", type=Path)
    parser.add_argument("--picker-angle-on-report", type=Path)
    parser.add_argument("--projection-fit-report", type=Path)
    args = parser.parse_args()
    try:
        render(args.report, args.output, args.capture_dir, args.previous_capture_dir,
               args.color_ranking_report, args.angle_review_report,
               args.culling_diagnostic_report, args.runtime_dat_read_report,
               args.race_entry_dat_read_report, args.alternate_course_dat_read_report,
               args.alternate_vehicle_dat_read_report,
               args.alternate_vehicle_course_dat_read_report,
               args.selected_model_projection_report,
               args.picker_angle_off_report, args.picker_angle_on_report,
               args.projection_fit_report)
    except (OSError, json.JSONDecodeError, KeyError, TypeError, ValueError) as error:
        print(f"MCR-06 matrix rendering failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
