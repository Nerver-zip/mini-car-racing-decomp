#!/usr/bin/env python3
"""Render binary-silhouette overlays for the shared picker projection fit."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from calibrate_mcr06_picker_projection import (
    ROW_BY_LABEL,
    load_frame,
    projection,
)
from score_mcr06_picker_silhouette import iou, parse_labeled_path, picker_mask


UPSCALE = 2
TILE_SIZE = (168 * UPSCALE, 84 * UPSCALE)
CORAL = (255, 127, 96)
CYAN = (70, 220, 234)
OVERLAP = (244, 246, 250)
BACKGROUND = (22, 27, 36)
PANEL = (31, 38, 49)
TEXT = (235, 239, 245)
MUTED = (178, 190, 204)


def font(size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
        Path("/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf"),
    )
    for path in candidates:
        if path.is_file():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default()


def overlay(reference: Image.Image, candidate: Image.Image | None = None) -> Image.Image:
    image = Image.new("RGB", reference.size, PANEL)
    out = image.load()
    ref = reference.load()
    cand = candidate.load() if candidate is not None else None
    for y in range(reference.height):
        for x in range(reference.width):
            is_ref = ref[x, y] != 0
            is_candidate = cand is not None and cand[x, y] != 0
            if is_ref and is_candidate:
                out[x, y] = OVERLAP
            elif is_ref:
                out[x, y] = CORAL
            elif is_candidate:
                out[x, y] = CYAN
    return image.resize(TILE_SIZE, Image.Resampling.NEAREST)


def frame_at(directory: Path, angle: int):
    path = next((item for item in directory.glob(f"angle-{angle:03d}*.png")), None)
    if path is None:
        raise ValueError(f"missing {angle} degree capture in {directory}")
    return load_frame(path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original-image", action="append", required=True, metavar="LABEL=PATH")
    parser.add_argument("--angle-report", required=True, type=Path)
    parser.add_argument("--fit-report", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    originals = dict(parse_labeled_path(value, "=") for value in args.original_image)
    if len(originals) != 8 or set(originals) != set(ROW_BY_LABEL):
        raise ValueError("supply exactly one original image for each picker label")
    angle_data = json.loads(args.angle_report.read_text(encoding="utf-8"))
    fit_data = json.loads(args.fit_report.read_text(encoding="utf-8"))
    shared = fit_data.get("shared_fit")
    if (fit_data.get("schema_version") != 1
            or fit_data.get("comparison_status") != "shared_projection_fit_diagnostic"
            or not isinstance(shared, dict)):
        raise ValueError("unsupported or incomplete projection fit report")
    comparisons = angle_data.get("comparisons")
    if not isinstance(comparisons, list):
        raise ValueError("angle report has no comparisons list")

    original_masks = {label: picker_mask(path) for label, path in originals.items()}
    candidates = {}
    for label, row in ROW_BY_LABEL.items():
        comparison = next((item for item in comparisons
                           if item.get("original_label") == label
                           and item.get("candidate_variant") == f"model{row}-v8"), None)
        if comparison is None:
            raise ValueError(f"angle report has no matching variant-8 sweep for {label}")
        directory = Path(str(comparison["candidate_directory"]))
        unadjusted_angle = int(fit_data["unadjusted_best_yaw"]["rows"][label]["yaw_degrees"])
        shared_angle = int(shared["rows"][label]["yaw_degrees"])
        candidates[label] = {
            "unadjusted_frame": frame_at(directory, unadjusted_angle),
            "shared_frame": frame_at(directory, shared_angle),
            "unadjusted_angle": unadjusted_angle,
            "shared_angle": shared_angle,
        }

    width = 1120
    title_height = 100
    row_height = 228
    footer_height = 70
    canvas = Image.new(
        "RGB", (width, title_height + row_height * 8 + footer_height), BACKGROUND
    )
    draw = ImageDraw.Draw(canvas)
    title_font = font(24)
    label_font = font(18)
    body_font = font(15)
    small_font = font(13)
    draw.text((32, 20), "Picker projection fit: binary silhouette overlays", fill=TEXT, font=title_font)
    draw.text((32, 56), "Coral: original only   Cyan: viewer only   White: overlap", fill=MUTED, font=body_font)
    columns = [32, 384, 736]
    draw.text((columns[0], 78), "Original thumbnail", fill=TEXT, font=small_font)
    draw.text((columns[1], 78), "Captured viewer projection", fill=TEXT, font=small_font)
    draw.text((columns[2], 78), "One shared fit", fill=TEXT, font=small_font)

    scale = float(shared["uniform_scale"])
    dx = float(shared["translation_x_px"])
    dy = float(shared["translation_y_px"])
    unadjusted_mean = float(fit_data["unadjusted_best_yaw"]["mean_iou"])
    for row_number, label in enumerate(sorted(ROW_BY_LABEL, key=ROW_BY_LABEL.get)):
        y = title_height + row_number * row_height
        draw.text((32, y + 4), f"{ROW_BY_LABEL[label]}  {label}", fill=TEXT, font=label_font)
        ref = original_masks[label]
        entries = candidates[label]
        unadjusted = projection(entries["unadjusted_frame"], 1.0, 0.0, 0.0)
        fitted = projection(entries["shared_frame"], scale, dx, dy)
        tiles = (
            overlay(ref),
            overlay(ref, unadjusted),
            overlay(ref, fitted),
        )
        for column, tile in enumerate(tiles):
            canvas.paste(tile, (columns[column], y + 30))
        unadjusted_iou = iou(ref, unadjusted)
        shared_iou = iou(ref, fitted)
        draw.text(
            (columns[1], y + 30 + TILE_SIZE[1] + 4),
            f"yaw {entries['unadjusted_angle']}°   IoU {unadjusted_iou:.4f}",
            fill=MUTED, font=small_font,
        )
        draw.text(
            (columns[2], y + 30 + TILE_SIZE[1] + 4),
            f"yaw {entries['shared_angle']}°   IoU {shared_iou:.4f}",
            fill=MUTED, font=small_font,
        )

    footer_y = title_height + row_height * 8 + 12
    draw.text(
        (32, footer_y),
        f"Shared fit: scale {scale:.4f}, translation ({dx:+.1f}, {dy:+.1f}) px; "
        f"mean IoU {unadjusted_mean:.6f} to {float(shared['mean_iou']):.6f}, "
        f"{int(shared['improved_rows_vs_unadjusted'])}/8 rows improve.",
        fill=TEXT, font=body_font,
    )
    draw.text(
        (32, footer_y + 24),
        "Shape-only diagnostic; it does not match texture, native lighting, visibility, or rasterization.",
        fill=MUTED, font=small_font,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(args.output, format="PNG", optimize=True)
    print(f"wrote silhouette fit review: {args.output} ({canvas.width}x{canvas.height})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
