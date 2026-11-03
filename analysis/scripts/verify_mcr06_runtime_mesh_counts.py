#!/usr/bin/env python3
"""Audit selected runtime mesh arrays against DAT payloads and wheel geometry."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
from typing import Any


RUNTIME_SCHEMA_V1 = "mcr06-picker-material-visibility-probe.v1"
RUNTIME_SCHEMA_V2 = "mcr06-picker-material-visibility-probe.v2"
RUNTIME_SCHEMA_V3 = "mcr06-picker-material-visibility-probe.v3"
RUNTIME_SCHEMA_V4 = "mcr06-picker-material-visibility-probe.v4"
RUNTIME_SCHEMA_V5 = "mcr06-picker-material-visibility-probe.v5"
RUNTIME_SCHEMA_V6 = "mcr06-picker-material-visibility-probe.v6"
RACE_RUNTIME_SCHEMA = "mcr06-race-renderer-visibility-probe.v2"
STAGE_SCHEMA_VERSION = 9
EXPECTED_WHEEL_FACE_COUNT = 52
HASH_LINE = re.compile(r"^(?P<sha256>[0-9a-f]{64})  (?P<label>.+)$")


class AuditError(ValueError):
    """Raised when the reports cannot support a bounded face-count audit."""


def _verify_run_hashes(
    runtime_probe: dict[str, Any], executable_sha256: str, dat_sha256: str
) -> None:
    run_dir = Path(str(runtime_probe.get("run_dir", "")))
    hash_path = run_dir / "hash-checks.txt"
    try:
        lines = hash_path.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        raise AuditError(f"runtime run has no readable hash-checks.txt: {error}") from error

    observed: dict[str, str] = {}
    for line in lines:
        match = HASH_LINE.fullmatch(line)
        if match:
            observed[match.group("label")] = match.group("sha256")

    expected = {
        "post-run repository executable": executable_sha256,
        "post-run repository DAT": dat_sha256,
        "post-run mounted executable": executable_sha256,
        "post-run mounted DAT": dat_sha256,
    }
    for label, expected_sha256 in expected.items():
        if observed.get(label) != expected_sha256:
            raise AuditError(f"runtime hash check does not match the pinned {label}")


def audit_runtime_mesh_counts(
    runtime_probe: dict[str, Any],
    stage_report: dict[str, Any],
    runtime_probe_sha256: str,
    stage_dat_sha256: str,
) -> dict[str, Any]:
    runtime_schema = runtime_probe.get("schema")
    if runtime_schema not in (
        RUNTIME_SCHEMA_V1,
        RUNTIME_SCHEMA_V2,
        RUNTIME_SCHEMA_V3,
        RUNTIME_SCHEMA_V4,
        RUNTIME_SCHEMA_V5,
        RUNTIME_SCHEMA_V6,
        RACE_RUNTIME_SCHEMA,
    ):
        raise AuditError("unsupported runtime probe schema")
    if stage_report.get("schema_version") != STAGE_SCHEMA_VERSION:
        raise AuditError("stage report is not schema version 9")

    executable_sha256 = stage_report.get("reference_executable_sha256")
    if not isinstance(executable_sha256, str):
        raise AuditError("stage report is missing its pinned executable hash")
    if runtime_probe.get("canonical_dat_sha256") != stage_dat_sha256:
        raise AuditError("runtime probe and stage report reference different DAT hashes")
    _verify_run_hashes(runtime_probe, executable_sha256, stage_dat_sha256)

    source_rows = stage_report.get("resources")
    if not isinstance(source_rows, list):
        raise AuditError("stage report has no resource rows")
    source_by_row: dict[int, dict[str, Any]] = {}
    for row in source_rows:
        if row.get("variant_index") != 8:
            continue
        model_index = row.get("model_index")
        if not isinstance(model_index, int) or model_index in source_by_row:
            raise AuditError("variant-8 stage rows have missing or duplicate model indices")
        source_by_row[model_index] = row

    if sorted(source_by_row) != list(range(8)):
        raise AuditError("stage report must contain one variant-8 row for each of 8 models")

    captures = runtime_probe.get("captures")
    if not isinstance(captures, list) or len(captures) != 8:
        raise AuditError("runtime probe must contain eight picker captures")

    live_by_row: dict[int, dict[str, Any]] = {}
    for capture in captures:
        if not isinstance(capture, dict):
            raise AuditError("runtime capture is not an object")
        state = capture.get("renderer_state")
        if not isinstance(state, dict):
            raise AuditError("runtime capture has no selected renderer state")
        row_index = state.get("selected_row")
        if not isinstance(row_index, int) or row_index in live_by_row:
            raise AuditError("runtime captures have missing or duplicate selected rows")
        if capture.get("expected_row") != row_index:
            raise AuditError("captured picker row disagrees with the live selected row")
        live_by_row[row_index] = {"capture": capture, "state": state}

    if sorted(live_by_row) != list(range(8)):
        raise AuditError("runtime probe must cover each live selected row exactly once")

    result_rows = []
    observed_strides: set[int] = set()
    exact_metadata_rows = 0
    mismatched_metadata_rows = 0
    unreadable_metadata_rows = 0
    invalid_metadata_rows = 0
    exact_vertex_geometry_rows = 0
    mismatched_vertex_geometry_rows = 0
    unreadable_vertex_geometry_rows = 0
    invalid_vertex_geometry_rows = 0
    for row_index in range(8):
        source = source_by_row[row_index]
        capture = live_by_row[row_index]["capture"]
        state = live_by_row[row_index]["state"]
        source_faces = source.get("faces")
        wheel_faces = source.get("wheel_face_count")
        live_faces = state.get("face_count")
        source_textures = source.get("textures")
        live_textures = state.get("descriptor_count")
        variant_matches = state.get("exact_variant_matches_all_textures")
        face_table = state.get("face_table")
        face_flags = state.get("face_flags")
        if not all(isinstance(value, int) for value in (source_faces, wheel_faces, live_faces)):
            raise AuditError(f"row {row_index} has a missing face count")
        if not isinstance(source_textures, int) or not isinstance(live_textures, int):
            raise AuditError(f"row {row_index} has a missing texture descriptor count")
        if wheel_faces != EXPECTED_WHEEL_FACE_COUNT:
            raise AuditError(f"row {row_index} does not have the supported 52-face wheel assembly")
        if live_textures != source_textures or variant_matches != [8]:
            raise AuditError(f"row {row_index} live textures do not uniquely match variant 8")
        expected_live_faces = source_faces + wheel_faces
        if live_faces != expected_live_faces:
            raise AuditError(
                f"row {row_index} live face count {live_faces} does not equal "
                f"DAT faces plus wheel faces ({expected_live_faces})"
            )
        if not isinstance(face_table, str) or not isinstance(face_flags, str):
            raise AuditError(f"row {row_index} has no live face-table pointers")
        try:
            face_table_address = int(face_table, 16)
            face_flags_address = int(face_flags, 16)
        except ValueError as error:
            raise AuditError(f"row {row_index} has malformed face-table pointers") from error
        face_table_extent = face_flags_address - face_table_address
        if face_table_extent <= 0 or face_table_extent % live_faces != 0:
            raise AuditError(f"row {row_index} face-table extent is not divisible by its count")
        record_stride = face_table_extent // live_faces
        observed_strides.add(record_stride)
        metadata_status = "not_sampled"
        metadata = state.get("face_metadata_comparison")
        if runtime_schema in (
            RUNTIME_SCHEMA_V2,
            RUNTIME_SCHEMA_V3,
            RUNTIME_SCHEMA_V4,
            RUNTIME_SCHEMA_V5,
            RUNTIME_SCHEMA_V6,
        ):
            if not isinstance(metadata, dict):
                raise AuditError(f"row {row_index} has no face-metadata comparison")
            metadata_status = metadata.get("status")
            if metadata_status not in (
                "exact_match",
                "mismatch",
                "unreadable",
                "invalid_layout",
            ):
                raise AuditError(f"row {row_index} has an unsupported face-metadata status")
            if metadata_status != "invalid_layout" and metadata.get("source_resource_id") != source.get("dat_id"):
                raise AuditError(f"row {row_index} face metadata came from a different DAT resource")
            if metadata_status in ("exact_match", "mismatch"):
                if (
                    metadata.get("source_face_count") != source_faces
                    or metadata.get("compared_prefix_face_count") != source_faces
                    or metadata.get("live_face_count") != live_faces
                    or metadata.get("live_face_record_stride_bytes") != record_stride
                ):
                    raise AuditError(f"row {row_index} face-metadata comparison bounds disagree")
                selectors_match = metadata.get("texture_selector_prefix_exact_match")
                groups_match = metadata.get("component_group_prefix_exact_match")
                if not isinstance(selectors_match, bool) or not isinstance(groups_match, bool):
                    raise AuditError(f"row {row_index} face-metadata equality fields are missing")
                if metadata_status == "exact_match" and not (selectors_match and groups_match):
                    raise AuditError(f"row {row_index} exact face-metadata status is inconsistent")
                if metadata_status == "mismatch" and selectors_match and groups_match:
                    raise AuditError(f"row {row_index} mismatch face-metadata status is inconsistent")
                if selectors_match:
                    if metadata.get("source_texture_selector_sha256") != metadata.get(
                        "live_texture_selector_prefix_sha256"
                    ):
                        raise AuditError(f"row {row_index} matching texture-selector hashes disagree")
                if groups_match:
                    if metadata.get("source_component_group_sha256") != metadata.get(
                        "live_component_group_prefix_sha256"
                    ):
                        raise AuditError(f"row {row_index} matching component-group hashes disagree")
            if metadata_status == "exact_match":
                exact_metadata_rows += 1
            elif metadata_status == "mismatch":
                mismatched_metadata_rows += 1
            elif metadata_status == "invalid_layout":
                invalid_metadata_rows += 1
            else:
                unreadable_metadata_rows += 1
        nearest_angle_sample = capture.get(
            "nearest_runtime_angle_sample_to_screenshot_mtime"
        )
        if runtime_schema in (RUNTIME_SCHEMA_V4, RUNTIME_SCHEMA_V5, RUNTIME_SCHEMA_V6):
            if not isinstance(nearest_angle_sample, dict):
                raise AuditError(f"row {row_index} has no nearest screenshot-time angle sample")
            if nearest_angle_sample.get("selected_row") != row_index:
                raise AuditError(f"row {row_index} nearest angle sample selected another row")
            if not isinstance(nearest_angle_sample.get("angle_modulo_360"), int):
                raise AuditError(f"row {row_index} nearest angle sample has no angle")
            if not isinstance(
                nearest_angle_sample.get("signed_offset_from_screenshot_mtime_ms"),
                (int, float),
            ):
                raise AuditError(f"row {row_index} nearest angle sample has no timing offset")
        vertex_geometry_status = "not_sampled"
        vertex_geometry = state.get("vertex_geometry_comparison")
        vertex_table = state.get("vertex_table")
        descriptor_table = state.get("descriptor_table")
        if runtime_schema == RUNTIME_SCHEMA_V6:
            if not isinstance(vertex_geometry, dict):
                raise AuditError(f"row {row_index} has no source-vertex comparison")
            vertex_geometry_status = vertex_geometry.get("status")
            if vertex_geometry_status not in (
                "exact_match",
                "mismatch",
                "unreadable",
                "invalid_layout",
            ):
                raise AuditError(f"row {row_index} has an unsupported source-vertex status")
            live_vertices = state.get("vertex_count")
            source_vertices = source.get("vertices")
            wheel_vertices = source.get("wheel_vertex_count")
            if not all(
                isinstance(value, int)
                for value in (live_vertices, source_vertices, wheel_vertices)
            ):
                raise AuditError(f"row {row_index} has a missing vertex count")
            if not isinstance(vertex_table, str) or not isinstance(descriptor_table, str):
                raise AuditError(f"row {row_index} has no live vertex-table bounds")
            try:
                vertex_table_address = int(vertex_table, 16)
                descriptor_table_address = int(descriptor_table, 16)
            except ValueError as error:
                raise AuditError(f"row {row_index} has malformed vertex-table bounds") from error
            vertex_table_extent = descriptor_table_address - vertex_table_address
            if vertex_table_extent != live_vertices * 0x1C:
                raise AuditError(
                    f"row {row_index} vertex-table pointer spacing does not equal "
                    "the observed count times the static 28-byte record stride"
                )
            if vertex_geometry_status in ("exact_match", "mismatch"):
                vertices_match = vertex_geometry.get("source_xyz_prefix_exact_match")
                if (
                    vertex_geometry.get("source_resource_id") != source.get("dat_id")
                    or vertex_geometry.get("source_vertex_count") != source_vertices
                    or vertex_geometry.get("compared_prefix_vertex_count") != source_vertices
                    or vertex_geometry.get("live_vertex_count") != live_vertices
                    or vertex_geometry.get("live_vertex_record_stride_bytes") != 0x1C
                    or not isinstance(vertices_match, bool)
                ):
                    raise AuditError(f"row {row_index} source-vertex comparison bounds disagree")
                if vertex_geometry_status == "exact_match" and not vertices_match:
                    raise AuditError(f"row {row_index} exact source-vertex status is inconsistent")
                if vertex_geometry_status == "mismatch" and vertices_match:
                    raise AuditError(
                        f"row {row_index} mismatch source-vertex status is inconsistent"
                    )
                if vertices_match and (
                    vertex_geometry.get("source_xyz_sha256")
                    != vertex_geometry.get("live_xyz_prefix_sha256")
                ):
                    raise AuditError(f"row {row_index} matching source-vertex hashes disagree")
            if vertex_geometry_status == "exact_match":
                exact_vertex_geometry_rows += 1
            elif vertex_geometry_status == "mismatch":
                mismatched_vertex_geometry_rows += 1
            elif vertex_geometry_status == "invalid_layout":
                invalid_vertex_geometry_rows += 1
            else:
                unreadable_vertex_geometry_rows += 1
            expected_live_vertices = source_vertices + wheel_vertices
            vertex_count_consistent = live_vertices == expected_live_vertices
        else:
            live_vertices = source.get("vertices")
            source_vertices = source.get("vertices")
            wheel_vertices = source.get("wheel_vertex_count")
            expected_live_vertices = None
            vertex_count_consistent = None
            vertex_table_extent = None
        result_rows.append(
            {
                "selected_row": row_index,
                "picker_second": capture.get("second"),
                "runtime_angle_degrees": state.get("angle_modulo_360"),
                "angle_read_midpoint_minus_screenshot_mtime_ms": capture.get(
                    "angle_read_midpoint_minus_screenshot_mtime_ms"
                ),
                "angle_nearest_screenshot_mtime_degrees": (
                    nearest_angle_sample.get("angle_modulo_360")
                    if isinstance(nearest_angle_sample, dict)
                    else None
                ),
                "angle_nearest_screenshot_mtime_offset_ms": (
                    nearest_angle_sample.get("signed_offset_from_screenshot_mtime_ms")
                    if isinstance(nearest_angle_sample, dict)
                    else None
                ),
                "dat_id": source.get("dat_id"),
                "variant_index": 8,
                "exact_live_texture_matches": variant_matches,
                "source_dat_face_count": source_faces,
                "wheel_face_count": wheel_faces,
                "expected_live_face_count": expected_live_faces,
                "observed_live_face_count": live_faces,
                "face_table_pointer": face_table,
                "face_flags_pointer": face_flags,
                "face_table_extent_bytes": face_table_extent,
                "derived_face_record_stride_bytes": record_stride,
                "face_metadata_status": metadata_status,
                "face_metadata_comparison": metadata,
                "source_dat_vertex_count": source_vertices,
                "wheel_vertex_count": wheel_vertices,
                "expected_live_vertex_count": expected_live_vertices,
                "observed_live_vertex_count": live_vertices,
                "live_vertex_count_consistent_with_wheel_assembly": vertex_count_consistent,
                "vertex_table_pointer": vertex_table,
                "vertex_table_extent_bytes": vertex_table_extent,
                "vertex_table_extent_matches_count_and_stride": vertex_table_extent is not None,
                "vertex_geometry_status": vertex_geometry_status,
                "vertex_geometry_comparison": vertex_geometry,
                "visibility_mask": state.get("visibility_mask"),
                "status": "count_consistent",
            }
        )

    if len(observed_strides) != 1:
        raise AuditError("runtime face-table pointer spacing is inconsistent across rows")

    return {
        "schema": "mcr06-runtime-mesh-count-audit.v3",
        "runtime_run_id": Path(str(runtime_probe["run_dir"])).name,
        "runtime_probe_sha256": runtime_probe_sha256,
        "reference_executable_sha256": executable_sha256,
        "reference_dat_sha256": stage_dat_sha256,
        "verified_rows": len(result_rows),
        "wheel_face_count_per_row": EXPECTED_WHEEL_FACE_COUNT,
        "derived_face_record_stride_bytes": next(iter(observed_strides)),
        "exact_face_metadata_rows": exact_metadata_rows,
        "mismatched_face_metadata_rows": mismatched_metadata_rows,
        "unreadable_face_metadata_rows": unreadable_metadata_rows,
        "invalid_face_metadata_rows": invalid_metadata_rows,
        "exact_vertex_geometry_rows": exact_vertex_geometry_rows,
        "mismatched_vertex_geometry_rows": mismatched_vertex_geometry_rows,
        "unreadable_vertex_geometry_rows": unreadable_vertex_geometry_rows,
        "invalid_vertex_geometry_rows": invalid_vertex_geometry_rows,
        "vertex_count_consistent_rows": sum(
            row["live_vertex_count_consistent_with_wheel_assembly"] is True
            for row in result_rows
        ),
        "rows": result_rows,
        "interpretation": (
            "For every sampled picker row, the live renderer face count equals "
            "the selected DAT variant-8 face count plus the 52 generated wheel faces. "
            "The live face-flags pointer is also exactly face_count times 52 bytes "
            "after the face-table pointer for all eight rows. When reported as an exact "
            "face-metadata match, the source texture-selector and component-group byte "
            "sequences equal the corresponding live-array prefixes. For schema-v6 picker "
            "probes, source XYZ bytes are also compared against the first 12 bytes of each "
            "28-byte live vertex record, and the live count is compared with DAT vertices "
            "plus the stage report's generated wheel vertices. The vertex-table extent is "
            "checked against the descriptor-table start using the static 28-byte stride."
        ),
        "limitations": (
            "The byte comparison covers only face texture selectors and component-group "
            "bytes in the source-count-length live prefixes; schema-v6 source-vertex checks "
            "cover only XYZ on source vertices and do not compare transformed coordinates, "
            "corner indices, UVs, colors, or generated vertex/face suffix geometry. A "
            "source-vertex mismatch does not identify which runtime writer changed the sampled "
            "fields. Matching these fields does not establish pixel parity. The 100-Hz angle "
            "sample is matched to screenshot file mtime, which is only an approximate capture-time marker; "
            "neither value is a frame-presentation timestamp."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime-probe", type=Path, required=True)
    parser.add_argument("--stage-report", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        runtime_probe_bytes = args.runtime_probe.read_bytes()
        runtime_probe = json.loads(runtime_probe_bytes)
        stage_report = json.loads(args.stage_report.read_text(encoding="utf-8"))
        dat_path = Path(str(stage_report.get("dat_path", "")))
        if not dat_path.is_absolute():
            dat_path = Path(__file__).resolve().parents[2] / dat_path
        stage_dat_sha256 = hashlib.sha256(dat_path.read_bytes()).hexdigest()
        report = audit_runtime_mesh_counts(
            runtime_probe,
            stage_report,
            hashlib.sha256(runtime_probe_bytes).hexdigest(),
            stage_dat_sha256,
        )
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (OSError, json.JSONDecodeError, KeyError, TypeError, ValueError) as error:
        print(f"MCR-06 runtime mesh-count audit failed: {error}", file=sys.stderr)
        return 2
    print(f"verified_rows={report['verified_rows']}")
    print(f"wheel_faces_per_row={report['wheel_face_count_per_row']}")
    print(f"exact_face_metadata_rows={report['exact_face_metadata_rows']}")
    print(f"exact_source_vertex_rows={report['exact_vertex_geometry_rows']}")
    print(f"mismatched_source_vertex_rows={report['mismatched_vertex_geometry_rows']}")
    print(f"vertex_counts_matching_wheel_assembly={report['vertex_count_consistent_rows']}")
    print(f"report={args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
