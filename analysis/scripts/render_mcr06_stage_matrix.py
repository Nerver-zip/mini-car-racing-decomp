#!/usr/bin/env python3
"""Render the tracked MCR-06 matrix from a schema-9 canonical run report."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys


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
    comparisons = 0
    for row in rows:
        metric_results = row.get("metric_results")
        if not isinstance(metric_results, dict) or len(metric_results) != 4:
            raise ValueError("color ranking must contain four metrics per picker row")
        for result in metric_results.values():
            ranked = result.get("ranked_variants")
            if not isinstance(ranked, list) or not ranked:
                raise ValueError("color ranking metric has no ranked variants")
            winner = int(ranked[0]["variant"])
            wins[winner] = wins.get(winner, 0) + 1
            comparisons += 1
    winner = max(wins, key=wins.get)
    return (
        f"- Color-only candidate ranking from `{path.as_posix()}`: variant "
        f"{winner} ranked first in {wins[winner]}/{comparisons} hue-histogram "
        "comparisons. This does not identify the runtime DAT variant or establish appearance parity."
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
    if (data.get("schema") != "mcr.mcr03-dat-read-summary.v1"
            or data.get("schema_version") != 1
            or data.get("reference_executable_sha256") != PINNED_EXE_SHA256
            or data.get("reference_dat_sha256") != PINNED_DAT_SHA256):
        raise ValueError("runtime DAT read summary is not bound to the pinned assets")
    resources = data.get("resource_reads")
    if not isinstance(resources, list):
        raise ValueError("runtime DAT read summary has no resource list")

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
    for item in observed.values():
        if (item.get("unique_bytes") != item.get("length")
                or item.get("bytes_read") != item.get("length")
                or item.get("read_calls") != 1):
            raise ValueError("each reported picker model resource must be read once and in full")

    run_id = str(data.get("run_id", "unknown run"))
    picker_label = data.get("observed_picker_label")
    if picker_label is not None and picker_label not in MODELS.values():
        raise ValueError("runtime read report contains an unknown picker label")
    capture_note = (
        f"The 55-second picker capture is visually labeled `{picker_label}`."
        if picker_label is not None
        else "The run also captured the picker at 55 seconds; its label was not supplied."
    )
    lines = [
        "## Isolated picker startup DAT reads",
        "",
        f"The path-filtered trace from isolated run `{run_id}` records one complete read of each model's variant-8 resource. {capture_note} The DAT ID-to-model/variant association comes from the static MCR-04 table mapping. Because all eight model resources were read as a batch, this proves preload access; it does not prove which resource the currently selected vehicle rendered from or expose the live selection field.",
        "",
        "| Model | Model row | DAT ID | Variant | Archive offset | Length | Read bytes | Unique bytes | Read calls |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for model_index in range(8):
        item = observed[(model_index, 8)]
        lines.append(
            f"| {MODELS[model_index]} | {model_index} | {item['id']} | 8 | "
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


def render(
    report_path: Path,
    output_path: Path,
    capture_dir: Path,
    previous_capture_dir: Path | None,
    color_report: Path | None,
    angle_report: Path | None,
    culling_report: Path | None,
    runtime_read_report: Path | None,
) -> None:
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
    report_label = report_path.as_posix()
    lines = [
        "# MCR-06 full stage matrix",
        "",
        f"This tracked matrix is generated from the fresh schema-9 report at `{report_label}` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The optional picker camera applies the traced 8.8 matrix conversion, fixed-point vertex transform, and `FUN_004156c0` mode-2 viewport clipping at viewer-chosen centered offsets. The integer preview then applies recovered edge/span and UV stepping, and resolves a 2× RGB565 sample buffer through the traced mode-2 compositor; pipeline passes do not establish native-appearance compatibility or the runtime's picker offsets. A graphics-free port of the native visibility-grid-to-row-run builder passes synthetic regressions, and a hash-pinned metadata audit decodes all 50 table candidates with their static cell/span meanings resolved. The runtime-selected map and group mask remain unobserved, so row masks are not applied to these 104 renders.",
        "",
        "## Aggregate results",
        "",
        "- Matrix shape: 8 models × 13 variants = 104 rows.",
        "- Required viewer stages (geometry, texture decode, pixel conversion, UV addressing, material binding, texture application, component-group metadata, generated wheel geometry, integer scanline render, native viewport clipping, GPU upload, and visible geometry): "
        + "; ".join(f"{PIPELINE_LABELS[field]} {count}/104 `PASS`" for field, count in pipeline_counts.items())
        + ".",
        "- Generated wheel geometry: 104/104 `PASS`, with four groups, 64 generated vertices, and 52 generated faces per resource. Wheel cap UV mapping: 104/104 `PASS`; pinned executable material binding: 104/104 `PASS`. The embedded palette and indexed texture are read from the ignored local executable by hash and are not stored in Git. Angle bytes are traced to steering on wheel groups 1-2 and spin on all four groups; the viewer exposes byte-stepped diagnostic poses, while batch captures retain the zero-angle baseline. Live vehicle values and matched nonzero-angle projection remain unverified.",
        "- Native visibility masks: `NOT_APPLIED` for all 104 resources. Synthetic regressions cover the bounded grid-to-row-run helper; the metadata-only audit decoded all 50 candidate IDs (551,660 cells and 1,821,529 terminated span records) with no bounds or terminator failures. Static cell/span meanings are resolved; the runtime-selected resource and view mask remain unknown.",
        "- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The 8.8 coefficient conversion matches `FUN_004255d0`; the fixed-point body transform and mode-2 viewport clipping are applied. Center placement is a viewer input; native runtime offsets, live angle, lighting, and renderer row-span masks remain unmatched.",
        "- Original-image comparison: 104/104 `NOT_COMPARED`; four representative silhouette reviews remain qualitative, and picker projection, lighting, rasterization, and selected DAT-to-render binding do not match yet.",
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
            "The component-group byte is separate from the texture selector; canonical resources use group values 0–4. All 104 local PPM captures and the full report remain ignored under `analysis/raw/`. The isolated RGB565 masks describe one Wine 640×480×16 run. The picker preview applies the native fixed-point vertex transform and `FUN_004156c0` mode-2 clipping at viewer-centered offsets, then uses the recovered scanline edge and UV divisions, writes RGB565 pixels, and applies the mode-2 2× resolve before OpenGL upload. Runtime offsets, renderer row-span masks, exact lighting, live angle values, and runtime variant selection remain open. Protected remote validation is unavailable: the protected workflow is absent from `main`, GitHub reports no branch protection, environment, or self-hosted runner. The public Draft check is skipped by policy and is not counted as validation. See [reproduction and protected-CI status](../../docs/mcr-06-appearance-validation.md).",
            capture_comparison,
            "",
        ]
    )
    output_path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--capture-dir", type=Path, required=True)
    parser.add_argument("--previous-capture-dir", type=Path)
    parser.add_argument("--color-ranking-report", type=Path)
    parser.add_argument("--angle-review-report", type=Path)
    parser.add_argument("--culling-diagnostic-report", type=Path)
    parser.add_argument("--runtime-dat-read-report", type=Path)
    args = parser.parse_args()
    try:
        render(args.report, args.output, args.capture_dir, args.previous_capture_dir,
               args.color_ranking_report, args.angle_review_report,
               args.culling_diagnostic_report, args.runtime_dat_read_report)
    except (OSError, json.JSONDecodeError, KeyError, TypeError, ValueError) as error:
        print(f"MCR-06 matrix rendering failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
