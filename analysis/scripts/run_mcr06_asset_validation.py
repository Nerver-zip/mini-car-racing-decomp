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
EXPECTED_PAIRS = {(model, variant) for model in range(8) for variant in range(13)}
STAGE_FIELDS = (
    "geometry_pass",
    "texture_decode_pass",
    "uv_mapping_pass",
    "material_binding_pass",
    "texture_application_pass",
    "wheel_assembly_pass",
    "gpu_draw_pass",
    "visible_geometry_pass",
)
STAGE_STATUSES = {"pass", "fail", "not_run", "unverified", "not_applicable"}


def fail(message: str) -> int:
    print(f"MCR-06 asset validation failed: {message}", file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--viewer", required=True, type=Path)
    parser.add_argument("--dat", required=True, type=Path)
    parser.add_argument("--xvfb-run", required=True, type=Path)
    args = parser.parse_args()

    if not args.dat.is_file():
        print("SKIP: canonical DAT is not available on this runner")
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
    if data.get("schema_version") != 3 or not isinstance(resources, list):
        return fail("report schema version 3 or resource list is missing")
    if data.get("summary", {}).get("total") != 104 or len(resources) != 104:
        return fail("report does not contain exactly 104 resources")

    pairs: set[tuple[int, int]] = set()
    counters = {field: {} for field in STAGE_FIELDS}
    references: dict[str, int] = {}
    for row in resources:
        pair = (row.get("model_index"), row.get("variant_index"))
        pairs.add(pair)
        for field in STAGE_FIELDS:
            status = row.get(field)
            if status not in STAGE_STATUSES:
                return fail(f"invalid {field} status for resource {pair}")
            counters[field][status] = counters[field].get(status, 0) + 1
        comparison = row.get("reference_comparison_status")
        if comparison not in {"not_compared", "compared_match", "compared_mismatch"}:
            return fail(f"invalid reference comparison status for resource {pair}")
        references[comparison] = references.get(comparison, 0) + 1

    if pairs != EXPECTED_PAIRS:
        return fail("model/variant pairs do not cover the exact 8 by 13 catalog")
    for field in (
        "geometry_pass",
        "texture_decode_pass",
        "uv_mapping_pass",
        "material_binding_pass",
        "texture_application_pass",
        "gpu_draw_pass",
        "visible_geometry_pass",
    ):
        if counters[field].get("pass", 0) != 104:
            return fail(f"the 104-resource required stage {field} did not pass")

    if counters["wheel_assembly_pass"] != {"unverified": 104}:
        return fail("wheel assembly must remain unverified until its native path is traced")
    if references != {"not_compared": 104}:
        return fail("reference comparison must not pass without original-image validation")

    print(f"canonical_dat_sha256={actual_hash}")
    for field in STAGE_FIELDS:
        print(f"{field}={json.dumps(counters[field], sort_keys=True)}")
    print(f"reference_comparison_status={json.dumps(references, sort_keys=True)}")
    print("The report validates observed stages only; unverified stages are not passes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
