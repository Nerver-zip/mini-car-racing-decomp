#!/usr/bin/env python3
"""Compare same-second race captures from a gated-input and no-input run."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any

from PIL import Image, ImageChops


EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
VIEWPORT = (0, 0, 640, 480)
CAR_NEIGHBORHOOD = (280, 190, 380, 250)
HUD_CLOCK = (500, 39, 610, 65)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_run(run_dir: Path) -> tuple[dict[str, Any], str, str]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    hash_path = run_dir / "hash-checks.txt"
    if not report_path.is_file() or not hash_path.is_file():
        raise SystemExit(f"missing runtime report or hash checks under {run_dir}")
    report = json.loads(report_path.read_text(encoding="utf-8"))
    hash_text = hash_path.read_text(encoding="utf-8")
    if EXPECTED_EXE_SHA256 not in hash_text or EXPECTED_DAT_SHA256 not in hash_text:
        raise SystemExit(f"canonical EXE/DAT hashes are not verified in {run_dir}")
    return report, sha256(report_path.read_bytes()), sha256(hash_path.read_bytes())


def load_control_run(
    run_dir: Path,
) -> tuple[dict[str, Any], str | None, str, dict[str, Any] | None, str | None]:
    """Load a probed control report or a hash-checked direct-run manifest."""
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    hash_path = run_dir / "hash-checks.txt"
    if not hash_path.is_file():
        raise SystemExit(f"missing canonical hash checks under {run_dir}")
    hash_text = hash_path.read_text(encoding="utf-8")
    if EXPECTED_EXE_SHA256 not in hash_text or EXPECTED_DAT_SHA256 not in hash_text:
        raise SystemExit(f"canonical EXE/DAT hashes are not verified in {run_dir}")

    if report_path.is_file():
        report = json.loads(report_path.read_text(encoding="utf-8"))
        return report, sha256(report_path.read_bytes()), sha256(hash_path.read_bytes()), None, None

    metadata_path = run_dir / "no-input-control-metadata.json"
    if not metadata_path.is_file():
        raise SystemExit(
            f"missing runtime report or no-input control metadata under {run_dir}"
        )
    metadata_bytes = metadata_path.read_bytes()
    metadata = json.loads(metadata_bytes)
    if metadata.get("schema") != "mcr06-headless-no-input-control.v1":
        raise SystemExit(f"unrecognized no-input control manifest under {run_dir}")
    if (
        metadata.get("canonical_executable_sha256") != EXPECTED_EXE_SHA256
        or metadata.get("canonical_dat_sha256") != EXPECTED_DAT_SHA256
    ):
        raise SystemExit(f"control manifest does not name the canonical build under {run_dir}")
    if metadata.get("input") != "none":
        raise SystemExit(f"control manifest records input under {run_dir}")
    report = {
        "course_choice": metadata.get("course"),
        "model_row": metadata.get("picker_row"),
        "canonical_dat_sha256": metadata.get("canonical_dat_sha256"),
        "controlled_input": None,
    }
    return (
        report,
        None,
        sha256(hash_path.read_bytes()),
        metadata,
        sha256(metadata_bytes),
    )


def pixel_summary(before: Image.Image, after: Image.Image, box: tuple[int, int, int, int]) -> dict[str, Any]:
    before_region = before.crop(box)
    after_region = after.crop(box)
    difference = ImageChops.difference(before_region, after_region)
    changed_mask = ImageChops.lighter(
        ImageChops.lighter(
            difference.getchannel("R"), difference.getchannel("G")
        ),
        difference.getchannel("B"),
    ).point(lambda value: 255 if value else 0)
    changed_pixels = changed_mask.histogram()[255]
    relative_bbox = changed_mask.getbbox()
    absolute_bbox = None
    if relative_bbox is not None:
        absolute_bbox = [
            relative_bbox[0] + box[0],
            relative_bbox[1] + box[1],
            relative_bbox[2] + box[0],
            relative_bbox[3] + box[1],
        ]
    channel_histograms = [channel.histogram() for channel in difference.split()]
    channel_error_sum = sum(
        value * count
        for histogram in channel_histograms
        for value, count in enumerate(histogram)
    )
    total_channel_values = before_region.width * before_region.height * 3
    return {
        "region_xyxy": list(box),
        "pixel_count": before_region.width * before_region.height,
        "changed_pixel_count": changed_pixels,
        "changed_pixel_fraction": round(
            changed_pixels / (before_region.width * before_region.height), 6
        ),
        "changed_bounds_xyxy": absolute_bbox,
        "mean_absolute_channel_error": round(
            channel_error_sum / total_channel_values, 6
        ),
        "max_channel_error": max(
            (
                index
                for histogram in channel_histograms
                for index, count in enumerate(histogram)
                if count and index
            ),
            default=0,
        ),
    }


def bright_yellow_component_summary(
    image: Image.Image, box: tuple[int, int, int, int]
) -> dict[str, Any]:
    """Measure the largest bright-yellow component as a livery-position candidate."""
    left, top, right, bottom = box
    width, height = right - left, bottom - top
    pixels = image.load()
    mask = bytearray(width * height)
    candidate_count = 0
    for local_y in range(height):
        for local_x in range(width):
            red, green, blue = pixels[left + local_x, top + local_y]
            selected = (
                red > 140
                and green > 140
                and blue < 125
                and abs(red - green) < 40
                and green - blue > 50
            )
            index = local_y * width + local_x
            mask[index] = selected
            candidate_count += selected

    visited = bytearray(width * height)
    largest: dict[str, Any] | None = None
    for start, selected in enumerate(mask):
        if not selected or visited[start]:
            continue
        stack = [start]
        visited[start] = 1
        count = sum_x = sum_y = 0
        min_x = width
        min_y = height
        max_x = max_y = -1
        while stack:
            current = stack.pop()
            local_y, local_x = divmod(current, width)
            count += 1
            sum_x += local_x
            sum_y += local_y
            min_x = min(min_x, local_x)
            min_y = min(min_y, local_y)
            max_x = max(max_x, local_x)
            max_y = max(max_y, local_y)
            for dy in (-1, 0, 1):
                next_y = local_y + dy
                if not 0 <= next_y < height:
                    continue
                for dx in (-1, 0, 1):
                    if dx == 0 and dy == 0:
                        continue
                    next_x = local_x + dx
                    if not 0 <= next_x < width:
                        continue
                    neighbor = next_y * width + next_x
                    if mask[neighbor] and not visited[neighbor]:
                        visited[neighbor] = 1
                        stack.append(neighbor)
        if largest is None or count > largest["pixel_count"]:
            largest = {
                "pixel_count": count,
                "bbox_xyxy": [
                    min_x + left,
                    min_y + top,
                    max_x + left + 1,
                    max_y + top + 1,
                ],
                "centroid_xy": [
                    round(left + sum_x / count + 0.5, 3),
                    round(top + sum_y / count + 0.5, 3),
                ],
            }

    return {
        "candidate_pixel_count": candidate_count,
        "largest_8_connected_component": largest,
        "interpretation_boundary": (
            "diagnostic bright-yellow mask for this livery and ROI; not semantic segmentation"
        ),
    }


def compare_yellow_components(
    control: Image.Image,
    driven: Image.Image,
    box: tuple[int, int, int, int],
) -> dict[str, Any]:
    control_summary = bright_yellow_component_summary(control, box)
    driven_summary = bright_yellow_component_summary(driven, box)
    control_component = control_summary["largest_8_connected_component"]
    driven_component = driven_summary["largest_8_connected_component"]
    if control_component is None or driven_component is None:
        deltas = None
    else:
        deltas = {
            "bbox_xyxy": [
                driven_component["bbox_xyxy"][index]
                - control_component["bbox_xyxy"][index]
                for index in range(4)
            ],
            "centroid_xy": [
                round(
                    driven_component["centroid_xy"][index]
                    - control_component["centroid_xy"][index],
                    3,
                )
                for index in range(2)
            ],
        }
    return {
        "region_xyxy": list(box),
        "threshold": "R>140, G>140, B<125, abs(R-G)<40, G-B>50",
        "control": control_summary,
        "gated_input": driven_summary,
        "gated_input_minus_control": deltas,
    }


def capture_at(run_dir: Path, second: int) -> tuple[Image.Image, str]:
    screenshot_path = run_dir / f"picker-{second}s.ppm"
    if not screenshot_path.is_file():
        raise SystemExit(f"missing scheduled screenshot: {screenshot_path}")
    payload = screenshot_path.read_bytes()
    with Image.open(screenshot_path) as opened:
        opened.load()
        image = opened.convert("RGB")
    if image.size != (1024, 768):
        raise SystemExit(f"unexpected Xvfb root image size: {image.size}")
    return image, sha256(payload)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-run", required=True, type=Path)
    parser.add_argument("--control-run", required=True, type=Path)
    parser.add_argument("--seconds", nargs="+", required=True, type=int)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    input_run = args.input_run.resolve()
    control_run = args.control_run.resolve()
    input_report, input_report_sha, input_hashes_sha = load_run(input_run)
    (
        control_report,
        control_report_sha,
        control_hashes_sha,
        control_metadata,
        control_metadata_sha,
    ) = load_control_run(control_run)
    identity_fields = (
        ("course_choice", "model_row", "canonical_dat_sha256")
        if control_metadata is not None
        else (
            "course_choice",
            "model_row",
            "model_dat_ids_by_variant",
            "canonical_dat_sha256",
        )
    )
    mismatches = {
        field: [input_report.get(field), control_report.get(field)]
        for field in identity_fields
        if input_report.get(field) != control_report.get(field)
    }
    if mismatches:
        raise SystemExit(f"run identity mismatch: {json.dumps(mismatches, sort_keys=True)}")
    if input_report.get("course_choice") != "second-next":
        raise SystemExit("the motion comparison is scoped to the two-arrow course")
    model_row = input_report.get("model_row")
    if isinstance(model_row, bool) or not isinstance(model_row, int) or not 0 <= model_row < 8:
        raise SystemExit("the motion comparison requires a picker row from 0 through 7")

    controlled_input = input_report.get("controlled_input") or {}
    gate_logs = controlled_input.get("race_start_gate_logs") or []
    input_log = "\n".join(entry.get("text", "") for entry in gate_logs)
    helper_log = controlled_input.get("sendinput_helper_log") or ""
    if "race-start gate saw" not in input_log or "key-down=1 key-up=1" not in helper_log:
        raise SystemExit("input run lacks a passed race gate and successful SendInput log")
    if control_metadata is None:
        if (control_report.get("controlled_input") or {}).get("sendinput_helper_log"):
            raise SystemExit("control run unexpectedly contains a successful SendInput log")
    else:
        captured_seconds = set(control_metadata.get("capture_seconds", []))
        if not set(args.seconds).issubset(captured_seconds):
            raise SystemExit("control manifest does not include every requested capture second")

    samples = []
    for second in args.seconds:
        input_image, input_image_sha = capture_at(input_run, second)
        control_image, control_image_sha = capture_at(control_run, second)
        regions = {
            "viewport": VIEWPORT,
            "car_neighborhood": CAR_NEIGHBORHOOD,
            "hud_clock": HUD_CLOCK,
        }
        samples.append(
            {
                "runner_second": second,
                "input_screenshot_sha256": input_image_sha,
                "control_screenshot_sha256": control_image_sha,
                "regions": {
                    name: pixel_summary(control_image, input_image, box)
                    for name, box in regions.items()
                },
                "bright_yellow_livery_position_candidate": compare_yellow_components(
                    control_image, input_image, CAR_NEIGHBORHOOD
                ),
            }
        )

    report = {
        "schema": "mcr06-same-second-race-motion-comparison.v1",
        "comparison_scope": (
            "same runner-second captures from a gated Win32-input run and a "
            "no-input control; captures are not frame-locked to simulation ticks"
        ),
        "canonical_executable_sha256": EXPECTED_EXE_SHA256,
        "canonical_dat_sha256": EXPECTED_DAT_SHA256,
        "identity": {
            field: input_report.get(field)
            for field in identity_fields
        },
        "input_run": {
            "directory": str(input_run),
            "report_sha256": input_report_sha,
            "hash_checks_sha256": input_hashes_sha,
            "gate_log": input_log,
            "sendinput_helper_log": helper_log,
        },
        "control_run": {
            "directory": str(control_run),
            "report_sha256": control_report_sha,
            "metadata_sha256": control_metadata_sha,
            "hash_checks_sha256": control_hashes_sha,
            "sendinput_helper_log": None,
            "race_gate_log": (
                "\n".join(
                    entry.get("text", "")
                    for entry in ((control_report.get("controlled_input") or {}).get("race_start_gate_logs") or [])
                )
                if control_metadata is None
                else "not applicable; direct-run control sent no race input"
            ),
            "metadata": control_metadata,
        },
        "samples": samples,
    }
    output_path = args.output.resolve() if args.output else input_run / "same-second-control-pixel-diff.json"
    output_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"report={output_path}")
    print(f"sha256={sha256(output_path.read_bytes())}")
    for sample in samples:
        viewport = sample["regions"]["viewport"]
        car = sample["regions"]["car_neighborhood"]
        print(
            f"second={sample['runner_second']} "
            f"viewport_changed={viewport['changed_pixel_count']}/{viewport['pixel_count']} "
            f"car_neighborhood_changed={car['changed_pixel_count']}/{car['pixel_count']}"
        )
        candidate = sample["bright_yellow_livery_position_candidate"]
        print(
            f"  yellow_candidate_bbox_delta="
            f"{candidate['gated_input_minus_control']['bbox_xyxy'] if candidate['gated_input_minus_control'] else None} "
            f"centroid_delta="
            f"{candidate['gated_input_minus_control']['centroid_xy'] if candidate['gated_input_minus_control'] else None}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
