#!/usr/bin/env python3
"""Compare a WineDbg-paused mode-1 RGB565 car surface to its paused display."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

from PIL import Image


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def average_rgb565_pair(left: int, right: int) -> int:
    red = (((left & 0xF800) + (right & 0xF800)) >> 1) & 0xF800
    green = (((left & 0x07E0) + (right & 0x07E0)) >> 1) & 0x07E0
    blue = (((left & 0x001F) + (right & 0x001F)) >> 1) & 0x001F
    return red | green | blue


def decode_rgb565(pixel: int) -> tuple[int, int, int]:
    red = (pixel >> 11) & 0x1F
    green = (pixel >> 5) & 0x3F
    blue = pixel & 0x1F
    return (
        (red << 3) | (red >> 2),
        (green << 2) | (green >> 4),
        (blue << 3) | (blue >> 2),
    )


def compare_run(run_dir: Path, viewport: tuple[int, int, int, int]) -> dict[str, object]:
    report_path = run_dir / "runtime-race-renderer-visibility-probe.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    helper = report.get("map_helper_call_entry") or {}
    capture = helper.get("mode1_surface_capture") or {}
    if capture.get("status") != "captured":
        raise ValueError("runtime report has no verified GDB mode-1 surface capture")

    hint = capture.get("hint") or {}
    layout = capture.get("runtime_layout") or {}
    width = int(layout["surface_width"])
    height = int(layout["surface_height"])
    clipped_width = int(layout["clipped_width"])
    origin_x = int(layout["origin_x"])
    origin_y = int(layout["origin_y"])
    byte_count = int(layout["byte_count"])
    expected_byte_count = width * height * 2
    if byte_count != expected_byte_count or byte_count > 4 * 1024 * 1024:
        raise ValueError("mode-1 surface dimensions exceed the recorded bounded layout")
    if clipped_width <= 0 or clipped_width > width or clipped_width % 2:
        raise ValueError("mode-1 clipped width is invalid")

    surface_name = capture.get("path")
    if not isinstance(surface_name, str):
        raise ValueError("runtime report has no raw surface-buffer path")
    surface_path = run_dir / surface_name
    surface_bytes = surface_path.read_bytes()
    surface_hash = sha256(surface_bytes)
    if surface_hash != capture.get("sha256"):
        raise ValueError("raw RGB565 buffer hash does not match the runtime report")
    if len(surface_bytes) != byte_count:
        raise ValueError("raw RGB565 buffer length does not match its recorded dimensions")

    frame_info = helper.get("breakpoint_frame_capture") or {}
    frame_path = run_dir / str(frame_info.get("path", ""))
    frame_bytes = frame_path.read_bytes()
    frame_hash = sha256(frame_bytes)
    if frame_hash != frame_info.get("sha256"):
        raise ValueError("paused root frame hash does not match the runtime report")
    with Image.open(frame_path) as source:
        root_image = source.convert("RGB")
    vx0, vy0, vx1, vy1 = viewport
    if vx0 < 0 or vy0 < 0 or vx1 > root_image.width or vy1 > root_image.height:
        raise ValueError("game viewport extends beyond the paused root capture")
    game_image = root_image.crop(viewport)

    output_width = clipped_width // 2
    output_height = height
    output_rect = [origin_x, origin_y, origin_x + output_width, origin_y + output_height]
    left, top, right, bottom = output_rect
    if left < 0 or top < 0 or right > game_image.width or bottom > game_image.height:
        raise ValueError("mode-1 output rectangle extends beyond the game viewport")

    words = [word[0] for word in struct.iter_unpack("<H", surface_bytes)]
    compared = exact = within_one = error_sum = max_error = 0
    predicted_rgb = bytearray()
    screenshot_rgb = bytearray()
    for y in range(output_height):
        for x in range(output_width):
            index = y * width + x * 2
            first, second = words[index], words[index + 1]
            if first == 0 or second == 0:
                continue
            predicted = decode_rgb565(average_rgb565_pair(first, second))
            actual = game_image.getpixel((left + x, top + y))
            errors = [abs(predicted[channel] - actual[channel]) for channel in range(3)]
            compared += 1
            exact += predicted == actual
            within_one += max(errors) <= 1
            error_sum += sum(errors)
            max_error = max(max_error, *errors)
            predicted_rgb.extend(predicted)
            screenshot_rgb.extend(actual)

    return {
        "schema": "mcr06-paused-mode1-surface-comparison.v1",
        "run_id": run_dir.name,
        "surface_capture": {
            "path": surface_path.name,
            "sha256": surface_hash,
            "renderer_address": layout.get("renderer_address"),
            "surface_pointer": layout.get("surface_pointer"),
            "source_memory_sample_second": hint.get("source_capture_second"),
            "source_screenshot_sha256": hint.get("source_screenshot_sha256"),
            "width": width,
            "height": height,
            "clipped_width": clipped_width,
            "origin_xy": [origin_x, origin_y],
            "byte_count": byte_count,
            "pixel_format": "RGB565",
        },
        "paused_display": {
            "path": frame_path.name,
            "sha256": frame_hash,
            "root_dimensions": list(root_image.size),
            "game_viewport_xyxy_in_root": list(viewport),
            "mode1_output_rect_xyxy": output_rect,
        },
        "comparison": {
            "status": "compared_fully_covered_horizontal_pairs",
            "compared_pixels": compared,
            "exact_rgb888_matches": exact,
            "exact_match_ratio": exact / compared if compared else None,
            "within_one_channel_level_pixels": within_one,
            "mean_abs_channel_error": error_sum / (compared * 3) if compared else None,
            "max_channel_error": max_error,
            "predicted_rgb_sha256": sha256(bytes(predicted_rgb)),
            "screenshot_sample_rgb_sha256": sha256(bytes(screenshot_rgb)),
            "zero_or_partially_covered_pairs_excluded": True,
            "same_process_pause": True,
            "render_tick_identity": "unverified; surface buffer may reflect the last completed draw at call entry",
        },
        "interpretation_boundary": (
            "mode-1 renderer surface compared at the call-entry pause; this is "
            "not a full-screen DirectDraw-buffer capture or viewer-parity claim"
        ),
    }


def parse_viewport(value: str) -> tuple[int, int, int, int]:
    try:
        coordinates = tuple(int(part, 10) for part in value.split(","))
    except ValueError as error:
        raise argparse.ArgumentTypeError("viewport must be x0,y0,x1,y1 integers") from error
    if len(coordinates) != 4:
        raise argparse.ArgumentTypeError("viewport must be x0,y0,x1,y1 integers")
    x0, y0, x1, y1 = coordinates
    if x0 < 0 or y0 < 0 or x1 - x0 != 640 or y1 - y0 != 480:
        raise argparse.ArgumentTypeError("viewport must describe a 640x480 game area")
    return coordinates


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-dir", required=True, type=Path)
    parser.add_argument("--viewport", type=parse_viewport, default=(0, 0, 640, 480))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = compare_run(args.run_dir, args.viewport)
    output = args.output or args.run_dir / "map-call-entry-mode1-surface-comparison.json"
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(output)
    print(json.dumps(result["comparison"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
