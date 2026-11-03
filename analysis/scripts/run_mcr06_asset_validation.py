#!/usr/bin/env python3
"""Run the canonical 104-resource MCR-06 stage report under isolated Xvfb."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


CANONICAL_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
CANONICAL_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_PAIRS = {(model, variant) for model in range(8) for variant in range(13)}
STAGE_FIELDS = (
    "geometry_pass",
    "texture_decode_pass",
    "pixel_format_conversion_pass",
    "uv_addressing_pass",
    "material_binding_pass",
    "texture_application_pass",
    "component_group_metadata_pass",
    "wheel_assembly_pass",
    "wheel_uv_pass",
    "wheel_material_pass",
    "gpu_draw_pass",
    "visible_geometry_pass",
    "integer_scanline_render_pass",
    "native_viewport_clipping_pass",
)
STAGE_STATUSES = {"pass", "fail", "not_run", "unverified", "not_applicable"}


def fail(message: str) -> int:
    print(f"MCR-06 asset validation failed: {message}", file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--viewer", required=True, type=Path)
    parser.add_argument("--dat", required=True, type=Path)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--xvfb-run", required=True, type=Path)
    args = parser.parse_args()

    if not args.dat.is_file() or not args.exe.is_file():
        print("SKIP: canonical DAT and hash-pinned executable are required on this runner")
        return 77
    if not args.viewer.is_file():
        return fail("native vehicle viewer executable is missing")
    if not args.xvfb_run.is_file():
        return fail("xvfb-run was not found")

    digest = hashlib.sha256()
    with args.dat.open("rb") as dat_file:
        for chunk in iter(lambda: dat_file.read(1024 * 1024), b""):
            digest.update(chunk)
    actual_hash = digest.hexdigest()
    if actual_hash != CANONICAL_DAT_SHA256:
        return fail("DAT SHA-256 does not match the pinned canonical archive")

    digest = hashlib.sha256()
    with args.exe.open("rb") as exe_file:
        for chunk in iter(lambda: exe_file.read(1024 * 1024), b""):
            digest.update(chunk)
    actual_exe_hash = digest.hexdigest()
    if actual_exe_hash != CANONICAL_EXE_SHA256:
        return fail("EXE SHA-256 does not match the pinned canonical executable")

    with tempfile.TemporaryDirectory(prefix="mcr06-asset-validation-") as temporary:
        report = Path(temporary) / "vehicle-appearance-validation.json"
        command = [
            str(args.xvfb_run),
            "-a",
            "-s",
            "-screen 0 800x600x24 +extension GLX +render -noreset",
            str(args.viewer),
            "--validate-all",
            "--dat",
            str(args.dat),
            "--exe",
            str(args.exe),
            "--native-picker-camera",
            "--integer-scanline-preview",
            "--report",
            str(report),
        ]
        environment = os.environ.copy()
        environment["LIBGL_ALWAYS_SOFTWARE"] = "1"
        environment["SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER"] = "skip"
        result = subprocess.run(command, env=environment, check=False, text=True)
        if result.returncode != 0:
            return fail(f"viewer batch validation exited with {result.returncode}")
        if not report.is_file():
            return fail("viewer did not produce its structured report")

        try:
            data = json.loads(report.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            return fail(f"viewer report is not valid JSON: {error}")

    resources = data.get("resources")
    if data.get("schema_version") != 9 or not isinstance(resources, list):
        return fail("report schema version 9 or resource list is missing")
    if data.get("reference_executable_sha256") != CANONICAL_EXE_SHA256:
        return fail("report is not bound to the pinned Asphalt Duell executable")
    pixel_format = data.get("native_pixel_format", {})
    if pixel_format != {
        "status": "observed_in_isolated_wine",
        "display_mode": "640x480x16",
        "red_mask": "0x0000f800",
        "green_mask": "0x000007e0",
        "blue_mask": "0x0000001f",
    }:
        return fail("report is missing the captured Wine RGB565 pixel format")
    if data.get("wheel_assembly_status", "").split(":", 1)[0] != "native_geometry":
        return fail("report must identify the generated mode-1 wheel geometry")
    if data.get("wheel_material_status", "").split(":", 1)[0] != "pass":
        return fail("report does not confirm the hash-pinned wheel cap material path")
    if data.get("wheel_texture_asset", {}).get("status") != "loaded":
        return fail("report does not confirm the embedded wheel texture was loaded")
    if data.get("integer_scanline_preview_status", "").split(":", 1)[0] != "pass":
        return fail("report does not confirm the recovered integer scanline preview")
    if data.get("native_viewport_status", "").split(":", 1)[0] != "pass":
        return fail("report does not confirm native mode-2 viewport clipping")
    if data.get("reference_comparison_status", "").split(":", 1)[0] != "not_compared":
        return fail("batch rows must not claim a matched original-image comparison")
    if data.get("summary", {}).get("total") != 104 or len(resources) != 104:
        return fail("report does not contain exactly 104 resources")

    pairs: set[tuple[int, int]] = set()
    counters = {field: {} for field in STAGE_FIELDS}
    references: dict[str, int] = {}
    for row in resources:
        pair = (row.get("model_index"), row.get("variant_index"))
        pairs.add(pair)
        if row.get("wheel_assembly_pass") == "pass" and (
            row.get("wheel_instance_count") != 4
            or row.get("wheel_vertex_count") != 64
            or row.get("wheel_face_count") != 52
        ):
            return fail(f"native wheel geometry counts do not match the traced generator for {pair}")
        if row.get("wheel_uv_pass") != "pass" or row.get("wheel_material_pass") != "pass":
            return fail(f"wheel cap UV or material binding did not pass for {pair}")
        for field in STAGE_FIELDS:
            status = row.get(field)
            if status not in STAGE_STATUSES:
                return fail(f"invalid {field} status for resource {pair}")
            counters[field][status] = counters[field].get(status, 0) + 1
        group_counts = row.get("component_group_face_counts")
        if (
            not isinstance(group_counts, dict)
            or any(not isinstance(count, int) for count in group_counts.values())
            or sum(group_counts.values()) != row.get("faces")
        ):
            return fail(f"component-group counts do not cover every face for resource {pair}")
        if any(not str(group).isdigit() or int(group) > 9 or not isinstance(count, int) or count <= 0
               for group, count in group_counts.items()):
            return fail(f"invalid component-group ID or face count for resource {pair}")
        comparison = row.get("reference_comparison_status")
        if comparison not in {"not_compared", "compared_match", "compared_mismatch"}:
            return fail(f"invalid reference comparison status for resource {pair}")
        references[comparison] = references.get(comparison, 0) + 1

    if pairs != EXPECTED_PAIRS:
        return fail("model/variant pairs do not cover the exact 8 by 13 catalog")
    for field in (
        "geometry_pass",
        "texture_decode_pass",
        "pixel_format_conversion_pass",
        "uv_addressing_pass",
        "material_binding_pass",
        "texture_application_pass",
        "component_group_metadata_pass",
        "gpu_draw_pass",
        "visible_geometry_pass",
        "integer_scanline_render_pass",
        "native_viewport_clipping_pass",
        "wheel_uv_pass",
        "wheel_material_pass",
    ):
        if counters[field].get("pass", 0) != 104:
            return fail(f"the 104-resource required stage {field} did not pass")

    if counters["wheel_assembly_pass"] != {"pass": 104}:
        return fail("all canonical resources must render the traced four-wheel geometry")
    if counters["wheel_uv_pass"] != {"pass": 104}:
        return fail("all canonical wheel cap UVs must match the traced descriptor mapping")
    if counters["wheel_material_pass"] != {"pass": 104}:
        return fail("all canonical wheel caps must bind the embedded indexed material")
    if counters["integer_scanline_render_pass"] != {"pass": 104}:
        return fail("the integer scanline renderer must complete all 104 resources")
    if counters["native_viewport_clipping_pass"] != {"pass": 104}:
        return fail("native mode-2 viewport clipping must complete all 104 resources")
    if references != {"not_compared": 104}:
        return fail("reference comparison must not pass without original-image validation")

    print(f"canonical_dat_sha256={actual_hash}")
    print(f"canonical_exe_sha256={actual_exe_hash}")
    for field in STAGE_FIELDS:
        print(f"{field}={json.dumps(counters[field], sort_keys=True)}")
    print(f"reference_comparison_status={json.dumps(references, sort_keys=True)}")
    print("Wheel geometry, cap UVs, embedded material, integer scanline output, and native mode-2 viewport clipping pass all 104 resources; angle-byte sources and wheel-group transforms are statically traced, while live values, runtime offsets, row masks, lighting, and matched original appearance remain open.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
