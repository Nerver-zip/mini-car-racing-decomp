#!/usr/bin/env python3
"""Compare a locked renderer target, its consumer output, and post-Flip pixels."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_ppm_rgb(path: Path) -> tuple[int, int, bytes]:
    """Read a bounded 8-bit binary P6 image without external image packages."""
    data = path.read_bytes()
    position = 0
    whitespace = b" \t\r\n\v\f"

    def token() -> bytes:
        nonlocal position
        while position < len(data):
            if data[position] in whitespace:
                position += 1
            elif data[position] == ord("#"):
                newline = data.find(b"\n", position)
                position = len(data) if newline < 0 else newline + 1
            else:
                break
        start = position
        while position < len(data) and data[position] not in whitespace + b"#":
            position += 1
        value = data[start:position]
        if position < len(data) and data[position] in whitespace:
            delimiter = data[position]
            position += 1
            if delimiter == ord("\r") and position < len(data) and data[position] == ord("\n"):
                position += 1
        return value

    if token() != b"P6":
        raise ValueError(f"{path.name} is not a P6 PPM")
    width, height, max_value = (int(token()) for _ in range(3))
    if width <= 0 or height <= 0 or max_value != 255:
        raise ValueError(f"{path.name} has an unsupported PPM layout")
    pixels = data[position:]
    if len(pixels) != width * height * 3:
        raise ValueError(f"{path.name} pixel payload size does not match its header")
    return width, height, pixels


def compare_post_flip_display(run_dir: Path) -> dict[str, object]:
    report = json.loads(
        (run_dir / "runtime-race-renderer-visibility-probe.json").read_text(
            encoding="utf-8"
        )
    )
    helper = report.get("map_helper_call_entry") or {}
    before = helper.get("breakpoint_frame_capture") or {}
    after = helper.get("directdraw_flip_capture") or {}
    if before.get("status") != "captured" or after.get("status") != "captured":
        return {
            "status": "required_display_capture_missing",
            "before_status": before.get("status"),
            "after_flip_status": after.get("status"),
        }
    before_path = run_dir / str(before.get("path"))
    after_path = run_dir / str(after.get("path"))
    try:
        before_hash = sha256(before_path.read_bytes())
        after_hash = sha256(after_path.read_bytes())
        if before_hash != before.get("sha256") or after_hash != after.get("sha256"):
            return {"status": "display_capture_hash_mismatch"}
        before_width, before_height, before_pixels = read_ppm_rgb(before_path)
        after_width, after_height, after_pixels = read_ppm_rgb(after_path)
    except (OSError, ValueError) as error:
        return {"status": "display_capture_unreadable", "reason": str(error)}
    if (before_width, before_height) != (after_width, after_height):
        return {
            "status": "display_capture_dimensions_changed",
            "before_dimensions": [before_width, before_height],
            "after_dimensions": [after_width, after_height],
        }

    viewport = (0, 0, min(640, before_width), min(480, before_height))
    observed = helper.get("observed_call") or {}
    region = (observed.get("projected_region") or {}).get("signed_i32_endpoints")
    region_values = None
    if isinstance(region, list) and len(region) == 4:
        try:
            x0, y0, x1, y1 = (int(value) for value in region)
        except (TypeError, ValueError):
            x0 = y0 = x1 = y1 = -1
        if 0 <= x0 < x1 <= viewport[2] and 0 <= y0 < y1 <= viewport[3]:
            region_values = (x0, y0, x1, y1)

    viewport_changed = 0
    region_changed = 0
    for y in range(viewport[1], viewport[3]):
        for x in range(viewport[0], viewport[2]):
            offset = (y * before_width + x) * 3
            changed = before_pixels[offset:offset + 3] != after_pixels[offset:offset + 3]
            if changed:
                viewport_changed += 1
                if region_values is not None:
                    x0, y0, x1, y1 = region_values
                    if x0 <= x < x1 and y0 <= y < y1:
                        region_changed += 1
    viewport_pixels = (viewport[2] - viewport[0]) * (viewport[3] - viewport[1])
    region_pixels = (
        (region_values[2] - region_values[0]) * (region_values[3] - region_values[1])
        if region_values is not None else None
    )
    return {
        "status": "compared_after_flip",
        "run_id": run_dir.name,
        "before_capture_boundary": "FUN_0044c0c0 entry, before map-helper output",
        "after_capture_boundary": "return from main-view DirectDraw Flip wrapper FUN_00441650",
        "dimensions": [before_width, before_height],
        "game_viewport_xyxy": list(viewport),
        "viewport_changed_pixels": viewport_changed,
        "viewport_total_pixels": viewport_pixels,
        "viewport_changed_ratio": viewport_changed / viewport_pixels,
        "helper_projected_region_xyxy": list(region_values) if region_values else None,
        "region_changed_pixels": region_changed if region_values else None,
        "region_total_pixels": region_pixels,
        "before_sha256": before_hash,
        "after_flip_sha256": after_hash,
        "interpretation_boundary": (
            "pixel changes measure the displayed private-Xvfb viewport across two "
            "different frame boundaries; they do not establish original-to-viewer parity"
        ),
    }


def compare(run_dir: Path) -> dict[str, object]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    helper = report.get("map_helper_call_entry") or {}
    before = helper.get("mode1_surface_capture") or {}
    after = helper.get("post_413a10_return_capture") or {}
    after_surface = after.get("surface_capture") or {}
    before_layout = before.get("runtime_layout") or {}
    after_layout = after_surface.get("runtime_layout") or {}

    if before.get("status") != "captured" or after_surface.get("status") != "captured":
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "required_capture_missing"}
    if before_layout.get("renderer_address") != after.get("renderer_address"):
        return {
            "schema": "mcr06-call-consumer-surface-comparison.v1",
            "status": "renderer_address_mismatch",
            "before_renderer": before_layout.get("renderer_address"),
            "after_renderer": after.get("renderer_address"),
        }

    fields = (
        "surface_pointer",
        "surface_width",
        "surface_height",
        "clipped_width",
        "origin_x",
        "origin_y",
        "byte_count",
    )
    try:
        before_values = {key: int(before_layout[key], 0) for key in fields}
        after_values = {key: int(after_layout[key], 0) for key in fields}
    except (KeyError, TypeError, ValueError):
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "surface_layout_unparseable"}
    if before_values != after_values:
        return {
            "schema": "mcr06-call-consumer-surface-comparison.v1",
            "status": "surface_layout_changed",
            "before": before_values,
            "after": after_values,
        }

    before_name = before.get("path")
    after_name = after_surface.get("path")
    if not isinstance(before_name, str) or not isinstance(after_name, str):
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "surface_path_missing"}
    before_bytes = (run_dir / before_name).read_bytes()
    after_bytes = (run_dir / after_name).read_bytes()
    byte_count = before_values["byte_count"]
    width = before_values["surface_width"]
    height = before_values["surface_height"]
    if (
        byte_count <= 0
        or byte_count > 4 * 1024 * 1024
        or byte_count != width * height * 2
        or len(before_bytes) != byte_count
        or len(after_bytes) != byte_count
    ):
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "surface_size_mismatch"}
    if sha256(before_bytes) != before.get("sha256"):
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "before_hash_mismatch"}
    if sha256(after_bytes) != after_surface.get("sha256"):
        return {"schema": "mcr06-call-consumer-surface-comparison.v1",
                "status": "after_hash_mismatch"}

    changed = 0
    min_x, min_y, max_x, max_y = width, height, -1, -1
    rows: dict[str, int] = {}
    for index, (old, new) in enumerate(zip(
        struct.iter_unpack("<H", before_bytes),
        struct.iter_unpack("<H", after_bytes),
    )):
        if old[0] == new[0]:
            continue
        x, y = index % width, index // width
        changed += 1
        min_x, min_y = min(min_x, x), min(min_y, y)
        max_x, max_y = max(max_x, x), max(max_y, y)
        rows[str(y)] = rows.get(str(y), 0) + 1
    return {
        "schema": "mcr06-call-consumer-surface-comparison.v1",
        "status": "compared_same_renderer_same_surface",
        "run_id": run_dir.name,
        "comparison_boundary": {
            "before": "FUN_0044c0c0 entry, before map-helper output",
            "after": "caller return at 0x423eba after FUN_00413a10",
        },
        "renderer_address": before_layout["renderer_address"],
        "surface_pointer": hex(before_values["surface_pointer"]),
        "surface_dimensions": [width, height],
        "origin_xy": [before_values["origin_x"], before_values["origin_y"]],
        "changed_rgb565_words": changed,
        "total_rgb565_words": width * height,
        "changed_ratio": changed / (width * height),
        "changed_word_bounds_xyxy_inclusive": (
            [min_x, min_y, max_x, max_y] if changed else None
        ),
        "changed_words_per_row": rows,
        "before_sha256": sha256(before_bytes),
        "after_sha256": sha256(after_bytes),
        "interpretation_boundary": (
            "same renderer and same surface sampled on either side of the helper "
            "plus FUN_00413a10; this does not identify every row-code consumer "
            "or establish original-to-viewer pixel parity"
        ),
    }


def compare_projected_face_target(run_dir: Path) -> dict[str, object]:
    """Check the candidate target buffer fields used by FUN_00417050."""
    report = json.loads(
        (run_dir / "runtime-race-renderer-visibility-probe.json").read_text(
            encoding="utf-8"
        )
    )
    helper = report.get("map_helper_call_entry") or {}
    buffers = helper.get("projected_face_target_buffers") or {}
    lock_binding = helper.get("view_queue_surface_binding") or {}
    before = buffers.get("before_helper") or {}
    after = buffers.get("after_fun_00413a10") or {}
    if before.get("status") != "captured" or after.get("status") != "captured":
        return {"status": "required_target_capture_missing"}
    before_fields = before.get("fields") or {}
    after_fields = after.get("fields") or {}
    names = ("target_pointer", "pitch_words", "row_limit", "renderer_mode_0x100")
    try:
        left = {name: int(before_fields[name], 0) for name in names}
        right = {name: int(after_fields[name], 0) for name in names}
        before_region = tuple(
            int(value, 10) for value in before_fields["region_xyxy"].split(",")
        )
        after_region = tuple(
            int(value, 10) for value in after_fields["region_xyxy"].split(",")
        )
        region_width = int(before_fields["region_width"], 0)
        region_height = int(before_fields["region_height"], 0)
        before_bytes_expected = int(before_fields["byte_count"], 0)
        after_bytes_expected = int(after_fields["byte_count"], 0)
    except (KeyError, TypeError, ValueError):
        return {"status": "target_fields_unparseable"}
    if left != right or before_region != after_region:
        return {
            "status": "target_layout_or_pointer_changed",
            "before": left,
            "after": right,
            "before_region_xyxy": list(before_region),
            "after_region_xyxy": list(after_region),
        }
    if (
        len(before_region) != 4
        or before_region[2] - before_region[0] != region_width
        or before_region[3] - before_region[1] != region_height
        or region_width <= 0
        or region_height <= 0
        or before_region[0] < 0
        or before_region[2] > left["pitch_words"]
        or before_region[1] < 0
        or before_region[3] > left["row_limit"]
    ):
        return {"status": "target_region_outside_layout"}
    expected_bytes = ((region_height - 1) * left["pitch_words"] + region_width) * 2
    if before_bytes_expected != expected_bytes or after_bytes_expected != expected_bytes:
        return {
            "status": "target_byte_count_disagrees_with_region",
            "expected_bytes": expected_bytes,
            "before_bytes": before_bytes_expected,
            "after_bytes": after_bytes_expected,
        }
    before_path = run_dir / str(before.get("path"))
    after_path = run_dir / str(after.get("path"))
    before_bytes = before_path.read_bytes()
    after_bytes = after_path.read_bytes()
    if len(before_bytes) != expected_bytes or len(after_bytes) != expected_bytes:
        return {"status": "target_capture_size_mismatch"}
    before_hash, after_hash = sha256(before_bytes), sha256(after_bytes)
    if before_hash != before.get("sha256") or after_hash != after.get("sha256"):
        return {"status": "target_capture_hash_mismatch"}
    pitch = left["pitch_words"]
    width, height = region_width, region_height
    try:
        lock_surface_pointer = int(
            lock_binding.get("locked_surface_pointer_argument", ""), 0
        )
        lock_pitch = int(lock_binding.get("half_pitch_argument", ""), 0)
    except (TypeError, ValueError):
        lock_surface_pointer = None
        lock_pitch = None
    lock_matches = {
        "view_queue_status_matched": lock_binding.get("status") == "matched",
        "locked_pointer_matches_renderer_plus_0x104": (
            lock_surface_pointer == left["target_pointer"]
        ),
        "half_pitch_matches_renderer_plus_0x108": (
            lock_pitch == left["pitch_words"]
        ),
        "view_this_matches_map_helper_scene": (
            lock_binding.get("view_call_this")
            == lock_binding.get("map_helper_scene_this")
        ),
        "return_address_is_FUN_004215c0_callsite": (
            lock_binding.get("view_call_return_address") == "0x421885"
        ),
    }
    changed = 0
    min_x, min_y, max_x, max_y = before_region[2], before_region[3], -1, -1
    for y in range(height):
        row_offset = y * pitch * 2
        for x in range(width):
            offset = row_offset + x * 2
            old = struct.unpack_from("<H", before_bytes, offset)[0]
            new = struct.unpack_from("<H", after_bytes, offset)[0]
            if old == new:
                continue
            changed += 1
            min_x = min(min_x, before_region[0] + x)
            min_y = min(min_y, before_region[1] + y)
            max_x = max(max_x, before_region[0] + x)
            max_y = max(max_y, before_region[1] + y)
    return {
        "status": "compared_same_target_buffer",
        "field_basis": buffers.get("field_basis"),
        "runtime_target_role": (
            "DirectDraw locked surface pixel buffer"
            if all(lock_matches.values())
            else "unresolved renderer target candidate"
        ),
        "target_pointer": hex(left["target_pointer"]),
        "pitch_words": pitch,
        "row_limit": left["row_limit"],
        "sampled_region_xyxy": list(before_region),
        "renderer_mode_0x100": left["renderer_mode_0x100"],
        "directdraw_lock_binding": {
            "status": "matched" if all(lock_matches.values()) else "unresolved",
            "locked_surface_pointer_argument": lock_binding.get(
                "locked_surface_pointer_argument"
            ),
            "half_pitch_argument": lock_binding.get("half_pitch_argument"),
            "comparisons": lock_matches,
            "static_basis": lock_binding.get("static_basis"),
        },
        "changed_rgb565_words": changed,
        "total_rgb565_words": width * height,
        "changed_ratio": changed / (width * height),
        "changed_word_bounds_xyxy_inclusive": (
            [min_x, min_y, max_x, max_y] if changed else None
        ),
        "before_sha256": before_hash,
        "after_sha256": after_hash,
        "interpretation_boundary": (
            "FUN_00417050 target fields equal the DirectDraw Lock pointer/pitch "
            "only when all live callsite comparisons pass; post-Flip display "
            "timing and original-to-viewer parity remain separate questions"
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-dir", required=True, type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = compare(args.run_dir)
    result["post_flip_display_comparison"] = compare_post_flip_display(args.run_dir)
    result["projected_face_target_candidate"] = compare_projected_face_target(
        args.run_dir
    )
    output = args.output or args.run_dir / "map-call-consumer-surface-comparison.json"
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(output)
    print(json.dumps(result, indent=2))
    return 0 if (
        result.get("status") == "compared_same_renderer_same_surface"
        or result["projected_face_target_candidate"].get("status")
        == "compared_same_target_buffer"
        or result["post_flip_display_comparison"].get("status")
        == "compared_after_flip"
    ) else 2


if __name__ == "__main__":
    raise SystemExit(main())
