#!/usr/bin/env python3
"""Compare a paused FUN_0044c0c0 rectangle with a color mask in that frame.

This reports threshold-mask overlap only. It does not infer the native
rectangle endpoint convention, identify a full vehicle silhouette, or score
viewer parity.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image


DEFAULT_ROI = (280, 195, 385, 245)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_roi(value: str) -> tuple[int, int, int, int]:
    try:
        coordinates = tuple(int(part, 10) for part in value.split(","))
    except ValueError as error:
        raise argparse.ArgumentTypeError("ROI must be x0,y0,x1,y1 integers") from error
    if len(coordinates) != 4:
        raise argparse.ArgumentTypeError("ROI must be x0,y0,x1,y1 integers")
    x0, y0, x1, y1 = coordinates
    if x0 < 0 or y0 < 0 or x1 <= x0 or y1 <= y0:
        raise argparse.ArgumentTypeError("ROI must be a positive half-open rectangle")
    return coordinates


def threshold_mask(rgb: Image.Image, roi: tuple[int, int, int, int]) -> list[list[bool]]:
    x0, y0, x1, y1 = roi
    pixels = rgb.load()
    mask = []
    for y in range(y0, y1):
        row = []
        for x in range(x0, x1):
            red, green, blue = pixels[x, y]
            row.append(red > 170 and green > 145 and blue < 105 and red - green < 70)
        mask.append(row)
    return mask


def connected_components(
    mask: list[list[bool]],
    roi: tuple[int, int, int, int],
    rectangle: tuple[int, int, int, int],
) -> list[dict[str, object]]:
    roi_x0, roi_y0, _, _ = roi
    rect_x0, rect_y0, rect_x1, rect_y1 = rectangle
    height = len(mask)
    width = len(mask[0]) if height else 0
    visited: set[tuple[int, int]] = set()
    components = []

    for y in range(height):
        for x in range(width):
            if not mask[y][x] or (x, y) in visited:
                continue
            visited.add((x, y))
            stack = [(x, y)]
            count = 0
            inside = 0
            min_x = max_x = x
            min_y = max_y = y
            while stack:
                current_x, current_y = stack.pop()
                count += 1
                absolute_x = roi_x0 + current_x
                absolute_y = roi_y0 + current_y
                inside += (
                    rect_x0 <= absolute_x < rect_x1
                    and rect_y0 <= absolute_y < rect_y1
                )
                min_x = min(min_x, current_x)
                max_x = max(max_x, current_x)
                min_y = min(min_y, current_y)
                max_y = max(max_y, current_y)
                for next_y in range(max(0, current_y - 1), min(height, current_y + 2)):
                    for next_x in range(max(0, current_x - 1), min(width, current_x + 2)):
                        if mask[next_y][next_x] and (next_x, next_y) not in visited:
                            visited.add((next_x, next_y))
                            stack.append((next_x, next_y))
            components.append(
                {
                    "pixels": count,
                    "bbox_xyxy": [
                        roi_x0 + min_x,
                        roi_y0 + min_y,
                        roi_x0 + max_x + 1,
                        roi_y0 + max_y + 1,
                    ],
                    "pixels_inside_call_rectangle": inside,
                }
            )
    return sorted(components, key=lambda component: (-int(component["pixels"]), component["bbox_xyxy"]))


def changed_pixels(first: Image.Image, second: Image.Image, box: tuple[int, int, int, int]) -> int:
    first_bytes = first.crop(box).tobytes()
    second_bytes = second.crop(box).tobytes()
    return sum(
        first_bytes[index:index + 3] != second_bytes[index:index + 3]
        for index in range(0, len(first_bytes), 3)
    )


def compare_run(
    run_dir: Path,
    roi: tuple[int, int, int, int],
    viewport: tuple[int, int, int, int],
    reference_run: Path | None = None,
) -> dict[str, object]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    helper = report.get("map_helper_call_entry")
    if not isinstance(helper, dict) or helper.get("status") != "captured":
        raise ValueError("runtime report has no captured map-helper call entry")
    observation = helper.get("observed_call")
    if not isinstance(observation, dict):
        raise ValueError("runtime report has no parsed call-entry arguments")
    endpoints = observation.get("projected_region", {}).get("signed_i32_endpoints")
    if not isinstance(endpoints, list) or len(endpoints) != 4:
        raise ValueError("runtime report has no signed four-endpoint rectangle")
    rectangle = tuple(int(value) for value in endpoints)

    frame_info = helper.get("breakpoint_frame_capture") or {}
    frame_name = frame_info.get("path")
    if not isinstance(frame_name, str):
        raise ValueError("runtime report has no breakpoint frame path")
    frame_path = run_dir / frame_name
    frame_bytes = frame_path.read_bytes()
    frame_hash = sha256(frame_bytes)
    expected_frame_hash = frame_info.get("sha256")
    if expected_frame_hash != frame_hash:
        raise ValueError("breakpoint frame hash does not match the runtime report")
    with Image.open(frame_path) as image:
        root_rgb = image.convert("RGB")
    viewport_x0, viewport_y0, viewport_x1, viewport_y1 = viewport
    if viewport_x1 - viewport_x0 != 640 or viewport_y1 - viewport_y0 != 480:
        raise ValueError("the current MCR-06 DirectDraw mode requires a 640x480 viewport")
    if viewport_x0 < 0 or viewport_y0 < 0 or viewport_x1 > root_rgb.width or viewport_y1 > root_rgb.height:
        raise ValueError("viewport extends beyond the private Xvfb root capture")
    rgb = root_rgb.crop(viewport)
    if roi[2] > rgb.width or roi[3] > rgb.height:
        raise ValueError("ROI extends beyond the paused frame")

    mask = threshold_mask(rgb, roi)
    roi_x0, roi_y0, roi_x1, roi_y1 = roi
    rect_x0, rect_y0, rect_x1, rect_y1 = rectangle
    mask_pixels = 0
    inside_pixels = 0
    min_x = min_y = None
    max_x = max_y = None
    for local_y, row in enumerate(mask):
        for local_x, selected in enumerate(row):
            if not selected:
                continue
            x = roi_x0 + local_x
            y = roi_y0 + local_y
            mask_pixels += 1
            inside_pixels += rect_x0 <= x < rect_x1 and rect_y0 <= y < rect_y1
            min_x = x if min_x is None else min(min_x, x)
            min_y = y if min_y is None else min(min_y, y)
            max_x = x if max_x is None else max(max_x, x)
            max_y = y if max_y is None else max(max_y, y)

    renderers = (report.get("capture") or {}).get("renderers", [])
    visibility = renderers[0].get("visibility_map_call", {}) if renderers else {}
    lineage = visibility.get("dispatch_owner_lineage", {})
    map_id = (lineage.get("map_resource_id_candidate") or {}).get("value")
    selection = report.get("selection_attempt") or {}
    model_ids = report.get("model_dat_ids_by_variant") or []
    source_model_id = model_ids[8] if len(model_ids) > 8 else None
    bbox = (
        [min_x, min_y, max_x + 1, max_y + 1]
        if mask_pixels
        else None
    )
    result = {
        "schema": "mcr06-map-call-rectangle-pixel-comparison.v1",
        "run_id": run_dir.name,
        "source_frame": frame_name,
        "source_frame_sha256": frame_hash,
        "source_root_dimensions": list(root_rgb.size),
        "game_viewport_xyxy_in_root": list(viewport),
        "screenshot_boundary": frame_info.get("boundary"),
        "selected_vehicle": {
            "picker_row": report.get("model_row"),
            "label": selection.get("expected_label"),
            "model_resource_id": source_model_id,
            "variant": 8,
        },
        "course": {
            "choice": report.get("course_choice"),
            "owner_field_value": map_id,
            "grid_sha256": (
                (visibility.get("visibility_map_object") or {})
                .get("grid_summary", {})
                .get("sha256")
            ),
        },
        "call": {
            "function_va": observation.get("function_va"),
            "rectangle_xyxy": list(rectangle),
            "projected_x_raw": (
                observation.get("stack_arguments", {})
                .get("param_7_projected_x_offset_raw", {})
                .get("hex")
            ),
            "projected_y_raw": (
                observation.get("stack_arguments", {})
                .get("param_8_projected_y_offset_raw", {})
                .get("hex")
            ),
            "projection_units": "unresolved",
        },
        "yellow_pixel_mask": {
            "roi_xyxy": list(roi),
            "predicate": "R>170 and G>145 and B<105 and R-G<70",
            "pixels_in_roi": mask_pixels,
            "pixels_inside_rectangle": inside_pixels,
            "pixels_outside_rectangle": mask_pixels - inside_pixels,
            "fraction_inside": inside_pixels / mask_pixels if mask_pixels else None,
            "bbox_xyxy": bbox,
            "8_connected_components_largest_first": connected_components(
                mask, roi, rectangle
            ),
        },
        "rectangle_membership_convention": (
            "half-open x0<=x<x1, y0<=y<y1 for the threshold calculation; "
            "native endpoint convention remains unverified"
        ),
        "interpretation_boundary": (
            "color-threshold overlap only; not full vehicle silhouette, and "
            "not a rendering-parity result"
        ),
    }
    if reference_run is not None:
        reference_report_path = reference_run / "runtime-race-renderer-visibility-probe.json"
        reference_report = json.loads(reference_report_path.read_text(encoding="utf-8"))
        reference_helper = reference_report.get("map_helper_call_entry") or {}
        reference_frame_info = reference_helper.get("breakpoint_frame_capture") or {}
        reference_frame_path = reference_run / reference_frame_info.get("path", "")
        reference_bytes = reference_frame_path.read_bytes()
        reference_hash = sha256(reference_bytes)
        if reference_hash != reference_frame_info.get("sha256"):
            raise ValueError("reference breakpoint frame hash does not match its runtime report")
        with Image.open(reference_frame_path) as reference_image:
            reference_root_rgb = reference_image.convert("RGB")
        reference_viewport = reference_root_rgb.crop(viewport)
        if reference_viewport.size != rgb.size:
            raise ValueError("reference and current game viewport sizes differ")
        reference_observation = reference_helper.get("observed_call") or {}
        result["reference_frame_comparison"] = {
            "reference_run_id": reference_run.name,
            "reference_frame": reference_frame_info.get("path"),
            "reference_frame_sha256": reference_hash,
            "reference_runner_second": reference_report.get("map_helper_call_entry", {}).get(
                "scheduled_after_runner_second"
            ),
            "current_runner_second": helper.get("scheduled_after_runner_second"),
            "reference_rectangle_xyxy": (
                reference_observation.get("projected_region", {}).get("signed_i32_endpoints")
            ),
            "current_rectangle_xyxy": list(rectangle),
            "reference_projected_x_raw": (
                reference_observation.get("stack_arguments", {})
                .get("param_7_projected_x_offset_raw", {})
                .get("hex")
            ),
            "current_projected_x_raw": result["call"]["projected_x_raw"],
            "reference_projected_y_raw": (
                reference_observation.get("stack_arguments", {})
                .get("param_8_projected_y_offset_raw", {})
                .get("hex")
            ),
            "current_projected_y_raw": result["call"]["projected_y_raw"],
            "changed_pixels": {
                "game_viewport": changed_pixels(reference_viewport, rgb, (0, 0, 640, 480)),
                "comparison_roi": changed_pixels(reference_viewport, rgb, roi),
            },
            "timing_boundary": (
                "two independently paused screenshots with active HUD clocks; "
                "not a simulation-tick-locked pair"
            ),
        }
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-dir", required=True, type=Path)
    parser.add_argument("--roi", type=parse_roi, default=DEFAULT_ROI)
    parser.add_argument(
        "--viewport",
        type=parse_roi,
        default=(0, 0, 640, 480),
        help="game viewport x0,y0,x1,y1 in the private Xvfb root (default: 0,0,640,480)",
    )
    parser.add_argument(
        "--reference-run",
        type=Path,
        help="optional earlier run directory for paused-frame and call-argument comparison",
    )
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = compare_run(args.run_dir, args.roi, args.viewport, args.reference_run)
    output = args.output or args.run_dir / "map-call-entry-moving-rectangle-pixel-comparison.json"
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(output)
    print(f"mask_pixels={result['yellow_pixel_mask']['pixels_in_roi']}")
    print(f"inside_rectangle={result['yellow_pixel_mask']['pixels_inside_rectangle']}")
    print(f"fraction_inside={result['yellow_pixel_mask']['fraction_inside']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
